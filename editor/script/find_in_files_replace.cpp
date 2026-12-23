/**************************************************************************/
/*  find_in_files_replace.cpp                                             */

#include "core/io/file_access.h"
#include "core/io/resource.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/script/find_in_files_results_panel.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/script_text_editor.h"
#include "scene/ui/tree.h"

void FindInFilesResultsPanel::replace_all() {
	Vector<TreeItem *> replaced;
	for (const KeyValue<String, TreeItem *> &file : file_rows) {
		const String path = file.value->get_metadata(0);
		Vector<Result> targets;
		for (TreeItem *row = file.value->get_first_child(); row; row = row->get_next()) {
			if (!row->is_checked(0)) {
				continue;
			}
			const HashMap<TreeItem *, Result>::Iterator found = matches.find(row);
			RETURN_IF(!found);
			targets.push_back(found->value);
			replaced.push_back(row);
		}
		if (!targets.is_empty()) {
			_apply_replaces_in_file(path, targets, replace_text);
		}
	}
	for (TreeItem *row : replaced) {
		_remove_result(row);
	}
	emit_signal(CACHED_NAME("files_modified"));

	if (symbol_rename.script_path.is_empty()) {
		return;
	}
	// A rename started in the script editor, so the focus goes back there.
	ScriptTextEditor *script_editor = Object::cast_to<ScriptTextEditor>(ScriptEditor::get_singleton()->get_current_editor());
	if (script_editor && script_editor->is_visible_in_stage()) {
		script_editor->get_code_editor()->get_text_editor()->grab_focus();
	}
}

void FindInFilesResultsPanel::_on_button_clicked(TreeItem *p_row, int p_column, int p_id, int p_mouse_button) {
	if (p_id == FIND_BUTTON_REPLACE) {
		const String new_text = replace_text;
		const String file_path = p_row->get_metadata(0);
		Vector<Result> targets;
		if (file_rows.has(file_path)) {
			for (TreeItem *row = p_row->get_first_child(); row; row = row->get_next()) {
				const HashMap<TreeItem *, Result>::Iterator found = matches.find(row);
				RETURN_IF(!found);
				targets.push_back(found->value);
			}
			_apply_replaces_in_file(file_path, targets, new_text);
		} else {
			targets.push_back(matches.find(p_row)->value);
			const String path = p_row->get_parent()->get_metadata(0);
			_apply_replaces_in_file(path, targets, new_text);
		}
		emit_signal(CACHED_NAME("files_modified"));
	}
	_remove_result(p_row);
}

void FindInFilesResultsPanel::_replace_in_lines(Vector<String> &r_lines, const Vector<Result> &p_results, const String &p_new_text, const String &p_path) const {
	// Last first, so an earlier column on the same line stays where it was.
	for (int i = p_results.size() - 1; i >= 0; i--) {
		const Result &result = p_results[i];
		const int line = result.line_number - 1;
		if (line < 0 || line >= r_lines.size()) {
			continue;
		}
		if (!find_in_files_rules::replace_match(r_lines.write[line], finder->get_query(), result.match, p_new_text)) {
			print_verbose(vformat(R"(Occurrence no longer matches, replace will be ignored in "%s": line %d, col %d.)", p_path, line, result.match.begin));
		}
	}
}

// An open file is changed in its editor, where it can be undone. Any other file
// is rewritten on disk and the editor is told about it.
void FindInFilesResultsPanel::_apply_replaces_in_file(const String &p_path, const Vector<Result> &p_results, const String &p_new_text) {
	TextEditorBase *editor = find_in_files_open_editor(p_path);
	if (editor) {
		CodeEdit *code_edit = editor->get_code_editor()->get_text_editor();
		Vector<String> lines = code_edit->get_text().split("\n");
		_replace_in_lines(lines, p_results, p_new_text, p_path);

		code_edit->begin_complex_operation();
		const Variant caret_and_scroll = editor->get_navigation_state();
		code_edit->set_text(String("\n").join(lines));
		code_edit->emit_signal(SCENE_NAME(text_changed));
		editor->set_edit_state(caret_and_scroll);
		code_edit->end_complex_operation();
		return;
	}

	const Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	RETURN_IF_MSG(f.is_null(), "Cannot open file from path '" + p_path + "'.");
	Vector<String> lines = f->get_as_text().split("\n");
	_replace_in_lines(lines, p_results, p_new_text, p_path);

	const Error err = f->reopen(p_path, FileAccess::WRITE);
	RETURN_IF_MSG(err != OK, "Cannot create file in path '" + p_path + "'.");
	f->store_string(String("\n").join(lines));
	f->close();

	const Ref<Resource> resource = ResourceCache::get_ref(p_path);
	if (resource.is_valid()) {
		resource->reload_from_file();
	}
	EditorFileSystem::get_singleton()->update_file(p_path);
}
