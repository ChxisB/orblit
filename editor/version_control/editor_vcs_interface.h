/**************************************************************************/
/*  editor_vcs_interface.h                                                */

#pragma once

#include "core/object/orblit_virtual.gen.h"
#include "core/string/ustring.h"
#include "core/variant/typed_array.h"

class EditorVCSInterface : public Object {
	ORBLIT_CLASS(EditorVCSInterface, Object)

public:
	enum ChangeType {
		CHANGE_TYPE_NEW = 0,
		CHANGE_TYPE_MODIFIED = 1,
		CHANGE_TYPE_RENAMED = 2,
		CHANGE_TYPE_DELETED = 3,
		CHANGE_TYPE_TYPECHANGE = 4,
		CHANGE_TYPE_UNMERGED = 5
	};

	enum TreeArea {
		TREE_AREA_COMMIT = 0,
		TREE_AREA_STAGED = 1,
		TREE_AREA_UNSTAGED = 2
	};

	struct DiffLine {
		int new_line_no;
		int old_line_no;
		String content;
		String status;

		String old_text;
		String new_text;
	};

	struct DiffHunk {
		int new_start;
		int old_start;
		int new_lines;
		int old_lines;
		List<DiffLine> diff_lines;
	};

	struct DiffFile {
		String new_file;
		String old_file;
		List<DiffHunk> diff_hunks;
	};

	struct Commit {
		String author;
		String msg;
		String id;
		int64_t unix_timestamp;
		int64_t offset_minutes;
	};

	struct StatusFile {
		TreeArea area;
		ChangeType change_type;
		String file_path;
	};

protected:
	static EditorVCSInterface *singleton;

	static void register_members();

	DiffLine _convert_diff_line(const Dictionary &in_diff_line);
	DiffHunk _convert_diff_hunk(const Dictionary &in_diff_hunk);
	DiffFile _convert_diff_file(const Dictionary &in_diff_file);
	Commit _convert_commit(const Dictionary &in_commit);
	StatusFile _convert_status_file(const Dictionary &in_status_file);

	// Proxy endpoints for extensions to implement
	ORBLIT_VIRTUAL1R_REQUIRED(bool, _initialize, String);
	ORBLIT_VIRTUAL5_REQUIRED(_set_credentials, String, String, String, String, String);
	ORBLIT_VIRTUAL0R_REQUIRED(TypedArray<Dictionary>, _get_modified_files_data);
	ORBLIT_VIRTUAL1_REQUIRED(_stage_file, String);
	ORBLIT_VIRTUAL1_REQUIRED(_unstage_file, String);
	ORBLIT_VIRTUAL1_REQUIRED(_discard_file, String);
	ORBLIT_VIRTUAL2(_commit, String, bool);
	ORBLIT_VIRTUAL0R(bool, _allow_amends);
	ORBLIT_VIRTUAL2R_REQUIRED(TypedArray<Dictionary>, _get_diff, String, int);
	ORBLIT_VIRTUAL0R_REQUIRED(bool, _shut_down);
	ORBLIT_VIRTUAL0R_REQUIRED(String, _get_vcs_name);
	ORBLIT_VIRTUAL1R_REQUIRED(TypedArray<Dictionary>, _get_previous_commits, int);
	ORBLIT_VIRTUAL0R_REQUIRED(TypedArray<String>, _get_branch_list);
	ORBLIT_VIRTUAL0R_REQUIRED(TypedArray<String>, _get_remotes);
	ORBLIT_VIRTUAL1_REQUIRED(_create_branch, String);
	ORBLIT_VIRTUAL1_REQUIRED(_remove_branch, String);
	ORBLIT_VIRTUAL2_REQUIRED(_create_remote, String, String);
	ORBLIT_VIRTUAL1_REQUIRED(_remove_remote, String);
	ORBLIT_VIRTUAL0R_REQUIRED(String, _get_current_branch_name);
	ORBLIT_VIRTUAL1R_REQUIRED(bool, _checkout_branch, String);
	ORBLIT_VIRTUAL1_REQUIRED(_pull, String);
	ORBLIT_VIRTUAL2_REQUIRED(_push, String, bool);
	ORBLIT_VIRTUAL1_REQUIRED(_fetch, String);
	ORBLIT_VIRTUAL2R_REQUIRED(TypedArray<Dictionary>, _get_line_diff, String, String);

public:
	static EditorVCSInterface *get_singleton();
	static void set_singleton(EditorVCSInterface *in_singleton);

	enum class VCSMetadata {
		NONE,
		GIT,
	};
	static void create_vcs_metadata_files(VCSMetadata in_vcs_metadata_type, String &in_dir_arg);
	// Runs `git init` in the folder.
	static void start_git_repository(const String &in_dir_arg);

	// Proxies to the editor for use
	bool initialize(const String &in_project_path);
	void set_credentials(const String &in_username, const String &in_password, const String &in_ssh_public_key_path, const String &in_ssh_private_key_path, const String &in_ssh_passphrase);
	List<StatusFile> get_modified_files_data();
	void stage_file(const String &in_file_path);
	void unstage_file(const String &in_file_path);
	void discard_file(const String &in_file_path);
	void commit(const String &in_msg_arg, bool in_amend);
	bool allow_amends();
	List<DiffFile> get_diff(const String &in_identifier, TreeArea in_area);
	bool shut_down();
	String get_vcs_name();
	List<Commit> get_previous_commits(int in_max_commits);
	List<String> get_branch_list();
	List<String> get_remotes();
	void create_branch(const String &in_branch_name);
	void remove_branch(const String &in_branch_name);
	void create_remote(const String &in_remote_name, const String &in_remote_url);
	void remove_remote(const String &in_remote_name);
	String get_current_branch_name();
	bool checkout_branch(const String &in_branch_name);
	void pull(const String &in_remote);
	void push(const String &in_remote, bool in_force);
	void fetch(const String &in_remote);
	List<DiffHunk> get_line_diff(const String &in_file_path, const String &in_text);

	// Helper functions to create and convert Dictionary into data structures
	Dictionary create_diff_line(int in_new_line_no, int in_old_line_no, const String &in_content_arg, const String &in_status);
	Dictionary create_diff_hunk(int in_old_start, int in_new_start, int in_old_lines, int in_new_lines);
	Dictionary create_diff_file(const String &in_new_file, const String &in_old_file);
	Dictionary create_commit(const String &in_msg_arg, const String &in_author, const String &in_id_arg, int64_t in_unix_timestamp, int64_t in_offset_minutes);
	Dictionary create_status_file(const String &in_file_path, ChangeType in_change, TreeArea in_area);
	Dictionary add_line_diffs_into_diff_hunk(Dictionary in_diff_hunk, TypedArray<Dictionary> in_line_diffs);
	Dictionary add_diff_hunks_into_diff_file(Dictionary in_diff_file, TypedArray<Dictionary> in_diff_hunks);

	void popup_error(const String &in_msg_arg);
};

DECLARE_VARIANT_ENUM(EditorVCSInterface::ChangeType);
DECLARE_VARIANT_ENUM(EditorVCSInterface::TreeArea);
