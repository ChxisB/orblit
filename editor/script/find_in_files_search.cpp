/**************************************************************************/
/*  find_in_files_search.cpp                                              */

#include "find_in_files_search.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource.h"
#include "core/os/os.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/script_text_editor.h"
#include "editor/shader/shader_editor_plugin.h"

// Longest a frame spends searching before the editor gets it back.
static constexpr uint64_t FIND_IN_FILES_SLICE_MSEC = 8;
// A folder that the file system reports as endless still ends the search.
static constexpr int FIND_IN_FILES_MAX_ENTRIES = 100'000;

static DocumentEditorContainer *find_in_files_container_for(const Ref<Resource> &p_resource) {
	ShaderEditorPlugin *shaders = ShaderEditorPlugin::get_singleton();
	if (shaders && shaders->handles(p_resource.ptr())) {
		return shaders->get_shader_container();
	}
	ScriptEditorPlugin *scripts = ScriptEditorPlugin::get_singleton();
	if (scripts && scripts->handles(p_resource.ptr())) {
		return ScriptEditor::get_singleton()->get_script_container();
	}
	return nullptr;
}

TextEditorBase *find_in_files_open_editor(const String &p_path) {
	const Ref<Resource> resource = ResourceCache::get_ref(p_path);
	if (resource.is_null()) {
		return nullptr;
	}
	DocumentEditorContainer *container = find_in_files_container_for(resource);
	return container ? Object::cast_to<TextEditorBase>(container->get_resource_editor(resource)) : nullptr;
}

void FindInFilesSearch::copy_from(const FindInFilesSearch *p_other) {
	if (!p_other) {
		return;
	}
	query = p_other->query;
	root_dir = p_other->root_dir;
	extension_filter = p_other->extension_filter;
	include_filter = p_other->include_filter;
	exclude_filter = p_other->exclude_filter;
}

void FindInFilesSearch::prepare_rename(const String &p_symbol, const EditorLanguage::LookupResult &p_lookup, const String &p_extension) {
	// A symbol is one exact word.
	query.pattern = p_symbol;
	query.match_case = true;
	query.whole_words = true;
	symbol_rename = p_lookup;
	extension_filter.clear();
	extension_filter.insert(p_extension);
}

void FindInFilesSearch::_notification(int p_what) {
	if (p_what == NOTIFICATION_FRAME) {
		_search_for_a_slice();
	}
}

void FindInFilesSearch::start() {
	if (query.pattern.is_empty()) {
		print_verbose("Nothing to search, pattern is empty");
		emit_signal(SCENE_NAME(finished));
		return;
	}
	include_wildcards = find_in_files_rules::parse_wildcards(include_filter);
	exclude_wildcards = find_in_files_rules::parse_wildcards(exclude_filter);
	if (extension_filter.is_empty()) {
		print_verbose("Nothing to search, filter matches no files");
		emit_signal(SCENE_NAME(finished));
		return;
	}

	pending_folders.clear();
	pending_folders.push_back(root_dir);
	files_to_scan.clear();
	total_files = 0;
	set_frame_enabled(true);
}

void FindInFilesSearch::stop() {
	set_frame_enabled(false);
}

void FindInFilesSearch::_search_for_a_slice() {
	OS *os = OS::get_singleton();
	const uint64_t deadline = os->get_ticks_msec() + FIND_IN_FILES_SLICE_MSEC;
	while (is_frame_enabled()) {
		_step();
		if (os->get_ticks_msec() > deadline) {
			break;
		}
	}
}

void FindInFilesSearch::_step() {
	if (!pending_folders.is_empty()) {
		_scan_next_folder();
	} else if (!files_to_scan.is_empty()) {
		_scan_next_file();
	} else {
		_finish();
	}
}

