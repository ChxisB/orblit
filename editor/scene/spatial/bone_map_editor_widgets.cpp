/**************************************************************************/
/*  bone_map_editor_widgets.cpp                                           */

#include "bone_map_editor_widgets.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/inspector/editor_properties.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/texture.h"
#include "scene/spatial/skeleton_spatial.h"
#include "scene/ui/separator.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"

BoneMapperButton::BoneMapperButton(const StringName &in_profile_bone_name, bool in_require, bool in_selected) :
		profile_bone_name(in_profile_bone_name), require(in_require), selected(in_selected) {
}

void BoneMapperButton::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		_build();
	}
}

void BoneMapperButton::_build() {
	set_texture_normal(get_editor_theme_icon(selected ? "BoneMapperHandleSelected" : "BoneMapperHandle"));
	for (const Side side : { SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM }) {
		set_offset(side, 0);
	}
	// The theme dims icons in one of its variants. The handle must stay bright.
	set_modulate(EditorThemeManager::is_dark_icon_and_font() ? Color(1, 1, 1) : Color(4.25, 4.25, 4.25));

	dot = heap_new(TextureRect);
	dot->set_texture(get_editor_theme_icon(CACHED_NAME("BoneMapperHandleCircle")));
	add_child(dot);
	set_state(BONE_MAP_STATE_UNSET);
}

void BoneMapperButton::set_state(BoneMapState in_state) {
	// In the order of BoneMapState.
	static const char *const COLOR_SETTINGS[] = {
		"editors/bone_mapper/handle_colors/unset",
		"editors/bone_mapper/handle_colors/set",
		"editors/bone_mapper/handle_colors/missing",
		"editors/bone_mapper/handle_colors/error",
	};
	dot->set_modulate(GET_EDITOR_SETTING(COLOR_SETTINGS[in_state]));
}

BoneMapperItem::BoneMapperItem(const Ref<BoneMap> &in_bone_map, const StringName &in_profile_bone_name) :
		bone_map(in_bone_map), profile_bone_name(in_profile_bone_name) {
}

void BoneMapperItem::register_members() {
	ADD_SIGNAL(MethodInfo("pick", PropertyInfo(Variant::STRING_NAME, "profile_bone_name")));
}

void BoneMapperItem::_notification(int in_what) {
	const Callable refresh = member_callable(this, &BoneMapperItem::_refresh);
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		_build();
		bone_map->connect("bone_map_updated", refresh);
	} else if (in_what == NOTIFICATION_EXIT_STAGE && bone_map.is_valid() && bone_map->is_connected("bone_map_updated", refresh)) {
		bone_map->disconnect("bone_map_updated", refresh);
	}
}

void BoneMapperItem::_build() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);

	name_field = heap_new(EditorPropertyText);
	name_field->set_object_and_property(bone_map.ptr(), "bone_map/" + String(profile_bone_name));
	name_field->set_label(profile_bone_name);
	name_field->set_selectable(false);
	name_field->set_h_size_flags(SIZE_EXPAND_FILL);
	name_field->update_property();
	name_field->connect("property_changed", member_callable(this, &BoneMapperItem::_write_value));
	row->add_child(name_field);

	Button *picker_button = heap_new(Button);
	picker_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ClassList")));
	picker_button->connect(SCENE_NAME(pressed), member_callable(this, &BoneMapperItem::_request_picker));
	row->add_child(picker_button);

	add_child(heap_new(HSeparator));
}

void BoneMapperItem::_refresh() {
	if (name_field->get_edited_object() && name_field->get_edited_property()) {
		name_field->update_property();
	}
}

void BoneMapperItem::_request_picker() {
	emit_signal(CACHED_NAME("pick"), profile_bone_name);
}

void BoneMapperItem::_write_value(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	bone_map->set(in_property, in_value);
}

BonePicker::BonePicker(const Skeleton3D *in_skeleton) :
		skeleton(in_skeleton) {
}

void BonePicker::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		_build();
	}
}

void BonePicker::_build() {
	set_title(TTR("Bone Picker:"));

	VBoxContainer *layout = heap_new(VBoxContainer);
	add_child(layout);

	bones = heap_new(Tree);
	bones->set_hide_root(true);
	bones->set_select_mode(Tree::SELECT_SINGLE);
	// Bone names are data, not text to translate.
	bones->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	bones->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	bones->connect("item_activated", member_callable(this, &BonePicker::_accept));
	layout->add_child(bones);

	_fill_tree();
}

void BonePicker::_fill_tree() {
	bones->clear();
	if (!skeleton) {
		return;
	}

	struct Pending {
		int bone;
		TreeItem *parent;
	};
	const Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("Bone"));
	LocalVector<Pending> queue;
	TreeItem *root = bones->create_item();
	for (const int bone : skeleton->get_parentless_bones()) {
		queue.push_back({ bone, root });
	}
	for (uint32_t head = 0; head < queue.size(); head++) {
		const Pending next = queue[head];
		TreeItem *item = bones->create_item(next.parent);
		item->set_text(0, skeleton->get_bone_name(next.bone));
		item->set_metadata(0, "bones/" + itos(next.bone));
		item->set_icon(0, icon);
		item->set_selectable(0, true);
		// Only the first root starts open.
		item->set_collapsed(head != 0);
		for (const int child : skeleton->get_bone_children(next.bone)) {
			queue.push_back({ child, item });
		}
	}
}

bool BonePicker::has_selected_bone() const {
	return bones->get_selected() != nullptr;
}

StringName BonePicker::get_selected_bone() const {
	const TreeItem *item = bones->get_selected();
	return item ? StringName(item->get_text(0)) : StringName();
}
