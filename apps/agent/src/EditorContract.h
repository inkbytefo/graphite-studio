#pragma once

#include <nlohmann/json.hpp>
#include "core/BrushLibrary.h"
#include <stdexcept>
#include <string>
#include <string_view>

namespace agent {

class ProtocolError : public std::runtime_error {
public:
    ProtocolError(std::string code, const std::string& message, std::size_t operation = 0)
        : std::runtime_error(message), m_Code(std::move(code)), m_Operation(operation) {}
    const std::string& Code() const { return m_Code; }
    std::size_t Operation() const { return m_Operation; }
private:
    std::string m_Code;
    std::size_t m_Operation;
};

inline nlohmann::json DescribeError(const std::exception& error) {
    nlohmann::json data{{"error", error.what()}, {"error_code", "execution_error"}};
    if (const auto* protocol = dynamic_cast<const ProtocolError*>(&error)) {
        data["error_code"] = protocol->Code();
        if (protocol->Operation()) data["operation_index"] = protocol->Operation();
    } else if (dynamic_cast<const nlohmann::json::exception*>(&error)) {
        data["error_code"] = "invalid_argument";
    }
    return data;
}

inline bool IsInspectionTool(std::string_view name) {
    return name == "list_brush_presets" || name == "get_editor_contract" || name == "inspect_document" || name == "preview_document" ||
        name == "sample_pixel" || name == "inspect_histogram";
}

inline nlohmann::json BrushCatalog() {
    auto entries = nlohmann::json::array();
    for (const auto& preset : core::BuiltinBrushes()) {
        entries.push_back({{"id", preset.id}, {"name", preset.name}, {"family", preset.family},
            {"operation", preset.params.smudge ? "brush.smudge" : "brush.stroke"},
            {"sample", preset.smudgeVisible ? "visible_layers" : "active_layer"}});
    }
    return {{"presets", std::move(entries)}};
}

inline nlohmann::json EditorContract(bool live) {
    using Json = nlohmann::json;
    return {
        {"schema_version", 1}, {"mode", live ? "live" : "standalone"},
        {"coordinate_units", "pixels"},
        {"coordinates", {{"origin", "top_left"}, {"axis_x", "right"}, {"axis_y", "down"},
            {"document_geometry", "source_canvas"}, {"visible_output", "canvas_bounds"},
            {"layer_transform_pivot", "layer_local"}}},
        {"identifiers", {{"document_id", "session_scoped"}, {"layer_id", "document_scoped"},
            {"expected_revision", "required_for_mutation"}, {"proposal_id", "live_session_scoped"}}},
        {"operations_per_batch", 64},
        {"output_jobs", {{"available", !live}, {"concurrent_limit", live ? 0 : 1},
            {"starts_on_first_poll", true}, {"can_cancel_before_publication", true}}},
        {"mutation", {{"atomic_batch", true}, {"preview_mutates_document", false},
            {"requires_desktop_approval", live}}},
        {"errors", Json::array({"invalid_argument", "invalid_edit", "no_document", "revision_conflict",
            "unknown_tool", "unsupported_tool", "editor_busy", "proposal_pending", "proposal_not_found",
            "nothing_to_undo", "unsaved_changes", "output_job_not_found", "io_error", "render_error", "execution_error"})}
    };
}

} // namespace agent
