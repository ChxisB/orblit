/**************************************************************************/
/*  editor_properties_resource.cpp                                        */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/scene/stage_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/planar/gpu_particles_planar.h"
#include "scene/resources/mesh.h"
#include "scene/resources/sky.h"
#include "scene/spatial/fog_volume.h"
#include "scene/spatial/gpu_particles_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/display/display_system.h"

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_VISUAL_SHADER_ENABLED
#include "modules/rendering/visual_shader/vs_nodes/visual_shader_nodes.h"
#endif // MODULE_VISUAL_SHADER_ENABLED

namespace {

// Both path based editors need a scene to resolve paths against. When the edited object
// is no entity, the inspected object and then the oldest selection stand in.
Entity *entity_fallback_base(Entity *in_start) {
	if (in_start) {
		return in_start;
	}
	Entity *inspected = Object::cast_to<Entity>(InspectorDock::get_inspector_singleton()->get_edited_object());
	if (inspected) {
		return inspected;
	}

	const auto *history = EditorNode::get_singleton()->get_editor_selection_history();
	if (history->get_path_size() == 0) {
		return nullptr;
	}
	return Object::cast_to<Entity>(ObjectRegistry::get_instance(history->get_path_object(0)));
}

} //namespace

// EditorPropertyEntityPath

EditorPropertyEntityPath::EditorPropertyEntityPath() {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_theme_constant_override("separation", 0);
	add_child(row);

	assign = heap_new(Button);
	assign->set_accessibility_name(TTRC("Assign Node"));
	assign->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	assign->set_flat(true);
	assign->set_expand_icon(true);
	assign->set_clip_text(true);
	assign->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	assign->set_h_size_flags(SIZE_EXPAND_FILL);
	assign->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyEntityPath::_node_assign));
	assign->connect(SCENE_NAME(draw), member_callable(this, &EditorPropertyEntityPath::_assign_draw));
	assign->connect(SCENE_NAME(gui_input), member_callable(this, &EditorPropertyEntityPath::_button_input));
	SET_DRAG_FORWARDING_CD(assign, EditorPropertyEntityPath);
	row->add_child(assign);

	menu_button = heap_new(Button);
	menu_button->set_button_mask(MouseButtonMask::LEFT | MouseButtonMask::RIGHT);
	menu_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyEntityPath::_popup_menu).bind(Vector2i(-1, -1)));
	row->add_child(menu_button);

	edit = heap_new(LineEdit);
	edit->set_accessibility_name(TTRC("Node Path"));
	edit->hide();
	edit->set_h_size_flags(SIZE_EXPAND_FILL);
	edit->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorPropertyEntityPath::_accept_text));
	edit->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyEntityPath::_text_submitted));
	row->add_child(edit);
}

void EditorPropertyEntityPath::_set_read_only(bool in_read_only) {
	assign->set_disabled(in_read_only);
}

Variant EditorPropertyEntityPath::_get_cache_value(const StringName &in_prop, bool &out_valid) const {
	if (in_prop != get_edited_property()) {
		return Variant();
	}
	out_valid = true;
	return const_cast<EditorPropertyEntityPath *>(this)->get_edited_object()->get(get_edited_property(), &out_valid);
}

Entity *EditorPropertyEntityPath::get_base_node() {
	Object *edited = get_edited_object();
	Entity *base_node = Object::cast_to<Entity>(edited);

	// A proxy object names the entity that its paths are relative to.
	if (!base_node && edited->has_meta("__base_node_relative")) {
		base_node = Object::cast_to<Entity>(edited->get_meta("__base_node_relative"));
	}
	base_node = entity_fallback_base(base_node);
	if (!use_path_from_scene_root) {
		return base_node;
	}

	Callable::CallError call_error;
	Object *root_entity = edited->callp(CACHED_NAME("get_root_path"), nullptr, 0, call_error);
	if (call_error.error == Callable::CallError::CALL_OK) {
		return Object::cast_to<Entity>(root_entity);
	}

	if (!base_node) {
		return nullptr; // An external resource has no scene.
	}
	if (base_node->is_instance()) {
		return base_node;
	}
	Entity *owner = base_node->get_owner();
	return owner ? owner : get_stage()->get_edited_scene_root();
}

