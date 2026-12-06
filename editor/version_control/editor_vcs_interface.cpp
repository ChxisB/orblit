/**************************************************************************/
/*  editor_vcs_interface.cpp                                              */

#include "editor_vcs_interface.h"

#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/editor_node.h"

EditorVCSInterface *EditorVCSInterface::singleton = nullptr;

void EditorVCSInterface::popup_error(const String &in_msg_arg) {
	// TRANSLATORS: %s refers to the name of a version control system (e.g. "Git").
	EditorNode::get_singleton()->show_warning(in_msg_arg.strip_edges(), vformat(TTR("%s Error"), get_vcs_name()));
}

bool EditorVCSInterface::initialize(const String &in_project_path) {
	bool result = false;
	ORBLIT_VIRTUAL_CALL(_initialize, in_project_path, result);
	return result;
}

void EditorVCSInterface::set_credentials(const String &in_username, const String &in_password, const String &in_ssh_public_key, const String &in_ssh_private_key, const String &in_ssh_passphrase) {
	ORBLIT_VIRTUAL_CALL(_set_credentials, in_username, in_password, in_ssh_public_key, in_ssh_private_key, in_ssh_passphrase);
}

List<String> EditorVCSInterface::get_remotes() {
	TypedArray<String> result;
	if (!ORBLIT_VIRTUAL_CALL(_get_remotes, result)) {
		return {};
	}

	List<String> remotes;
	for (int i = 0; i < result.size(); i++) {
		remotes.push_back(result[i]);
	}
	return remotes;
}

List<EditorVCSInterface::StatusFile> EditorVCSInterface::get_modified_files_data() {
	TypedArray<Dictionary> result;
	if (!ORBLIT_VIRTUAL_CALL(_get_modified_files_data, result)) {
		return {};
	}

	List<EditorVCSInterface::StatusFile> status_files;
	for (int i = 0; i < result.size(); i++) {
		status_files.push_back(_convert_status_file(result[i]));
	}
	return status_files;
}

void EditorVCSInterface::stage_file(const String &in_file_path) {
	ORBLIT_VIRTUAL_CALL(_stage_file, in_file_path);
}

void EditorVCSInterface::unstage_file(const String &in_file_path) {
	ORBLIT_VIRTUAL_CALL(_unstage_file, in_file_path);
}

void EditorVCSInterface::discard_file(const String &in_file_path) {
	ORBLIT_VIRTUAL_CALL(_discard_file, in_file_path);
}

void EditorVCSInterface::commit(const String &in_msg_arg, bool in_amend) {
	if (ORBLIT_VIRTUAL_CALL(_commit, in_msg_arg, in_amend)) {
		return;
	}

	PRINT_ERROR_ONCE("Required virtual method " + get_class() + "::_commit must be overridden before calling.");
}

bool EditorVCSInterface::allow_amends() {
	bool result = false;
	ORBLIT_VIRTUAL_CALL(_allow_amends, result);
	return result;
}

List<EditorVCSInterface::DiffFile> EditorVCSInterface::get_diff(const String &in_identifier, TreeArea in_area) {
	TypedArray<Dictionary> result;
	if (!ORBLIT_VIRTUAL_CALL(_get_diff, in_identifier, int(in_area), result)) {
		return {};
	}

	List<DiffFile> diff_files;
	for (int i = 0; i < result.size(); i++) {
		diff_files.push_back(_convert_diff_file(result[i]));
	}
	return diff_files;
}

List<EditorVCSInterface::Commit> EditorVCSInterface::get_previous_commits(int in_max_commits) {
	TypedArray<Dictionary> result;
	if (!ORBLIT_VIRTUAL_CALL(_get_previous_commits, in_max_commits, result)) {
		return {};
	}

	List<EditorVCSInterface::Commit> commits;
	for (int i = 0; i < result.size(); i++) {
		commits.push_back(_convert_commit(result[i]));
	}
	return commits;
}

List<String> EditorVCSInterface::get_branch_list() {
	TypedArray<String> result;
	if (!ORBLIT_VIRTUAL_CALL(_get_branch_list, result)) {
		return {};
	}

	List<String> branch_list;
	for (int i = 0; i < result.size(); i++) {
		branch_list.push_back(result[i]);
	}
	return branch_list;
}

void EditorVCSInterface::create_branch(const String &in_branch_name) {
	ORBLIT_VIRTUAL_CALL(_create_branch, in_branch_name);
}

