/**************************************************************************/
/*  script_editor_debugger_live_edit.cpp                                  */

#include "core/object/callable_mp.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_node.h"
#include "scene/ui/button.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/separator.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"

namespace {

// A read only field for one value the session reports.
LineEdit *make_readout(const String &in_name) {
	LineEdit *field = heap_new(LineEdit);
	field->set_editable(false);
	field->set_accessibility_name(in_name);
	return field;
}

void add_labeled_row(Control *in_grid, const String &in_label, Control *in_value) {
	in_grid->add_child(heap_new(Label(in_label)));
	in_grid->add_child(in_value);
}

} // namespace

void ScriptEditorDebugger::_build_misc_tab() {
	VBoxContainer *page = heap_new(VBoxContainer);
	page->set_name(TTRC("Misc"));
	tabs->add_child(page);

	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(2);
	page->add_child(grid);

	misc.clicked_control = make_readout(TTRC("Clicked Control:"));
	misc.clicked_control->set_h_size_flags(SIZE_EXPAND_FILL);
	add_labeled_row(grid, TTRC("Clicked Control:"), misc.clicked_control);
	misc.clicked_control_type = make_readout(TTRC("Clicked Control Type:"));
	add_labeled_row(grid, TTRC("Clicked Control Type:"), misc.clicked_control_type);

	HBoxContainer *root_row = heap_new(HBoxContainer);
	misc.live_root = make_readout(TTRC("Live Edit Root:"));
	misc.live_root->set_h_size_flags(SIZE_EXPAND_FILL);
	root_row->add_child(misc.live_root);
	misc.set_root = heap_new(Button(TTRC("Set From Tree")));
	misc.set_root->connect(SCENE_NAME(pressed), member_callable(this, &ScriptEditorDebugger::_live_edit_set));
	root_row->add_child(misc.set_root);
	misc.clear_root = heap_new(Button(TTRC("Clear")));
	misc.clear_root->connect(SCENE_NAME(pressed), member_callable(this, &ScriptEditorDebugger::_live_edit_clear));
	root_row->add_child(misc.clear_root);
	add_labeled_row(grid, TTRC("Live Edit Root:"), root_row);

	page->add_child(heap_new(HSeparator));

	HBoxContainer *export_row = heap_new(HBoxContainer);
	Button *export_measures = heap_new(Button(TTRC("Export measures as CSV")));
	export_measures->connect(SCENE_NAME(pressed), member_callable(this, &ScriptEditorDebugger::_export_csv));
	export_row->add_child(export_measures);
	page->add_child(export_row);
}

void ScriptEditorDebugger::set_live_debugging(bool in_enable) {
	live_debug = in_enable;
}

void ScriptEditorDebugger::_send_live(const String &in_message, const Array &in_args) {
	if (live_debug) {
		_put_msg(in_message, in_args);
	}
}

void ScriptEditorDebugger::live_debug_create_node(const EntityPath &in_parent, const String &in_type_arg, const String &in_name_arg) {
	_send_live("scene:live_create_node", { in_parent, in_type_arg, in_name_arg });
}

void ScriptEditorDebugger::live_debug_instantiate_node(const EntityPath &in_parent, const String &in_path, const String &in_name_arg) {
	_send_live("scene:live_instantiate_node", { in_parent, in_path, in_name_arg });
}

void ScriptEditorDebugger::live_debug_remove_node(const EntityPath &in_at) {
	_send_live("scene:live_remove_node", { in_at });
}

void ScriptEditorDebugger::live_debug_remove_and_keep_node(const EntityPath &in_at, ObjectID in_keep_id) {
	_send_live("scene:live_remove_and_keep_node", { in_at, in_keep_id });
}

void ScriptEditorDebugger::live_debug_restore_node(ObjectID in_id_arg, const EntityPath &in_at, int in_at_pos) {
	_send_live("scene:live_restore_node", { in_id_arg, in_at, in_at_pos });
}

void ScriptEditorDebugger::live_debug_duplicate_node(const EntityPath &in_at, const String &in_new_name) {
	_send_live("scene:live_duplicate_node", { in_at, in_new_name });
}

void ScriptEditorDebugger::live_debug_reparent_node(const EntityPath &in_at, const EntityPath &in_new_place, const String &in_new_name, int in_at_pos) {
	_send_live("scene:live_reparent_node", { in_at, in_new_place, in_new_name, in_at_pos });
}

// The game is told a path once and hears its number from then on.
int ScriptEditorDebugger::_get_node_path_cache(const EntityPath &in_path) {
	const int *known = node_path_cache.getptr(in_path);
	if (known) {
		return *known;
	}
	node_path_cache[in_path] = ++last_path_id;
	_put_msg("scene:live_node_path", { in_path, last_path_id });
	return last_path_id;
}

int ScriptEditorDebugger::_get_res_path_cache(const String &in_path) {
	const int *known = res_path_cache.getptr(in_path);
	if (known) {
		return *known;
	}
	res_path_cache[in_path] = ++last_path_id;
	_put_msg("scene:live_res_path", { in_path, last_path_id });
	return last_path_id;
}

