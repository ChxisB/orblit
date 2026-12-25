/**************************************************************************/
/*  editor_object_selector.cpp                                            */

#include "editor_object_selector.h"

#include "core/object/callable_mp.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/scene/stage_kind_names.h"
#include "scene/ui/box_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/panel_container.h"

Size2 EditorObjectSelector::get_minimum_size() const {
	return main_mc->get_minimum_size();
}

void EditorObjectSelector::_add_children_to_popup(Object *in_obj, int in_depth) {
	if (in_depth > 8) {
		return;
	}

	List<PropertyInfo> pinfo;
	in_obj->get_property_list(&pinfo);
	for (const PropertyInfo &E : pinfo) {
		if (!(E.usage & PROPERTY_USAGE_EDITOR)) {
			continue;
		}
		if (E.hint != PROPERTY_HINT_RESOURCE_TYPE) {
			continue;
		}

		Variant value = in_obj->get(E.name);
		if (value.get_type() != Variant::OBJECT) {
			continue;
		}
		Object *obj = value;
		if (!obj) {
			continue;
		}

		Ref<Texture2D> obj_icon = EditorNode::get_singleton()->get_object_icon(obj);

		String proper_name = "";
		Vector<String> name_parts = E.name.split("/");

		for (int i = 0; i < name_parts.size(); i++) {
			if (i > 0) {
				proper_name += " > ";
			}
			proper_name += name_parts[i].capitalize();
		}

		int index = sub_objects_menu->get_item_count();
		sub_objects_menu->add_icon_item(obj_icon, proper_name, objects.size());
		sub_objects_menu->set_item_indent(index, in_depth);
		objects.push_back(obj->get_instance_id());

		_add_children_to_popup(obj, in_depth + 1);
	}
}

void EditorObjectSelector::_show_popup() {
	if (sub_objects_menu->is_visible()) {
		sub_objects_menu->hide();
		return;
	}

	sub_objects_menu->clear();

	Rect2 rect = get_screen_rect();
	rect.position.y += rect.size.height;
	rect.size.height = 0;

	sub_objects_menu->set_min_size(Size2(0, 0));
	sub_objects_menu->popup(rect);
}

void EditorObjectSelector::_about_to_show() {
	Object *obj = ObjectRegistry::get_instance(history->get_path_object(history->get_path_size() - 1));
	if (!obj) {
		return;
	}

	objects.clear();

	_add_children_to_popup(obj);
	if (sub_objects_menu->get_item_count() == 0) {
		sub_objects_menu->add_item(TTR("No sub-resources found."));
		sub_objects_menu->set_item_disabled(0, true);
	}
}

void EditorObjectSelector::update_path() {
	for (int i = 0; i < history->get_path_size(); i++) {
		Object *obj = ObjectRegistry::get_instance(history->get_path_object(i));
		if (!obj) {
			continue;
		}

		Ref<Texture2D> obj_icon = EditorNode::get_singleton()->get_object_icon(obj);
		if (obj_icon.is_valid()) {
			current_object_icon->set_texture(obj_icon);
		}

		if (i == history->get_path_size() - 1) {
			const String name = InspectorDock::get_object_display_name(obj);
			current_object_label->set_text(name);
			set_tooltip_text(name + "\n" + vformat(TTR("Type: %s"), obj->get_class()) + "\n" + TTR("Click to open a list of sub-resources."));
			_show_kind(obj);
		}
	}
}

void EditorObjectSelector::clear_path() {
	set_disabled(true);
	set_tooltip_text("");

	current_object_label->set_text("");
	current_object_icon->set_texture(nullptr);
	icon_chip->hide();
	kind_row->hide();
	sub_objects_icon->hide();
}

void EditorObjectSelector::enable_path() {
	set_disabled(false);
	icon_chip->show();
	sub_objects_icon->show();
}

// Under the name: what the thing is in plain words, then its class. Several
// entities edited together share neither.
void EditorObjectSelector::_show_kind(const Object *in_object) {
	kind_row->set_visible(!in_object->is_class("MultiEntityEdit"));
	const String class_name = in_object->get_class();
	const String kind = StageKindNames::get_plain_name(class_name);
	kind_label->set_text(kind.is_empty() ? EditorInspectorCategory::get_plain_name(class_name) : kind);
	class_label->set_text(class_name);
}

