/**************************************************************************/
/*  scene_debugger.cpp                                                    */

#include "scene_debugger.h"

#include "core/config/engine.h"
#include "core/containers/local_vector.h"
#include "core/debugger/debugger_marshalls.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/remote_debugger.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/input/shortcut.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/math_fieldwise.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/variant/array.h"
#include "scene/debugger/scene_debugger_object.h"
#include "scene/planar/camera_planar.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/audio/audio_system.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system.h"

#ifndef SPATIAL_DISABLED
#include "scene/spatial/camera_spatial.h"
#endif

#ifdef DEBUG_ENABLED
#include "scene/debugger/runtime_entity_select.h"
#endif

#ifndef PHYSICS_PLANAR_DISABLED
#include "systems/physics_planar/physics_system_planar.h"
#endif

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/physics_system_spatial.h"
#endif

SceneDebugger::SceneDebugger() {
	singleton = this;

#ifdef DEBUG_ENABLED
	LiveEditor::singleton = heap_new(LiveEditor);
	RuntimeEntitySelect::singleton = heap_new(RuntimeEntitySelect);

	EngineDebugger::register_message_capture("scene", EngineDebugger::Capture(nullptr, SceneDebugger::parse_message));
#endif
}

SceneDebugger::~SceneDebugger() {
#ifdef DEBUG_ENABLED
	if (LiveEditor::singleton) {
		EngineDebugger::unregister_message_capture("scene");
		heap_delete(LiveEditor::singleton);
		LiveEditor::singleton = nullptr;
	}

	if (RuntimeEntitySelect::singleton) {
		heap_delete(RuntimeEntitySelect::singleton);
		RuntimeEntitySelect::singleton = nullptr;
	}
#endif // DEBUG_ENABLED

	singleton = nullptr;
}

void SceneDebugger::initialize() {
	if (EngineDebugger::is_active()) {
#ifdef DEBUG_ENABLED
		_init_message_handlers();
#endif
		heap_new(SceneDebugger);
	}
}

void SceneDebugger::deinitialize() {
	heap_delete(singleton);
}

#ifdef DEBUG_ENABLED

void SceneDebugger::_handle_input(const Ref<InputEvent> &in_event, const Ref<Shortcut> &in_shortcut) {
	Ref<InputEventKey> k = in_event;
	if (in_shortcut.is_valid() && k.is_valid() && k->is_pressed() && !k->is_echo() && in_shortcut->matches_event(k)) {
		EngineDebugger::get_singleton()->send_message("request_quit", Array());
	}
}

void SceneDebugger::_handle_embed_input(const Ref<InputEvent> &in_event, const Dictionary &in_settings) {
	Ref<InputEventKey> k = in_event;
	if (k.is_null() || !k->is_pressed()) {
		return;
	}

	LocalVector<String> shortcuts = {
		"editor/suspend_resume_embedded_project",
		"canvas_item_editor/select_mode",
		"canvas_item_editor/pan_mode",
#ifdef TOOLS_ENABLED
		"canvas_item_editor/move_mode",
		"canvas_item_editor/rotate_mode",
		"canvas_item_editor/scale_mode",
		"canvas_item_editor/use_local_space",
#endif
	};
	for (const String &key : shortcuts) {
		Ref<Shortcut> shortcut = in_settings.get(key, Ref<Shortcut>());
		if (shortcut.is_valid() && shortcut->matches_event(k) && !k->is_echo()) {
			EngineDebugger::get_singleton()->send_message("editor_shortcut_pressed", { key });
			return;
		}
	}

	Ref<Shortcut> shortcut = in_settings.get("editor/next_frame_embedded_project", Ref<Shortcut>());
	if (shortcut.is_valid() && shortcut->matches_event(k)) {
		EngineDebugger::get_singleton()->send_message("editor_shortcut_pressed", { "editor/next_frame_embedded_project" });
		return;
	}

#ifdef TOOLS_ENABLED
	if (RuntimeEntitySelect::get_singleton()->node_select_type == RuntimeEntitySelect::NODE_TYPE_NONE) {
		return; // Ignore undo/redo actions in Input mode, as it can result in unwanted edits.
	}

	String action;
	shortcut = in_settings.get("ui_undo", Ref<Shortcut>());
	if (shortcut.is_valid() && shortcut->matches_event(k)) {
		action = "ui_undo";
	} else {
		shortcut = in_settings.get("ui_redo", Ref<Shortcut>());
		if (shortcut.is_valid() && shortcut->matches_event(k)) {
			action = "ui_redo";
		}
	}

	if (action.is_empty()) {
		return;
	}

	Input *input = Input::get_singleton();
	bool was_input_disabled = input->is_input_disabled();
	if (was_input_disabled) {
		input->set_disable_input(false);
	}

	const bool mouse_pressed = (int)Input::get_singleton()->get_mouse_button_mask() & 0x7;

	if (was_input_disabled) {
		input->set_disable_input(true);
	}

	// Undo/redo actions should not be done while mouse buttons are pressed,
	// since it could mean that nodes are being manipulated.
	if (mouse_pressed) {
		Vector<String> strings = { RTR("Can't undo while mouse buttons are pressed.") };
		Vector<int> types = { RemoteDebugger::MESSAGE_TYPE_EDITOR };
		EngineDebugger::get_singleton()->send_message("output", { strings, types });
		return;
	}

	EngineDebugger::get_singleton()->send_message("editor_shortcut_pressed", { action });
#endif
}

void SceneDebugger::_on_window_size_changed() {
	_msg_window_request_size(Array());
}

void SceneDebugger::_on_output_max_linear_value_changed(float max_linear_value) {
	_msg_hdr_output_request_state(Array());
}

Error SceneDebugger::_msg_setup_scene(const Array &in_args) {
	Stage::get_singleton()->get_root()->connect(SCENE_NAME(window_input), static_callable(SceneDebugger::_handle_input).bind(DebuggerMarshalls::deserialize_key_shortcut(in_args)));
	return OK;
}

