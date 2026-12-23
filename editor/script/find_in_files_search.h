/**************************************************************************/
/*  find_in_files_search.h                                                */

#pragma once

#include "core/containers/local_vector.h"
#include "editor/script/find_in_files_rules.h"
#include "scene/stage/entity.h"

class DirAccess;
class TextEditorBase;

// The text editor that has the file open, if any. Its text is newer than the file.
[[nodiscard]] TextEditorBase *find_in_files_open_editor(const String &p_path);

// Walks the project a few milliseconds a frame and reports each match.
class FindInFilesSearch : public Entity {
	ORBLIT_CLASS(FindInFilesSearch, Entity);

	find_in_files_rules::Query query;
	String include_filter;
	String exclude_filter;
	HashSet<String> extension_filter;
	String root_dir;
	EditorLanguage::LookupResult symbol_rename;

	HashSet<String> include_wildcards;
	HashSet<String> exclude_wildcards;
	// Folders are all listed before any file is read, so progress is known.
	LocalVector<String> pending_folders;
	Vector<String> files_to_scan;
	int total_files = 0;

	void _search_for_a_slice();
	void _step();
	void _scan_next_folder();
	void _scan_next_file();
	void _finish();
	void _list_folder(const String &p_path, PackedStringArray &r_folders, PackedStringArray &r_files) const;
	bool _is_wanted(const Ref<DirAccess> &p_dir, const String &p_folder, const String &p_name) const;
	void _scan_file(const String &p_path);

protected:
	void _notification(int p_what);
	static void register_members();

public:
	// Takes over what to look for and where, not the symbol being renamed.
	void copy_from(const FindInFilesSearch *p_other);

	void set_search_text(const String &p_pattern) { query.pattern = p_pattern; }
	void set_whole_words(bool p_whole_words) { query.whole_words = p_whole_words; }
	void set_match_case(bool p_match_case) { query.match_case = p_match_case; }
	void set_filter(const HashSet<String> &p_extensions) { extension_filter = p_extensions; }
	void set_includes(const String &p_filter) { include_filter = p_filter; }
	void set_excludes(const String &p_filter) { exclude_filter = p_filter; }
	void set_folder(const String &p_folder) { root_dir = p_folder; }

	[[nodiscard]] const find_in_files_rules::Query &get_query() const { return query; }
	[[nodiscard]] String get_search_text() const { return query.pattern; }
	[[nodiscard]] bool is_whole_words() const { return query.whole_words; }
	[[nodiscard]] bool is_match_case() const { return query.match_case; }
	[[nodiscard]] const HashSet<String> &get_filter() const { return extension_filter; }
	[[nodiscard]] String get_includes() const { return include_filter; }
	[[nodiscard]] String get_excludes() const { return exclude_filter; }
	[[nodiscard]] String get_folder() const { return root_dir; }
	[[nodiscard]] bool is_rename_mode() const { return !symbol_rename.script_path.is_empty(); }

	// Sets the search up to find every use of a symbol in scripts of one kind.
	void prepare_rename(const String &p_symbol, const EditorLanguage::LookupResult &p_lookup, const String &p_extension);

	void start();
	void stop();

	[[nodiscard]] float get_progress() const;
};