void EditorVCSInterface::create_remote(const String &in_remote_name, const String &in_remote_url) {
	ORBLIT_VIRTUAL_CALL(_create_remote, in_remote_name, in_remote_url);
}

void EditorVCSInterface::remove_branch(const String &in_branch_name) {
	ORBLIT_VIRTUAL_CALL(_remove_branch, in_branch_name);
}

void EditorVCSInterface::remove_remote(const String &in_remote_name) {
	ORBLIT_VIRTUAL_CALL(_remove_remote, in_remote_name);
}

String EditorVCSInterface::get_current_branch_name() {
	String result;
	ORBLIT_VIRTUAL_CALL(_get_current_branch_name, result);
	return result;
}

bool EditorVCSInterface::checkout_branch(const String &in_branch_name) {
	bool result = false;
	ORBLIT_VIRTUAL_CALL(_checkout_branch, in_branch_name, result);
	return result;
}

void EditorVCSInterface::pull(const String &in_remote) {
	ORBLIT_VIRTUAL_CALL(_pull, in_remote);
}

void EditorVCSInterface::push(const String &in_remote, bool in_force) {
	ORBLIT_VIRTUAL_CALL(_push, in_remote, in_force);
}

void EditorVCSInterface::fetch(const String &in_remote) {
	ORBLIT_VIRTUAL_CALL(_fetch, in_remote);
}

List<EditorVCSInterface::DiffHunk> EditorVCSInterface::get_line_diff(const String &in_file_path, const String &in_text) {
	TypedArray<Dictionary> result;
	if (!ORBLIT_VIRTUAL_CALL(_get_line_diff, in_file_path, in_text, result)) {
		return {};
	}

	List<DiffHunk> diff_hunks;
	for (int i = 0; i < result.size(); i++) {
		diff_hunks.push_back(_convert_diff_hunk(result[i]));
	}
	return diff_hunks;
}

bool EditorVCSInterface::shut_down() {
	bool result = false;
	ORBLIT_VIRTUAL_CALL(_shut_down, result);
	return result;
}

String EditorVCSInterface::get_vcs_name() {
	String result;
	ORBLIT_VIRTUAL_CALL(_get_vcs_name, result);
	return result;
}

Dictionary EditorVCSInterface::create_diff_line(int in_new_line_no, int in_old_line_no, const String &in_content_arg, const String &in_status) {
	Dictionary diff_line;
	diff_line["new_line_no"] = in_new_line_no;
	diff_line["old_line_no"] = in_old_line_no;
	diff_line["content"] = in_content_arg;
	diff_line["status"] = in_status;

	return diff_line;
}

Dictionary EditorVCSInterface::create_diff_hunk(int in_old_start, int in_new_start, int in_old_lines, int in_new_lines) {
	Dictionary diff_hunk;
	diff_hunk["new_lines"] = in_new_lines;
	diff_hunk["old_lines"] = in_old_lines;
	diff_hunk["new_start"] = in_new_start;
	diff_hunk["old_start"] = in_old_start;
	diff_hunk["diff_lines"] = TypedArray<Dictionary>();
	return diff_hunk;
}

Dictionary EditorVCSInterface::add_line_diffs_into_diff_hunk(Dictionary in_diff_hunk, TypedArray<Dictionary> in_line_diffs) {
	in_diff_hunk["diff_lines"] = in_line_diffs;
	return in_diff_hunk;
}

Dictionary EditorVCSInterface::create_diff_file(const String &in_new_file, const String &in_old_file) {
	Dictionary file_diff;
	file_diff["new_file"] = in_new_file;
	file_diff["old_file"] = in_old_file;
	file_diff["diff_hunks"] = TypedArray<Dictionary>();
	return file_diff;
}

Dictionary EditorVCSInterface::create_commit(const String &in_msg_arg, const String &in_author, const String &in_id_arg, int64_t in_unix_timestamp, int64_t in_offset_minutes) {
	Dictionary commit_info;
	commit_info["message"] = in_msg_arg;
	commit_info["author"] = in_author;
	commit_info["unix_timestamp"] = in_unix_timestamp;
	commit_info["offset_minutes"] = in_offset_minutes;
	commit_info["id"] = in_id_arg;
	return commit_info;
}

Dictionary EditorVCSInterface::add_diff_hunks_into_diff_file(Dictionary in_diff_file, TypedArray<Dictionary> in_diff_hunks) {
	in_diff_file["diff_hunks"] = in_diff_hunks;
	return in_diff_file;
}

