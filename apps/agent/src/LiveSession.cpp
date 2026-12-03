#include "agent/LiveSession.h"
#include "EditorContract.h"
#include "LiveTransport.h"
#include "core/Image.h"
#include <chrono>
#include <deque>
#include <optional>
#include <stdexcept>

namespace agent {
namespace {

struct Stamp {
    std::uint64_t tab = 0, layers = 0, target = 0, history = 0, layerSelection = 0;
    core::Rect selection;
    std::shared_ptr<const core::Bytes> coverage;
    bool mask = false;
    bool operator==(const Stamp&) const = default;
};

Stamp Capture(const core::Document* doc, std::uint64_t tab) {
    if (!doc) return {};
    const auto* layer = doc->layers.Selected();
    return {tab, doc->layers.Revision(), layer ? layer->id : 0, doc->history.CurrentRevision(), doc->layers.SelectionRevision(),
        doc->selection, doc->selectionPixels, doc->layers.EditingMask()};
}

std::uint64_t Upload(const core::Image& image, gfx::Texture& texture) {
    if (!texture.Create(image.GetWidth(), image.GetHeight(), gfx::PixelFormat::Rgba, gfx::Sampling::Linear) ||
        !texture.Upload(0, 0, image.GetWidth(), image.GetHeight(), image.GetPixels(), std::size_t(image.GetWidth()) * 4))
        throw std::runtime_error("BGFX could not upload the review preview");
    return texture.UiId();
}

} // namespace

struct LiveSession::State {
    explicit State(const std::filesystem::path& path) : transport(path, true) {}
    LiveTransport transport;
    Stamp stamp;
    std::uint64_t revision = 1, nextId = 1;
    struct Proposal {
        std::uint64_t id, tab, revision;
        Json arguments;
        Review view;
        std::array<gfx::Texture, 2> textures;
    };
    std::optional<Proposal> proposal;
    std::optional<bool> decision;
    std::deque<std::pair<std::uint64_t, Json>> receipts;
    std::chrono::steady_clock::time_point nextPoll{};
    std::string status;

    void Observe(const core::Document* doc, std::uint64_t tab) {
        const auto now = Capture(doc, tab);
        if (now == stamp) return;
        stamp = now;
        ++revision;
        if (proposal && proposal->revision != revision) proposal->view.stale = true;
    }

    void Record(const char* result, std::string detail = {}) {
        receipts.emplace_back(proposal->id, Json{{"proposal_id", proposal->id}, {"status", result}, {"detail", std::move(detail)}});
        if (receipts.size() > 32) receipts.pop_front();
        proposal.reset();
    }

