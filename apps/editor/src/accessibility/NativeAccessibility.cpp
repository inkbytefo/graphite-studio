#include "gui/NativeAccessibility.h"

#ifdef GRAPHITE_HAVE_LINUX_ATSPI
#include "imgui_internal.h"
#include <atk/atk.h>
#include <atk-bridge.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gui {
namespace {

using Id = std::uint64_t;
constexpr Id ApplicationId = 1, FrameId = 2;
struct Geometry { int x = 0, y = 0, width = 0, height = 0; };
struct Spec {
    Id id = 0, parent = 0;
    std::string name;
    AtkRole role = ATK_ROLE_UNKNOWN;
    Geometry rect;
    bool enabled = true, focusable = false, focused = false, actionable = false, selected = false;
};
struct NodeData {
    Spec value;
    std::vector<AtkObject*> children; // Borrowed; State owns all registered nodes.
};

struct GraphiteAccessible {
    AtkObject parent;
    NodeData* data;
};
struct GraphiteAccessibleClass { AtkObjectClass parent; };

void ComponentInit(AtkComponentIface* iface);
void ActionInit(AtkActionIface* iface);

G_DEFINE_TYPE_WITH_CODE(GraphiteAccessible, graphite_accessible, ATK_TYPE_OBJECT,
    G_IMPLEMENT_INTERFACE(ATK_TYPE_COMPONENT, ComponentInit)
    G_IMPLEMENT_INTERFACE(ATK_TYPE_ACTION, ActionInit))

struct GraphiteWindow { GraphiteAccessible parent; };
struct GraphiteWindowClass { GraphiteAccessibleClass parent; };

G_DEFINE_TYPE_WITH_CODE(GraphiteWindow, graphite_window, graphite_accessible_get_type(),
    G_IMPLEMENT_INTERFACE(ATK_TYPE_WINDOW, nullptr))

void graphite_window_class_init(GraphiteWindowClass*) {}
void graphite_window_init(GraphiteWindow*) {}

NodeData& Data(gpointer object) { return *static_cast<GraphiteAccessible*>(object)->data; }

struct State {
    std::unordered_map<Id, AtkObject*> nodes;
    std::vector<Spec> items;
    std::unordered_map<ImGuiID, std::size_t> framePanels;
    Id requestsFocus = 0, requestsActivation = 0;
    Geometry bounds;
    bool active = false, previousActive = false;
    bool bridgeInitialized = false;

    ~State() {
        if (bridgeInitialized) atk_bridge_adaptor_cleanup();
        for (auto [id, node] : nodes) {
            Data(node).children.clear();
            atk_object_set_parent(node, nullptr);
        }
        for (auto [id, node] : nodes) g_object_unref(node);
    }

    AtkObject* GetOrCreate(const Spec& spec) {
        auto& node = nodes[spec.id];
        if (!node) {
            node = ATK_OBJECT(g_object_new(spec.id == FrameId ? graphite_window_get_type() :
                graphite_accessible_get_type(), nullptr));
            atk_object_set_role(node, spec.role);
            const auto stableId = std::to_string(spec.id);
            atk_object_set_accessible_id(node, stableId.c_str());
        }
        return node;
    }