const EntityPath EditorPropertyEntityPath::_get_node_path() const {
	const Variant current = get_edited_property_value();
	Entity *target = Object::cast_to<Entity>(current);
	if (!target) {
		return current;
	}
	if (!target->is_inside_stage()) {
		return EntityPath();
	}

	const Entity *base_node = const_cast<EditorPropertyEntityPath *>(this)->get_base_node();
	return (base_node ? base_node : get_stage()->get_edited_scene_root())->get_path_to(target);
}

bool EditorPropertyEntityPath::_resolve_selection(const EntityPath &in_path, bool in_absolute, Entity *in_base, EntityPath &r_path) {
	r_path = in_path;
	if (in_base) {
		r_path = in_absolute ? in_base->get_path().rel_path_to(in_path) : in_path;
		Entity *target = in_base->get_entity_or_null(r_path);
		RETURN_VALUE_IF_NULL_EDITOR_MSG(target, false, vformat(TTR("Invalid node path \"%s\" (relative to %s)."), r_path, in_base->get_name()));
		return true;
	}

	if (Object::cast_to<RefCounted>(get_edited_object())) {
		Entity *target = get_entity(in_path);
		RETURN_VALUE_IF_NULL(target, false);
		r_path = get_stage()->get_edited_scene_root()->get_path_to(target);
	}
	return true;
}

void EditorPropertyEntityPath::_node_selected(const EntityPath &in_path, bool in_absolute) {
	Entity *base_node = get_base_node();
	EntityPath path;
	if (!_resolve_selection(in_path, in_absolute, base_node, path)) {
		return;
	}

	if (editing_node) {
		Entity *scope = base_node ? base_node : get_stage()->get_edited_scene_root();
		emit_changed(get_edited_property(), scope->get_entity(path));
	} else {
		emit_changed(get_edited_property(), path);
	}
	update_property();
}

void EditorPropertyEntityPath::_node_assign() {
	if (!scene_tree) {
		scene_tree = heap_new(StageDialog);
		scene_tree->set_valid_types(valid_types);
		scene_tree->get_scene_tree()->set_show_enabled_subscene(true);
		add_child(scene_tree);
		scene_tree->connect("selected", member_callable(this, &EditorPropertyEntityPath::_node_selected).bind(true));
	}

	const Variant current = get_edited_property_value();
	Entity *preselected = nullptr;
	if (current.get_type() == Variant::Type::ENTITY_PATH) {
		Entity *base_node = get_base_node();
		preselected = base_node ? base_node->get_entity_or_null(current) : nullptr;
	} else {
		preselected = Object::cast_to<Entity>(current);
	}
	scene_tree->popup_scenetree_dialog(preselected, get_base_node());
}

void EditorPropertyEntityPath::_assign_draw() {
	if (!dropping) {
		return;
	}
	const Color outline = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	assign->draw_rect(Rect2(Point2(), assign->get_size()), outline, false);
}

void EditorPropertyEntityPath::_create_menu() {
	menu = heap_new(PopupMenu);
	menu->add_item(TTRC("Clear"), ACTION_CLEAR);
	menu->add_item(TTRC("Copy as Text"), ACTION_COPY);
	menu->add_item(TTRC("Edit"), ACTION_EDIT);
	menu->add_item(TTRC("Show Node in Tree"), ACTION_SELECT);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyEntityPath::_menu_option));
	add_child(menu);
	notification(NOTIFICATION_THEME_CHANGED); // Gives the new menu its icons.
}

void EditorPropertyEntityPath::_popup_menu(const Vector2i &in_pos_arg) {
	if (!menu) {
		_create_menu();
	}

	const EntityPath &current = _get_node_path();
	const Entity *edited_entity = Object::cast_to<Entity>(get_edited_object());
	menu->set_item_disabled(ACTION_CLEAR, current.is_empty() || is_read_only());
	menu->set_item_disabled(ACTION_COPY, current.is_empty());
	menu->set_item_disabled(ACTION_EDIT, is_read_only());
	menu->set_item_disabled(ACTION_SELECT, !edited_entity || !edited_entity->has_entity(current));
	menu->reset_size();

	if (in_pos_arg.x >= 0) {
		menu->set_position(in_pos_arg);
	} else {
		// Opened from the button: line the menu up with the button's right edge.
		const int menu_width = menu->get_contents_minimum_size().width;
		menu->set_position(menu_button->get_screen_rect().get_end() - Vector2(menu_width, 0));
	}
	menu->popup();
}

