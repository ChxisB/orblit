/**************************************************************************/
/*  dependency_editor.cpp                                                 */

#include "editor/file_system/dependency_editor.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/dependency_dialog_support.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tree.h"

DependencyEditor::DependencyEditor() {
	VBoxContainer *rows = heap_new(VBoxContainer);
	add_child(rows);
	_add_heading_row(rows);
	_add_filter_row(rows);
	_add_dependency_tree(rows);

	warning_label = heap_new(Label);
	warning_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	rows->add_child(warning_label);

	set_title(TTR("Dependency Editor"));

	search = heap_new(EditorFileDialog);
	search->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	search->connect("file_selected", member_callable(this, &DependencyEditor::_replacement_selected));
	add_child(search);
}

void DependencyEditor::_add_heading_row(VBoxContainer *in_rows) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_rows->add_child(row);

	Label *heading = heap_new(Label(TTR("Dependencies:")));
	heading->set_theme_type_variation("HeaderSmall");
	row->add_child(heading);
	row->add_spacer();

	fix_button = heap_new(Button(TTR("Fix Broken")));
	fix_button->connect(SCENE_NAME(pressed), member_callable(this, &DependencyEditor::_fix_all));
	row->add_child(fix_button);
}

void DependencyEditor::_add_filter_row(VBoxContainer *in_rows) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_rows->add_child(row);

	filter = heap_new(LineEdit);
	filter->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	filter->set_placeholder(TTRC("Filter Dependencies"));
	filter->set_accessibility_name(TTRC("Filter Dependencies"));
	filter->set_clear_button_enabled(true);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &DependencyEditor::_update_list).unbind(1));
	row->add_child(filter);

	menu_sort = heap_new(MenuButton);
	menu_sort->set_theme_type_variation("FlatMenuButton");
	menu_sort->set_flat(false);
	menu_sort->set_tooltip_text(TTRC("Sort Dependencies"));
	menu_sort->set_accessibility_name(TTRC("Sort Dependencies"));
	row->add_child(menu_sort);

	// Listed in enum order, so that a menu index is also a sort order.
	static const char *const SORT_LABELS[] = {
		TTRC("Sort by Type (Ascending)"),
		TTRC("Sort by Type (Descending)"),
		TTRC("Sort by Name (Ascending)"),
		TTRC("Sort by Name (Descending)"),
		TTRC("Sort by Path (Ascending)"),
		TTRC("Sort by Path (Descending)"),
	};
	static_assert(std_size(SORT_LABELS) == (int)DependencyEditorSortBy::MAX);

	PopupMenu *popup = menu_sort->get_popup();
	for (int i = 0; i < (int)DependencyEditorSortBy::MAX; i++) {
		popup->add_radio_check_item(SORT_LABELS[i], i);
	}
	popup->set_item_checked((int)sort_by, true);
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &DependencyEditor::_sort_option_selected));
}

void DependencyEditor::_add_dependency_tree(VBoxContainer *in_rows) {
	tree = heap_new(Tree);
	tree->set_theme_type_variation("TreeTable");
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_columns(COLUMN_COUNT);
	tree->set_column_titles_visible(true);
	tree->set_hide_root(true);
	tree->set_hide_folding(true);

	struct ColumnLook {
		const char *title;
		int expand_ratio;
	};
	static const ColumnLook LOOKS[COLUMN_COUNT] = {
		{ TTRC("Type"), 2 },
		{ TTRC("Name"), 3 },
		{ TTRC("Path"), 5 },
	};
	for (int i = 0; i < COLUMN_COUNT; i++) {
		tree->set_column_title(i, LOOKS[i].title);
		tree->set_column_expand_ratio(i, LOOKS[i].expand_ratio);
		tree->set_column_clip_content(i, true);
	}
	tree->connect("button_clicked", member_callable(this, &DependencyEditor::_load_pressed));

	MarginContainer *margin = heap_new(MarginContainer);
	margin->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	margin->add_child(tree);
	in_rows->add_child(margin);
}

void DependencyEditor::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	menu_sort->set_button_icon(get_editor_theme_icon(CACHED_NAME("Sort")));
	filter->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
	warning_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color("warning_color", EditorStringName(Editor)));
}