Error SceneDebugger::_msg_setup_game_view(const Array &in_args) {
	Window *root = Stage::get_singleton()->get_root();
	root->connect("size_changed", static_callable(SceneDebugger::_on_window_size_changed));
	root->connect("output_max_linear_value_changed", static_callable(SceneDebugger::_on_output_max_linear_value_changed));
	EngineDebugger::get_singleton()->send_message("game_view:setup_complete", Array());
	return OK;
}

Error SceneDebugger::_msg_request_scene_tree(const Array &in_args) {
	LiveEditor::get_singleton()->_send_tree();
	return OK;
}

Error SceneDebugger::_msg_save_node(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() != 2, ERR_INVALID_DATA);
	_save_node(in_args[0], in_args[1]);
	Array arr;
	arr.append(in_args[1]);
	EngineDebugger::get_singleton()->send_message("filesystem:update_file", { arr });
	return OK;
}

Error SceneDebugger::_msg_inspect_objects(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	Vector<ObjectID> ids;
	for (const Variant &id : (Array)in_args[0]) {
		ids.append(ObjectID(id.operator uint64_t()));
	}
	_send_object_ids(ids, in_args[1]);
	return OK;
}

Error SceneDebugger::_msg_change_canvas_item_states(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() != 1, ERR_INVALID_DATA);
	for (KeyValue kv : (Dictionary)in_args[0]) {
		CanvasItem *ci = ObjectRegistry::get_instance<CanvasItem>(kv.key);
		if (ci) {
			ci->_edit_set_state(kv.value);
		}
	}
	return OK;
}

Error SceneDebugger::_msg_clear_selection(const Array &in_args) {
	RuntimeEntitySelect::get_singleton()->_clear_selection();
	return OK;
}

Error SceneDebugger::_msg_suspend_changed(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	bool suspended = in_args[0];
	Stage::get_singleton()->set_suspend(suspended);
	RuntimeEntitySelect::get_singleton()->_update_input_state();
	return OK;
}

Error SceneDebugger::_msg_next_frame(const Array &in_args) {
	_next_frame();
	return OK;
}

Error SceneDebugger::_msg_speed_changed(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	double time_scale_user = in_args[0];
	Engine::get_singleton()->set_user_time_scale(time_scale_user);
	return OK;
}

Error SceneDebugger::_msg_debug_mute_audio(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	bool do_mute = in_args[0];
	AudioSystem::get_singleton()->set_debug_mute(do_mute);
	return OK;
}

Error SceneDebugger::_msg_window_request_size(const Array &in_args) {
	Array size;
	size.append(Stage::get_singleton()->get_root()->get_size());
	EngineDebugger::get_singleton()->send_message("game_view:window_size", size);
	return OK;
}

Error SceneDebugger::_msg_hdr_output_request_state(const Array &in_args) {
	DisplaySystem *ds = DisplaySystem::get_singleton();
	bool renderer_supports_hdr_output = false;
#if defined(RD_ENABLED)
	RenderingDevice *rendering_device = RenderingDevice::get_singleton();
	if (rendering_device && rendering_device->has_feature(RenderingDevice::SUPPORTS_HDR_OUTPUT)) {
		renderer_supports_hdr_output = true;
	}
#endif

	Array state;
	state.append(ds->window_is_hdr_output_requested());
	state.append(ds->window_is_hdr_output_enabled());
	state.append(ds->window_get_hdr_output_current_reference_luminance());
	state.append(ds->window_get_hdr_output_current_max_luminance());
	state.append(ds->window_get_output_max_linear_value());
	state.append(ds->has_feature(DisplaySystemEnums::Feature::FEATURE_HDR_OUTPUT));
	state.append(renderer_supports_hdr_output);

	EngineDebugger::get_singleton()->send_message("game_view:hdr_state", state);
	return OK;
}

Error SceneDebugger::_msg_hdr_output_toggle_requested(const Array &in_args) {
	DisplaySystem *ds = DisplaySystem::get_singleton();
	ds->window_request_hdr_output(!ds->window_is_hdr_output_requested());
	return OK;
}

Error SceneDebugger::_msg_set_debug_collisions(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	bool enabled = in_args[0];
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2D::get_singleton()->debug_set_enabled(enabled);
#endif
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->debug_set_enabled(enabled);
#endif
	return OK;
}

Error SceneDebugger::_msg_override_cameras(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	bool enable = in_args[0];
	bool from_editor = in_args[1];
#ifndef PLANAR_DISABLED
	Stage::get_singleton()->get_root()->enable_camera_2d_override(enable);
#endif // PLANAR_DISABLED
#ifndef SPATIAL_DISABLED
	Stage::get_singleton()->get_root()->enable_camera_3d_override(enable);
#endif // SPATIAL_DISABLED
	RuntimeEntitySelect::get_singleton()->_set_camera_override_enabled(enable && !from_editor);
	return OK;
}

Error SceneDebugger::_msg_set_object_property(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 3, ERR_INVALID_DATA);
	_set_object_property(in_args[0], in_args[1], in_args[2]);
	RuntimeEntitySelect::get_singleton()->_queue_selection_update();
	return OK;
}

Error SceneDebugger::_msg_set_object_property_field(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 4, ERR_INVALID_DATA);
	_set_object_property(in_args[0], in_args[1], in_args[2], in_args[3]);
	RuntimeEntitySelect::get_singleton()->_queue_selection_update();
	return OK;
}

Error SceneDebugger::_msg_reload_cached_files(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	PackedStringArray files = in_args[0];
	reload_cached_files(files);
	return OK;
}

Error SceneDebugger::_msg_setup_embedded_shortcuts(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty() || in_args[0].get_type() != Variant::DICTIONARY, ERR_INVALID_DATA);
	Dictionary dict = in_args[0];
	LocalVector<Variant> keys = dict.get_key_list();

	for (const Variant &key : keys) {
		dict[key] = DebuggerMarshalls::deserialize_key_shortcut(dict[key]);
	}

	Stage::get_singleton()->get_root()->connect(SCENE_NAME(window_input), static_callable(SceneDebugger::_handle_embed_input).bind(dict));
	return OK;
}

