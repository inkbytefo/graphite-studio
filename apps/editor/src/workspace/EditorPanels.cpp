#include "gui/Workspace.h"
#include "gui/NativeAccessibility.h"
#include "gui/BrandAssets.h"
#include "gui/Theme.h"
#include "core/DocumentCommands.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace gui {
namespace {

struct LayerDragPayload {
    std::uint64_t tab, id;
};

void EmptyPanel() {
    ImGui::TextDisabled("Open or create a document.");
}

void Thumb(render2d::RasterTextures& textures, const core::Raster* raster, bool selected, const char* id, const char* tooltip, bool& clicked) {
    const auto* style = &ImGui::GetStyle();
    const ImVec2 size{36, 29};
    clicked = AccessibleIconButton(id, size);
    ImGui::SetItemTooltip("%s", tooltip);
    const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (!ImGui::IsItemVisible()) return;
    const ImVec2 p{a.x + 3, a.y + 3}, q{b.x - 3, b.y - 3};
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(p, q, IM_COL32(116, 109, 96, 255), style->FrameRounding);
    if (raster) {
        const ImVec2 midpoint{(p.x + q.x) / 2, (p.y + q.y) / 2};
        draw->AddRectFilled(p, midpoint, IM_COL32(161, 153, 140, 255));
        draw->AddRectFilled(midpoint, q, IM_COL32(161, 153, 140, 255));
        if (raster->Channels() != 4 || raster->HasCoverage())
            draw->AddImage(static_cast<ImTextureID>(textures.Get(*raster).UiId()), p, q);
    } else {
        draw->AddCircle({(p.x + q.x) * 0.5f, (p.y + q.y) * 0.5f}, 7, ImGui::GetColorU32(Gold), 24, 1.5f);
        draw->AddLine({(p.x + q.x) * 0.5f, p.y + 4}, {(p.x + q.x) * 0.5f, q.y - 4}, ImGui::GetColorU32(Gold));
    }
    if (selected) draw->AddRect({a.x + 1, a.y + 1}, {b.x - 1, b.y - 1}, ImGui::GetColorU32(Gold), 3, 0, 1.6f);
}

} // namespace

void Workspace::FinishProperty(bool cancel) {
    if (!m_Property.layer) return;
    auto edit = std::exchange(m_Property, {});
    if (auto* doc = Active()) {
        if (auto* layer = doc->layers.Find(edit.layer)) {
            if (cancel) {
                core::commands::UpdateLayer(*doc, layer->id, edit.before);
            } else if (layer->props != edit.before) {
                core::commands::Commit(*doc, edit.label);
            }
        }
    }
}

void Workspace::TrackProperty(core::Layer& layer, const core::LayerProperties& before,
                              const char* label, const core::LayerProperties& proposed, bool changed) {
    if (ImGui::IsItemActivated()) {
        FinishProperty();
        m_Property = {layer.id, before, label};
    }
    if (changed) core::commands::UpdateLayer(*Active(), layer.id, proposed, m_Property.layer ? nullptr : label);
    if (ImGui::IsItemDeactivated() && m_Property.label == label) FinishProperty();
}