void EditorPropertyEntityPath::_menu_option(int in_idx_arg) {
	if (in_idx_arg == ACTION_CLEAR) {
		emit_changed(get_edited_property(), editing_node ? Variant() : Variant(EntityPath()));
		update_property();
	} else if (in_idx_arg == ACTION_COPY) {
		DisplaySystem::get_singleton()->clipboard_set(String(_get_node_path()));
	} else if (in_idx_arg == ACTION_EDIT) {
		assign->hide();
		menu->hide();
		edit->set_text(String(_get_node_path()));
		edit->show();
		member_callable((Control *)edit, &Control::grab_focus).call_deferred(false);
	} else if (in_idx_arg == ACTION_SELECT) {
		_show_target_in_tree();
	}
}

void EditorPropertyEntityPath::_show_target_in_tree() {
	const Entity *base_node = get_base_node();
	RETURN_IF_NULL(base_node);

	Entity *target = base_node->get_entity_or_null(_get_node_path());
	RETURN_IF_NULL(target);

	StageDock::get_singleton()->make_visible();
	member_callable(StageDock::get_singleton(), &StageDock::highlight_node).call_deferred(target);
}

void EditorPropertyEntityPath::_accept_text() {
	_text_submitted(edit->get_text());
}

void EditorPropertyEntityPath::_text_submitted(const String &in_text) {
	_node_selected(EntityPath(in_text), false);
	edit->hide();
	assign->show();
}

void EditorPropertyEntityPath::_button_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> click = in_event;
	if (click.is_valid() && click->is_pressed() && click->get_button_index() == MouseButton::RIGHT) {
		_popup_menu(assign->get_screen_position() + click->get_position());
	}
}

bool EditorPropertyEntityPath::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	return !is_read_only() && is_drop_valid(in_data_arg);
}

void EditorPropertyEntityPath::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	RETURN_IF(!is_drop_valid(in_data_arg));
	const Dictionary drag_data = in_data_arg;
	const Array dragged = drag_data["nodes"];

	Entity *dropped = get_stage()->get_edited_scene_root()->get_entity(dragged[0]);
	if (dropped) {
		_node_selected(dropped->get_path());
	}
}

bool EditorPropertyEntityPath::_matches_valid_types(Entity *in_dropped) const {
	// Without a type list every entity is welcome.
	if (valid_types.is_empty()) {
		return true;
	}

	for (const StringName &type : valid_types) {
		if (in_dropped->is_class(type) || EditorNode::get_singleton()->is_object_of_custom_type(in_dropped, type)) {
			return true;
		}
		// A script type is matched by the path of the script or of any script it extends.
		for (Ref<Script> script = in_dropped->get_script(); script.is_valid(); script = script->get_base_script()) {
			if (script->get_path() == type) {
				return true;
			}
		}
	}
	return false;
}

bool EditorPropertyEntityPath::is_drop_valid(const Dictionary &in_drag_data) const {
	if (!in_drag_data.has("type") || in_drag_data["type"] != "nodes") {
		return false;
	}
	const Array dragged = in_drag_data["nodes"];
	if (dragged.size() != 1) {
		return false;
	}

	// A drag from another scene would resolve to the wrong entity.
	Object *source_root = in_drag_data.get("scene_root", (Object *)nullptr);
	if (source_root && get_stage()->get_edited_scene_root() != source_root) {
		return false;
	}

	Entity *dropped = get_stage()->get_edited_scene_root()->get_entity(dragged[0]);
	RETURN_VALUE_IF_NULL(dropped, false);
	return _matches_valid_types(dropped);
}