// region Live editing.

Error SceneDebugger::_msg_live_set_root(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_root_func(in_args[0], in_args[1]);
	return OK;
}

Error SceneDebugger::_msg_live_node_path(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_node_path_func(in_args[0], in_args[1]);
	return OK;
}

Error SceneDebugger::_msg_live_res_path(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_res_path_func(in_args[0], in_args[1]);
	return OK;
}

Error SceneDebugger::_msg_live_node_prop_res(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 3, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_node_set_res_func(in_args[0], in_args[1], in_args[2]);
	return OK;
}

Error SceneDebugger::_msg_live_node_prop(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 3, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_node_set_func(in_args[0], in_args[1], in_args[2]);
	return OK;
}

Error SceneDebugger::_msg_live_res_prop_res(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 3, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_res_set_res_func(in_args[0], in_args[1], in_args[2]);
	return OK;
}

Error SceneDebugger::_msg_live_res_prop(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 3, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_res_set_func(in_args[0], in_args[1], in_args[2]);
	return OK;
}

Error SceneDebugger::_msg_live_node_call(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	LocalVector<Variant> args;
	LocalVector<Variant *> argptrs;
	args.resize(in_args.size() - 2);
	argptrs.resize(args.size());
	for (uint32_t i = 0; i < args.size(); i++) {
		args[i] = in_args[i + 2];
		argptrs[i] = &args[i];
	}
	LiveEditor::get_singleton()->_node_call_func(in_args[0], in_args[1], argptrs.size() ? (const Variant **)argptrs.ptr() : nullptr, argptrs.size());
	return OK;
}

Error SceneDebugger::_msg_live_res_call(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	LocalVector<Variant> args;
	LocalVector<Variant *> argptrs;
	args.resize(in_args.size() - 2);
	argptrs.resize(args.size());
	for (uint32_t i = 0; i < args.size(); i++) {
		args[i] = in_args[i + 2];
		argptrs[i] = &args[i];
	}
	LiveEditor::get_singleton()->_res_call_func(in_args[0], in_args[1], argptrs.size() ? (const Variant **)argptrs.ptr() : nullptr, argptrs.size());
	return OK;
}

Error SceneDebugger::_msg_live_create_node(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 3, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_create_node_func(in_args[0], in_args[1], in_args[2]);
	return OK;
}

Error SceneDebugger::_msg_live_instantiate_node(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 3, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_instance_node_func(in_args[0], in_args[1], in_args[2]);
	return OK;
}

Error SceneDebugger::_msg_live_remove_node(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_remove_node_func(in_args[0]);
	RuntimeEntitySelect::get_singleton()->_queue_selection_update();
	return OK;
}

Error SceneDebugger::_msg_live_remove_and_keep_node(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_remove_and_keep_node_func(in_args[0], in_args[1]);
	RuntimeEntitySelect::get_singleton()->_queue_selection_update();
	return OK;
}

Error SceneDebugger::_msg_live_restore_node(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 3, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_restore_node_func(in_args[0], in_args[1], in_args[2]);
	return OK;
}

Error SceneDebugger::_msg_live_duplicate_node(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_duplicate_node_func(in_args[0], in_args[1]);
	return OK;
}

Error SceneDebugger::_msg_live_reparent_node(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 4, ERR_INVALID_DATA);
	LiveEditor::get_singleton()->_reparent_node_func(in_args[0], in_args[1], in_args[2], in_args[3]);
	return OK;
}

// endregion

// region Runtime Entity Selection.

Error SceneDebugger::_msg_runtime_node_select_setup(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty() || in_args[0].get_type() != Variant::DICTIONARY, ERR_INVALID_DATA);
	RuntimeEntitySelect::get_singleton()->_setup(in_args[0]);
	return OK;
}

Error SceneDebugger::_msg_runtime_node_select_set_node_type(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	RuntimeEntitySelect::NodeType type = (RuntimeEntitySelect::NodeType)in_args[0];
	RuntimeEntitySelect::get_singleton()->_set_node_type(type);
	return OK;
}

Error SceneDebugger::_msg_runtime_node_select_set_ci_tool(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() != 2, ERR_INVALID_DATA);
	CanvasItemManipulator::Tool tool = (CanvasItemManipulator::Tool)in_args[0];
	bool shift_pressed = in_args[1];
	RuntimeEntitySelect::get_singleton()->_set_ci_tool(tool, shift_pressed);
	return OK;
}

#ifdef TOOLS_ENABLED
Error SceneDebugger::_msg_runtime_node_select_set_ci_local_space(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	bool enabled = in_args[0];
	RuntimeEntitySelect::get_singleton()->_set_ci_local_space(enabled);
	return OK;
}
#endif

Error SceneDebugger::_msg_runtime_node_select_set_n3d_tool(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	RuntimeEntitySelect::SelectMode tool = (RuntimeEntitySelect::SelectMode)in_args[0];
	RuntimeEntitySelect::get_singleton()->_set_n3d_tool(tool);
	return OK;
}

Error SceneDebugger::_msg_runtime_node_select_set_selection_visible(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	bool visible = in_args[0];
	RuntimeEntitySelect::get_singleton()->_set_selection_visible(visible);
	return OK;
}

Error SceneDebugger::_msg_runtime_node_select_set_avoid_locked(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	bool avoid_locked = in_args[0];
	RuntimeEntitySelect::get_singleton()->_set_avoid_locked(avoid_locked);
	return OK;
}

Error SceneDebugger::_msg_runtime_node_select_set_prefer_group(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	bool prefer_group = in_args[0];
	RuntimeEntitySelect::get_singleton()->_set_prefer_group(prefer_group);
	return OK;
}