void FindInFilesSearch::_scan_next_folder() {
	const String folder = pending_folders[pending_folders.size() - 1];
	pending_folders.resize(pending_folders.size() - 1);

	PackedStringArray folders;
	PackedStringArray files;
	_list_folder("res://" + folder, folders, files);
	// Taken from the back, so a folder is finished before its siblings.
	for (const String &name : folders) {
		pending_folders.push_back(folder.path_join(name));
	}
	files_to_scan.append_array(files);

	if (pending_folders.is_empty()) {
		total_files = files_to_scan.size();
	}
}

void FindInFilesSearch::_scan_next_file() {
	const String path = files_to_scan[files_to_scan.size() - 1];
	files_to_scan.resize(files_to_scan.size() - 1);
	_scan_file(path);
}

void FindInFilesSearch::_finish() {
	print_verbose("Search complete");
	set_frame_enabled(false);
	emit_signal(SCENE_NAME(finished));
}

float FindInFilesSearch::get_progress() const {
	if (total_files == 0) {
		return 0;
	}
	return static_cast<float>(total_files - files_to_scan.size()) / static_cast<float>(total_files);
}

void FindInFilesSearch::_list_folder(const String &p_path, PackedStringArray &r_folders, PackedStringArray &r_files) const {
	const Ref<DirAccess> dir = DirAccess::open(p_path);
	if (dir.is_null()) {
		print_verbose("Cannot open directory! " + p_path);
		return;
	}
	const String data_dir = ProjectSettings::get_singleton()->get_project_data_dir_name();

	dir->list_dir_begin();
	for (int i = 0; i < FIND_IN_FILES_MAX_ENTRIES; i++) {
		const String name = dir->get_next();
		if (name.is_empty()) {
			break;
		}
		if (name == ".oignore") {
			// The marker hides the whole folder, also what was listed before it.
			r_folders.clear();
			r_files.clear();
			break;
		}
		if (name.begins_with(".") || name == data_dir || dir->current_is_hidden()) {
			continue;
		}
		if (dir->current_is_dir()) {
			r_folders.push_back(name);
		} else if (_is_wanted(dir, p_path, name)) {
			r_files.push_back(p_path.path_join(name));
		}
	}
}

bool FindInFilesSearch::_is_wanted(const Ref<DirAccess> &p_dir, const String &p_folder, const String &p_name) const {
	if (!extension_filter.has(p_name.get_extension())) {
		return false;
	}
	if (include_wildcards.is_empty() && exclude_wildcards.is_empty()) {
		return true;
	}
	const String path = p_folder.path_join(p_name);
	const bool case_sensitive = p_dir->is_case_sensitive(p_folder);
	if (find_in_files_rules::matches_any(exclude_wildcards, path, case_sensitive)) {
		return false;
	}
	return include_wildcards.is_empty() || find_in_files_rules::matches_any(include_wildcards, path, case_sensitive);
}

void FindInFilesSearch::_scan_file(const String &p_path) {
	Vector<String> lines;
	if (TextEditorBase *editor = find_in_files_open_editor(p_path)) {
		// A rename looks names up in the resource, so it needs the typed text.
		editor->apply_code();
		lines = editor->get_code_editor()->get_text_editor()->get_text().split("\n");
	} else {
		const Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
		RETURN_IF_MSG(f.is_null(), "Cannot open file from path '" + p_path + "'.");
		lines = f->get_as_text().split("\n");
	}

	int line_number = 0;
	for (const String &line : lines) {
		line_number++;
		find_in_files_rules::Match match;
		while (find_in_files_rules::find_match(line, query, match.end, match)) {
			emit_signal(CACHED_NAME("result_found"), p_path, line_number, match.begin, match.end, line);
		}
	}
}

void FindInFilesSearch::register_members() {
	ADD_SIGNAL(MethodInfo("result_found",
			PropertyInfo(Variant::STRING, "path"),
			PropertyInfo(Variant::INT, "line_number"),
			PropertyInfo(Variant::INT, "begin"),
			PropertyInfo(Variant::INT, "end"),
			PropertyInfo(Variant::STRING, "text")));

	ADD_SIGNAL(MethodInfo("finished"));
}
