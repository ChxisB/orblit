/**************************************************************************/
/*  dependency_owners_dialog.cpp                                          */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/file_system/dependency_dialog_support.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/item_list.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/popup_menu.h"

namespace {

Label *add_owners_message_label(VBoxContainer *in_rows) {
	Label *label = heap_new(Label);
	label->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	label->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	in_rows->add_child(label);
	return label;
}

} // namespace

DependencyEditorOwners::DependencyEditorOwners() {
	file_options = heap_new(PopupMenu);
	file_options->connect(SCENE_NAME(id_pressed), member_callable(this, &DependencyEditorOwners::_file_option));
	add_child(file_options);

	VBoxContainer *rows = heap_new(VBoxContainer);
	add_child(rows);
	_add_message_labels(rows);
	_add_owner_list(rows);

	set_title(TTRC("Owners List"));
}

void DependencyEditorOwners::_add_message_labels(VBoxContainer *in_rows) {
	owners_count = add_owners_message_label(in_rows);

	no_owners_label = add_owners_message_label(in_rows);
	no_owners_label->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	no_owners_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	no_owners_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	no_owners_label->hide();
}

void DependencyEditorOwners::_add_owner_list(VBoxContainer *in_rows) {
	owners_margin = DependencyDialogs::add_borderless_margin(in_rows);

	owners = heap_new(ItemList);
	owners->set_select_mode(ItemList::SELECT_MULTI);
	owners->set_allow_rmb_select(true);
	owners->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	owners->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	owners->connect("item_activated", member_callable(this, &DependencyEditorOwners::_select_file));
	owners->connect("item_clicked", member_callable(this, &DependencyEditorOwners::_list_rmb_clicked));
	owners->connect("empty_clicked", member_callable(this, &DependencyEditorOwners::_empty_clicked));
	owners_margin->add_child(owners);
}

void DependencyEditorOwners::show(const String &in_path) {
	owners->clear();
	_add_file_owners(in_path);
	_add_setting_owners(in_path);
	_show_result(in_path);
	popup_centered_ratio(0.3);
}

void DependencyEditorOwners::_add_file_owners(const String &in_path) {
	DependencyDialogs::for_each_file(EditorFileSystem::get_singleton()->get_filesystem(), [this, &in_path](EditorFileSystemDirectory *in_folder, int in_index) {
		if (!in_folder->get_file_deps(in_index).has(in_path)) {
			return;
		}
		const Ref<Texture2D> icon = EditorNode::get_singleton()->get_class_icon(in_folder->get_file_type(in_index));
		owners->add_item(in_folder->get_file_path(in_index), icon);
	});
}

void DependencyEditorOwners::_add_setting_owners(const String &in_path) {
	for (const DependencyDialogs::PathSetting &setting : DependencyDialogs::read_path_settings()) {
		if (setting.path == in_path) {
			owners->add_item(vformat(TTR("Project setting: %s"), setting.name));
			owners->set_item_icon(-1, get_editor_theme_icon(CACHED_NAME("ClassList")));
		}
	}
}

void DependencyEditorOwners::_show_result(const String &in_path) {
	const int count = owners->get_item_count();
	const bool has_owners = count > 0;
	owners_count->set_visible(has_owners);
	owners_margin->set_visible(has_owners);
	no_owners_label->set_visible(!has_owners);

	if (has_owners) {
		owners_count->set_text(vformat(TTR("Owners of: %s (Total: %d)"), in_path.get_file(), count));
	} else {
		no_owners_label->set_text(vformat(TTR("No owners found for: %s"), in_path.get_file()));
	}
}

String DependencyEditorOwners::_get_open_label(const PackedInt32Array &in_selected) const {
	bool only_scenes = true;
	for (int i = 0; i < in_selected.size() && only_scenes; i++) {
		only_scenes = ResourceLoader::get_resource_type(owners->get_item_text(in_selected[i])) == "Prefab";
	}
	if (only_scenes) {
		return TPL(in_selected.size(), TTRC("Open Scene"), TTRC("Open Scenes"));
	}
	return in_selected.size() == 1 ? TTR("Open") : String();
}

void DependencyEditorOwners::_list_rmb_clicked(int in_item, const Vector2 &in_position, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT) {
		return;
	}

	file_options->clear();
	file_options->reset_size();
	if (in_item >= 0) {
		const String label = _get_open_label(owners->get_selected_items());
		if (label.is_empty()) {
			return;
		}
		file_options->add_icon_item(get_editor_theme_icon(CACHED_NAME("Load")), label, FILE_MENU_OPEN);
	}

	file_options->set_position(owners->get_screen_position() + in_position);
	file_options->reset_size();
	file_options->popup();
}

void DependencyEditorOwners::_empty_clicked(const Vector2 &in_position, MouseButton in_button) {
	if (in_button == MouseButton::LEFT) {
		owners->deselect_all();
	}
}

void DependencyEditorOwners::_select_file(int in_index) {
	EditorNode::get_singleton()->load_scene_or_resource(owners->get_item_text(in_index));
	hide();
	emit_signal(SCENE_NAME(confirmed));
}

void DependencyEditorOwners::_file_option(int in_option) {
	if (in_option != FILE_MENU_OPEN) {
		return;
	}
	const PackedInt32Array selected = owners->get_selected_items();
	for (const int index : selected) {
		if (index < 0 || index >= owners->get_item_count()) {
			break;
		}
		_select_file(index);
	}
}