    void Sync() {
        std::unordered_map<Id, std::vector<AtkObject*>> children;
        std::unordered_map<Id, bool> alive;
        for (const auto& spec : items) {
            auto* node = GetOrCreate(spec);
            const auto old = std::exchange(Data(node).value, spec);
            if (old.name != spec.name) atk_object_set_name(node, spec.name.c_str());
            if (spec.parent) children[spec.parent].push_back(node);
            alive.insert({spec.id, true});
            if (old.focused != spec.focused) atk_object_notify_state_change(node, ATK_STATE_FOCUSED, spec.focused);
            if (old.enabled != spec.enabled) {
                atk_object_notify_state_change(node, ATK_STATE_ENABLED, spec.enabled);
                atk_object_notify_state_change(node, ATK_STATE_SENSITIVE, spec.enabled);
            }
            if (old.selected != spec.selected && spec.role == ATK_ROLE_CHECK_BOX)
                atk_object_notify_state_change(node, ATK_STATE_CHECKED, spec.selected);
            if (old.selected != spec.selected && spec.role == ATK_ROLE_LIST_ITEM)
                atk_object_notify_state_change(node, ATK_STATE_SELECTED, spec.selected);
        }
        // Reparent before notifying so clients querying after an add see the new tree.
        for (const auto& [id, node] : nodes) {
            const auto parent = alive.contains(id) ? Data(node).value.parent : Id{};
            auto* target = parent ? nodes.at(parent) : nullptr;
            if (atk_object_get_parent(node) != target) atk_object_set_parent(node, target);
        }
        for (const auto& [id, node] : nodes) {
            auto it = children.find(id);
            auto& current = Data(node).children;
            auto next = it == children.end() ? std::vector<AtkObject*>{} : std::move(it->second);
            if (current == next) continue;
            const auto before = std::exchange(current, std::move(next));
            for (std::size_t i = 0; i < before.size(); ++i)
                if (std::ranges::find(current, before[i]) == current.end())
                    g_signal_emit_by_name(node, "children-changed::remove", static_cast<guint>(i), before[i]);
            for (std::size_t i = 0; i < current.size(); ++i)
                if (std::ranges::find(before, current[i]) == before.end())
                    g_signal_emit_by_name(node, "children-changed::add", static_cast<guint>(i), current[i]);
        }
        for (auto it = nodes.begin(); it != nodes.end();) {
            if (alive.contains(it->first)) { ++it; continue; }
            atk_object_notify_state_change(it->second, ATK_STATE_DEFUNCT, TRUE);
            g_object_unref(it->second);
            it = nodes.erase(it);
        }
        if (auto* frame = nodes.at(FrameId); active != previousActive) {
            atk_object_notify_state_change(frame, ATK_STATE_ACTIVE, active);
            g_signal_emit_by_name(frame, active ? "activate" : "deactivate");
            previousActive = active;
        }
        if (requestsFocus && !alive.contains(requestsFocus)) requestsFocus = 0;
        if (requestsActivation && !alive.contains(requestsActivation)) requestsActivation = 0;
    }
};

std::unique_ptr<State> bridge;
AtkObject* Root() {
    if (!bridge) return nullptr;
    const auto it = bridge->nodes.find(ApplicationId);
    return it == bridge->nodes.end() ? nullptr : it->second;
}

void graphite_accessible_finalize(GObject* object) {
    delete static_cast<GraphiteAccessible*>(static_cast<void*>(object))->data;
    G_OBJECT_CLASS(graphite_accessible_parent_class)->finalize(object);
}

void graphite_accessible_class_init(GraphiteAccessibleClass* klass) {
    G_OBJECT_CLASS(klass)->finalize = graphite_accessible_finalize;
    auto* object = ATK_OBJECT_CLASS(klass);
    object->get_n_children = +[](AtkObject* self) { return static_cast<gint>(Data(self).children.size()); };
    object->ref_child = +[](AtkObject* self, gint index) -> AtkObject* {
        const auto& children = Data(self).children;
        return index >= 0 && static_cast<std::size_t>(index) < children.size() ?
            ATK_OBJECT(g_object_ref(children[static_cast<std::size_t>(index)])) : nullptr;
    };
    object->get_index_in_parent = +[](AtkObject* self) {
        auto* parent = atk_object_get_parent(self);
        if (!parent || !G_TYPE_CHECK_INSTANCE_TYPE(parent, graphite_accessible_get_type())) return -1;
        const auto& siblings = Data(parent).children;
        const auto it = std::ranges::find(siblings, self);
        return it == siblings.end() ? -1 : static_cast<gint>(it - siblings.begin());
    };
    object->ref_state_set = +[](AtkObject* self) {
        const auto& s = Data(self).value;
        auto* states = atk_state_set_new();
        if (!bridge || !bridge->nodes.contains(s.id)) {
            atk_state_set_add_state(states, ATK_STATE_DEFUNCT);
            return states;
        }
        atk_state_set_add_state(states, ATK_STATE_VISIBLE);
        atk_state_set_add_state(states, ATK_STATE_SHOWING);
        if (s.enabled) {
            atk_state_set_add_state(states, ATK_STATE_ENABLED);
            atk_state_set_add_state(states, ATK_STATE_SENSITIVE);
        }
        if (s.focusable) atk_state_set_add_state(states, ATK_STATE_FOCUSABLE);
        if (s.focused) atk_state_set_add_state(states, ATK_STATE_FOCUSED);
        if (s.role == ATK_ROLE_FRAME && bridge->active) atk_state_set_add_state(states, ATK_STATE_ACTIVE);
        if (s.role == ATK_ROLE_DIALOG) atk_state_set_add_state(states, ATK_STATE_MODAL);
        if (s.role == ATK_ROLE_LIST_ITEM) atk_state_set_add_state(states, ATK_STATE_SELECTABLE);
        if (s.role == ATK_ROLE_LIST_ITEM && s.selected) atk_state_set_add_state(states, ATK_STATE_SELECTED);
        if (s.role == ATK_ROLE_CHECK_BOX && s.selected) atk_state_set_add_state(states, ATK_STATE_CHECKED);
        return states;
    };
}

void graphite_accessible_init(GraphiteAccessible* self) { self->data = new NodeData; }

void ComponentInit(AtkComponentIface* iface) {
    iface->get_extents = +[](AtkComponent* self, gint* x, gint* y, gint* width, gint* height, AtkCoordType coord) {
        auto r = Data(self).value.rect;
        if (bridge && coord == ATK_XY_WINDOW) {
            r.x -= bridge->bounds.x;
            r.y -= bridge->bounds.y;
        } else if (coord == ATK_XY_PARENT) {
            if (auto* parent = atk_object_get_parent(ATK_OBJECT(self)); parent &&
                G_TYPE_CHECK_INSTANCE_TYPE(parent, graphite_accessible_get_type())) {
                r.x -= Data(parent).value.rect.x;
                r.y -= Data(parent).value.rect.y;
            }
        }
        if (x) *x = r.x;
        if (y) *y = r.y;
        if (width) *width = r.width;
        if (height) *height = r.height;
    };
    iface->grab_focus = +[](AtkComponent* self) -> gboolean {
        const auto& s = Data(self).value;
        if (!bridge || !s.enabled || !s.focusable || !bridge->nodes.contains(s.id)) return FALSE;
        bridge->requestsFocus = s.id;
        return TRUE;
    };
}

void ActionInit(AtkActionIface* iface) {
    iface->get_n_actions = +[](AtkAction* self) { return Data(self).value.actionable ? 1 : 0; };
    iface->get_name = +[](AtkAction* self, gint index) -> const gchar* {
        return index == 0 && Data(self).value.actionable ? "activate" : nullptr;
    };
    iface->do_action = +[](AtkAction* self, gint index) -> gboolean {
        const auto& s = Data(self).value;
        if (!bridge || index != 0 || !s.enabled || !s.actionable || !bridge->nodes.contains(s.id)) return FALSE;
        bridge->requestsActivation = s.id;
        return TRUE;
    };
}

AtkRole AtkRoleFor(AccessibleRole role) {
    switch (role) {
    case AccessibleRole::Button: return ATK_ROLE_PUSH_BUTTON;
    case AccessibleRole::CheckBox: return ATK_ROLE_CHECK_BOX;
    case AccessibleRole::Entry: return ATK_ROLE_ENTRY;
    case AccessibleRole::MenuItem: return ATK_ROLE_MENU_ITEM;
    case AccessibleRole::ComboBox: return ATK_ROLE_COMBO_BOX;
    case AccessibleRole::Slider: return ATK_ROLE_SLIDER;
    case AccessibleRole::Layer: return ATK_ROLE_LIST_ITEM;
    }
    return ATK_ROLE_UNKNOWN;
}

std::string Name(std::string_view text) { return std::string(text.substr(0, text.find("##"))); }

Geometry Rect(ImVec2 low, ImVec2 high) {
    return {bridge->bounds.x + static_cast<int>(std::floor(low.x)),
        bridge->bounds.y + static_cast<int>(std::floor(low.y)),
        std::max(0, static_cast<int>(std::ceil(high.x - low.x))),
        std::max(0, static_cast<int>(std::ceil(high.y - low.y)))};
}

} // namespace

