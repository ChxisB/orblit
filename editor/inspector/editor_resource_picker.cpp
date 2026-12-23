/**************************************************************************/
/*  editor_resource_picker.cpp                                            */

#include "editor_resource_picker.h"

#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/property_utils.h"
#include "scene/resources/gradient_texture.h"
#include "scene/ui/button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/texture_rect.h"

void EditorResourcePicker::_show_on_assign_button() {
	preview_rect->set_texture(Ref<Texture2D>());
	assign_button->set_custom_minimum_size(assign_button_min_size);

	if (edited_resource.is_null()) {
		assign_button->set_button_icon(Ref<Texture2D>());
		assign_button->set_text(TTR("<empty>"));
		assign_button->set_tooltip_text("");
		return;
	}

	const String type_name = _get_resource_type(edited_resource);
	const String path = edited_resource->get_path();
	const bool is_file = path.is_resource_file();

	String caption = edited_resource->get_name();
	if (caption.is_empty()) {
		caption = is_file ? path.get_file() : type_name;
	}
	assign_button->set_button_icon(EditorNode::get_singleton()->get_object_icon(edited_resource.ptr()));
	assign_button->set_text(caption);
	assign_button->set_tooltip_text((is_file ? path + "\n" : String()) + TTR("Type:") + " " + type_name);

	// The thumbnail arrives later and replaces the text set above.
	EditorResourcePreview::get_singleton()->queue_edited_resource_preview(edited_resource, member_callable(this, &EditorResourcePicker::_update_resource_preview).bind(edited_resource->get_instance_id()));
}

void EditorResourcePicker::_update_resource() {
	if (preview_rect) {
		_show_on_assign_button();
	} else if (edited_resource.is_valid()) {
		const String path = edited_resource->get_path();
		assign_button->set_tooltip_text((path.is_resource_file() ? path + "\n" : String()) + TTR("Type:") + " " + edited_resource->get_class());
	}

	_update_unique_button();
	_update_button_states();
}

void EditorResourcePicker::_update_button_states() {
	const bool is_empty = edited_resource.is_null();
	assign_button->set_disabled(!editable && is_empty);
	quick_load_button->set_visible(editable && is_empty);
}

void EditorResourcePicker::_update_unique_button() {
	if (edited_resource.is_null()) {
		make_unique_button->set_visible(false);
		return;
	}

	const bool can_unique = _is_uniqueness_enabled();
	const bool can_unique_deep = _is_uniqueness_enabled(true);
	EditorNode *editor = EditorNode::get_singleton();
	const bool is_shared = editor->get_resource_count(edited_resource) > 1;
	const bool is_external = !editor->is_resource_internal_to_scene(edited_resource) && !Object::cast_to<Script>(edited_resource.ptr());

	make_unique_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Instance")));
	make_unique_button->set_visible(is_shared || is_external);
	make_unique_button->set_disabled((!can_unique && !can_unique_deep) || !editable);
	make_unique_button->set_tooltip_text(_get_unique_tooltip(can_unique, can_unique_deep));
}

// The name a user knows the type by, which a custom type script may override.
String EditorResourcePicker::_get_tooltip_type_name() const {
	if (edited_resource->has_meta(SCENE_NAME(_custom_type_script))) {
		const Ref<Script> custom_script = PropertyUtils::get_custom_type_script(edited_resource.ptr());
		if (custom_script.is_valid() && !custom_script->get_global_name().is_empty()) {
			return custom_script->get_global_name();
		}
	}
	return edited_resource->get_class();
}

String EditorResourcePicker::_get_sharing_tooltip() const {
	EditorNode *editor = EditorNode::get_singleton();
	const int users = editor->get_resource_count(edited_resource);
	if (users > 1) {
		return vformat(TTRN("This %s is used in %d place.", "This %s is used in %d places.", users), _get_tooltip_type_name(), users);
	}
	if (!editor->is_resource_internal_to_scene(edited_resource)) {
		return vformat(TTR("This %s is external to scene."), _get_tooltip_type_name());
	}
	return String();
}

