/**************************************************************************/
/*  find_in_files_results_rows.cpp                                        */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/script/find_in_files_results_panel.h"
#include "scene/stage/stage.h"
#include "scene/ui/label.h"
#include "scene/ui/tree.h"

void FindInFilesResultsPanel::_on_result_found(const String &p_path, int p_line_number, int p_begin, int p_end, const String &p_line) {
	TreeItem *file_row = _count_in_file_row(p_path);
	// A file row is a heading. It is dimmed and cannot be picked.
	file_row->set_custom_color(0, results_display->get_theme_color(SCENE_NAME(font_color)) * Color(1, 1, 1, 0.67));
	file_row->set_selectable(0, false);

	const find_in_files_rules::ResultRow row = find_in_files_rules::make_result_row(p_line, p_line_number, p_begin);
	_add_match_row(file_row, { p_line_number, { p_begin, p_end }, row });
}

TreeItem *FindInFilesResultsPanel::_count_in_file_row(const String &p_path) {
	const HashMap<String, TreeItem *>::Iterator found = file_rows.find(p_path);
	if (found) {
		file_match_counts[found->value]++;
		return found->value;
	}
	TreeItem *file_row = results_display->create_item();
	file_row->set_text(0, p_path);
	file_row->set_metadata(0, p_path);
	_add_row_buttons(file_row, 0, TTR("Replace all matches in file"));
	// The column is restrained to checkboxes, so the file name spans the rest.
	file_row->set_expand_right(0, true);

	file_rows[p_path] = file_row;
	file_match_counts[file_row] = 1;
	return file_row;
}

void FindInFilesResultsPanel::_add_match_row(TreeItem *p_file_row, const Result &p_result) {
	const int column = with_replace ? 1 : 0;
	TreeItem *row = results_display->create_item(p_file_row);
	// The cell mode comes first, because setting it resets the cell.
	row->set_cell_mode(column, TreeItem::CELL_MODE_CUSTOM);
	if (!with_replace) {
		row->set_text(column, p_result.row.text);
	}
	row->set_custom_draw_callback(column, member_callable(this, &FindInFilesResultsPanel::_draw_result_text));
	matches[row] = p_result;

	if (with_replace) {
		_update_replace_item(row, p_result);
		const String path = p_file_row->get_metadata(0);
		const bool checked = _is_rename_target(path, p_result);
		row->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		row->set_checked(0, checked);
		row->set_editable(0, true);
	}
	_add_row_buttons(row, column, TTR("Replace"));
}

// A plain replacement takes every match. A rename only takes the matches that
// the language resolves to the same symbol.
bool FindInFilesResultsPanel::_is_rename_target(const String &p_path, const Result &p_result) const {
	if (symbol_rename.script_path.is_empty()) {
		return true;
	}
	const Ref<Script> script = ResourceLoader::load(p_path);
	if (script.is_null()) {
		PRINT_ERROR(vformat("Failed to load Script at \"%s\".", p_path));
		return false;
	}
	const Vector<String> lines = script->get_source_code().split("\n");
	const int line_index = p_result.line_number - 1;
	// The file on disk can be ahead of a resource that was loaded earlier.
	if (line_index >= lines.size()) {
		return false;
	}
	const find_in_files_rules::Match &match = p_result.match;
	const String name = lines[line_index].substr(match.begin, match.end - match.begin);
	const String source = find_in_files_rules::mark_for_lookup(lines, line_index, match.begin);

	EditorLanguage::LookupResult looked_up;
	const Error err = script->get_language()->get_editor_language()->lookup_code_for_rename(source, name, script->get_path(), looked_up);
	return err == OK && find_in_files_rules::names_same_symbol(looked_up, symbol_rename);
}