#ifndef PLANAR_DISABLED
Error SceneDebugger::_msg_runtime_node_select_reset_camera_2d(const Array &in_args) {
	RuntimeEntitySelect::get_singleton()->_reset_camera_2d();
	return OK;
}

Error SceneDebugger::_msg_transform_camera_2d(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);
	RETURN_VALUE_IF(!Stage::get_singleton()->get_root()->is_camera_2d_override_enabled(), ERR_BUG);
	Transform2D transform = in_args[0];
	Camera2D *override_camera = Stage::get_singleton()->get_root()->get_override_camera_2d();
	override_camera->set_offset(transform.affine_inverse().get_origin());
	override_camera->set_zoom(transform.get_scale());
	RuntimeEntitySelect::get_singleton()->_queue_selection_update();
	return OK;
}
#endif // PLANAR_DISABLED

#ifndef SPATIAL_DISABLED
Error SceneDebugger::_msg_runtime_node_select_reset_camera_3d(const Array &in_args) {
	RuntimeEntitySelect::get_singleton()->_reset_camera_3d();
	return OK;
}

Error SceneDebugger::_msg_transform_camera_3d(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 5, ERR_INVALID_DATA);
	RETURN_VALUE_IF(!Stage::get_singleton()->get_root()->is_camera_3d_override_enabled(), ERR_BUG);
	Transform3D transform = in_args[0];
	bool is_perspective = in_args[1];
	float size_or_fov = in_args[2];
	float depth_near = in_args[3];
	float depth_far = in_args[4];

	Camera3D *override_camera = Stage::get_singleton()->get_root()->get_override_camera_3d();
	if (is_perspective) {
		override_camera->set_perspective(size_or_fov, depth_near, depth_far);
	} else {
		override_camera->set_orthogonal(size_or_fov, depth_near, depth_far);
	}
	override_camera->set_transform(transform);
	RuntimeEntitySelect::get_singleton()->_queue_selection_update();
	return OK;
}
#endif // SPATIAL_DISABLED

// endregion

// region Embedded process screenshot.

// Saves what the game shows as a PNG in the temporary folder. Whoever asked deletes it.
static Error _save_screenshot(String &out_path, Size2i &out_size) {
	Viewport *viewport = Stage::get_singleton()->get_root();
	RETURN_VALUE_IF_NULL_MSG(viewport, ERR_UNCONFIGURED, "Cannot get a viewport from the main screen.");
	Ref<ViewportTexture> texture = viewport->get_texture();
	RETURN_VALUE_IF_MSG(texture.is_null(), ERR_UNCONFIGURED, "Cannot get a viewport texture from the main screen.");
	Ref<Image> img = texture->get_image();
	RETURN_VALUE_IF_MSG(img.is_null(), ERR_UNCONFIGURED, "Cannot get an image from a viewport texture of the main screen.");
	img->clear_mipmaps();

	const String TEMP_DIR = OS::get_singleton()->get_temp_path();
	uint32_t suffix_i = 0;
	String path;
	while (true) {
		String datetime = Time::get_singleton()->get_datetime_string_from_system().remove_chars("-T:");
		datetime += itos(Time::get_singleton()->get_ticks_usec());
		String suffix = datetime + (suffix_i > 0 ? itos(suffix_i) : "");
		path = TEMP_DIR.path_join("scr-" + suffix + ".png");
		if (!DirAccess::exists(path)) {
			break;
		}
		suffix_i += 1;
	}
#ifdef RD_ENABLED
	RenderingDevice *rendering_device = RenderingDevice::get_singleton();
	if (rendering_device && RenderingSystem::get_singleton()->viewport_is_using_hdr_2d(viewport->get_viewport_rid())) {
		img->linear_to_srgb();
	}
#endif
	out_path = path;
	out_size = img->get_size();
	return img->save_png(path);
}

Error SceneDebugger::_msg_rq_screenshot(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);

	String path;
	Size2i size;
	const Error saved = _save_screenshot(path, size);
	if (saved != OK) {
		return saved;
	}
	EngineDebugger::get_singleton()->send_message("game_view:get_screenshot", { in_args[0], size.width, size.height, path });

	return OK;
}

// The debugger sends an object as a bare id, so an object goes as its file path or class.
static Variant _to_plain(const Variant &in_value) {
	if (in_value.get_type() != Variant::OBJECT) {
		return in_value;
	}
	Object *object = in_value.get_validated_object();
	const Resource *resource = Object::cast_to<Resource>(object);
	if (resource && !resource->get_path().is_empty()) {
		return resource->get_path();
	}
	return object ? Variant("<" + object->get_class() + ">") : Variant();
}

static Dictionary _describe_live_entity(const String &in_path) {
	Dictionary answer;
	Entity *scene = Stage::get_singleton()->get_current_scene();
	Entity *from = scene ? scene : Stage::get_singleton()->get_root();
	Entity *entity = in_path.is_empty() ? from : from->get_entity_or_null(in_path);
	if (!entity) {
		answer["error"] = vformat("The running game has no entity at %s.", in_path);
		return answer;
	}
	Array children;
	for (int i = 0; i < entity->get_child_count(false); i++) {
		const Entity *child = entity->get_child(i, false);
		Dictionary shape;
		shape["name"] = String(child->get_name());
		shape["class"] = child->get_class();
		children.push_back(shape);
	}
	List<PropertyInfo> list;
	entity->get_property_list(&list);
	Dictionary properties;
	for (const PropertyInfo &info : list) {
		if (info.usage & (PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_SCRIPT_VARIABLE)) {
			properties[info.name] = _to_plain(entity->get(info.name));
		}
	}
	answer["path"] = String(entity->get_path());
	answer["class"] = entity->get_class();
	answer["children"] = children;
	answer["properties"] = properties;
	return answer;
}

