/**************************************************************************/
/*  editor_plugin_list.cpp                                                */

#include "editor_plugin_list.h"

bool EditorPluginList::forward_gui_input(const Ref<InputEvent> &in_event) const {
	bool discard = false;

	for (EditorPlugin *plugin : plugins_list) {
		if (plugin->forward_canvas_gui_input(in_event)) {
			discard = true;
		}
	}

	return discard;
}

EditorPlugin::AfterGUIInput EditorPluginList::forward_3d_gui_input(Camera3D *in_camera, const Ref<InputEvent> &in_event, bool in_serve_when_force_input_enabled) const {
	EditorPlugin::AfterGUIInput after = EditorPlugin::AFTER_GUI_INPUT_PASS;

	for (EditorPlugin *plugin : plugins_list) {
		if (!in_serve_when_force_input_enabled && plugin->is_input_event_forwarding_always_enabled()) {
			continue;
		}

		EditorPlugin::AfterGUIInput current_after = plugin->forward_3d_gui_input(in_camera, in_event);
		if (current_after == EditorPlugin::AFTER_GUI_INPUT_STOP) {
			after = EditorPlugin::AFTER_GUI_INPUT_STOP;
		}
		if (after != EditorPlugin::AFTER_GUI_INPUT_STOP && current_after == EditorPlugin::AFTER_GUI_INPUT_CUSTOM) {
			after = EditorPlugin::AFTER_GUI_INPUT_CUSTOM;
		}
	}

	return after;
}

void EditorPluginList::forward_canvas_draw_over_viewport(Control *in_overlay) const {
	for (EditorPlugin *plugin : plugins_list) {
		plugin->forward_canvas_draw_over_viewport(in_overlay);
	}
}

void EditorPluginList::forward_canvas_force_draw_over_viewport(Control *in_overlay) const {
	for (EditorPlugin *plugin : plugins_list) {
		plugin->forward_canvas_force_draw_over_viewport(in_overlay);
	}
}

void EditorPluginList::forward_3d_draw_over_viewport(Control *in_overlay) const {
	for (EditorPlugin *plugin : plugins_list) {
		plugin->forward_3d_draw_over_viewport(in_overlay);
	}
}

void EditorPluginList::forward_3d_force_draw_over_viewport(Control *in_overlay) const {
	for (EditorPlugin *plugin : plugins_list) {
		plugin->forward_3d_force_draw_over_viewport(in_overlay);
	}
}

void EditorPluginList::add_plugin(EditorPlugin *in_plugin) {
	RETURN_IF(plugins_list.has(in_plugin));
	plugins_list.push_back(in_plugin);
}

void EditorPluginList::remove_plugin(EditorPlugin *in_plugin) {
	plugins_list.erase(in_plugin);
}