Dictionary EditorVCSInterface::create_status_file(const String &in_file_path, ChangeType in_change, TreeArea in_area) {
	Dictionary sf;
	sf["file_path"] = in_file_path;
	sf["change_type"] = in_change;
	sf["area"] = in_area;
	return sf;
}

EditorVCSInterface::DiffLine EditorVCSInterface::_convert_diff_line(const Dictionary &in_diff_line) {
	DiffLine d;
	d.new_line_no = in_diff_line["new_line_no"];
	d.old_line_no = in_diff_line["old_line_no"];
	d.content = in_diff_line["content"];
	d.status = in_diff_line["status"];
	return d;
}

EditorVCSInterface::DiffHunk EditorVCSInterface::_convert_diff_hunk(const Dictionary &in_diff_hunk) {
	DiffHunk dh;
	dh.new_lines = in_diff_hunk["new_lines"];
	dh.old_lines = in_diff_hunk["old_lines"];
	dh.new_start = in_diff_hunk["new_start"];
	dh.old_start = in_diff_hunk["old_start"];
	TypedArray<Dictionary> diff_lines = in_diff_hunk["diff_lines"];
	for (int i = 0; i < diff_lines.size(); i++) {
		DiffLine dl = _convert_diff_line(diff_lines[i]);
		dh.diff_lines.push_back(dl);
	}
	return dh;
}

EditorVCSInterface::DiffFile EditorVCSInterface::_convert_diff_file(const Dictionary &in_diff_file) {
	DiffFile df;
	df.new_file = in_diff_file["new_file"];
	df.old_file = in_diff_file["old_file"];
	TypedArray<Dictionary> diff_hunks = in_diff_file["diff_hunks"];
	for (int i = 0; i < diff_hunks.size(); i++) {
		DiffHunk dh = _convert_diff_hunk(diff_hunks[i]);
		df.diff_hunks.push_back(dh);
	}
	return df;
}

EditorVCSInterface::Commit EditorVCSInterface::_convert_commit(const Dictionary &in_commit) {
	EditorVCSInterface::Commit c;
	c.msg = in_commit["message"];
	c.author = in_commit["author"];
	c.unix_timestamp = in_commit["unix_timestamp"];
	c.offset_minutes = in_commit["offset_minutes"];
	c.id = in_commit["id"];
	return c;
}

EditorVCSInterface::StatusFile EditorVCSInterface::_convert_status_file(const Dictionary &in_status_file) {
	StatusFile sf;
	sf.file_path = in_status_file["file_path"];
	sf.change_type = (ChangeType)(int)in_status_file["change_type"];
	sf.area = (TreeArea)(int)in_status_file["area"];
	return sf;
}

