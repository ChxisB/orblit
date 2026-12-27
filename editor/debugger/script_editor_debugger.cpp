/**************************************************************************/
/*  script_editor_debugger.cpp                                            */

#include "script_editor_debugger.h"

#include "core/containers/local_vector.h"
#include "core/debugger/debugger_marshalls.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/debugger/editor_debugger_speed.h"
#include "editor/debugger/editor_expression_evaluator.h"
#include "editor/debugger/editor_performance_profiler.h"
#include "editor/debugger/editor_profiler.h"
#include "editor/debugger/editor_visual_profiler.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_board.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/debugger/scene_debugger_object.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"

namespace {

// A message is its name, the thread that sent it and its arguments.
bool is_debugger_message(const Array &in_message) {
	return in_message.size() == 3 && in_message[0].get_type() == Variant::STRING && in_message[1].get_type() == Variant::INT && in_message[2].get_type() == Variant::ARRAY;
}

// The 2D editor's pan and zoom, as the transform of a canvas.
Transform2D canvas_editor_transform() {
	const Dictionary state = CanvasItemEditor::get_singleton()->get_state();
	const float zoom = state["zoom"];
	const Point2 offset = state["ofs"];
	Transform2D transform;
	transform.scale_basis(Size2(zoom, zoom));
	transform.columns[2] = -offset * zoom;
	return transform;
}

// The 3D editor's camera in the order the game reads it: transform, whether it
// is in perspective, field of view or size, near and far.
Array viewport_camera_state() {
	const Camera3D *camera = Entity3DEditor::get_singleton()->get_last_used_viewport()->get_camera_3d();
	const bool perspective = camera->get_projection() != Camera3D::PROJECTION_ORTHOGONAL;
	return Array{ camera->get_camera_transform(), perspective, perspective ? camera->get_fov() : camera->get_size(), camera->get_near(), camera->get_far() };
}

} // namespace

ScriptEditorDebugger::ScriptEditorDebugger() {
	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);
	_build_header(column);
	tabs = heap_new(TabContainer);
	tabs->set_tabs_visible(false);
	tabs->set_v_size_flags(SIZE_EXPAND_FILL);
	column->add_child(tabs);
	tabs->connect("tab_changed", member_callable(this, &ScriptEditorDebugger::_tab_changed));

	InspectorDock::get_inspector_singleton()->connect("object_id_selected", member_callable(this, &ScriptEditorDebugger::_remote_object_selected));
	EditorFileSystem::get_singleton()->connect("resources_reimported", member_callable(this, &ScriptEditorDebugger::_resources_reimported));

	// Each of these adds its tab, so the calls are in tab order.
	_build_stack_tab();
	_build_errors_tab();

	file_dialog = heap_new(EditorFileDialog);
	file_dialog->connect("file_selected", member_callable(this, &ScriptEditorDebugger::_file_selected));
	add_child(file_dialog);

	_build_profiler_tabs();
	_build_memory_tab();
	_build_misc_tab();
	speed = heap_new(EditorDebuggerSpeed);
	speed->set_name(TTRC("Speed"));
	tabs->add_child(speed);
	scene_tree = heap_new(SceneDebuggerTree);

	_update_buttons_state();
}

ScriptEditorDebugger::~ScriptEditorDebugger() {
	// The widgets are gone by now, so this cannot go through _close_peer().
	if (peer.is_valid()) {
		peer->close();
	}
	heap_delete(scene_tree);
}

void ScriptEditorDebugger::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POSTINITIALIZE: {
			connect("session_started", member_callable(expression_evaluator, &EditorExpressionEvaluator::on_start));
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (is_ready()) {
				_retranslate_breakpoints();
				_update_stop_places();
				update_tabs();
				_sync_header();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;

		case NOTIFICATION_FRAME: {
			_process_frame();
		} break;
	}
}

void ScriptEditorDebugger::_apply_theme() {
	if (tabs->has_theme_stylebox_override(SCENE_NAME(panel))) {
		add_style();
	}
	_theme_stack_tab();
	_theme_memory_tab();
	_theme_errors_tab();
}