void EditorPropertyEntityPath::update_property() {
	const Entity *base_node = get_base_node();
	const EntityPath &path = _get_node_path();
	assign->set_tooltip_text(String(path));

	if (path.is_empty()) {
		assign->set_button_icon(Ref<Texture2D>());
		assign->set_text(TTR("Assign..."));
		assign->set_flat(false);
		return;
	}
	assign->set_flat(true);

	const auto show_plain_path = [&]() {
		assign->set_button_icon(Ref<Texture2D>());
		assign->set_text(String(path));
	};
	if (!base_node || !base_node->has_entity(path)) {
		show_plain_path();
		return;
	}

	const Entity *target = base_node->get_entity(path);
	RETURN_IF_NULL(target);

	// Generated names such as "@Timer@2" mean nothing to the user, so the path is shown.
	String caption = target->get_name();
	if (caption.contains_char('@')) {
		show_plain_path();
		return;
	}
	if (path.get_subname_count() > 0) {
		caption += ":" + path.get_concatenated_subnames();
	}
	assign->set_text(caption);
	assign->set_button_icon(EditorNode::get_singleton()->get_object_icon(target));
}

void EditorPropertyEntityPath::setup(const Vector<StringName> &in_valid_types, bool in_use_path_from_scene_root, bool in_editing_node) {
	valid_types = in_valid_types;
	editing_node = in_editing_node;
	use_path_from_scene_root = in_use_path_from_scene_root;
}

void EditorPropertyEntityPath::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		menu_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
		if (menu) {
			menu->set_item_icon(ACTION_CLEAR, get_editor_theme_icon(CACHED_NAME("Clear")));
			menu->set_item_icon(ACTION_COPY, get_editor_theme_icon(CACHED_NAME("ActionCopy")));
			menu->set_item_icon(ACTION_EDIT, get_editor_theme_icon(CACHED_NAME("Edit")));
			menu->set_item_icon(ACTION_SELECT, get_editor_theme_icon(CACHED_NAME("ExternalLink")));
		}
		// A fixed icon width avoids blurry or oversized icons.
		assign->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
	} else if (in_what == NOTIFICATION_DRAG_BEGIN) {
		dropping = !is_read_only() && is_drop_valid(get_viewport()->gui_get_drag_data());
		if (dropping) {
			assign->queue_redraw();
		}
	} else if (in_what == NOTIFICATION_DRAG_END && dropping) {
		dropping = false;
		assign->queue_redraw();
	}
}

// EditorPropertyRID

EditorPropertyRID::EditorPropertyRID() {
	label = heap_new(Label);
	add_child(label);
}

void EditorPropertyRID::update_property() {
	const RID rid = get_edited_property_value();
	label->set_text(rid.is_valid() ? "RID: " + uitos(rid.get_id()) : TTR("Invalid RID"));
}

// EditorPropertyResource

EditorPropertyResource::EditorPropertyResource() {
	use_sub_inspector = bool(GET_EDITOR_SETTING("interface/inspector/open_resources_in_current_inspector"));
	has_borders = true;
}

void EditorPropertyResource::register_members() {
	ClassRegistry::bind_method(D_METHOD("_should_stop_editing"), &EditorPropertyResource::_should_stop_editing);
}

void EditorPropertyResource::_set_read_only(bool in_read_only) {
	resource_picker->set_editable(!in_read_only);
}

EditorResourcePicker *EditorPropertyResource::_create_picker(Object *in_object, const String &in_path, const String &in_base_type) {
	Entity *owner_entity = Object::cast_to<Entity>(in_object);
	ShaderMaterial *edited_material = Object::cast_to<ShaderMaterial>(in_object);

	if (in_path == "script" && in_base_type == "Script" && owner_entity) {
		EditorScriptPicker *script_picker = heap_new(EditorScriptPicker);
		script_picker->set_script_owner(owner_entity);
		return script_picker;
	}
	if (in_path == "shader" && in_base_type == "Shader" && edited_material) {
		EditorShaderPicker *shader_picker = heap_new(EditorShaderPicker);
		shader_picker->set_edited_material(edited_material);
		connect(SCENE_NAME(started), member_callable(this, &EditorPropertyResource::_update_preferred_shader));
		return shader_picker;
	}
	if (ClassRegistry::is_parent_class(in_base_type, "AudioStream")) {
		return heap_new(EditorAudioStreamPicker);
	}
	return heap_new(EditorResourcePicker);
}

