"""Verify the native Linux accessibility tree against a running Graphite window.

Run from the same graphical D-Bus session as a fresh Graphite Studio instance.
Requires python3-gi and the AT-SPI 2.0 GIR typelib.
"""
import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib


def wait_for(predicate, what, seconds=8):
    deadline = time.monotonic() + seconds
    context = GLib.MainContext.default()
    while time.monotonic() < deadline:
        while context.pending():
            context.iteration(False)
        result = predicate()
        if result:
            return result
        time.sleep(0.05)
    raise AssertionError(f"Did not observe {what}")


def children(obj):
    return [obj.get_child_at_index(i) for i in range(obj.get_child_count())]


def find(root, name, role=None):
    if root.get_name() == name and (role is None or root.get_role() == role):
        return root
    for child in children(root):
        if child and (found := find(child, name, role)):
            return found
    return None


def find_application():
    desktop = Atspi.get_desktop(0)
    for app in children(desktop):
        if app and app.get_name() == "Graphite Studio":
            return app
    return None


def run():
    Atspi.init()
    app = wait_for(find_application, "Graphite Studio on the real AT-SPI desktop")
    new = wait_for(lambda: find(app, "New document", Atspi.Role.PUSH_BUTTON), "New document push button")
    assert new.get_state_set().contains(Atspi.StateType.FOCUSABLE)
    assert new.get_component_iface().get_extents(Atspi.CoordType.SCREEN).width > 0
    seen = []

    def on_focus(event, *_):
        if event.detail1 == 1:
            seen.append(event.source.get_name())

    listener = Atspi.EventListener.new(on_focus)
    assert listener.register("object:state-changed:focused")
    try:
        assert new.get_component_iface().grab_focus()
        wait_for(lambda: "New document" in seen, "New document focused event")
        assert new.get_state_set().contains(Atspi.StateType.FOCUSED)
        assert new.get_action_iface().get_n_actions() == 1
        assert new.get_action_iface().do_action(0)
        dialog = wait_for(lambda: find(app, "New document", Atspi.Role.DIALOG), "native New document dialog")
        assert find(dialog, "Name", Atspi.Role.ENTRY)
        cancel = find(dialog, "Cancel", Atspi.Role.PUSH_BUTTON)
        assert cancel and cancel.get_action_iface().do_action(0)
        wait_for(lambda: find(app, "New document", Atspi.Role.DIALOG) is None, "dialog removal after real action")
        new = find(app, "New document", Atspi.Role.PUSH_BUTTON)
        assert new and new.get_action_iface().do_action(0)
        dialog = wait_for(lambda: find(app, "New document", Atspi.Role.DIALOG), "reopened New document dialog")
        create = find(dialog, "Create", Atspi.Role.PUSH_BUTTON)
        assert create and create.get_action_iface().do_action(0)
        brush = wait_for(lambda: find(app, "Brush", Atspi.Role.PUSH_BUTTON), "editor Brush tool")
        assert find(app, "Background", Atspi.Role.LIST_ITEM)
        assert brush.get_component_iface().grab_focus()
        wait_for(lambda: "Brush" in seen, "editor Brush focused event")
        palette = find(app, "Search commands", Atspi.Role.MENU_ITEM)
        assert palette and palette.get_action_iface().do_action(0)
        search = wait_for(lambda: find(app, "Search commands", Atspi.Role.DIALOG), "command palette")
        assert find(search, "Find a command", Atspi.Role.ENTRY)
        print("AT-SPI tree, roles, extents, focus and real actions across welcome, dialogs, tools and layers verified.")
    finally:
        listener.deregister("object:state-changed:focused")


if __name__ == "__main__":
    run()