void ScriptEditorDebugger::_process_frame() {
	if (is_session_active()) {
		peer->poll();
		if (camera_override == EditorDebuggerNode::OVERRIDE_EDITORS) {
			_send_editor_cameras();
		}
		// A halted game draws only when it is asked to.
		if (is_breaked() && can_request_idle_draw) {
			_put_msg("servers:draw", Array());
			can_request_idle_draw = false;
		}
	}
	_drain_messages();
}

void ScriptEditorDebugger::_send_editor_cameras() {
	_put_msg("scene:transform_camera_2d", Array{ canvas_editor_transform() });
	_put_msg("scene:transform_camera_3d", viewport_camera_state());
}

// Handles what the game sent, for about 20 ms so the editor stays usable.
void ScriptEditorDebugger::_drain_messages() {
	const uint64_t until = OS::get_singleton()->get_ticks_msec() + 20;
	while (peer.is_valid() && peer->has_message()) {
		const Array message = peer->get_message();
		if (!is_debugger_message(message)) {
			_stop_and_notify();
			RETURN_AFTER_ERROR_MSG("Invalid message format received from peer");
		}
		_parse_message(message[0], message[1], message[2]);
		if (OS::get_singleton()->get_ticks_msec() > until) {
			break;
		}
	}

	// The game may have gone without saying so.
	if (!is_session_active()) {
		_stop_and_notify();
	}
}

void ScriptEditorDebugger::start(Ref<RemoteDebuggerPeer> in_peer) {
	_clear_errors_list();
	stop();

	profiler->set_enabled(true, true);
	visual_profiler->set_enabled(true);

	peer = in_peer;
	RETURN_IF(in_peer.is_null());

	performance_profiler->reset();
	speed->reset();
	camera_override = EditorDebuggerNode::OVERRIDE_NONE;
	set_frame_enabled(true);
	_update_buttons_state();

	// The same keys that stop the game from the editor stop it from its window.
	_put_msg("scene:setup_scene", DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("editor/stop_running_project")));
	_start_requested_profilers();
}

// The profiler tabs remember per project whether to start with the game.
void ScriptEditorDebugger::_start_requested_profilers() {
	EditorSettings *settings = EditorSettings::get_singleton();
	if (settings->get_project_metadata("debug_options", "autostart_profiler", false)) {
		profiler->set_profiling(true);
	}
	if (settings->get_project_metadata("debug_options", "autostart_visual_profiler", false)) {
		visual_profiler->set_profiling(true);
	}
}

void ScriptEditorDebugger::stop() {
	set_frame_enabled(false);
	threads_debugged.clear();
	debugging_thread_id = Thread::UNASSIGNED_ID;
	remote_pid = 0;
	_clear_execution();
	inspector->clear_cache();
	_close_peer();

	// The next game numbers its paths and functions for itself.
	node_path_cache.clear();
	res_path_cache.clear();
	profiler_signature.clear();

	profiler->set_enabled(false, false);
	profiler->set_profiling(false);
	visual_profiler->set_enabled(false);
	visual_profiler->set_profiling(false);
	speed->reset();

	audio_muted_on_break = false;
	inspector->edit(nullptr);
	_update_buttons_state();
}

void ScriptEditorDebugger::_close_peer() {
	if (peer.is_null()) {
		return;
	}
	peer->close();
	peer.unref();
	stack.reason->set_text("");
	stack.reason->set_tooltip_text("");
	stack.reason->set_custom_minimum_size(Size2(0, 0));
}

void ScriptEditorDebugger::_stop_and_notify() {
	stop();
	emit_signal(CACHED_NAME("stopped"));
}

void ScriptEditorDebugger::_update_buttons_state() {
	const bool active = is_session_active();
	const bool paused = active && is_breaked();
	const bool can_step = paused && is_debuggable();
	stack.step->set_disabled(!can_step);
	stack.next->set_disabled(!can_step);
	stack.out->set_disabled(!can_step);
	stack.copy->set_disabled(!paused);
	stack.docontinue->set_disabled(!paused);
	stack.dobreak->set_disabled(!active || is_breaked());

	memory.refresh->set_disabled(!active);
	misc.clear_root->set_disabled(!active);
	// Setting the root needs a node picked in the Remote scene tree.
	misc.set_root->set_disabled(!active || !editor_remote_tree || !editor_remote_tree->get_selected());

	_refresh_thread_list();
	_update_step_page();
}