void EditorPropertyResource::setup(Object *in_object, const String &in_path, const String &in_base_type) {
	if (resource_picker) {
		heap_delete(resource_picker);
		resource_picker = nullptr;
	}
	resource_picker = _create_picker(in_object, in_path, in_base_type);

	resource_picker->set_base_type(in_base_type);
	resource_picker->set_resource_owner(in_object);
	resource_picker->set_property_path(in_path);
	resource_picker->set_h_size_flags(SIZE_EXPAND_FILL);
	resource_picker->set_editable(true);
	add_child(resource_picker);

	resource_picker->connect("resource_selected", member_callable(this, &EditorPropertyResource::_resource_selected));
	resource_picker->connect("resource_changed", member_callable(this, &EditorPropertyResource::_resource_changed));
	resource_picker->connect("_resource_expand_requested", member_callable(this, &EditorPropertyResource::_resource_expand_requested));

	for (int i = 0; i < resource_picker->get_child_count(); i++) {
		Button *picker_button = Object::cast_to<Button>(resource_picker->get_child(i));
		if (picker_button) {
			add_focusable(picker_button);
		}
	}
}

void EditorPropertyResource::make_passthrough(bool in_passthrough) {
	resource_picker->make_passthrough(in_passthrough);
}

void EditorPropertyResource::_resource_selected(const Ref<Resource> &in_resource, bool in_inspect) {
	_select_resource(in_resource, in_inspect, false);
}

void EditorPropertyResource::_resource_expand_requested(const Ref<Resource> &in_resource, bool in_inspect) {
	_select_resource(in_resource, in_inspect, true);
}

bool EditorPropertyResource::_edit_in_owning_scene(const Ref<Resource> &in_resource) {
	if (!in_resource->is_built_in() || in_resource->get_path().is_empty()) {
		return false;
	}

	const String scene_path = in_resource->get_path().get_slice("::", 0);
	List<String> scene_extensions;
	ResourceLoader::get_recognized_extensions_for_type("Prefab", &scene_extensions);
	if (!scene_extensions.find(scene_path.get_extension())) {
		return false;
	}

	const Entity *open_scene = EditorNode::get_singleton()->get_edited_scene();
	if (open_scene && open_scene->get_scene_file_path() == scene_path) {
		return false;
	}
	// An imported scene is read only, so its resources cannot be edited in place.
	if (FileAccess::exists(scene_path + ".import")) {
		return false;
	}

	member_callable(EditorNode::get_singleton(), &EditorNode::edit_foreign_resource).call_deferred(in_resource);
	return true;
}

void EditorPropertyResource::_select_resource(const Ref<Resource> &in_resource, bool in_inspect, bool in_force_open) {
	if (in_inspect && _edit_in_owning_scene(in_resource)) {
		return;
	}

	if (!in_inspect && use_sub_inspector) {
		const bool unfold = in_force_open || !get_edited_object()->editor_is_section_unfolded(get_edited_property());
		get_edited_object()->editor_set_section_unfold(get_edited_property(), unfold);
		user_opened_editor = unfold;
		update_property();
	} else if (!is_checkable() || is_checked()) {
		emit_signal(CACHED_NAME("resource_selected"), get_edited_property(), in_resource);
	}
}

bool EditorPropertyResource::_would_recurse(const Ref<Resource> &in_resource) {
	Resource *edited_resource = Object::cast_to<Resource>(get_edited_object());
	if (!edited_resource) {
		return false;
	}
	HashSet<Resource *> visited;
	visited.insert(edited_resource);
	return EditorNode::find_recursive_resources(in_resource, visited);
}

void EditorPropertyResource::_reject_resource() {
	emit_changed(get_edited_property(), Ref<Resource>());
	update_property();
}

String EditorPropertyResource::_get_viewport_texture_problem() {
	Resource *host = Object::cast_to<Resource>(get_edited_object());
#ifdef MODULE_VISUAL_SHADER_ENABLED
	if (Object::cast_to<VisualShaderNodeTexture>(host)) {
		return TTR("Can't create a ViewportTexture in a Texture2D node because the texture will not be bound to a scene.\nUse a Texture2DParameter node instead and set the texture in the \"Shader Parameters\" tab.");
	}
#endif // MODULE_VISUAL_SHADER_ENABLED
	if (host && host->get_path().is_resource_file()) {
		return TTR("Can't create a ViewportTexture on resources saved as a file.\nResource needs to belong to a scene.");
	}
	if (host && !host->is_local_to_scene()) {
		return TTR("Can't create a ViewportTexture on this resource because it's not set as local to scene.\nPlease switch on the 'local to scene' property on it (and all resources containing it up to a node).");
	}
	return String();
}