void EditorVCSInterface::register_members() {
	// Proxy end points that implement the VCS specific operations that the editor demands.
	ORBLIT_VIRTUAL_BIND(_initialize, "project_path");
	ORBLIT_VIRTUAL_BIND(_set_credentials, "username", "password", "ssh_public_key_path", "ssh_private_key_path", "ssh_passphrase");
	ORBLIT_VIRTUAL_BIND(_get_modified_files_data);
	ORBLIT_VIRTUAL_BIND(_stage_file, "file_path");
	ORBLIT_VIRTUAL_BIND(_unstage_file, "file_path");
	ORBLIT_VIRTUAL_BIND(_discard_file, "file_path");
	ORBLIT_VIRTUAL_BIND(_commit, "msg", "amend");
	ORBLIT_VIRTUAL_BIND(_allow_amends);
	ORBLIT_VIRTUAL_BIND(_get_diff, "identifier", "area");
	ORBLIT_VIRTUAL_BIND(_shut_down);
	ORBLIT_VIRTUAL_BIND(_get_vcs_name);
	ORBLIT_VIRTUAL_BIND(_get_previous_commits, "max_commits");
	ORBLIT_VIRTUAL_BIND(_get_branch_list);
	ORBLIT_VIRTUAL_BIND(_get_remotes);
	ORBLIT_VIRTUAL_BIND(_create_branch, "branch_name");
	ORBLIT_VIRTUAL_BIND(_remove_branch, "branch_name");
	ORBLIT_VIRTUAL_BIND(_create_remote, "remote_name", "remote_url");
	ORBLIT_VIRTUAL_BIND(_remove_remote, "remote_name");
	ORBLIT_VIRTUAL_BIND(_get_current_branch_name);
	ORBLIT_VIRTUAL_BIND(_checkout_branch, "branch_name");
	ORBLIT_VIRTUAL_BIND(_pull, "remote");
	ORBLIT_VIRTUAL_BIND(_push, "remote", "force");
	ORBLIT_VIRTUAL_BIND(_fetch, "remote");
	ORBLIT_VIRTUAL_BIND(_get_line_diff, "file_path", "text");

	ClassRegistry::bind_method(D_METHOD("create_diff_line", "new_line_no", "old_line_no", "content", "status"), &EditorVCSInterface::create_diff_line);
	ClassRegistry::bind_method(D_METHOD("create_diff_hunk", "old_start", "new_start", "old_lines", "new_lines"), &EditorVCSInterface::create_diff_hunk);
	ClassRegistry::bind_method(D_METHOD("create_diff_file", "new_file", "old_file"), &EditorVCSInterface::create_diff_file);
	ClassRegistry::bind_method(D_METHOD("create_commit", "msg", "author", "id", "unix_timestamp", "offset_minutes"), &EditorVCSInterface::create_commit);
	ClassRegistry::bind_method(D_METHOD("create_status_file", "file_path", "change_type", "area"), &EditorVCSInterface::create_status_file);
	ClassRegistry::bind_method(D_METHOD("add_diff_hunks_into_diff_file", "diff_file", "diff_hunks"), &EditorVCSInterface::add_diff_hunks_into_diff_file);
	ClassRegistry::bind_method(D_METHOD("add_line_diffs_into_diff_hunk", "diff_hunk", "line_diffs"), &EditorVCSInterface::add_line_diffs_into_diff_hunk);
	ClassRegistry::bind_method(D_METHOD("popup_error", "msg"), &EditorVCSInterface::popup_error);

	BIND_ENUM_VALUE(CHANGE_TYPE_NEW);
	BIND_ENUM_VALUE(CHANGE_TYPE_MODIFIED);
	BIND_ENUM_VALUE(CHANGE_TYPE_RENAMED);
	BIND_ENUM_VALUE(CHANGE_TYPE_DELETED);
	BIND_ENUM_VALUE(CHANGE_TYPE_TYPECHANGE);
	BIND_ENUM_VALUE(CHANGE_TYPE_UNMERGED);

	BIND_ENUM_VALUE(TREE_AREA_COMMIT);
	BIND_ENUM_VALUE(TREE_AREA_STAGED);
	BIND_ENUM_VALUE(TREE_AREA_UNSTAGED);
}

EditorVCSInterface *EditorVCSInterface::get_singleton() {
	return singleton;
}

void EditorVCSInterface::set_singleton(EditorVCSInterface *in_singleton) {
	singleton = in_singleton;
}

void EditorVCSInterface::create_vcs_metadata_files(VCSMetadata in_vcs_metadata_type, String &in_dir_arg) {
	if (in_vcs_metadata_type == VCSMetadata::GIT) {
		Ref<FileAccess> f = FileAccess::open(in_dir_arg.path_join(".gitignore"), FileAccess::WRITE);
		if (f.is_null()) {
			RETURN_AFTER_ERROR_MSG("Couldn't create .gitignore in project path.");
		} else {
			f->store_line("# Orblit 4+ specific ignores");
			f->store_line(".orblit/");
			f->store_line("/android/");
		}
		f = FileAccess::open(in_dir_arg.path_join(".gitattributes"), FileAccess::WRITE);
		if (f.is_null()) {
			RETURN_AFTER_ERROR_MSG("Couldn't create .gitattributes in project path.");
		} else {
			f->store_line("# Normalize EOL for all files that Git considers text files.");
			f->store_line("* text=auto eol=lf");
		}
	}
}

void EditorVCSInterface::start_git_repository(const String &in_dir_arg) {
	List<String> args;
	args.push_back("-C");
	args.push_back(in_dir_arg);
	args.push_back("init");
	args.push_back("--quiet");
	String output;
	int exit_code = -1;
	// A missing Git must not stop project creation, so this only warns.
	const Error err = OS::get_singleton()->execute("git", args, &output, &exit_code, true);
	if (err != OK || exit_code != 0) {
		PRINT_WARNING(vformat("Could not start a Git repository in %s. Install Git, or run git init there. %s", in_dir_arg, output.strip_edges()));
	}
}
