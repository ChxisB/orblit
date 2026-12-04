/**************************************************************************/
/*  editor_object_selector.cpp                                            */

#include "editor_object_selector.h"

#include "core/object/callable_mp.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "scene/ui/box_container.h"
#include "scene/ui/margin_container.h"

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
		}
	}
}

void EditorObjectSelector::clear_path() {
	set_disabled(true);
	set_tooltip_text("");

	current_object_label->set_text("");
	current_object_icon->set_texture(nullptr);
	sub_objects_icon->hide();
}

void EditorObjectSelector::enable_path() {
	set_disabled(false);
	sub_objects_icon->show();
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

			int icon_size = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));

			current_object_icon->set_custom_minimum_size(Size2(icon_size, icon_size));
			current_object_label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts)));
			sub_objects_icon->set_texture(get_theme_icon(CACHED_NAME("arrow"), CACHED_NAME("OptionButton")));
			sub_objects_menu->add_theme_constant_override("icon_max_width", icon_size);
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			update_path();
		} break;

		case NOTIFICATION_START: {
			connect(SCENE_NAME(pressed), member_callable(this, &EditorObjectSelector::_show_popup));
		} break;
	}
}

EditorObjectSelector::EditorObjectSelector(EditorSelectionHistory *in_history_arg) {
	history = in_history_arg;

	main_mc = heap_new(MarginContainer);
	main_mc->set_theme_type_variation("ObjectSelectorMargin");
	main_mc->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	add_child(main_mc);

	HBoxContainer *main_hb = heap_new(HBoxContainer);
	main_mc->add_child(main_hb);

	current_object_icon = heap_new(TextureRect);
	current_object_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	current_object_icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	current_object_icon->set_v_size_flags(SIZE_SHRINK_CENTER);
	main_hb->add_child(current_object_icon);

	current_object_label = heap_new(Label);
	current_object_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	current_object_label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	current_object_label->set_h_size_flags(SIZE_EXPAND_FILL);
	current_object_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	main_hb->add_child(current_object_label);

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