String EditorResourcePicker::_get_unique_tooltip(bool p_can_unique, bool p_can_unique_deep) const {
	String tooltip = _get_sharing_tooltip();
	if (!editable) {
		return tooltip + "\n" + vformat(TTR("The %s cannot be edited in the inspector and can't be made unique directly."), _get_tooltip_type_name());
	}

	if (p_can_unique) {
		tooltip += "\n" + TTR("Left-click to make it unique.");
	}
	if (p_can_unique_deep) {
		tooltip += "\n" + TTR("It is possible to make its subresources unique.") + "\n" + TTR("Right-click to make them unique.");
	}
	if (!p_can_unique && EditorNode::get_singleton()->get_editor_selection()->get_full_selected_node_list().size() == 1) {
		tooltip += "\n" + TTR("In order to duplicate it, make its parent Resource unique.");
	}
	return tooltip;
}

void EditorResourcePicker::_update_resource_preview(const String &p_path, const Ref<Texture2D> &p_preview, const Ref<Texture2D> &p_small_preview, ObjectID p_resource_id) {
	// The value may have changed while the preview was being made.
	if (edited_resource.is_null() || edited_resource->get_instance_id() != p_resource_id || !preview_rect) {
		return;
	}

	const Ref<Script> script = edited_resource;
	if (script.is_valid()) {
		assign_button->set_text(script->get_path().get_file());
		return;
	}
	if (p_preview.is_valid()) {
		_show_thumbnail(p_preview);
	}
}