void EditorPropertyResource::_ask_for_viewport() {
	if (!scene_tree) {
		scene_tree = heap_new(StageDialog);
		scene_tree->set_title(TTR("Pick a Viewport"));

		Vector<StringName> viewport_types;
		viewport_types.push_back("Viewport");
		scene_tree->set_valid_types(viewport_types);
		scene_tree->get_scene_tree()->set_show_enabled_subscene(true);

		add_child(scene_tree);
		scene_tree->connect("selected", member_callable(this, &EditorPropertyResource::_viewport_selected));
	}
	scene_tree->popup_scenetree_dialog();
}

void EditorPropertyResource::_resource_changed(const Ref<Resource> &in_resource) {
	if (_would_recurse(in_resource)) {
		member_callable(EditorNode::get_singleton(), &EditorNode::show_warning).call_deferred(TTR("Recursion detected, unable to assign resource to property."), TTR("Warning!"));
		_reject_resource();
		return;
	}

	if (in_resource.is_valid() && in_resource->is_local_to_scene()) {
		Entity *local_scene = _get_base_node();
		if (local_scene) {
			HashMap<Ref<Resource>, Ref<Resource>> remap;
			in_resource->configure_for_local_scene(local_scene, remap);
		} else {
			PRINT_WARNING("You are attempting to assign a local-to-scene resource outside the scene.");
		}
	}

	// Only the main script of an object swaps its stored properties. A script typed
	// export variable of that script must not trigger the save and restore.
	const Ref<Script> new_script = in_resource;
	const bool replaces_main_script = get_edited_object() && new_script.is_valid() && get_edited_property() == CoreStringName(script);
	if (replaces_main_script) {
		InspectorDock::get_singleton()->store_script_properties(get_edited_object());
		new_script->call("set_instance_base_type", get_edited_object()->get_class());
	}

	const Ref<ViewportTexture> viewport_texture = in_resource;
	if (viewport_texture.is_valid()) {
		const String problem = _get_viewport_texture_problem();
		if (!problem.is_empty()) {
			EditorNode::get_singleton()->show_warning(problem);
			_reject_resource();
			return;
		}
	}

	emit_changed(get_edited_property(), in_resource);
	update_property();

	if (replaces_main_script) {
		InspectorDock::get_singleton()->apply_script_properties(get_edited_object());
	}

	// A viewport texture without a viewport is useless, so ask for one right away.
	if (viewport_texture.is_valid() && viewport_texture->get_viewport_path_in_scene().is_empty()) {
		_ask_for_viewport();
	}
}

void EditorPropertyResource::_sub_inspector_property_keyed(const String &in_property, const Variant &in_value, bool in_advance) {
	// The value may be null. Passing the arguments by pointer keeps the argument count intact.
	const Variant args[3] = { String(get_edited_property()) + ":" + in_property, in_value, in_advance };
	const Variant *argp[3] = { &args[0], &args[1], &args[2] };
	emit_signalp(CACHED_NAME("property_keyed_with_value"), argp, 3);
}

void EditorPropertyResource::_sub_inspector_resource_selected(const Ref<Resource> &in_resource, const String &in_property) {
	emit_signal(CACHED_NAME("resource_selected"), String(get_edited_property()) + ":" + in_property, in_resource);
}

void EditorPropertyResource::_sub_inspector_object_id_selected(int in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), get_edited_property(), in_id_arg);
}

void EditorPropertyResource::_open_editor_pressed() {
	const Ref<Resource> current = get_edited_property_value();
	if (current.is_valid()) {
		EditorNode::get_singleton()->edit_item(current.ptr(), this, user_opened_editor);
	}
}