void FindInFilesResultsPanel::_add_row_buttons(TreeItem *p_row, int p_column, const String &p_replace_tooltip) {
	if (with_replace) {
		p_row->add_button(p_column, get_editor_theme_icon(CACHED_NAME("ReplaceText")), FIND_BUTTON_REPLACE, false, p_replace_tooltip);
	}
	p_row->add_button(p_column, get_editor_theme_icon(CACHED_NAME("Close")), FIND_BUTTON_REMOVE, false, TTR("Remove result"));
}

void FindInFilesResultsPanel::_set_row_tooltips(TreeItem *p_row, int p_column, const String &p_replace_tooltip) {
	if (with_replace) {
		p_row->set_button_tooltip_text(p_column, p_row->get_button_by_id(p_column, FIND_BUTTON_REPLACE), p_replace_tooltip);
	}
	p_row->set_button_tooltip_text(p_column, p_row->get_button_by_id(p_column, FIND_BUTTON_REMOVE), TTR("Remove result"));
}

void FindInFilesResultsPanel::_set_row_icons(TreeItem *p_row, int p_column) {
	if (with_replace) {
		p_row->set_button(p_column, p_row->get_button_by_id(p_column, FIND_BUTTON_REPLACE), get_editor_theme_icon(CACHED_NAME("ReplaceText")));
	}
	p_row->set_button(p_column, p_row->get_button_by_id(p_column, FIND_BUTTON_REMOVE), get_editor_theme_icon(CACHED_NAME("Close")));
}

void FindInFilesResultsPanel::_retranslate() {
	_update_matches_text();

	const int column = with_replace ? 1 : 0;
	for (TreeItem *file_row = results_display->get_root()->get_first_child(); file_row; file_row = file_row->get_next()) {
		_set_row_tooltips(file_row, 0, TTR("Replace all matches in file"));
		for (TreeItem *row = file_row->get_first_child(); row; row = row->get_next()) {
			_set_row_tooltips(row, column, TTR("Replace"));
		}
	}
}

void FindInFilesResultsPanel::_remove_result(TreeItem *p_row) {
	const String path = p_row->get_metadata(0);
	matches.erase(p_row);
	// A file row takes its matches with it.
	if (file_match_counts.has(p_row)) {
		for (TreeItem *row = p_row->get_first_child(); row; row = row->get_next()) {
			matches.erase(row);
		}
		p_row->clear_children();
		file_rows.erase(path);
		file_match_counts.erase(p_row);
	}

	TreeItem *parent = p_row->get_parent();
	if (parent && parent != results_display->get_root()) {
		if (file_match_counts.has(parent)) {
			file_match_counts[parent]--;
		}
		if (file_match_counts[parent] == 0) {
			file_rows.erase(parent->get_metadata(0));
			get_stage()->queue_delete(parent);
		}
	}
	get_stage()->queue_delete(p_row);
	_update_matches_text();
}

void FindInFilesResultsPanel::_update_matches_text() {
	const int match_count = matches.size();
	const int file_count = file_rows.size();
	// One translated phrase for each shape, as the catalogs have them.
	String total;
	if (file_count != 1) {
		total = TTR("%d matches in %d files");
	} else if (match_count == 1) {
		total = TTR("%d match in %d file");
	} else {
		total = TTR("%d matches in %d file");
	}
	status_label->set_text(vformat(total, match_count, file_count));

	for (TreeItem *file_row = results_display->get_root()->get_first_child(); file_row; file_row = file_row->get_next()) {
		const int in_file = file_match_counts[file_row];
		const String path = file_row->get_metadata(0);
		file_row->set_text(0, path + " (" + vformat(TTRN("%d match", "%d matches", in_file), in_file) + ")");
	}
}

void FindInFilesResultsPanel::_update_replace_preview() {
	RETURN_IF(!with_replace);
	for (const KeyValue<TreeItem *, Result> &match : matches) {
		_update_replace_item(match.key, match.value);
	}
}

void FindInFilesResultsPanel::_update_replace_item(TreeItem *p_row, const Result &p_result) {
	p_row->set_text(1, find_in_files_rules::preview_row(p_result.row, p_result.match, replace_text));
}