void EditorResourcePicker::_show_thumbnail(const Ref<Texture2D> &p_preview) {
	const int thumbnail_size = (int)GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size") * EDSCALE;

	const Ref<Texture2D> icon = assign_button->get_button_icon();
	if (icon.is_valid()) {
		// Keep the thumbnail clear of the icon.
		const float margin = assign_button->get_theme_stylebox(CoreStringName(normal))->get_content_margin(SIDE_LEFT);
		preview_rect->set_offset(SIDE_LEFT, icon->get_width() + margin + get_theme_constant(CACHED_NAME("h_separation"), CACHED_NAME("Button")));
	}

	// Gradients read best stretched over the whole row. Pictures keep their shape and get a taller row.
	const bool is_gradient = Ref<GradientTexture1D>(edited_resource).is_valid() || Ref<Gradient>(edited_resource).is_valid();
	preview_rect->set_stretch_mode(is_gradient ? TextureRect::STRETCH_SCALE : TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	assign_button->set_custom_minimum_size(is_gradient ? assign_button_min_size : assign_button_min_size.max(Size2i(1, thumbnail_size)));
	preview_rect->set_texture(p_preview);
	assign_button->set_text("");

	if (preview_rect->get_size().x <= thumbnail_size) {
		assign_button->set_button_icon(Ref<Texture2D>());
		preview_rect->set_offset(SIDE_LEFT, 0);
	}
}

void EditorResourcePicker::_resource_selected() {
	if (edited_resource.is_valid()) {
		emit_signal(CACHED_NAME("resource_selected"), edited_resource, false);
		return;
	}
	// With nothing to inspect, clicking offers what can be assigned.
	edit_button->set_pressed(true);
	_update_menu();
}

void EditorResourcePicker::_resource_changed() {
	emit_signal(CACHED_NAME("resource_changed"), edited_resource);
	_update_resource();
}

void EditorResourcePicker::_file_selected(const String &p_path) {
	Ref<Resource> loaded_resource = ResourceLoader::load(p_path);
	RETURN_IF_MSG(loaded_resource.is_null(), "Cannot load resource from path '" + p_path + "'.");

	if (!base_type.is_empty()) {
		String type_name = loaded_resource->get_class();
		const Ref<Script> script = loaded_resource->get_script();
		const String global_name = script.is_valid() ? String(EditorNode::get_editor_data().script_class_get_name(script->get_path())) : String();
		if (!global_name.is_empty()) {
			type_name = global_name;
		}

		bool is_match = false;
		for (const String &base : base_type.split(",")) {
			is_match = global_name.is_empty() ? loaded_resource->is_class(base) : EditorNode::get_editor_data().script_class_is_parent(type_name, base);
			if (is_match) {
				break;
			}
		}
		if (!is_match) {
			EditorNode::get_singleton()->show_warning(vformat(TTR("The selected resource (%s) does not match any type expected for this property (%s)."), type_name, base_type));
			return;
		}
	}

	edited_resource = loaded_resource;
	_resource_changed();
}

void EditorResourcePicker::_resource_saved(Object *p_resource) {
	if (edited_resource.is_valid() && edited_resource.ptr() == p_resource) {
		_resource_changed();
	}
}

void EditorResourcePicker::_button_draw() {
	if (dropping) {
		const Color highlight = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
		assign_button->draw_rect(Rect2(Point2(), assign_button->get_size()), highlight, false);
	}
}

void EditorResourcePicker::_on_unique_button_pressed() {
	Input *input = Input::get_singleton();
	if (input->is_mouse_button_pressed(MouseButton::LEFT)) {
		_edit_menu_cbk(OBJ_MENU_MAKE_UNIQUE);
	} else if (input->is_mouse_button_pressed(MouseButton::RIGHT) && _is_uniqueness_enabled(true)) {
		_edit_menu_cbk(OBJ_MENU_MAKE_UNIQUE_RECURSIVE);
	}
}

void EditorResourcePicker::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_base_type", "base_type"), &EditorResourcePicker::set_base_type);
	ClassRegistry::bind_method(D_METHOD("get_base_type"), &EditorResourcePicker::get_base_type);
	ClassRegistry::bind_method(D_METHOD("get_allowed_types"), &EditorResourcePicker::get_allowed_types);
	ClassRegistry::bind_method(D_METHOD("set_edited_resource", "resource"), &EditorResourcePicker::set_edited_resource);
	ClassRegistry::bind_method(D_METHOD("get_edited_resource"), &EditorResourcePicker::get_edited_resource);
	ClassRegistry::bind_method(D_METHOD("set_toggle_mode", "enable"), &EditorResourcePicker::set_toggle_mode);
	ClassRegistry::bind_method(D_METHOD("is_toggle_mode"), &EditorResourcePicker::is_toggle_mode);
	ClassRegistry::bind_method(D_METHOD("set_toggle_pressed", "pressed"), &EditorResourcePicker::set_toggle_pressed);
	ClassRegistry::bind_method(D_METHOD("set_editable", "enable"), &EditorResourcePicker::set_editable);
	ClassRegistry::bind_method(D_METHOD("is_editable"), &EditorResourcePicker::is_editable);

	ORBLIT_VIRTUAL_BIND(_set_create_options, "menu_node");
	ORBLIT_VIRTUAL_BIND(_handle_menu_selected, "id");

	const String resource_class = Resource::get_static_class_name();
	const PropertyInfo resource_argument(Variant::OBJECT, "resource", PROPERTY_HINT_RESOURCE_TYPE, resource_class);
	const PropertyInfo inspect_argument(Variant::BOOL, "inspect");

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "base_type"), "set_base_type", "get_base_type");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "edited_resource", PROPERTY_HINT_RESOURCE_TYPE, resource_class, PROPERTY_USAGE_NONE), "set_edited_resource", "get_edited_resource");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editable"), "set_editable", "is_editable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "toggle_mode"), "set_toggle_mode", "is_toggle_mode");

	ADD_SIGNAL(MethodInfo("resource_selected", resource_argument, inspect_argument));
	ADD_SIGNAL(MethodInfo("resource_changed", resource_argument));
	ADD_SIGNAL(MethodInfo("_resource_expand_requested", resource_argument, inspect_argument));
}