// Only nodes of the edited scene and resources saved to a file have a
// counterpart in the game. Naming one registers it there, so this also sends.
bool ScriptEditorDebugger::_live_target(Object *in_base, LiveTarget &r_target) {
	Entity *node = Object::cast_to<Entity>(in_base);
	if (node) {
		r_target.is_node = true;
		r_target.path_id = _get_node_path_cache(EditorNode::get_singleton()->get_edited_scene()->get_path_to(node));
		return true;
	}
	const Resource *resource = Object::cast_to<Resource>(in_base);
	if (!resource || resource->get_path().is_empty()) {
		return false;
	}
	r_target.is_node = false;
	r_target.path_id = _get_res_path_cache(resource->get_path());
	return true;
}

void ScriptEditorDebugger::_method_changed(Object *in_base, const StringName &in_name_arg, const Variant **in_args, int in_argcount) {
	if (!in_base || !live_debug || !is_session_active() || !EditorNode::get_singleton()->get_edited_scene()) {
		return;
	}
	// Objects and RIDs mean nothing in the game's process.
	for (int i = 0; i < in_argcount; i++) {
		if (in_args[i]->get_type() == Variant::OBJECT || in_args[i]->get_type() == Variant::RID) {
			return;
		}
	}
	LiveTarget target;
	if (!_live_target(in_base, target)) {
		return;
	}
	Array msg = { target.path_id, in_name_arg };
	for (int i = 0; i < in_argcount; i++) {
		msg.push_back(*in_args[i]);
	}
	_put_msg(target.is_node ? "scene:live_node_call" : "scene:live_res_call", msg);
}

void ScriptEditorDebugger::_property_changed(Object *in_base, const StringName &in_property, const Variant &in_value) {
	if (!in_base || !live_debug || !EditorNode::get_singleton()->get_edited_scene()) {
		return;
	}
	LiveTarget target;
	if (!_live_target(in_base, target)) {
		return;
	}
	if (!in_value.is_ref_counted()) {
		_put_msg(target.is_node ? "scene:live_node_prop" : "scene:live_res_prop", { target.path_id, in_property, in_value });
		return;
	}
	// The game loads a resource value by its path, so one without is not sent.
	const Ref<Resource> resource = in_value;
	if (resource.is_valid() && !resource->get_path().is_empty()) {
		_put_msg(target.is_node ? "scene:live_node_prop_res" : "scene:live_res_prop_res", { target.path_id, in_property, resource->get_path() });
	}
}

void ScriptEditorDebugger::_live_edit_set() {
	if (!is_session_active() || !editor_remote_tree) {
		return;
	}
	const TreeItem *item = editor_remote_tree->get_selected();
	if (!item) {
		return;
	}
	String path;
	for (; item; item = item->get_parent()) {
		path = "/" + item->get_text(0) + path;
	}
	EditorNode::get_editor_data().set_edited_scene_live_edit_root(EntityPath(path));
	update_live_edit_root();
}

void ScriptEditorDebugger::_live_edit_clear() {
	EditorNode::get_editor_data().set_edited_scene_live_edit_root(EntityPath("/root"));
	update_live_edit_root();
}

void ScriptEditorDebugger::update_live_edit_root() {
	const EntityPath root = EditorNode::get_editor_data().get_edited_scene_live_edit_root();
	const Entity *scene = EditorNode::get_singleton()->get_edited_scene();
	_put_msg("scene:live_set_root", { root, scene ? scene->get_scene_file_path() : String() });
	misc.live_root->set_text(String(root));
}

bool ScriptEditorDebugger::get_debug_mute_audio() const {
	return debug_mute_audio;
}

void ScriptEditorDebugger::_send_debug_mute_audio_msg(bool in_mute) {
	_put_msg("scene:debug_mute_audio", { in_mute });
}

// The game is muted while the setting or a break asks for it, so one of them
// only unmutes when the other does not hold the mute.
void ScriptEditorDebugger::set_debug_mute_audio(bool in_mute) {
	if (in_mute || !audio_muted_on_break) {
		_send_debug_mute_audio_msg(in_mute);
	}
	debug_mute_audio = in_mute;
}

void ScriptEditorDebugger::_mute_audio_on_break(bool in_mute) {
	if (in_mute || !debug_mute_audio) {
		_send_debug_mute_audio_msg(in_mute);
	}
	audio_muted_on_break = in_mute;
}

void ScriptEditorDebugger::set_debug_collisions(bool in_enable) {
	_put_msg("scene:set_debug_collisions", { in_enable });
}

EditorDebuggerNode::CameraOverride ScriptEditorDebugger::get_camera_override() const {
	return camera_override;
}

void ScriptEditorDebugger::set_camera_override(EditorDebuggerNode::CameraOverride in_override) {
	_put_msg("scene:override_cameras", { in_override != EditorDebuggerNode::OVERRIDE_NONE, in_override == EditorDebuggerNode::OVERRIDE_EDITORS });
	camera_override = in_override;
}