static void _send_action(const StringName &in_action, bool in_pressed) {
	Ref<InputEventAction> event;
	event.instantiate();
	event->set_action(in_action);
	event->set_pressed(in_pressed);
	event->set_strength(in_pressed ? 1.0f : 0.0f);
	Input::get_singleton()->parse_input_event(event);
}

static Dictionary _press_action(const StringName &in_action, double in_seconds) {
	Dictionary answer;
	if (!InputMap::get_singleton()->has_action(in_action)) {
		answer["error"] = vformat("The running game has no input action %s.", in_action);
		return answer;
	}
	_send_action(in_action, true);
	// The game releases it, so the editor does not have to wait.
	Stage::get_singleton()->create_timer(in_seconds, true, false, true)->connect("timeout", static_callable(&_send_action).bind(in_action, false));
	answer["pressed"] = String(in_action);
	answer["seconds"] = in_seconds;
	return answer;
}

static Dictionary _take_screenshot() {
	Dictionary answer;
	String path;
	Size2i size;
	if (_save_screenshot(path, size) != OK) {
		answer["error"] = "The running game could not take a picture of its screen.";
		return answer;
	}
	answer["path"] = path;
	answer["width"] = size.width;
	answer["height"] = size.height;
	return answer;
}

// Answers the editor's assistant tools about the running game: [id, kind, args...].
Error SceneDebugger::_msg_assistant(const Array &in_args) {
	RETURN_VALUE_IF(in_args.size() < 2, ERR_INVALID_DATA);
	const String kind = in_args[1];
	Dictionary answer;
	if (kind == "describe" && in_args.size() == 3) {
		answer = _describe_live_entity(in_args[2]);
	} else if (kind == "press" && in_args.size() == 4) {
		answer = _press_action(in_args[2], in_args[3]);
	} else if (kind == "screenshot") {
		answer = _take_screenshot();
	} else {
		return ERR_INVALID_DATA;
	}
	EngineDebugger::get_singleton()->send_message("assistant:reply", { in_args[0], answer });
	return OK;
}

Error SceneDebugger::_msg_report_window_focused(const Array &in_args) {
	RETURN_VALUE_IF(in_args.is_empty(), ERR_INVALID_DATA);

	bool focused = in_args[0];
	Input::get_singleton()->embedder_focused = focused;
	Input::get_singleton()->release_pressed_events();
	return OK;
}

// endregion

HashMap<String, SceneDebugger::ParseMessageFunc> SceneDebugger::message_handlers;

Error SceneDebugger::parse_message(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured) {
	RETURN_VALUE_IF_NULL(Stage::get_singleton(), ERR_UNCONFIGURED);
	RETURN_VALUE_IF_NULL(LiveEditor::get_singleton(), ERR_UNCONFIGURED);
	RETURN_VALUE_IF_NULL(RuntimeEntitySelect::get_singleton(), ERR_UNCONFIGURED);

	ParseMessageFunc *fn_ptr = message_handlers.getptr(in_msg_arg);
	if (fn_ptr) {
		out_captured = true;
		return (*fn_ptr)(in_args);
	}

	if (in_msg_arg.begins_with("live_") || in_msg_arg.begins_with("runtime_node_select_")) {
		// Messages with these prefixes are reserved and should be handled by the LiveEditor or RuntimeEntitySelect classes,
		// so return ERR_SKIP.
		out_captured = true;
		return ERR_SKIP;
	}

	out_captured = false;

	return OK;
}

void SceneDebugger::_init_message_handlers() {
	message_handlers["setup_scene"] = _msg_setup_scene;
	message_handlers["setup_game_view"] = _msg_setup_game_view;
	message_handlers["setup_embedded_shortcuts"] = _msg_setup_embedded_shortcuts;
	message_handlers["request_scene_tree"] = _msg_request_scene_tree;
	message_handlers["save_node"] = _msg_save_node;
	message_handlers["inspect_objects"] = _msg_inspect_objects;
	message_handlers["change_canvas_item_states"] = _msg_change_canvas_item_states;
	message_handlers["clear_selection"] = _msg_clear_selection;
	message_handlers["suspend_changed"] = _msg_suspend_changed;
	message_handlers["next_frame"] = _msg_next_frame;
	message_handlers["speed_changed"] = _msg_speed_changed;
	message_handlers["debug_mute_audio"] = _msg_debug_mute_audio;
	message_handlers["window_request_size"] = _msg_window_request_size;
	message_handlers["hdr_output_request_state"] = _msg_hdr_output_request_state;
	message_handlers["hdr_output_toggle_requested"] = _msg_hdr_output_toggle_requested;
	message_handlers["set_debug_collisions"] = _msg_set_debug_collisions;
	message_handlers["override_cameras"] = _msg_override_cameras;
#ifndef PLANAR_DISABLED
	message_handlers["transform_camera_2d"] = _msg_transform_camera_2d;
#endif // PLANAR_DISABLED
#ifndef SPATIAL_DISABLED
	message_handlers["transform_camera_3d"] = _msg_transform_camera_3d;
#endif // SPATIAL_DISABLED
	message_handlers["set_object_property"] = _msg_set_object_property;
	message_handlers["set_object_property_field"] = _msg_set_object_property_field;
	message_handlers["reload_cached_files"] = _msg_reload_cached_files;
	message_handlers["live_set_root"] = _msg_live_set_root;
	message_handlers["live_node_path"] = _msg_live_node_path;
	message_handlers["live_res_path"] = _msg_live_res_path;
	message_handlers["live_node_prop_res"] = _msg_live_node_prop_res;
	message_handlers["live_node_prop"] = _msg_live_node_prop;
	message_handlers["live_res_prop_res"] = _msg_live_res_prop_res;
	message_handlers["live_res_prop"] = _msg_live_res_prop;
	message_handlers["live_node_call"] = _msg_live_node_call;
	message_handlers["live_res_call"] = _msg_live_res_call;
	message_handlers["live_create_node"] = _msg_live_create_node;
	message_handlers["live_instantiate_node"] = _msg_live_instantiate_node;
	message_handlers["live_remove_node"] = _msg_live_remove_node;
	message_handlers["live_remove_and_keep_node"] = _msg_live_remove_and_keep_node;
	message_handlers["live_restore_node"] = _msg_live_restore_node;
	message_handlers["live_duplicate_node"] = _msg_live_duplicate_node;
	message_handlers["live_reparent_node"] = _msg_live_reparent_node;
	message_handlers["runtime_node_select_setup"] = _msg_runtime_node_select_setup;
	message_handlers["runtime_node_select_set_node_type"] = _msg_runtime_node_select_set_node_type;
	message_handlers["runtime_node_select_set_selection_visible"] = _msg_runtime_node_select_set_selection_visible;
	message_handlers["runtime_node_select_set_ci_tool"] = _msg_runtime_node_select_set_ci_tool;
#ifdef TOOLS_ENABLED
	message_handlers["runtime_node_select_set_ci_local_space"] = _msg_runtime_node_select_set_ci_local_space;
#endif // TOOLS_ENABLED
	message_handlers["runtime_node_select_set_n3d_tool"] = _msg_runtime_node_select_set_n3d_tool;
	message_handlers["runtime_node_select_set_avoid_locked"] = _msg_runtime_node_select_set_avoid_locked;
	message_handlers["runtime_node_select_set_prefer_group"] = _msg_runtime_node_select_set_prefer_group;
#ifndef PLANAR_DISABLED
	message_handlers["runtime_node_select_reset_camera_2d"] = _msg_runtime_node_select_reset_camera_2d;
#endif // PLANAR_DISABLED
#ifndef SPATIAL_DISABLED
	message_handlers["runtime_node_select_reset_camera_3d"] = _msg_runtime_node_select_reset_camera_3d;
#endif // SPATIAL_DISABLED
	message_handlers["rq_screenshot"] = _msg_rq_screenshot;
	message_handlers["assistant"] = _msg_assistant;
	message_handlers["report_window_focused"] = _msg_report_window_focused;
}

