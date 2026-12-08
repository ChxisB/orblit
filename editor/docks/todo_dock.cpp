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
void TodoDock::_collect(const String &p_dir, const HashMap<String, Vector<String>> &p_delimiters) {
	// A folder with an ignore file is hidden from the editor, so its sources are not the project's.
	if (FileAccess::exists(p_dir.path_join(".oignore"))) {
		return;
	}
	for (const String &name : DirAccess::get_directories_at(p_dir)) {
		if (!name.begins_with(".")) {
			_collect(p_dir.path_join(name), p_delimiters);
		}
	}
	for (const String &name : DirAccess::get_files_at(p_dir)) {
		const Vector<String> *delimiters = p_delimiters.getptr(name.get_extension().to_lower());
		if (delimiters != nullptr) {
			const String path = p_dir.path_join(name);
			items.append_array(TodoScanner::scan_text(path, FileAccess::get_file_as_string(path), *delimiters));
		}
	}
}

Color TodoDock::_get_marker_color(const String &p_marker) const {
	if (p_marker == "FIXME" || p_marker == "BUG") {
		return get_theme_color(SNAME("error_color"), EditorStringName(Editor));
	}
	if (p_marker == "HACK" || p_marker == "XXX") {
		return get_theme_color(SNAME("warning_color"), EditorStringName(Editor));
	}
	return get_theme_color(SNAME("accent_color"), EditorStringName(Editor));
}

void TodoDock::_add_group(TreeItem *p_root, const String &p_marker) {
	int count = 0;
	for (const TodoItem &item : items) {
		count += item.marker == p_marker ? 1 : 0;
	}
	if (count == 0) {
		return;
	}
	TreeItem *group = tree->create_item(p_root);
	group->set_text(0, vformat("%s  %d", p_marker, count));
	group->set_custom_color(0, _get_marker_color(p_marker));
	group->set_selectable(0, false);
	group->set_selectable(1, false);
	for (int i = 0; i < items.size(); i++) {
		if (items[i].marker != p_marker) {
			continue;
		}
		TreeItem *row = tree->create_item(group);
		row->set_text(0, items[i].text.is_empty() ? p_marker : items[i].text);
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

void TodoDock::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_START: {
			EditorFileSystem::get_singleton()->connect("filesystem_changed", callable_mp(this, &TodoDock::_on_filesystem_changed));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage() && need_refresh) {
				_refresh();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			refresh_button->set_button_icon(get_editor_theme_icon(SNAME("Reload")));
		} break;
	}
}

TodoDock::TodoDock() {
	set_name(TTRC("Todo"));
	set_icon_name("CheckBox");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_todo_bottom_panel", TTRC("Toggle Todo Dock")));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);

	VBoxContainer *main_vb = memnew(VBoxContainer);
	add_child(main_vb);

	HBoxContainer *bar = memnew(HBoxContainer);
	bar->set_alignment(BoxContainer::ALIGNMENT_END);
	main_vb->add_child(bar);

	refresh_button = memnew(Button);
	refresh_button->set_flat(true);
	refresh_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	refresh_button->set_tooltip_text(TTRC("Scan the scripts again"));
	refresh_button->connect(SceneStringName(pressed), callable_mp(this, &TodoDock::_refresh));
	bar->add_child(refresh_button);

	tree = memnew(Tree);
	tree->set_hide_root(true);
	tree->set_columns(2);
	tree->set_column_expand(1, false);
	tree->set_column_custom_minimum_width(1, 140 * EDSCALE);
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->connect("item_activated", callable_mp(this, &TodoDock::_on_item_activated));
	main_vb->add_child(tree);

	empty_state = memnew(VBoxContainer);
	empty_state->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	empty_state->set_v_size_flags(SIZE_EXPAND_FILL);
	main_vb->add_child(empty_state);

	Label *heading = memnew(Label(TTRC("Nothing marked")));
	heading->set_theme_type_variation("HeaderSmall");
	heading->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_state->add_child(heading);

	Label *hint = memnew(Label(TTRC("A comment that starts with TODO, FIXME, BUG, HACK, XXX or NOTE is listed here.")));
	hint->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_state->add_child(hint);
}
