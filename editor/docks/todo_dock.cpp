/**************************************************************************/
/*  todo_dock.cpp                                                         */

#include "todo_dock.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/tree.h"

// Source files a project keeps beside its scripts. The file system dock does not list them, so they are read from the disk.
static const char *const SOURCE_COMMENTS[][2] = {
	{ "cs", "// /* */" },
	{ "c", "// /* */" },
	{ "cc", "// /* */" },
	{ "cpp", "// /* */" },
	{ "h", "// /* */" },
	{ "hpp", "// /* */" },
	{ "gdshader", "// /* */" },
	{ "glsl", "// /* */" },
	{ "py", "#" },
	{ "sh", "#" },
};

// The comment delimiters of each extension. A script language that is registered gives its own.
static HashMap<String, Vector<String>> _get_comment_delimiters() {
	HashMap<String, Vector<String>> delimiters;
	for (const auto &source : SOURCE_COMMENTS) {
		delimiters[source[0]] = String(source[1]).split(" ");
	}
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		const ScriptLanguage *language = ScriptSystem::get_language(i);
		if (!language->get_comment_delimiters().is_empty()) {
			delimiters[language->get_extension().to_lower()] = language->get_comment_delimiters();
		}
	}
	return delimiters;
}

// shortcut: every file is read on the UI thread when the dock shows. Scan on a thread when a project has thousands of files.
void TodoDock::_collect(const String &in_dir_arg, const HashMap<String, Vector<String>> &in_delimiters) {
	// A folder with an ignore file is hidden from the editor, so its sources are not the project's.
	if (FileAccess::exists(in_dir_arg.path_join(".oignore"))) {
		return;
	}
	for (const String &name : DirAccess::get_directories_at(in_dir_arg)) {
		if (!name.begins_with(".")) {
			_collect(in_dir_arg.path_join(name), in_delimiters);
		}
	}
	for (const String &name : DirAccess::get_files_at(in_dir_arg)) {
		const Vector<String> *delimiters = in_delimiters.getptr(name.get_extension().to_lower());
		if (delimiters != nullptr) {
			const String path = in_dir_arg.path_join(name);
			items.append_array(TodoScanner::scan_text(path, FileAccess::get_file_as_string(path), *delimiters));
		}
	}
}

Color TodoDock::_get_marker_color(const String &in_marker) const {
	if (in_marker == "FIXME" || in_marker == "BUG") {
		return get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
	}
	if (in_marker == "HACK" || in_marker == "XXX") {
		return get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
	}
	return get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
}

void TodoDock::_add_group(TreeItem *in_root, const String &in_marker) {
	int count = 0;
	for (const TodoItem &item : items) {
		count += item.marker == in_marker ? 1 : 0;
	}
	if (count == 0) {
		return;
	}
	TreeItem *group = tree->create_item(in_root);
	group->set_text(0, vformat("%s  %d", in_marker, count));
	group->set_custom_color(0, _get_marker_color(in_marker));
	group->set_selectable(0, false);
	group->set_selectable(1, false);
	for (int i = 0; i < items.size(); i++) {
		if (items[i].marker != in_marker) {
			continue;
		}
		TreeItem *row = tree->create_item(group);
		row->set_text(0, items[i].text.is_empty() ? in_marker : items[i].text);
		row->set_text(1, vformat("%s:%d", items[i].path.get_file(), items[i].line));
		row->set_text_alignment(1, HORIZONTAL_ALIGNMENT_RIGHT);
		row->set_tooltip_text(0, vformat("%s line %d", items[i].path, items[i].line));
		row->set_metadata(0, i);
	}
}

void TodoDock::_refresh() {
	need_refresh = false;
	items.clear();
	_collect("res://", _get_comment_delimiters());
	tree->clear();
	TreeItem *tree_root = tree->create_item();
	for (const String &marker : TodoScanner::get_markers()) {
		_add_group(tree_root, marker);
	}
	tree->set_visible(!items.is_empty());
	empty_state->set_visible(items.is_empty());
}

void TodoDock::_on_filesystem_changed() {
	if (is_visible_in_stage()) {
		_refresh();
	} else {
		need_refresh = true;
	}
}

void TodoDock::_on_item_activated() {
	const TreeItem *selected = tree->get_selected();
	if (selected == nullptr || selected->get_metadata(0).get_type() != Variant::INT) {
		return;
	}
	const TodoItem &item = items[selected->get_metadata(0)];
	const Ref<Resource> script = ResourceLoader::load(item.path);
	if (script.is_null()) {
		// A source file the editor has no loader for opens in the system's editor.
		OS::get_singleton()->shell_open(ProjectSettings::get_singleton()->globalize_path(item.path));
		return;
	}
	ScriptEditor::get_singleton()->edit(script, item.line - 1, 0);
	EditorNode::get_singleton()->push_item(script.ptr(), "", true);
	ScriptEditor::get_singleton()->focus_script_editor(script);
}

void TodoDock::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			EditorFileSystem::get_singleton()->connect("filesystem_changed", member_callable(this, &TodoDock::_on_filesystem_changed));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage() && need_refresh) {
				_refresh();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			refresh_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Reload")));
		} break;
	}
}

TodoDock::TodoDock() {
	set_name(TTRC("Todo"));
	set_icon_name("CheckBox");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_todo_bottom_panel", TTRC("Toggle Todo Dock")));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	add_child(main_vb);

	HBoxContainer *bar = heap_new(HBoxContainer);
	bar->set_alignment(BoxContainer::ALIGNMENT_END);
	main_vb->add_child(bar);

	refresh_button = heap_new(Button);
	refresh_button->set_flat(true);
	refresh_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	refresh_button->set_tooltip_text(TTRC("Scan the scripts again"));
	refresh_button->connect(SCENE_NAME(pressed), member_callable(this, &TodoDock::_refresh));
	bar->add_child(refresh_button);

	tree = heap_new(Tree);
	tree->set_hide_root(true);
	tree->set_columns(2);
	tree->set_column_expand(1, false);
	tree->set_column_custom_minimum_width(1, 140 * EDSCALE);
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->connect("item_activated", member_callable(this, &TodoDock::_on_item_activated));
	main_vb->add_child(tree);

	empty_state = heap_new(VBoxContainer);
	empty_state->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	empty_state->set_v_size_flags(SIZE_EXPAND_FILL);
	main_vb->add_child(empty_state);

	Label *heading = heap_new(Label(TTRC("Nothing marked")));
	heading->set_theme_type_variation("HeaderSmall");
	heading->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_state->add_child(heading);

	Label *hint = heap_new(Label(TTRC("A comment that starts with TODO, FIXME, BUG, HACK, XXX or NOTE is listed here.")));
	hint->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_state->add_child(hint);
}