void ScriptEditorDebugger::_refresh_thread_list() {
	LocalVector<ThreadDebugged> listed;
	for (const KeyValue<uint64_t, ThreadDebugged> &entry : threads_debugged) {
		listed.push_back(entry.value);
	}
	listed.sort();

	// Only a game with more than one paused thread needs to pick between them.
	stack.thread_row->set_visible(listed.size() > 1);
	stack.threads->clear();
	for (const ThreadDebugged &thread : listed) {
		const int index = stack.threads->get_item_count();
		stack.threads->add_item(thread.name);
		stack.threads->set_item_metadata(index, thread.thread_id);
		if (thread.thread_id == debugging_thread_id) {
			stack.threads->select(index);
		}
	}
}

void ScriptEditorDebugger::add_debugger_tab(Control *in_control) {
	tabs->add_child(in_control);
}

void ScriptEditorDebugger::remove_debugger_tab(Control *in_control) {
	int idx = tabs->get_tab_idx_from_control(in_control);
	RETURN_IF(idx < 0);
	in_control->queue_destroy();
}

int ScriptEditorDebugger::get_current_debugger_tab() const {
	return tabs->get_current_tab();
}

void ScriptEditorDebugger::switch_to_debugger(int in_debugger_tab_idx) {
	tabs->set_current_tab(in_debugger_tab_idx);
}

void ScriptEditorDebugger::_tab_changed(int in_tab) {
	_sync_header();
	// The Video RAM list is fetched again each time its tab is opened.
	if (tabs->get_tab_title(in_tab) == "Video RAM") {
		_video_mem_request();
	}
}

// The error list and the breakpoint list each have a right click menu.
void ScriptEditorDebugger::_item_menu_id_pressed(int in_option) {
	switch (in_option) {
		case ACTION_COPY_ERROR: {
			_copy_selected_error();
		} break;
		case ACTION_OPEN_SOURCE: {
			_open_selected_error_source();
		} break;
		case ACTION_DELETE_BREAKPOINT: {
			_delete_selected_breakpoint();
		} break;
		case ACTION_DELETE_BREAKPOINTS_IN_FILE: {
			_delete_breakpoints_in_selected_file();
		} break;
		case ACTION_DELETE_ALL_BREAKPOINTS: {
			_clear_breakpoints();
		} break;
	}
}

void ScriptEditorDebugger::add_style() {
	tabs->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("DebuggerPanel"), EditorStringName(EditorStyles)));
}

void ScriptEditorDebugger::clear_style() {
	tabs->remove_theme_style_override(SCENE_NAME(panel));
}

Size2 ScriptEditorDebugger::get_minimum_size() const {
	Size2 minimum = MarginContainer::get_minimum_size();
	// The tabs have no room for their content below this.
	minimum.y = MAX(minimum.y, 250 * EDSCALE);
	return minimum;
}

void ScriptEditorDebugger::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	// In a side dock the video memory list stops short of the panel's edge.
	const bool at_bottom = in_slot == EditorDock::DOCK_SLOT_BOTTOM;
	memory.frame->set_theme_type_variation(at_bottom ? "NoBorderHorizontal" : "NoBorderHorizontalBottom");
	memory.tree->set_scroll_hint_mode(at_bottom ? Tree::SCROLL_HINT_MODE_BOTTOM : Tree::SCROLL_HINT_MODE_DISABLED);
}

bool ScriptEditorDebugger::is_move_to_foreground() const {
	return move_to_foreground;
}

void ScriptEditorDebugger::set_move_to_foreground(bool in_move_to_foreground) {
	move_to_foreground = in_move_to_foreground;
}

void ScriptEditorDebugger::send_message(const String &in_message, const Array &in_args) {
	_put_msg(in_message, in_args);
}

Dictionary ScriptEditorDebugger::ask_game(const String &in_kind, const Array &in_args, int in_limit_ms) {
	const int question = ++assistant_question;
	Array message = { question, in_kind };
	message.append_array(in_args);
	send_message("scene:assistant", message);
	const uint64_t until = OS::get_singleton()->get_ticks_msec() + in_limit_ms;
	while (is_session_active() && assistant_answered != question && OS::get_singleton()->get_ticks_msec() < until) {
		// The tool call holds the main thread, so the messages are read here.
		notification(NOTIFICATION_FRAME);
		OS::get_singleton()->delay_usec(5000);
	}
	return assistant_answered == question ? assistant_answer : Dictionary();
}