    Result Dispatch(const std::string& tool, const Json& args, core::Document* doc, std::uint64_t tab,
                    render2d::Compositor& compositor, bool stable) {
        if (!args.is_object()) throw ProtocolError("invalid_argument", "Expected object arguments.");
        if (tool == "get_editor_contract") {
            if (!args.empty()) throw ProtocolError("invalid_argument", "Contract query has no arguments.");
            return {EditorContract(true), {}};
        }
        if (tool == "list_brush_presets") {
            if (!args.empty()) throw ProtocolError("invalid_argument", "Brush catalog query has no arguments.");
            return {BrushCatalog(), {}};
        }
        if (tool == "proposal_status") {
            if (args.size() != 1 || !args.contains("proposal_id") || !args.at("proposal_id").is_number_unsigned())
                throw ProtocolError("invalid_argument", "A positive proposal_id is required.");
            const auto id = args.at("proposal_id").get<std::uint64_t>();
            if (proposal && proposal->id == id)
                return {{{"proposal_id", id}, {"status", proposal->view.stale ? "stale" : "pending"}}, {}};
            for (const auto& item : receipts)
                if (item.first == id) return {item.second, {}};
            throw ProtocolError("proposal_not_found", "Proposal is unknown or its receipt expired.");
        }
        if (!doc) throw ProtocolError("no_document", "The desktop has no active document.");
        if (!stable) throw ProtocolError("editor_busy", "The desktop is editing. Retry after the active gesture finishes.");
        EditorHost editor(*doc, compositor, tab, revision);
        if (IsInspectionTool(tool))
            return editor.Call(tool, args);
        if (tool != "propose_edit") throw ProtocolError("unsupported_tool", "The tool is unavailable in a live session.");
        if (proposal) throw ProtocolError("proposal_pending", "A proposal is already awaiting a desktop decision.");

        const Json previewArgs = {{"max_side", 512}};
        const auto before = editor.Call("preview_document", previewArgs);
        Result after;
        try {
            Json draft = args;
            draft["max_side"] = 512;
            after = editor.Call("preview_edit", draft);
        } catch (...) {
            stamp = Capture(doc, tab);
            throw;
        }
        stamp = Capture(doc, tab);
        core::Image beforeImage, afterImage;
        if (!beforeImage.LoadFromMemory(before.png) || !afterImage.LoadFromMemory(after.png))
            throw std::runtime_error("Could not display the proposal preview.");
        auto& pending = proposal.emplace();
        pending.id = nextId++;
        pending.tab = tab;
        pending.revision = revision;
        pending.arguments = args;
        pending.view.label = args.value("label", std::string("Agent edit"));
        pending.view.operations = args.at("operations").size();
        pending.view.before = {Upload(beforeImage, pending.textures[0]), beforeImage.GetWidth(), beforeImage.GetHeight()};
        pending.view.after = {Upload(afterImage, pending.textures[1]), afterImage.GetWidth(), afterImage.GetHeight()};
        status = "Agent proposal ready for review.";
        return {{{"proposal_id", pending.id}, {"document_id", tab}, {"revision", revision}, {"status", "pending"}}, {}};
    }
};

LiveSession::LiveSession(const std::filesystem::path& path) : m_State(std::make_unique<State>(path)) {}
LiveSession::~LiveSession() = default;

void LiveSession::Tick(core::Document* doc, std::uint64_t tab, render2d::Compositor& compositor,
                       bool stable, bool canApprove) {
    auto& state = *m_State;
    state.Observe(doc, tab);
    if (state.decision && state.proposal) {
        const bool apply = *state.decision;
        state.decision.reset();
        if (!apply) {
            state.Record("declined");
            state.status = "Agent proposal declined.";
        } else if (!doc || !stable || !canApprove || state.proposal->view.stale || tab != state.proposal->tab) {
            state.Record("stale", "The document or edit target changed.");
            state.status = "Agent proposal expired. Ask for an updated proposal.";
        } else {
            try {
                auto args = state.proposal->arguments;
                args["label"] = std::string("Agent · ") + args.value("label", std::string("Edit"));
                if (args["label"].get_ref<const std::string&>().size() > 160) args["label"] = "Agent edit";
                EditorHost(*doc, compositor, tab, state.revision).Call("edit_document", args);
                state.Observe(doc, tab);
                state.Record("applied");
                state.status = "Agent edit applied. Ctrl+Z to undo.";
            } catch (const std::exception& failure) {
                state.stamp = Capture(doc, tab);
                state.Record("failed", failure.what());
                state.status = "Agent edit could not be applied.";
            }
        }
    }

    const auto now = std::chrono::steady_clock::now();
    if (now < state.nextPoll) return;
    state.nextPoll = now + std::chrono::milliseconds(80);
    state.transport.Poll([&](const std::string& tool, const Json& args) {
        return state.Dispatch(tool, args, doc, tab, compositor, stable);
    });
}

const LiveSession::Review* LiveSession::Pending() const {
    return m_State->proposal ? &m_State->proposal->view : nullptr;
}
void LiveSession::Decide(bool apply) { if (m_State->proposal) m_State->decision = apply; }
std::string LiveSession::TakeStatus() { return std::exchange(m_State->status, {}); }

} // namespace agent