void Workspace::RenderLayers() {
    if (!ImGui::Begin("Layers", &m_Docks.layers, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    auto* doc = Active();
    if (!doc) {
        EmptyPanel();
        ImGui::End();
        return;
    }
    auto& stack = doc->layers;
    ImGui::BeginDisabled(m_Canvas.Busy());
    const auto& style = ImGui::GetStyle();
    const auto buttonWidth = [&](const char* label) { return ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x; };
    const auto sameLineIfFits = [&](const char* next) {
        const float contentRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + buttonWidth(next) <= contentRight)
            ImGui::SameLine();
    };
    const auto actionButton = [&](const char* text, Action action, const char* detail) {
        ImGui::BeginDisabled(!Enabled(action));
        if (AccessibleButton(text)) Queue(action);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            const auto* layer = stack.Selected();
            auto error = core::LayerTreeError::None;
            if (layer && action == Action::Delete) error = stack.ValidateDelete(layer->id);
            if (layer && action == Action::Duplicate) error = stack.ValidateDuplicate(layer->id);
            if (error != core::LayerTreeError::None) ImGui::SetTooltip("%s", core::LayerTreeMessage(error));
            else if (const auto key = ActionShortcutLabel(action); !key.empty()) ImGui::SetTooltip("%s (%s)", detail, key.c_str());
            else ImGui::SetTooltip("%s", detail);
        }
        ImGui::EndDisabled();
    };
    const float availableWidth = ImGui::GetContentRegionAvail().x;
    const auto fits = [&](std::initializer_list<const char*> labels) {
        auto remaining = availableWidth + style.ItemSpacing.x;
        for (auto* label : labels) remaining -= buttonWidth(label) + style.ItemSpacing.x;
        return remaining >= 0;
    };
    const auto adjustmentMenu = [&] {
        if (ImGui::MenuItem("Brightness / Contrast", nullptr, false, Enabled(Action::Adjustment))) Queue(Action::Adjustment);
        if (ImGui::MenuItem("Levels", nullptr, false, Enabled(Action::Levels))) Queue(Action::Levels);
        if (ImGui::MenuItem("Curves", nullptr, false, Enabled(Action::Curves))) Queue(Action::Curves);
        if (ImGui::MenuItem("Hue / Saturation", nullptr, false, Enabled(Action::HueSaturation))) Queue(Action::HueSaturation);
        if (ImGui::MenuItem("Black & White", nullptr, false, Enabled(Action::BlackWhite))) Queue(Action::BlackWhite);
    };
    const bool fullCreation = fits({"+ Layer", "+ Mask", "+ Tone", "+ Group"});
    const char* addLayer = fullCreation ? "+ Layer" : "Layer";
    const char* addMask = fullCreation ? "+ Mask" : "Mask";
    actionButton(addLayer, Action::RasterLayer, "New raster layer");
    sameLineIfFits(addMask);
    actionButton(addMask, Action::AddMask, "Add editable layer mask");
    if (fullCreation) {
        ImGui::SameLine();
        if (AccessibleButton("+ Tone")) ImGui::OpenPopup("##Adjustments");
        if (ImGui::BeginPopup("##Adjustments")) {
            adjustmentMenu();
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        actionButton("+ Group", Action::NewGroup, "Create a layer group");
    } else {
        sameLineIfFits("Add…");
        if (AccessibleButton("Add…###AddLayerType")) ImGui::OpenPopup("##AddLayerType");
        if (ImGui::BeginPopup("##AddLayerType")) {
            if (AccessibleMenuItem("New group", nullptr, false, Enabled(Action::NewGroup))) Queue(Action::NewGroup);
            if (ImGui::BeginMenu("Adjustment")) {
                adjustmentMenu();
                ImGui::EndMenu();
            }
            ImGui::EndPopup();
        }
    }
    if (stack.MultiSelected().size() > 1) ImGui::TextDisabled("%zu layers selected", stack.MultiSelected().size());
    ImGui::Separator();
    const bool compactFooter = !fits({"Up", "Down", "Duplicate", "Delete"});
    const float height = std::max(38.0f, ImGui::GetContentRegionAvail().y -
        ImGui::GetFrameHeightWithSpacing() - 7);
    ImGui::BeginChild("##LayerRows", {0, height});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {5, 6});
    std::vector<int> rows;
    const auto append = [&](auto&& self, std::uint64_t parent) -> void {
        const auto children = stack.Children(parent);
        for (auto it = children.rbegin(); it != children.rend(); ++it) {
            rows.push_back(*it);
            const auto* layer = stack.At(*it);
            if (layer->props.kind == core::LayerKind::Group && !m_CollapsedGroups.contains({m_Current, layer->id}))
                self(self, layer->id);
        }
    };
    append(append, 0);
    for (std::size_t row = 0; row < rows.size(); ++row) {
        const int index = rows[row];
        auto& layer = *stack.At(index);
        const float indent = float(stack.Depth(layer.id)) * 12.0f;
        if (indent) ImGui::Indent(indent);
        ImGui::PushID(&layer);
        const bool group = layer.props.kind == core::LayerKind::Group;
        const auto groupKey = std::pair{m_Current, layer.id};
        const bool primary = stack.Selected() == &layer;
        const auto& selection = stack.MultiSelected();
        const bool selected = std::find(selection.begin(), selection.end(), layer.id) != selection.end();
        if (selected) {
            const auto pos = ImGui::GetCursorScreenPos();
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(pos, {pos.x + ImGui::GetContentRegionAvail().x, pos.y + 30},
                ImGui::GetColorU32(ImGuiCol_Header), 3);
            if (primary)
                draw->AddLine({pos.x + 1, pos.y + 4}, {pos.x + 1, pos.y + 26}, ImGui::GetColorU32(ActiveAccent()), 2);
        }
        if (AccessibleIconButton(layer.props.visible ? "Hide layer###Visibility" : "Show layer###Visibility", {23, 29})) {
            FinishProperty();
            auto props = layer.props;
            props.visible = !props.visible;
            core::commands::UpdateLayer(*doc, layer.id, props, props.visible ? "Show layer" : "Hide layer");
        }
        m_Brand.DrawItemIcon(layer.props.visible ? Icon::EyeOpen : Icon::EyeClosed, 21,
            ImGui::GetColorU32(layer.props.visible ? ImGuiCol_Text : ImGuiCol_TextDisabled));
        ImGui::SetItemTooltip("%s", layer.props.visible ? "Hide layer" : "Show layer");
        ImGui::SameLine();
        bool thumb = false;
        if (group) {
            const bool collapsed = m_CollapsedGroups.contains(groupKey);
            if (AccessibleButton(collapsed ? ">##Group" : "v##Group", {36, 29})) {
                if (collapsed) m_CollapsedGroups.erase(groupKey);
                else m_CollapsedGroups.insert(groupKey);
            }
            ImGui::SetItemTooltip("%s", collapsed ? "Expand group" : "Collapse group");
        } else {
            Thumb(m_Canvas.Composite().SourceTextures(), layer.image.get(), primary && !stack.EditingMask(), layer.image ? "Edit layer pixels###Pixels" : layer.props.vectors ? "Select vector layer###Pixels" : "Edit adjustment###Pixels",
                layer.image ? "Edit layer pixels" : layer.props.vectors ? "Select vector layer" : "Edit adjustment", thumb);
            if (thumb) {
                FinishProperty();
                stack.Select(layer.id);
            }
        }
        ImGui::SameLine();
        if (layer.mask) {
            Thumb(m_Canvas.Composite().SourceTextures(), layer.mask.get(), primary && stack.EditingMask(), "Edit layer mask###Mask", "Edit layer mask", thumb);
            if (thumb) {
                FinishProperty();
                stack.Select(layer.id, true);
            }
            ImGui::SameLine();
        }
        if (AccessibleIconButton(layer.props.locked ? "Unlock layer###Lock" : "Lock layer###Lock", {21, 29})) {
            FinishProperty();
            auto props = layer.props;
            props.locked = !props.locked;
            core::commands::UpdateLayer(*doc, layer.id, props, props.locked ? "Lock layer" : "Unlock layer");
        }
        m_Brand.DrawItemIcon(layer.props.locked ? Icon::Lock : Icon::Unlock, 19,
            ImGui::GetColorU32(layer.props.locked ? ActiveAccent() : ActiveMuted()));
        ImGui::SetItemTooltip("%s", layer.props.locked ? "Unlock layer" : "Lock layer");
        ImGui::SameLine();
        auto item = layer.props.name;
        std::ranges::replace(item, '#', ' ');
        item += "###Row";
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));
        const bool selectedRow = ImGui::Selectable(item.c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick, {0, 29});
        ImGui::PopStyleColor();
        const bool nativeRow = NativeAccessibleItem(layer.props.name, AccessibleRole::Layer, true, selected);
        if (selectedRow || nativeRow) {
            FinishProperty();
            const auto& io = ImGui::GetIO();
            if (io.KeyShift && stack.Selected()) {
                const auto anchor = std::find(rows.begin(), rows.end(), stack.SelectedIndex());
                if (anchor == rows.end()) stack.Select(layer.id);
                else {
                    const auto from = static_cast<std::size_t>(anchor - rows.begin());
                    std::vector<std::uint64_t> range;
                    for (auto n = std::min(from, row); n <= std::max(from, row); ++n)
                        if (n != row) range.push_back(stack.At(rows[n])->id);
                    range.push_back(layer.id);
                    stack.SelectMany(range);
                }
            } else if (io.KeyCtrl) {
                auto next = selection;
                if (!selected) next.push_back(layer.id);
                else if (next.size() > 1) std::erase(next, layer.id);
                stack.SelectMany(next);
            } else stack.Select(layer.id);
            if (!io.KeyShift && !io.KeyCtrl && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !layer.props.locked) {
                m_RenameLayer = layer.id;
                m_RenameTab = m_Current;
            }
        }
        if (group) ImGui::SetItemTooltip("%s · %.0f%%\nAlt-drag selected layers here to move them into the group.",
            layer.props.name.c_str(), layer.props.opacity * 100.0f);
        else ImGui::SetItemTooltip("%s · %.0f%%%s", layer.props.name.c_str(), layer.props.opacity * 100.0f,
            layer.props.clipped ? "\nClipped to the base below" : "");
        if (ImGui::IsItemVisible()) {
            const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            auto* draw = ImGui::GetWindowDrawList();
            draw->PushClipRect({a.x + 4, a.y}, {b.x - 3, b.y}, true);
            const auto textColor = ImGui::GetColorU32(layer.props.visible ? ImGuiCol_Text : ImGuiCol_TextDisabled);
            const float center = (a.y + b.y) * 0.5f;
            if (layer.props.clipped) {
                const auto iconColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
                draw->AddLine({a.x + 6, center - 4}, {a.x + 6, center + 3}, iconColor);
                draw->AddLine({a.x + 6, center + 3}, {a.x + 12, center + 3}, iconColor);
            }
            const float textX = a.x + (layer.props.clipped ? 16 : 7);
            draw->AddText({textX, a.y + (b.y - a.y - ImGui::GetFontSize()) * 0.5f},
                textColor, layer.props.name.c_str());
            draw->PopClipRect();
        }
        const auto rowMin = ImGui::GetItemRectMin(), rowMax = ImGui::GetItemRectMax();
        if (ImGui::BeginDragDropSource()) {
            const LayerDragPayload drag{m_Current, layer.id};
            ImGui::SetDragDropPayload("GRAPHITE_LAYER", &drag, sizeof(drag));
            if (selected && selection.size() > 1) ImGui::Text("%zu selected layers", selection.size());
            else ImGui::TextUnformatted(layer.props.name.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            constexpr ImGuiDragDropFlags flags = ImGuiDragDropFlags_AcceptBeforeDelivery |
                ImGuiDragDropFlags_AcceptNoDrawDefaultRect | ImGuiDragDropFlags_AcceptNoPreviewTooltip;
            if (const auto* payload = ImGui::AcceptDragDropPayload("GRAPHITE_LAYER", flags);
                payload && payload->DataSize == sizeof(LayerDragPayload)) {
                LayerDragPayload drag{};
                std::memcpy(&drag, payload->Data, sizeof(drag));
                const auto [tab, id] = drag;
                const auto& io = ImGui::GetIO();
                using enum core::LayerPlacement;
                const auto placement = group && io.KeyAlt ? Into : io.MousePos.y < (rowMin.y + rowMax.y) * 0.5f ? Above : Below;
                const auto ids = std::find(selection.begin(), selection.end(), id) == selection.end()
                    ? std::vector<std::uint64_t>{id} : selection;
                const core::LayerDrop drop{layer.id, placement};
                const auto error = tab == m_Current ? stack.ValidateMove(ids, drop) : core::LayerTreeError::InvalidTarget;
                const bool valid = error == core::LayerTreeError::None;
                auto* draw = ImGui::GetWindowDrawList();
                const auto color = ImGui::GetColorU32(valid ? ActiveAccent() : theme::Editor::TextError);
                if (placement == Into) draw->AddRect(rowMin, rowMax, color, 3.0f, 0, 2.0f);
                else {
                    const auto y = placement == Above ? rowMin.y : rowMax.y;
                    draw->AddLine({rowMin.x, y}, {rowMax.x, y}, color, 2.0f);
                }
                if (valid) ImGui::SetTooltip("Move %s %s", placement == Into ? "into" : placement == Above ? "above" : "below",
                    layer.props.name.c_str());
                else ImGui::SetTooltip("%s", core::LayerTreeMessage(error));
                if (payload->IsDelivery() && tab == m_Current) m_LayerDrop = LayerDropJob{tab, ids, drop};
            }
            ImGui::EndDragDropTarget();
        }
        const bool context = ImGui::BeginPopupContextItem("Layer actions");
        if (context) {
            if (!selected) {
                FinishProperty();
                stack.Select(layer.id);
            }
            if (ImGui::MenuItem("Rename", nullptr, false, !layer.props.locked)) {
                m_RenameLayer = layer.id;
                m_RenameTab = m_Current;
            }
            for (const auto& command : CommandList()) {
                if (command.action != Action::Duplicate && command.action != Action::Delete &&
                    command.action != Action::InvertMask && command.action != Action::RemoveMask &&
                    command.action != Action::MergeDown && command.action != Action::GroupLayers &&
                    command.action != Action::Ungroup && command.action != Action::RasterizeGroup && command.action != Action::Clip &&
                    command.action != Action::Unclip && command.action != Action::MoveOut) continue;
                const auto shortcut = ShortcutLabel(command);
                if (AccessibleMenuItem(command.text, shortcut.empty() ? nullptr : shortcut.c_str(), false, Enabled(command.action)))
                    Queue(command.action);
            }
        }
        if (context) ImGui::EndPopup();
        ImGui::PopID();
        if (indent) ImGui::Unindent(indent);
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
    if (m_RenameTab == m_Current) {
        if (const auto* layer = stack.Find(m_RenameLayer)) {
            std::snprintf(m_LayerName.data(), m_LayerName.size(), "%s", layer->props.name.c_str());
            ImGui::OpenPopup("Rename layer");
        }
        m_RenameTab = 0;
    }
    if (ImGui::BeginPopup("Rename layer")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        auto* layer = stack.Find(m_RenameLayer);
        const bool submitted = ImGui::InputText("##LayerName", m_LayerName.data(), m_LayerName.size(),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (submitted && m_LayerName[0] && layer && !layer->props.locked) {
            auto props = layer->props;
            props.name = m_LayerName.data();
            core::commands::UpdateLayer(*doc, layer->id, props, "Rename layer");
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::Separator();
    if (compactFooter) {
        if (AccessibleButton("Layer actions…")) ImGui::OpenPopup("##LayerFooterActions");
        if (ImGui::BeginPopup("##LayerFooterActions")) {
            if (AccessibleMenuItem("Move up", nullptr, false, Enabled(Action::Up))) Queue(Action::Up);
            if (AccessibleMenuItem("Move down", nullptr, false, Enabled(Action::Down))) Queue(Action::Down);
            if (AccessibleMenuItem("Duplicate", nullptr, false, Enabled(Action::Duplicate))) Queue(Action::Duplicate);
            if (AccessibleMenuItem("Delete", nullptr, false, Enabled(Action::Delete))) Queue(Action::Delete);
            ImGui::EndPopup();
        }
    } else {
        actionButton("Up", Action::Up, "Move layer up");
        ImGui::SameLine();
        actionButton("Down", Action::Down, "Move layer down");
        ImGui::SameLine();
        actionButton("Duplicate", Action::Duplicate, "Duplicate the active layer and its descendants");
        ImGui::SameLine();
        actionButton("Delete", Action::Delete, "Delete the active layer and its descendants");
    }
    ImGui::EndDisabled();
    ImGui::End();
}

void Workspace::RenderProperties() {
    if (!ImGui::Begin("Properties", &m_Docks.properties, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    auto* doc = Active();
    auto* layer = doc ? doc->layers.Selected() : nullptr;
    if (!layer) {
        EmptyPanel();
        ImGui::End();
        return;
    }
    auto& props = layer->props;
    ImGui::PushID(layer);
    ImGui::TextWrapped("%s", props.name.c_str());
    ImGui::TextDisabled("%s", doc->layers.EditingMask() ? "Editing mask" :
        props.kind == core::LayerKind::Group ? "Layer group" : layer->image ? "Raster layer" : layer->props.vectors ? "Vector layer" : "Adjustment layer");
    ImGui::Separator();
    ImGui::BeginDisabled(props.locked || m_Canvas.Busy());
    const float width = std::max(70.0f, ImGui::GetContentRegionAvail().x - 94);
    const auto slider = [&](const char* label, float core::LayerProperties::* field, float min, float max, const char* action) {
        const auto before = props;
        float displayed = props.*field * 100.0f;
        ImGui::SetNextItemWidth(width);
        const bool changed = ImGui::SliderFloat(label, &displayed, min, max, "%.0f%%", ImGuiSliderFlags_AlwaysClamp);
        auto proposed = before;
        proposed.*field = displayed / 100.0f;
        TrackProperty(*layer, before, action, proposed, changed);
    };
    slider("Opacity", &core::LayerProperties::opacity, 0, 100, "Layer opacity");
    if (layer->image || props.kind == core::LayerKind::Group || props.vectors) {
        ImGui::SetNextItemWidth(width);
        int blend = static_cast<int>(props.blend);
        if (ImGui::Combo("Blend", &blend, core::kBlendNames, IM_ARRAYSIZE(core::kBlendNames))) {
            FinishProperty();
            auto proposed = props;
            proposed.blend = static_cast<core::BlendMode>(blend);
            core::commands::UpdateLayer(*doc, layer->id, proposed, "Layer blend mode");
        }
        const auto offset = [&](const char* label, int core::LayerProperties::* field) {
            const auto before = props;
            ImGui::SetNextItemWidth(width);
            int displayed = props.*field;
            const bool changed = ImGui::DragInt(label, &displayed, 1, -core::Document::MaxDimension,
                core::Document::MaxDimension, "%d px", ImGuiSliderFlags_AlwaysClamp);
            auto proposed = before;
            proposed.*field = displayed;
            TrackProperty(*layer, before, label, proposed, changed);
        };
        if (props.vectors) ImGui::TextDisabled("%zu editable vector shapes", props.vectors->size());
        if (layer->image) {
            offset("Position X", &core::LayerProperties::x);
            offset("Position Y", &core::LayerProperties::y);
            ImGui::BeginDisabled(props.locked || !props.visible);
            if (AccessibleButton("Transform layer...")) Queue(Action::TransformLayer);
            ImGui::EndDisabled();
        }
    } else if (props.kind == core::LayerKind::Curves) {
        RenderCurve(*layer);
    } else if (props.kind == core::LayerKind::HueSaturation) {
        auto proposed = props;
        const auto before = props;
        ImGui::SetNextItemWidth(width);
        const bool changed = ImGui::SliderFloat("Hue", &proposed.hue, -180, 180, "%.0f deg",
            ImGuiSliderFlags_AlwaysClamp);
        TrackProperty(*layer, before, "Hue", proposed, changed);
        slider("Saturation", &core::LayerProperties::saturation, -100, 100, "Saturation");
    } else if (props.kind == core::LayerKind::BlackWhite) {
        constexpr const char* channels[] = {"Red", "Green", "Blue"};
        for (int i = 0; i < 3; ++i) {
            const auto before = props;
            auto proposed = before;
            auto& value = proposed.mix[i];
            ImGui::SetNextItemWidth(width);
            const float other = proposed.mix[(i + 1) % 3] + proposed.mix[(i + 2) % 3];
            const bool changed = ImGui::SliderFloat(channels[i], &value, std::max(0.0f, 0.001f - other), 1, "%.2f");
            TrackProperty(*layer, before, channels[i], proposed, changed);
        }
    } else if (props.kind == core::LayerKind::Levels) {
        slider("Black point", &core::LayerProperties::blackPoint, 0.0f, std::max(0.0f, (props.whitePoint - 0.002f) * 100.0f), "Levels black point");
        slider("White point", &core::LayerProperties::whitePoint, std::min(100.0f, (props.blackPoint + 0.002f) * 100.0f), 100.0f, "Levels white point");
        const auto before = props;
        auto proposed = before;
        ImGui::SetNextItemWidth(width);
        const bool changed = ImGui::SliderFloat("Gamma", &proposed.gamma, 0.1f, 10.0f, "%.2f",
            ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        TrackProperty(*layer, before, "Levels gamma", proposed, changed);
    } else {
        slider("Brightness", &core::LayerProperties::brightness, -100, 100, "Brightness");
        slider("Contrast", &core::LayerProperties::contrast, -100, 100, "Contrast");
    }
    const auto presets = core::commands::TonePresets(props.kind);
    if (!presets.empty()) {
        ImGui::SetNextItemWidth(width);
        if (ImGui::BeginCombo("Preset", "Choose a preset")) {
            for (const auto& preset : presets) if (ImGui::Selectable(preset.label)) {
                FinishProperty();
                core::commands::SetTonePreset(*doc, layer->id, preset.id);
            }
            ImGui::EndCombo();
        }
    }
    ImGui::EndDisabled();
    RenderHistogram(*doc);
    ImGui::PopID();
    ImGui::End();
}

void Workspace::RenderHistory() {
    if (ImGui::Begin("History", &m_Docks.history, ImGuiWindowFlags_NoCollapse)) {
        if (auto* doc = Active()) {
            const auto& history = doc->history;
            ImGui::BeginDisabled(m_Canvas.Busy());
            for (int index = static_cast<int>(history.Entries().size()) - 1; index >= 0; --index) {
                ImGui::PushID(index);
                const auto& entry = history.Entries()[index];
                const bool future = index > history.CurrentIndex();
                if (future) ImGui::PushStyleColor(ImGuiCol_Text, ActiveMuted());
                if (ImGui::Selectable(entry.name.c_str(), index == history.CurrentIndex(), 0, {0, 23}))
                    m_HistoryJump = index;
                if (future) ImGui::PopStyleColor();
                ImGui::PopID();
            }
            ImGui::EndDisabled();
        } else {
            EmptyPanel();
        }
    }
    ImGui::End();
}

void Workspace::RenderColor() {
    if (ImGui::Begin("Color", &m_Docks.color, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing)) {
        auto& color = m_Canvas.Brush().color;
        ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, 260.0f));
        ImGui::ColorPicker4("##Foreground", color.data(), ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoSidePreview);
        if (ImGui::SmallButton("Black")) color = {0, 0, 0, 1};
        ImGui::SameLine();
        if (ImGui::SmallButton("White")) color = {1, 1, 1, 1};
    }
    ImGui::End();
}

} // namespace gui