void EditorObjectSelector::_apply_theme() {
	const int icon_size = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	current_object_icon->set_custom_minimum_size(Size2(icon_size, icon_size));
	current_object_icon->set_self_modulate(get_theme_color(CACHED_NAME("icon_color"), CACHED_NAME("ObjectSelectorChip")));
	current_object_label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts)));

	const Color dim = get_theme_color(CACHED_NAME("class_color"), CACHED_NAME("EditorInspectorCategory"));
	kind_label->add_theme_color_override(SCENE_NAME(font_color), dim);
	class_label->add_theme_color_override(SCENE_NAME(font_color), dim);
	class_label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts)));
	class_label->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts)));

	sub_objects_icon->set_texture(get_theme_icon(CACHED_NAME("arrow"), CACHED_NAME("OptionButton")));
	sub_objects_menu->add_theme_constant_override("icon_max_width", icon_size);
}

void EditorObjectSelector::_id_pressed(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, objects.size());

	Object *obj = ObjectRegistry::get_instance(objects[in_idx_arg]);
	if (!obj) {
		return;
	}

	EditorNode::get_singleton()->push_item(obj);
}

void EditorObjectSelector::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			update_path();
			_apply_theme();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			update_path();
		} break;

		case NOTIFICATION_START: {
			connect(SCENE_NAME(pressed), member_callable(this, &EditorObjectSelector::_show_popup));
		} break;
	}
}

// The object's name, with its kind and class on a second line.
void EditorObjectSelector::_add_names(HBoxContainer *in_parent) {
	VBoxContainer *names = heap_new(VBoxContainer);
	names->set_h_size_flags(SIZE_EXPAND_FILL);
	names->set_v_size_flags(SIZE_SHRINK_CENTER);
	names->add_theme_constant_override("separation", 0);
	in_parent->add_child(names);

	current_object_label = heap_new(Label);
	current_object_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	current_object_label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS_FORCE);
	names->add_child(current_object_label);

	kind_row = heap_new(HBoxContainer);
	kind_row->hide();
	names->add_child(kind_row);
	kind_label = heap_new(Label);
	kind_row->add_child(kind_label);
	class_label = heap_new(Label);
	class_label->set_h_size_flags(SIZE_EXPAND_FILL);
	class_label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS_FORCE);
	class_label->connect(SCENE_NAME(resized), member_callable(this, &EditorObjectSelector::_fit_class));
	kind_row->add_child(class_label);
}

// Room for only a letter or two of the class says nothing, so it is not drawn.
// Hiding the label would stop the row measuring it again.
void EditorObjectSelector::_fit_class() {
	const float room = class_label->get_theme_font_size(SCENE_NAME(font_size)) * 3;
	class_label->set_self_modulate(Color(1, 1, 1, class_label->get_size().width < room ? 0 : 1));
}

EditorObjectSelector::EditorObjectSelector(EditorSelectionHistory *in_history_arg) {
	history = in_history_arg;

	main_mc = heap_new(MarginContainer);
	main_mc->set_theme_type_variation("ObjectSelectorMargin");
	main_mc->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	add_child(main_mc);

	HBoxContainer *main_hb = heap_new(HBoxContainer);
	main_mc->add_child(main_hb);

	icon_chip = heap_new(PanelContainer);
	icon_chip->set_theme_type_variation("ObjectSelectorChip");
	icon_chip->set_v_size_flags(SIZE_SHRINK_CENTER);
	icon_chip->set_mouse_filter(MOUSE_FILTER_IGNORE);
	icon_chip->hide();
	main_hb->add_child(icon_chip);

	current_object_icon = heap_new(TextureRect);
	current_object_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	current_object_icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	icon_chip->add_child(current_object_icon);

	_add_names(main_hb);

	sub_objects_icon = heap_new(TextureRect);
	sub_objects_icon->hide();
	sub_objects_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	main_hb->add_child(sub_objects_icon);

	sub_objects_menu = heap_new(PopupMenu);
	sub_objects_menu->set_shrink_width(false);
	add_child(sub_objects_menu);
	sub_objects_menu->connect("about_to_popup", member_callable(this, &EditorObjectSelector::_about_to_show));
	sub_objects_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorObjectSelector::_id_pressed));

	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
}