void InitializeNativeAccessibility() {
    if (bridge || (!g_getenv("DBUS_SESSION_BUS_ADDRESS") && !g_getenv("AT_SPI_BUS_ADDRESS"))) return;
    if (const auto* disabled = g_getenv("NO_AT_BRIDGE"); disabled && std::strcmp(disabled, "1") == 0) return;
    bridge = std::make_unique<State>();
    auto* util = ATK_UTIL_CLASS(g_type_class_ref(ATK_TYPE_UTIL));
    util->get_root = Root;
    util->get_toolkit_name = +[]() -> const gchar* { return "Graphite Studio"; };
    util->get_toolkit_version = +[]() -> const gchar* { return IMGUI_VERSION; };
    BeginNativeAccessibilityFrame(0, 0, 0, 0, false);
    EndNativeAccessibilityFrame();
    bridge->bridgeInitialized = atk_bridge_adaptor_init(nullptr, nullptr) == 0;
    g_type_class_unref(util);
    if (!bridge->bridgeInitialized) bridge.reset();
}

void ShutdownNativeAccessibility() {
    if (bridge && bridge->bridgeInitialized) {
        atk_bridge_adaptor_cleanup();
        bridge->bridgeInitialized = false;
    }
    bridge.reset();
}

bool NativeAccessibilityAvailable() { return bridge != nullptr; }