void SceneDebugger::_save_node(ObjectID id, const String &in_path) {
	Entity *node = ObjectRegistry::get_instance<Entity>(id);
	RETURN_IF_NULL(node);

#ifdef TOOLS_ENABLED
	HashMap<const Entity *, Entity *> duplimap;
	Entity *copy = node->duplicate_from_editor(duplimap);
#else
	Entity *copy = node->duplicate();
#endif // TOOLS_ENABLED

	// Handle Unique Nodes.
	for (int i = 0; i < copy->get_child_count(false); i++) {
		_set_node_owner_recursive(copy->get_child(i, false), copy);
	}
	// Root node cannot ever be unique name in its own Scene!
	copy->set_unique_name_in_owner(false);

	Ref<Prefab> ps = heap_new(Prefab);
	ps->pack(copy);
	ResourceSaver::save(ps, in_path);

	heap_delete(copy);
}

void SceneDebugger::_set_node_owner_recursive(Entity *in_node_arg, Entity *in_owner) {
	if (!in_node_arg->get_owner()) {
		in_node_arg->set_owner(in_owner);
	}

	for (int i = 0; i < in_node_arg->get_child_count(false); i++) {
		_set_node_owner_recursive(in_node_arg->get_child(i, false), in_owner);
	}
}

void SceneDebugger::_send_object_ids(const Vector<ObjectID> &in_ids, bool in_update_selection) {
	Vector<ObjectID> ids = in_ids;
	if (ids.size() > RuntimeEntitySelect::get_singleton()->max_selection) {
		ids.resize(RuntimeEntitySelect::get_singleton()->max_selection);
		RuntimeEntitySelect::get_singleton()->_show_limit_warning();
	}

	LocalVector<Entity *> nodes;
	Array objs;
	bool objs_missing = false;
	for (const ObjectID &id : ids) {
		SceneDebuggerObject obj(id);
		if (obj.id.is_null()) {
			objs_missing = true;
			continue;
		}

		if (in_update_selection) {
			if (Entity *node = ObjectRegistry::get_instance<Entity>(id)) {
				nodes.push_back(node);
			}
		}

		Array arr;
		obj.serialize(arr);
		objs.append(arr);
	}

	if (in_update_selection) {
		RuntimeEntitySelect::get_singleton()->_set_selected_nodes(Vector<Entity *>(nodes));
	}

	if (objs_missing) {
		Array invalid_selection;
		for (const ObjectID &id : ids) {
			invalid_selection.append(id);
		}

		EngineDebugger::get_singleton()->send_message(objs.is_empty() ? "remote_nothing_selected" : "remote_objects_selected", objs);
		EngineDebugger::get_singleton()->send_message("remote_selection_invalidated", { invalid_selection });
	} else {
		EngineDebugger::get_singleton()->send_message(in_update_selection ? "remote_objects_selected" : "scene:inspect_objects", objs);
	}
}

void SceneDebugger::_set_object_property(ObjectID in_id_arg, const String &in_property, const Variant &in_value, const String &in_field) {
	Object *obj = ObjectRegistry::get_instance(in_id_arg);
	if (!obj) {
		return;
	}

	String prop_name;
	if (in_property.begins_with("Members/")) {
		prop_name = in_property.get_slicec('/', in_property.get_slice_count("/") - 1);
	} else {
		prop_name = in_property;
	}

	Variant value = in_value;
	if (in_value.is_string() && (obj->get_static_property_type(prop_name) == Variant::OBJECT || in_property == "script")) {
		value = ResourceLoader::load(in_value);
	}

	if (!in_field.is_empty()) {
		// Only one specific field.
		value = fieldwise_assign(obj->get(prop_name), value, in_field);
	}

	obj->set(prop_name, value);
}

void SceneDebugger::_next_frame() {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree->is_suspended()) {
		return;
	}

	scene_tree->set_suspend(false);
	RenderingSystem::get_singleton()->connect("frame_post_draw", member_callable(scene_tree, &Stage::set_suspend).bind(true), Object::CONNECT_ONE_SHOT);
}