void EditorPropertyResource::_update_preferred_shader() {
	EditorProperty *outer_property = nullptr;
	for (Entity *ancestor = get_parent(); ancestor && !outer_property; ancestor = ancestor->get_parent()) {
		outer_property = Object::cast_to<EditorProperty>(ancestor);
	}
	if (!outer_property) {
		return;
	}

	EditorShaderPicker *shader_picker = Object::cast_to<EditorShaderPicker>(resource_picker);
	Object *outer_object = outer_property->get_edited_object();
	const StringName &outer_name = outer_property->get_edited_property();

	if ((Object::cast_to<GPUParticles2D>(outer_object) || Object::cast_to<GPUParticles3D>(outer_object)) && outer_name == CACHED_NAME("process_material")) {
		shader_picker->set_preferred_mode(Shader::MODE_PARTICLES);
	} else if (Object::cast_to<CanvasItem>(outer_object)) {
		shader_picker->set_preferred_mode(Shader::MODE_CANVAS_ITEM);
	} else if (Object::cast_to<FogVolume>(outer_object)) {
		shader_picker->set_preferred_mode(Shader::MODE_FOG);
	} else if (Object::cast_to<Entity3D>(outer_object) || Object::cast_to<Mesh>(outer_object)) {
		shader_picker->set_preferred_mode(Shader::MODE_SPATIAL);
	} else if (Object::cast_to<Sky>(outer_object)) {
		shader_picker->set_preferred_mode(Shader::MODE_SKY);
	}
}

bool EditorPropertyResource::_should_stop_editing() const {
	return !resource_picker->is_toggle_pressed();
}

Entity *EditorPropertyResource::_get_base_node() {
	Entity *base_node = entity_fallback_base(Object::cast_to<Entity>(get_edited_object()));
	if (!base_node) {
		return nullptr; // An external resource has no scene.
	}
	if (!base_node->get_scene_file_path().is_empty()) {
		return base_node;
	}
	Entity *owner = base_node->get_owner();
	return owner ? owner : get_stage()->get_edited_scene_root();
}

void EditorPropertyResource::_viewport_selected(const EntityPath &in_path) {
	Entity *selected = get_entity(in_path);
	if (!Object::cast_to<Viewport>(selected)) {
		EditorNode::get_singleton()->show_warning(TTR("Selected node is not a Viewport!"));
		return;
	}

	Ref<ViewportTexture> texture = get_edited_property_value();
	RETURN_IF(texture.is_null());

	Entity *local_scene = _get_base_node();
	RETURN_IF_NULL(local_scene);
	texture->set_viewport_path_in_scene(local_scene->get_path_to(selected));

	emit_changed(get_edited_property(), texture);
	update_property();
}

void EditorPropertyResource::_create_sub_inspector(const Ref<Resource> &in_resource) {
	sub_inspector = heap_new(EditorInspector);
	sub_inspector->set_use_doc_hints(true);
	sub_inspector->set_show_categories(true, true);
	sub_inspector->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);

	EditorInspector *outer_inspector = get_parent_inspector();
	if (outer_inspector) {
		sub_inspector->set_root_inspector(outer_inspector->get_root_inspector());
		sub_inspector->register_text_enter(outer_inspector->search_box);
	}
	sub_inspector->set_property_name_style(InspectorDock::get_singleton()->get_property_name_style());

	sub_inspector->connect("property_keyed", member_callable(this, &EditorPropertyResource::_sub_inspector_property_keyed));
	sub_inspector->connect("resource_selected", member_callable(this, &EditorPropertyResource::_sub_inspector_resource_selected));
	sub_inspector->connect("object_id_selected", member_callable(this, &EditorPropertyResource::_sub_inspector_object_id_selected));
	sub_inspector->set_draw_focus_border(false);
	sub_inspector->set_focus_mode(FocusMode::FOCUS_NONE);
	sub_inspector->set_use_filter(use_filter);
	sub_inspector->set_use_folding(is_using_folding());
	sub_inspector->set_read_only(is_read_only());
	sub_inspector->set_keying(is_keying());

	add_child(sub_inspector);
	resource_picker->set_toggle_pressed(true);
	set_bottom_editor(sub_inspector);

	// A resource with a dedicated editor opens it straight away.
	bool has_editor_plugin = false;
	for (int i = 0; i < EditorNode::get_editor_data().get_editor_plugin_count() && !has_editor_plugin; i++) {
		has_editor_plugin = EditorNode::get_editor_data().get_editor_plugin(i)->handles(in_resource.ptr());
	}
	if (has_editor_plugin) {
		_open_editor_pressed();
		opened_editor = true;
	}
}