void ScriptEditorDebugger::toggle_profiler(const String &in_profiler, bool in_enable, const Array &in_data_arg) {
	_put_msg("profiler:" + in_profiler, Array{ in_enable, in_data_arg });
}

void ScriptEditorDebugger::reload_all_scripts() {
	_put_msg("reload_all_scripts", Array(), _debugging_or_main_thread());
}

void ScriptEditorDebugger::reload_scripts(const Vector<String> &in_script_paths) {
	_put_msg("reload_scripts", Variant(in_script_paths).operator Array(), _debugging_or_main_thread());
}

void ScriptEditorDebugger::register_members() {
	ClassRegistry::bind_method(D_METHOD("live_debug_create_node"), &ScriptEditorDebugger::live_debug_create_node);
	ClassRegistry::bind_method(D_METHOD("live_debug_instantiate_node"), &ScriptEditorDebugger::live_debug_instantiate_node);
	ClassRegistry::bind_method(D_METHOD("live_debug_remove_node"), &ScriptEditorDebugger::live_debug_remove_node);
	ClassRegistry::bind_method(D_METHOD("live_debug_remove_and_keep_node"), &ScriptEditorDebugger::live_debug_remove_and_keep_node);
	ClassRegistry::bind_method(D_METHOD("live_debug_restore_node"), &ScriptEditorDebugger::live_debug_restore_node);
	ClassRegistry::bind_method(D_METHOD("live_debug_duplicate_node"), &ScriptEditorDebugger::live_debug_duplicate_node);
	ClassRegistry::bind_method(D_METHOD("live_debug_reparent_node"), &ScriptEditorDebugger::live_debug_reparent_node);
	ClassRegistry::bind_method(D_METHOD("update_remote_object", "id", "property", "value", "field"), &ScriptEditorDebugger::update_remote_object);

	const PropertyInfo script("script");
	const PropertyInfo line(Variant::INT, "line");
	// The order here is the order the engine reports the signals in.
	const MethodInfo signals[] = {
		// Entity has a "started" signal of its own, so the session's differs.
		MethodInfo("session_started"),
		MethodInfo("stopped"),
		MethodInfo("stop_requested"),
		MethodInfo("stack_frame_selected", PropertyInfo(Variant::INT, "frame")),
		MethodInfo("error_selected", PropertyInfo(Variant::INT, "error")),
		MethodInfo("breakpoint_selected", script, line),
		MethodInfo("set_execution", script, line),
		MethodInfo("clear_execution", script),
		MethodInfo("breaked", PropertyInfo(Variant::BOOL, "reallydid"), PropertyInfo(Variant::BOOL, "can_debug"), PropertyInfo(Variant::STRING, "reason"), PropertyInfo(Variant::BOOL, "has_stackdump")),
		MethodInfo("remote_objects_requested", PropertyInfo(Variant::ARRAY, "ids")),
		MethodInfo("remote_objects_updated", PropertyInfo(Variant::OBJECT, "remote_objects")),
		MethodInfo("remote_object_property_updated", PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::STRING, "property")),
		MethodInfo("remote_window_title_changed", PropertyInfo(Variant::STRING, "title")),
		MethodInfo("remote_tree_updated"),
		MethodInfo("remote_tree_select_requested", PropertyInfo(Variant::ARRAY, "ids")),
		MethodInfo("remote_tree_clear_selection_requested"),
		MethodInfo("output", PropertyInfo(Variant::STRING, "msg"), PropertyInfo(Variant::INT, "level")),
		MethodInfo("stack_dump", PropertyInfo(Variant::ARRAY, "stack_dump")),
		MethodInfo("stack_frame_vars", PropertyInfo(Variant::INT, "num_vars")),
		MethodInfo("stack_frame_var", PropertyInfo(Variant::ARRAY, "data")),
		MethodInfo("debug_data", PropertyInfo(Variant::STRING, "msg"), PropertyInfo(Variant::ARRAY, "data")),
		MethodInfo("set_breakpoint", script, line, PropertyInfo(Variant::BOOL, "enabled")),
		MethodInfo("clear_breakpoints"),
		MethodInfo("errors_cleared"),
	};
	for (const MethodInfo &info : signals) {
		ADD_SIGNAL(info);
	}
}