void SceneDebugger::add_to_cache(const String &in_filename, Entity *in_node_arg) {
	LiveEditor *debugger = LiveEditor::get_singleton();
	if (!debugger) {
		return;
	}

	if (EngineDebugger::get_script_debugger() && !in_filename.is_empty()) {
		debugger->live_scene_edit_cache[in_filename].insert(in_node_arg);
	}
}

void SceneDebugger::remove_from_cache(const String &in_filename, Entity *in_node_arg) {
	LiveEditor *debugger = LiveEditor::get_singleton();
	if (!debugger) {
		return;
	}

	HashMap<String, HashSet<Entity *>> &edit_cache = debugger->live_scene_edit_cache;
	HashMap<String, HashSet<Entity *>>::Iterator E = edit_cache.find(in_filename);
	if (E) {
		E->value.erase(in_node_arg);
		if (E->value.is_empty()) {
			edit_cache.remove(E);
		}
	}

	HashMap<Entity *, HashMap<ObjectID, Entity *>> &remove_list = debugger->live_edit_remove_list;
	HashMap<Entity *, HashMap<ObjectID, Entity *>>::Iterator F = remove_list.find(in_node_arg);
	if (F) {
		for (const KeyValue<ObjectID, Entity *> &G : F->value) {
			heap_delete(G.value);
		}
		remove_list.remove(F);
	}
}

void SceneDebugger::reload_cached_files(const PackedStringArray &in_files_arg) {
	for (const String &file : in_files_arg) {
		Ref<Resource> res = ResourceCache::get_ref(file);
		if (res.is_valid()) {
			res->reload_from_file();
		}
	}
}

SceneDebuggerObject::SceneDebuggerObject(ObjectID in_id_arg) :
		SceneDebuggerObject(ObjectRegistry::get_instance(in_id_arg)) {
}

/// LiveEditor
LiveEditor *LiveEditor::get_singleton() {
	return singleton;
}

void LiveEditor::_send_tree() {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	Array arr;
	// Encoded as a flat list depth first.
	SceneDebuggerTree tree(scene_tree->root);
	tree.serialize(arr);
	EngineDebugger::get_singleton()->send_message("scene:scene_tree", arr);
}

void LiveEditor::_node_path_func(const EntityPath &in_path, int in_id_arg) {
	live_edit_node_path_cache[in_id_arg] = in_path;
}

void LiveEditor::_res_path_func(const String &in_path, int in_id_arg) {
	live_edit_resource_cache[in_id_arg] = in_path;
}

void LiveEditor::_node_set_func(int in_id_arg, const StringName &in_prop, const Variant &in_value) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	if (!live_edit_node_path_cache.has(in_id_arg)) {
		return;
	}

	EntityPath np = live_edit_node_path_cache[in_id_arg];
	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	for (Entity *F : E->value) {
		Entity *n = F;

		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(np)) {
			continue;
		}
		Entity *n2 = n->get_entity(np);

		// Do not change transform of edited scene root, unless it's the scene being played.
		// See GH-86659 for additional context.
		bool keep_transform = (n2 == n) && (n2->get_parent() != scene_tree->root);
		Variant orig_tf;

		if (keep_transform) {
			if (n2->is_class("Entity3D")) {
				orig_tf = n2->call("get_transform");
			} else if (n2->is_class("CanvasItem")) {
				orig_tf = n2->call("_edit_get_state");
			}
		}

		n2->set(in_prop, in_value);

		if (keep_transform) {
			if (n2->is_class("Entity3D")) {
				Variant new_tf = n2->call("get_transform");
				if (new_tf != orig_tf) {
					n2->call("set_transform", orig_tf);
				}
			} else if (n2->is_class("CanvasItem")) {
				Variant new_tf = n2->call("_edit_get_state");
				if (new_tf != orig_tf) {
					n2->call("_edit_set_state", orig_tf);
				}
			}
		}
	}
}

void LiveEditor::_node_set_res_func(int in_id_arg, const StringName &in_prop, const String &in_value) {
	Ref<Resource> r = ResourceLoader::load(in_value);
	if (r.is_null()) {
		return;
	}
	_node_set_func(in_id_arg, in_prop, r);
}

void LiveEditor::_node_call_func(int in_id_arg, const StringName &in_method, const Variant **in_args, int in_argcount) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}
	if (!live_edit_node_path_cache.has(in_id_arg)) {
		return;
	}

	EntityPath np = live_edit_node_path_cache[in_id_arg];
	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	for (Entity *F : E->value) {
		Entity *n = F;

		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(np)) {
			continue;
		}
		Entity *n2 = n->get_entity(np);

		// Do not change transform of edited scene root, unless it's the scene being played.
		// See GH-86659 for additional context.
		bool keep_transform = (n2 == n) && (n2->get_parent() != scene_tree->root);
		Variant orig_tf;

		if (keep_transform) {
			if (n2->is_class("Entity3D")) {
				orig_tf = n2->call("get_transform");
			} else if (n2->is_class("CanvasItem")) {
				orig_tf = n2->call("_edit_get_state");
			}
		}

		Callable::CallError ce;
		n2->callp(in_method, in_args, in_argcount, ce);

		if (keep_transform) {
			if (n2->is_class("Entity3D")) {
				Variant new_tf = n2->call("get_transform");
				if (new_tf != orig_tf) {
					n2->call("set_transform", orig_tf);
				}
			} else if (n2->is_class("CanvasItem")) {
				Variant new_tf = n2->call("_edit_get_state");
				if (new_tf != orig_tf) {
					n2->call("_edit_set_state", orig_tf);
				}
			}
		}
	}
}