void EditorResourcePicker::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_STAGE: {
			EditorNode::get_singleton()->connect("resource_counter_changed", member_callable(this, &EditorResourcePicker::_update_resource));
			_update_resource();
			[[fallthrough]];
		}
		case NOTIFICATION_THEME_CHANGED: {
			const int icon_width = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
			make_unique_button->add_theme_constant_override("icon_max_width", icon_width);
			assign_button->add_theme_constant_override("icon_max_width", icon_width);
			if (edit_menu) {
				edit_menu->add_theme_constant_override("icon_max_width", icon_width);
			}
			quick_load_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("LoadQuick")));
			edit_button->set_button_icon(get_theme_icon(CACHED_NAME("select_arrow"), CACHED_NAME("Tree")));
		} break;

		case NOTIFICATION_DRAW: {
			draw_style_box(get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")), Rect2(Point2(), get_size()));
		} break;

		case NOTIFICATION_SORT_CHILDREN: {
			_update_resource();
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			if (editable && _is_drop_valid(get_viewport()->gui_get_drag_data())) {
				dropping = true;
				assign_button->queue_redraw();
			}
		} break;

		case NOTIFICATION_DRAG_END: {
			if (dropping) {
				dropping = false;
				assign_button->queue_redraw();
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			EditorNode *editor = EditorNode::get_singleton();
			const Callable on_saved = member_callable(this, &EditorResourcePicker::_resource_saved);
			if (editor->is_connected("resource_saved", on_saved)) {
				editor->disconnect("resource_saved", on_saved);
			}
			const Callable on_counted = member_callable(this, &EditorResourcePicker::_update_resource);
			if (editor->is_connected("resource_counter_changed", on_counted)) {
				editor->disconnect("resource_counter_changed", on_counted);
			}
		} break;
	}
}

void EditorResourcePicker::set_assign_button_min_size(const Size2i &p_size) {
	assign_button_min_size = p_size;
	assign_button->set_custom_minimum_size(p_size);
}

void EditorResourcePicker::set_base_type(const String &p_base_type) {
	base_type = p_base_type;
	if (base_type.is_empty() || edited_resource.is_null()) {
		return;
	}

	// The value stays. A mismatch is likely a mistake, so say so.
	if (!is_resource_allowed(edited_resource)) {
		PRINT_WARNING(vformat("Value mismatch between the new base type of this EditorResourcePicker, '%s', and the type of the value it already has, '%s'.", base_type, _describe_type(edited_resource)));
	}
}

Vector<String> EditorResourcePicker::get_allowed_types() const {
	_ensure_allowed_types();

	Vector<String> types;
	for (const StringName &type : allowed_types_without_convert) {
		types.push_back(type);
	}
	return types;
}

void EditorResourcePicker::make_passthrough(bool p_passthrough) {
	assign_button->set_mouse_filter(p_passthrough ? Control::MOUSE_FILTER_PASS : Control::MOUSE_FILTER_STOP);
	const Callable on_input = member_callable(this, &EditorResourcePicker::_button_input);
	if (p_passthrough) {
		assign_button->disconnect(SCENE_NAME(gui_input), on_input);
	} else {
		assign_button->connect(SCENE_NAME(gui_input), on_input);
	}
}

bool EditorResourcePicker::is_resource_allowed(const Ref<Resource> &p_resource) {
	if (p_resource.is_null() || base_type.is_empty()) {
		return true;
	}
	_ensure_allowed_types();

	// A custom type may be listed by its own name, or by the engine class under it.
	if (p_resource->get_script() && _is_type_valid(_get_custom_type_name(p_resource), allowed_types_with_convert)) {
		return true;
	}
	return _is_type_valid(p_resource->get_class(), allowed_types_with_convert);
}

void EditorResourcePicker::set_edited_resource(Ref<Resource> p_resource) {
	if (!is_resource_allowed(p_resource)) {
		RETURN_AFTER_ERROR_MSG(vformat("Failed to set a resource of the type '%s' because this EditorResourcePicker only accepts '%s' and its derivatives.", _describe_type(p_resource), base_type));
	}
	set_edited_resource_no_check(p_resource);
}