void EditorPropertyResource::_remove_sub_inspector() {
	set_bottom_editor(nullptr);
	heap_delete(sub_inspector);
	sub_inspector = nullptr;

	if (opened_editor) {
		EditorNode::get_singleton()->hide_unused_editors();
		opened_editor = false;
	}
}

void EditorPropertyResource::_sync_sub_inspector(const Ref<Resource> &in_resource) {
	if (in_resource.is_valid() && get_edited_object()->editor_is_section_unfolded(get_edited_property())) {
		if (!sub_inspector) {
			_create_sub_inspector(in_resource);
		}
		sub_inspector->set_read_only(is_checkable() && !is_checked());
		sub_inspector->set_category_color_level(get_sub_inspector_color_level());

		if (in_resource.ptr() != sub_inspector->get_edited_object()) {
			sub_inspector->edit(in_resource.ptr());
			_update_property_bg();
		}
	} else if (sub_inspector) {
		_remove_sub_inspector();
	}
}

void EditorPropertyResource::update_property() {
	const Ref<Resource> shown = get_edited_property_display_value();

	if (use_sub_inspector) {
		if (shown.is_valid() != resource_picker->is_toggle_mode()) {
			resource_picker->set_toggle_mode(shown.is_valid());
		}
		_sync_sub_inspector(shown);
	}

	resource_picker->set_edited_resource_no_check(shown);
	const Ref<Resource> &stored = get_edited_property_value();
	resource_picker->set_force_allow_unique(stored.is_null() && shown.is_valid());

	user_opened_editor = false;
}

void EditorPropertyResource::collapse_all_folding() {
	if (sub_inspector) {
		sub_inspector->collapse_all_folding();
	}
}

void EditorPropertyResource::expand_all_folding() {
	if (sub_inspector) {
		sub_inspector->expand_all_folding();
	}
}

void EditorPropertyResource::expand_revertable() {
	if (sub_inspector) {
		sub_inspector->expand_revertable();
	}
}

void EditorPropertyResource::set_use_sub_inspector(bool in_enable) {
	use_sub_inspector = in_enable;
}

void EditorPropertyResource::set_use_filter(bool in_use_arg) {
	use_filter = in_use_arg;
	if (sub_inspector) {
		update_property();
	}
}

void EditorPropertyResource::update_properties_recursive() {
	update_property();
	if (sub_inspector) {
		sub_inspector->update_properties_recursive();
	}
}

void EditorPropertyResource::fold_resource() {
	if (!get_edited_object()->editor_is_section_unfolded(get_edited_property())) {
		return;
	}
	resource_picker->set_toggle_pressed(false);
	get_edited_object()->editor_set_section_unfold(get_edited_property(), false);
	update_property();
}

void EditorPropertyResource::set_keying(bool in_keying) {
	EditorProperty::set_keying(in_keying);
	if (sub_inspector) {
		sub_inspector->set_keying(in_keying);
	}
}

bool EditorPropertyResource::is_colored(ColorationMode in_mode) {
	if (in_mode == COLORATION_CONTAINER_RESOURCE) {
		return sub_inspector != nullptr;
	}
	if (in_mode == COLORATION_RESOURCE) {
		return true;
	}
	if (in_mode == COLORATION_EXTERNAL && sub_inspector) {
		const Resource *shown = Object::cast_to<Resource>(sub_inspector->get_edited_object());
		return shown && !shown->is_built_in();
	}
	return false;
}

void EditorPropertyResource::_notification(int in_what) {
	if (in_what != NOTIFICATION_EXIT_STAGE) {
		return;
	}
	// A nested inspector that leaves the stage on its own folds its resource, unless the
	// main inspector is closing it from above.
	const EditorInspector *own_inspector = get_parent_inspector();
	const EditorInspector *main_inspector = InspectorDock::get_inspector_singleton();
	if (own_inspector && main_inspector && own_inspector != main_inspector && !main_inspector->is_ancestor_of(own_inspector)) {
		fold_resource();
	}
}
