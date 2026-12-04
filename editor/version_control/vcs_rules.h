/**************************************************************************/
/*  vcs_rules.h                                                           */

#pragma once

#include "core/containers/local_vector.h"
#include "editor/version_control/editor_vcs_interface.h"

// The text and pairing rules of the version control docks. They need no UI, so
// they are tested on their own.
namespace vcs_rules {

// The first line of a commit message.
[[nodiscard]] String summary_of(const String &in_message);
// Everything after the first line, without the blank lines around it.
[[nodiscard]] String body_of(const String &in_message);
// The local time of a commit followed by its offset from UTC.
[[nodiscard]] String date_string(int64_t in_unix_timestamp, int64_t in_offset_minutes);
[[nodiscard]] String commit_tab_title(int in_change_count);
// Puts a removed line and the line that replaced it on one row of the split
// view, with the old text on the left and the new text on the right.
[[nodiscard]] LocalVector<EditorVCSInterface::DiffLine> pair_diff_lines(const List<EditorVCSInterface::DiffLine> &in_lines);

struct Credentials {
	String username;
	String password;
	String public_key_path;
	String private_key_path;
	String passphrase;

	// Blank paths and names count as empty, but spaces can be a password.
	[[nodiscard]] bool is_blank() const;
};

// What the diff view prints above the files of one commit.
struct CommitHeader {
	String id;
	String author;
	String date;
	String subtitle;
};

} // namespace vcs_rules