void EditorResourcePicker::set_toggle_mode(bool p_enable) {
	assign_button->set_toggle_mode(p_enable);
}

bool EditorResourcePicker::is_toggle_mode() const {
	return assign_button->is_toggle_mode();
}

void EditorResourcePicker::set_toggle_pressed(bool p_pressed) {
	if (is_toggle_mode()) {
		assign_button->set_pressed(p_pressed);
	}
}

bool EditorResourcePicker::is_toggle_pressed() const {
	return assign_button->is_pressed();
}

void EditorResourcePicker::set_resource_owner(Object *p_owner) {
	resource_owner = p_owner;
}

void EditorResourcePicker::set_editable(bool p_editable) {
	editable = p_editable;
	edit_button->set_visible(editable);
	_update_button_states();
}

void EditorResourcePicker::_build_unique_button() {
	make_unique_button = heap_new(Button);
	make_unique_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	make_unique_button->set_flat(true);
	make_unique_button->set_button_mask(MouseButtonMask::LEFT | MouseButtonMask::RIGHT);
	make_unique_button->set_action_mode(BaseButton::ACTION_MODE_BUTTON_PRESS);
	make_unique_button->set_accessibility_name(TTRC("Number of Linked Resources."));
	make_unique_button->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	make_unique_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorResourcePicker::_on_unique_button_pressed));
	add_child(make_unique_button);
}

void EditorResourcePicker::_build_assign_button(bool p_with_preview) {
	assign_button = heap_new(Button);
	assign_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	assign_button->set_flat(true);
	assign_button->set_h_size_flags(SIZE_EXPAND_FILL);
	assign_button->set_expand_icon(true);
	assign_button->set_clip_text(true);
	assign_button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	assign_button->set_accessibility_name(TTRC("Assign Resource"));
	SET_DRAG_FORWARDING_GCD(assign_button, EditorResourcePicker);
	assign_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorResourcePicker::_resource_selected));
	assign_button->connect(SCENE_NAME(draw), member_callable(this, &EditorResourcePicker::_button_draw));
	assign_button->connect(SCENE_NAME(gui_input), member_callable(this, &EditorResourcePicker::_button_input));
	add_child(assign_button);

	if (!p_with_preview) {
		return;
	}
	preview_rect = heap_new(TextureRect);
	preview_rect->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	preview_rect->set_offset(SIDE_TOP, 1);
	preview_rect->set_offset(SIDE_BOTTOM, -1);
	preview_rect->set_offset(SIDE_RIGHT, -1);
	preview_rect->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	preview_rect->set_texture_filter(TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	assign_button->add_child(preview_rect);
}

void EditorResourcePicker::_build_menu_buttons() {
	quick_load_button = heap_new(Button);
	quick_load_button->set_theme_type_variation(CACHED_NAME("EditorInspectorFlatButton"));
	quick_load_button->set_tooltip_text(TTRC("Quick Load"));
	quick_load_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorResourcePicker::_edit_menu_cbk).bind(OBJ_MENU_QUICKLOAD));
	add_child(quick_load_button);

	edit_button = heap_new(Button);
	edit_button->set_theme_type_variation(CACHED_NAME("EditorInspectorFlatButton"));
	edit_button->set_toggle_mode(true);
	edit_button->set_action_mode(BaseButton::ACTION_MODE_BUTTON_PRESS);
	edit_button->set_accessibility_name(TTRC("Edit"));
	edit_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorResourcePicker::_update_menu));
	edit_button->connect(SCENE_NAME(gui_input), member_callable(this, &EditorResourcePicker::_button_input));
	add_child(edit_button);
}

EditorResourcePicker::EditorResourcePicker(bool p_hide_assign_button_controls) {
	_build_unique_button();
	_build_assign_button(!p_hide_assign_button_controls);
	_build_menu_buttons();
	add_theme_constant_override("separation", 0);
}