void BeginNativeAccessibilityFrame(int x, int y, int width, int height, bool focused) {
    if (!bridge) return;
    for (int i = 0; i < 24 && g_main_context_pending(nullptr); ++i)
        g_main_context_iteration(nullptr, FALSE);
    bridge->active = focused;
    bridge->bounds = {x, y, width, height};
    bridge->items.clear();
    bridge->framePanels.clear();
    bridge->items.push_back({ApplicationId, 0, "Graphite Studio", ATK_ROLE_APPLICATION, bridge->bounds});
    bridge->items.push_back({FrameId, ApplicationId, "Graphite Studio", ATK_ROLE_FRAME, bridge->bounds});
}

void EndNativeAccessibilityFrame() {
    if (bridge) bridge->Sync();
}

bool NativeAccessibleItem(std::string_view label, AccessibleRole role, bool actionable, bool selected) {
    if (!bridge || !ImGui::IsItemVisible()) return false;
    auto& g = *ImGui::GetCurrentContext();
    auto* window = ImGui::GetCurrentWindowRead();
    const auto item = g.LastItemData.ID;
    auto name = std::string(label);
    if (!item || !window || name.empty()) return false;
    const bool modal = (window->Flags & ImGuiWindowFlags_Modal) != 0;
    const auto windowId = static_cast<Id>(window->ID);
    const Id panelId = windowId << 32;
    const Id id = panelId | item;
    if (bridge->framePanels.try_emplace(window->ID, bridge->items.size()).second) {
        auto panelName = Name(window->Name);
        if (panelName.empty()) {
            panelName = window->ParentWindow ? Name(window->ParentWindow->Name) : std::string{};
            if (panelName.empty()) panelName = "Workspace";
        }
        bridge->items.push_back({panelId, FrameId, std::move(panelName),
            modal ? ATK_ROLE_DIALOG : ATK_ROLE_PANEL, Rect(window->Pos, {window->Pos.x + window->Size.x, window->Pos.y + window->Size.y})});
    }
    auto* top = ImGui::GetTopMostPopupModal();
    const bool available = !(g.LastItemData.ItemFlags & ImGuiItemFlags_Disabled) &&
        (!top || window == top || ImGui::IsWindowChildOf(window, top, true, false));
    if (available && bridge->requestsFocus == id) {
        ImGui::FocusWindow(window);
        ImGui::SetFocusID(item, window);
        ImGui::SetNavCursorVisible(true);
        bridge->requestsFocus = 0;
    }
    bridge->items.push_back({id, panelId, std::move(name), AtkRoleFor(role),
        Rect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), available, available,
        available && bridge->active && ImGui::IsItemFocused(), actionable, selected});
    return actionable && available && bridge->requestsActivation == id && std::exchange(bridge->requestsActivation, 0) != 0;
}

} // namespace gui
#else
namespace gui {
void InitializeNativeAccessibility() {}
void ShutdownNativeAccessibility() {}
bool NativeAccessibilityAvailable() { return false; }
void BeginNativeAccessibilityFrame(int, int, int, int, bool) {}
void EndNativeAccessibilityFrame() {}
bool NativeAccessibleItem(std::string_view, AccessibleRole, bool, bool) { return false; }
}
#endif
