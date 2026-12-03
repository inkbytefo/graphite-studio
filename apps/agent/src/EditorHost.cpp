#include "core/VectorSvg.h"
#include "EditorHost.h"
#include "EditorContract.h"
#include "ProtocolArguments.h"
#include "core/DocumentCommands.h"

namespace agent {
namespace {
using namespace protocol;

void CheckWritable(const std::filesystem::path& path, bool overwrite) {
    Require(overwrite || !std::filesystem::exists(path), "Target exists. Set overwrite=true to replace it.");
}

std::array<unsigned char, 4> Background(const Json& args) {
    if (!args.contains("background")) return {255, 255, 255, 255};
    const auto& raw = Field(args, "background");
    Require(raw.is_array() && raw.size() == 4, "Background must be [r,g,b,a].");
    std::array<unsigned char, 4> color{};
    for (int i = 0; i < 4; ++i) color[i] = static_cast<unsigned char>(Int(raw[i], 0, 255));
    return color;
}
} // namespace

using namespace protocol;

EditorHost::EditorHost(std::filesystem::path workspace) : m_Workspace(std::filesystem::canonical(workspace)) {
    Require(std::filesystem::is_directory(m_Workspace), "Workspace must be an existing directory.");
}

EditorHost::EditorHost(core::Document& document, render2d::Compositor& compositor, std::uint64_t id, std::uint64_t revision)
    : m_LiveDocument(&document), m_LiveCompositor(&compositor), m_Id(id), m_Revision(revision) {}

render2d::Compositor& EditorHost::Compositor() {
    return m_LiveCompositor ? *m_LiveCompositor : m_Graphics.Get();
}

std::filesystem::path EditorHost::Resolve(const Json& args, bool input) const {
    const auto relative = core::PathFromText(String(Field(args, "path"), 4096));
    Require(relative.is_relative() && !relative.has_root_name(), "Use a workspace-relative path.");
    const auto path = std::filesystem::weakly_canonical(m_Workspace / relative);
    const auto scoped = path.lexically_relative(m_Workspace);
    Require(!scoped.empty() && scoped != "." && *scoped.begin() != "..", "Path is outside the workspace.");
    if (input) Require(std::filesystem::is_regular_file(path), "Input must be an existing regular file.");
    else {
        Require(std::filesystem::is_directory(path.parent_path()), "Output directory does not exist.");
        Require(!std::filesystem::exists(path) || std::filesystem::is_regular_file(path), "Output must be a regular file.");
    }
    return path;
}

core::Document& EditorHost::Document() const {
    if (m_LiveDocument) return *m_LiveDocument;
    Require(m_Document != nullptr, "No document is open.", "no_document");
    return *m_Document;
}

core::Document& EditorHost::RequireRevision(const Json& args) const {
    auto& doc = Document();
    Require(m_Id == Id(args, "document_id") && m_Revision == Id(args, "expected_revision"),
        "Revision conflict. Inspect the document before retrying.", "revision_conflict");
    return doc;
}

void EditorHost::Replace(std::unique_ptr<core::Document> document) {
    m_Graphics.Invalidate();
    m_Document = std::move(document);
    ++m_Id;
    ++m_Revision;
}

Result EditorHost::DescribeOutputJob(OutputJobs::Job& job) {
    const auto& request = job.request;
    const bool save = request.kind == OutputKind::Save;
    const bool sameDocument = m_Document && m_Id == request.document;
    if (save && sameDocument && !job.saveRecorded && job.status == OutputStatus::Completed) {
        m_Document->RecordSnapshotSave(request.path, job.saveRevision);
        job.saveRecorded = true;
    }
    Json result{{"job_id", job.id}, {"kind", save ? "save" : "export"}, {"status", job.StateName()},
        {"progress_percent", job.progress->percent.load()}, {"document_id", request.document},
        {"source_revision", request.revision}, {"path", core::PathText(request.path.lexically_relative(m_Workspace))}};
    if (sameDocument) result["dirty"] = m_Document->Dirty();
    if (!job.error.empty()) {
        result["error"] = job.error;
        result["error_code"] = job.errorCode;
    }
    return {std::move(result), {}};
}

Result EditorHost::Call(const std::string& tool, const Json& args) {
    Require(args.is_object(), "Tool arguments must be an object.");
    if (tool == "get_editor_contract") {
        Fields(args, {});
        return {EditorContract(m_LiveDocument != nullptr), {}};
    }
    if (tool == "list_brush_presets") {
        Fields(args, {});
        return {BrushCatalog(), {}};
    }
    const bool review = tool == "preview_edit" || tool == "edit_document";
    const bool outputJob = tool == "start_output_job" || tool == "output_job_status" || tool == "cancel_output_job";
    if (m_LiveDocument)
        Require(IsInspectionTool(tool) || review, "Tool is unavailable in a live document.", "unsupported_tool");
    else if (!IsInspectionTool(tool) && !review && !outputJob &&
        tool != "open_document" && tool != "new_document" && tool != "close_document" &&
        tool != "undo_document" && tool != "redo_document" && tool != "save_document" && tool != "export_image" && tool != "export_vector_svg")
        throw ProtocolError("unknown_tool", "Unknown tool: " + tool);
    if (outputJob) {
        if (tool == "start_output_job") {
            Fields(args, {"kind", "path", "overwrite", "document_id", "expected_revision"});
            auto& doc = RequireRevision(args);
            Require(!m_OutputJobs.Active(), "An output job is already active. Poll or cancel it first.", "editor_busy");
            const auto kind = String(Field(args, "kind"), 16);
            Require(kind == "save" || kind == "export", "Output job kind must be save or export.");
            const auto path = Resolve(args, false);
            const bool overwrite = args.value("overwrite", false);
            CheckWritable(path, overwrite);
            const bool save = kind == "save";
            return DescribeOutputJob(m_OutputJobs.Start({save ? OutputKind::Save : OutputKind::Export, m_Workspace,
                path, m_Id, m_Revision, overwrite}, doc, save ? nullptr : &Compositor()));
        }
        Fields(args, {"job_id"});
        const auto id = Id(args, "job_id");
        auto* compositor = m_OutputJobs.NeedsGpu(id) ? &Compositor() : nullptr;
        return DescribeOutputJob(tool == "output_job_status" ? m_OutputJobs.Poll(id, compositor) :
            m_OutputJobs.Cancel(id, compositor));
    }
    if (tool == "inspect_document") {
        Fields(args, {});
        return {Describe(), {}};
    }
    if (tool == "preview_document") return Preview(args);
    if (tool == "inspect_histogram") {
        Fields(args, {});
        const auto histogram = Compositor().HistogramRgb(Document().layers);
        return {{{"document_id", m_Id}, {"revision", m_Revision}, {"bins", histogram.luminance},
            {"red", histogram.red}, {"green", histogram.green}, {"blue", histogram.blue}}, {}};
    }
    if (tool == "sample_pixel") {
        Fields(args, {"x", "y"});
        const auto& stack = Document().layers;
        const int x = Int(Field(args, "x"), 0, stack.Width() - 1);
        const int y = Int(Field(args, "y"), 0, stack.Height() - 1);
        const auto color = Compositor().Sample(stack, x, y);
        Require(color.has_value(), "Composite pixel could not be read.");
        return {{{"document_id", m_Id}, {"revision", m_Revision}, {"rgba", *color}}, {}};
    }
    if (tool == "open_document" || tool == "new_document") {
        Require(!m_Document || !m_Document->Dirty(), "Save or close the current document first.");
        std::unique_ptr<core::Document> doc;
        if (tool == "open_document") {
            Fields(args, {"path"});
            std::string error;
            doc = core::Document::Open(Resolve(args, true), error);
            Require(bool(doc), error);
        } else {
            Fields(args, {"name", "width", "height", "background", "ppi"});
            doc = core::Document::Create(String(Field(args, "name"), 1024),
                Int(Field(args, "width"), 1, core::Document::MaxDimension),
                Int(Field(args, "height"), 1, core::Document::MaxDimension), Background(args),
                args.contains("ppi") ? Int(args.at("ppi"), core::LayerStack::MinPpi, core::LayerStack::MaxPpi) : core::LayerStack::DefaultPpi);
            Require(bool(doc), "Invalid document dimensions.");
        }
        Replace(std::move(doc));
        return {Describe(), {}};
    }
    auto& doc = RequireRevision(args);
    if (tool == "close_document") {
        Fields(args, {"document_id", "expected_revision", "discard"});
        Require(!doc.Dirty() || args.value("discard", false), "Unsaved changes. Save or set discard=true.", "unsaved_changes");
        Replace(nullptr);
        return {{{"closed", true}}, {}};
    }
    if (tool == "edit_document" || tool == "preview_edit") {
        const bool preview = tool == "preview_edit";
        if (preview) Fields(args, {"document_id", "expected_revision", "label", "operations", "max_side"});
        else Fields(args, {"document_id", "expected_revision", "label", "operations"});
        const auto& operations = Field(args, "operations");
        Require(operations.is_array() && !operations.empty() && operations.size() <= 64, "Use 1 to 64 operations.");
        const auto label = args.contains("label") ? String(args.at("label"), 160) : "Agent edit";
        Result draft;
        core::commands::RunBatch(doc, label, [&] {
            for (size_t index = 0; index < operations.size(); ++index) {
                try {
                    Require(Edit(doc, operations[index]), "Edit is not valid for the current layer or selection.");
                } catch (const std::exception& error) {
                    throw ProtocolError("invalid_edit", "Operation " + std::to_string(index + 1) + ": " + error.what(), index + 1);
                }
            }
            if (preview) {
                draft = Preview(args.contains("max_side") ? Json{{"max_side", args.at("max_side")}} : Json::object());
                draft.data["draft"] = true;
            }
            return !preview;
        });
        if (preview) return draft;
        ++m_Revision;
        return {Describe(), {}};
    }
    if (tool == "undo_document" || tool == "redo_document") {
        Fields(args, {"document_id", "expected_revision"});
        const bool changed = tool == "undo_document" ? doc.history.Undo(doc.layers) : doc.history.Redo(doc.layers);
        Require(changed, "No history state in that direction.", "nothing_to_undo");
        ++m_Revision;
        return {Describe(), {}};
    }
    if (tool == "save_document" || tool == "export_image" || tool == "export_vector_svg") {
        Require(!m_OutputJobs.Active(), "An output job is already active. Poll or cancel it first.", "editor_busy");
        Fields(args, {"document_id", "expected_revision", "path", "overwrite"});
        const auto path = Resolve(args, false);
        const bool overwrite = args.value("overwrite", false);
        CheckWritable(path, overwrite);
        if (tool == "save_document") {
            std::string error;
            const bool saved = doc.Save(path, error, overwrite);
            Require(saved, error, "io_error");
        } else if (tool == "export_vector_svg") {
            std::string error;
            const bool written=core::ExportSelectedVectors(doc.layers,path,error,overwrite);
            Require(written,error,"io_error");
        } else {
            if (!Compositor().Export(doc.layers, path, overwrite))
                Require(false, Compositor().Error().empty() ? "Export failed. Use PNG, JPEG, BMP or TGA." : std::string(Compositor().Error()));
        }
        return {{{"path", core::PathText(path.lexically_relative(m_Workspace))}, {"document_id", m_Id},
            {"revision", m_Revision}, {"dirty", doc.Dirty()}}, {}};
    }
    throw ProtocolError("unknown_tool", "Unknown tool: " + tool);
}

} // namespace agent