void DependencyEditor::edit(const String &in_path) {
	editing = in_path;
	set_title(TTR("Dependencies For:") + " " + in_path.get_file());
	filter->set_text("");
	_update_menu_sort();
	_update_list();
	_show_in_use_warning();
	popup_centered_ratio(0.4);
}

void DependencyEditor::_show_in_use_warning() {
	const String file = editing.get_file();
	if (EditorNode::get_singleton()->is_scene_open(editing)) {
		warning_label->set_text(vformat(TTR("Scene \"%s\" is currently being edited. Changes will only take effect when reloaded."), file));
	} else if (ResourceCache::has(editing)) {
		warning_label->set_text(vformat(TTR("Resource \"%s\" is in use. Changes will only take effect when reloaded."), file));
	} else {
		warning_label->hide();
		return;
	}
	warning_label->show();
}

void DependencyEditor::_update_list() {
	List<String> dependencies;
	ResourceLoader::get_dependencies(editing, &dependencies, true);
	dependencies = DependencyRules::filter_by_path(dependencies, filter->get_text());
	DependencyRules::sort(dependencies, sort_by);

	tree->clear();
	missing.clear();
	TreeItem *root = tree->create_item();
	const Ref<Texture2D> load_icon = tree->get_theme_icon(CACHED_NAME("folder"), CACHED_NAME("FileDialog"));
	for (const String &dependency : dependencies) {
		_add_dependency_row(root, dependency, load_icon);
	}
	fix_button->set_disabled(missing.is_empty());
}

void DependencyEditor::_add_dependency_row(TreeItem *in_root, const String &in_dependency, const Ref<Texture2D> &in_load_icon) {
	TreeItem *item = tree->create_item(in_root);
	const String path = DependencyRules::get_resolved_path(in_dependency);
	if (!FileAccess::exists(path)) {
		item->set_custom_color(COLUMN_PATH, Color(1, 0.4, 0.3));
		missing.push_back(DependencyRules::get_stored_path(in_dependency));
	}

	const String type = DependencyRules::get_listed_type(in_dependency);
	item->set_metadata(COLUMN_TYPE, type);
	item->set_icon(COLUMN_TYPE, EditorNode::get_singleton()->get_class_icon(type));
	item->set_text(COLUMN_TYPE, type);
	item->set_text(COLUMN_NAME, path.get_file());
	item->set_text(COLUMN_PATH, path);
	item->add_button(COLUMN_PATH, in_load_icon, 0);
}

void DependencyEditor::_sort_option_selected(int in_id) {
	sort_by = (DependencyEditorSortBy)in_id;
	_update_menu_sort();
	_update_list();
}

void DependencyEditor::_update_menu_sort() {
	PopupMenu *popup = menu_sort->get_popup();
	for (int i = 0; i < (int)DependencyEditorSortBy::MAX; i++) {
		popup->set_item_checked(i, i == (int)sort_by);
	}
}

void DependencyEditor::_load_pressed(Object *in_item, int in_column, int in_id, MouseButton in_button) {
	if (in_button != MouseButton::LEFT) {
		return;
	}
	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	replacing = item->get_text(COLUMN_PATH);
	DependencyDialogs::setup_replacement_search(search, replacing, item->get_metadata(COLUMN_TYPE));
	search->popup_file_dialog();
}

void DependencyEditor::_replacement_selected(const String &in_path) {
	HashMap<String, String> remaps;
	remaps[replacing] = in_path;
	_apply_remaps(remaps);
}

void DependencyEditor::_fix_all() {
	EditorFileSystemDirectory *root = EditorFileSystem::get_singleton()->get_filesystem();
	if (!root) {
		return;
	}

	DependencyRepair repair;
	for (const String &path : missing) {
		repair.want(path);
	}
	DependencyDialogs::for_each_file(root, [&repair](EditorFileSystemDirectory *in_folder, int in_index) {
		const String name = in_folder->get_file(in_index);
		if (repair.wants(name)) {
			repair.offer(name, in_folder->get_file_path(in_index));
		}
	});

	const HashMap<String, String> remaps = repair.get_remaps();
	if (!remaps.is_empty()) {
		_apply_remaps(remaps);
	}
}

void DependencyEditor::_apply_remaps(const HashMap<String, String> &in_remaps) {
	ResourceLoader::rename_dependencies(editing, in_remaps);
	_update_list();
	EditorFileSystem::get_singleton()->update_file(editing);
}