void LiveEditor::_res_set_func(int in_id_arg, const StringName &in_prop, const Variant &in_value) {
	if (!live_edit_resource_cache.has(in_id_arg)) {
		return;
	}

	String resp = live_edit_resource_cache[in_id_arg];

	if (!ResourceCache::has(resp)) {
		return;
	}

	Ref<Resource> r = ResourceCache::get_ref(resp);
	if (r.is_null()) {
		return;
	}

	r->set(in_prop, in_value);
}

void LiveEditor::_res_set_res_func(int in_id_arg, const StringName &in_prop, const String &in_value) {
	Ref<Resource> r = ResourceLoader::load(in_value);
	if (r.is_null()) {
		return;
	}
	_res_set_func(in_id_arg, in_prop, r);
}

void LiveEditor::_res_call_func(int in_id_arg, const StringName &in_method, const Variant **in_args, int in_argcount) {
	if (!live_edit_resource_cache.has(in_id_arg)) {
		return;
	}

	String resp = live_edit_resource_cache[in_id_arg];

	if (!ResourceCache::has(resp)) {
		return;
	}

	Ref<Resource> r = ResourceCache::get_ref(resp);
	if (r.is_null()) {
		return;
	}

	Callable::CallError ce;
	r->callp(in_method, in_args, in_argcount, ce);
}

void LiveEditor::_root_func(const EntityPath &in_scene_path, const String &in_scene_from) {
	live_edit_root = in_scene_path;
	live_edit_scene = in_scene_from;
}

void LiveEditor::_create_node_func(const EntityPath &in_parent, const String &in_type_arg, const String &in_name_arg) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	for (Entity *F : E->value) {
		Entity *n = F;

		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(in_parent)) {
			continue;
		}
		Entity *n2 = n->get_entity(in_parent);

		Entity *no = Object::cast_to<Entity>(ClassRegistry::instantiate(in_type_arg));
		if (!no) {
			continue;
		}

		no->set_name(in_name_arg);
		n2->add_child(no);
	}
}

void LiveEditor::_instance_node_func(const EntityPath &in_parent, const String &in_path, const String &in_name_arg) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	Ref<Prefab> ps = ResourceLoader::load(in_path);

	if (ps.is_null()) {
		return;
	}

	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	for (Entity *F : E->value) {
		Entity *n = F;

		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(in_parent)) {
			continue;
		}
		Entity *n2 = n->get_entity(in_parent);

		Entity *no = ps->instantiate();
		if (!no) {
			continue;
		}

		no->set_name(in_name_arg);
		n2->add_child(no);
	}
}

void LiveEditor::_remove_node_func(const EntityPath &in_at) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	LocalVector<Entity *> to_delete;

	for (const Entity *n : E->value) {
		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(in_at)) {
			continue;
		}
		Entity *n2 = n->get_entity(in_at);

		to_delete.push_back(n2);
	}

	for (Entity *node : to_delete) {
		heap_delete(node);
	}
}

void LiveEditor::_remove_and_keep_node_func(const EntityPath &in_at, ObjectID in_keep_id) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	LocalVector<Entity *> to_remove;
	for (Entity *n : E->value) {
		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(in_at)) {
			continue;
		}

		to_remove.push_back(n);
	}

	for (Entity *n : to_remove) {
		Entity *n2 = n->get_entity(in_at);
		n2->get_parent()->remove_child(n2);
		live_edit_remove_list[n][in_keep_id] = n2;
	}
}

void LiveEditor::_restore_node_func(ObjectID in_id_arg, const EntityPath &in_at, int in_at_pos) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	for (HashSet<Entity *>::Iterator F = E->value.begin(); F;) {
		HashSet<Entity *>::Iterator N = F;
		++N;

		Entity *n = *F;

		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(in_at)) {
			continue;
		}
		Entity *n2 = n->get_entity(in_at);

		HashMap<Entity *, HashMap<ObjectID, Entity *>>::Iterator EN = live_edit_remove_list.find(n);

		if (!EN) {
			continue;
		}

		HashMap<ObjectID, Entity *>::Iterator FN = EN->value.find(in_id_arg);

		if (!FN) {
			continue;
		}
		n2->add_child(FN->value);

		EN->value.remove(FN);

		if (EN->value.is_empty()) {
			live_edit_remove_list.remove(EN);
		}

		F = N;
	}
}

void LiveEditor::_duplicate_node_func(const EntityPath &in_at, const String &in_new_name) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	for (Entity *F : E->value) {
		Entity *n = F;

		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(in_at)) {
			continue;
		}
		Entity *n2 = n->get_entity(in_at);

		Entity *dup = n2->duplicate(Entity::DUPLICATE_SIGNALS | Entity::DUPLICATE_GROUPS | Entity::DUPLICATE_SCRIPTS);

		if (!dup) {
			continue;
		}

		dup->set_name(in_new_name);
		n2->get_parent()->add_child(dup);
	}
}

void LiveEditor::_reparent_node_func(const EntityPath &in_at, const EntityPath &in_new_place, const String &in_new_name, int in_at_pos) {
	Stage *scene_tree = Stage::get_singleton();
	if (!scene_tree) {
		return;
	}

	Entity *base = nullptr;
	if (scene_tree->root->has_entity(live_edit_root)) {
		base = scene_tree->root->get_entity(live_edit_root);
	}

	HashMap<String, HashSet<Entity *>>::Iterator E = live_scene_edit_cache.find(live_edit_scene);
	if (!E) {
		return; //scene not editable
	}

	for (Entity *F : E->value) {
		Entity *n = F;

		if (base && !base->is_ancestor_of(n)) {
			continue;
		}

		if (!n->has_entity(in_at)) {
			continue;
		}
		Entity *nfrom = n->get_entity(in_at);

		if (!n->has_entity(in_new_place)) {
			continue;
		}
		Entity *nto = n->get_entity(in_new_place);

		nfrom->get_parent()->remove_child(nfrom);
		nfrom->set_name(in_new_name);

		nto->add_child(nfrom);
		if (in_at_pos >= 0) {
			nto->move_child(nfrom, in_at_pos);
		}
	}
}
#endif // DEBUG_ENABLED
