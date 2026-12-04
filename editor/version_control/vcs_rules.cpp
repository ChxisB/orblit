/**************************************************************************/
/*  vcs_rules.cpp                                                         */

#include "vcs_rules.h"

#include "core/os/time.h"

namespace vcs_rules {

String summary_of(const String &in_message) {
	return in_message.substr(0, in_message.find_char('\n'));
}

String body_of(const String &in_message) {
	// A message of one line has no break, and substr then returns nothing.
	return in_message.substr(in_message.find_char('\n')).strip_edges();
}

String date_string(int64_t in_unix_timestamp, int64_t in_offset_minutes) {
	const int64_t local_seconds = in_unix_timestamp + in_offset_minutes * 60;
	const Time *time = Time::get_singleton();
	return vformat("%s %s", time->get_datetime_string_from_unix_time(local_seconds, true), time->get_offset_string_from_offset_minutes(in_offset_minutes));
}

String commit_tab_title(int in_change_count) {
	const String title = TTR("Commit");
	if (in_change_count <= 0) {
		return title;
	}
	return title + " (" + itos(in_change_count) + ")";
}

namespace {

// Collects the rows of the split view. Removed lines wait, in order, for the
// added lines that replace them.
class SplitRows {
	LocalVector<EditorVCSInterface::DiffLine> &rows;
	// Every row from here on is a removed line that still has no partner.
	uint32_t first_unpaired = 0;

	void _append(const EditorVCSInterface::DiffLine &in_line, const String &in_old_text, const String &in_new_text) {
		EditorVCSInterface::DiffLine row = in_line;
		row.old_text = in_old_text;
		row.new_text = in_new_text;
		rows.push_back(row);
		if (row.new_line_no != -1) {
			first_unpaired = rows.size();
		}
	}

	void _add_new_side(const EditorVCSInterface::DiffLine &in_line, const String &in_text) {
		if (first_unpaired == rows.size()) {
			_append(in_line, "", in_text);
			return;
		}
		EditorVCSInterface::DiffLine &row = rows[first_unpaired++];
		row.new_text = in_text;
		row.new_line_no = in_line.new_line_no;
	}

public:
	explicit SplitRows(LocalVector<EditorVCSInterface::DiffLine> &out_rows) :
			rows(out_rows) {}

	void add(const EditorVCSInterface::DiffLine &in_line) {
		const String text = in_line.content.strip_edges(false, true);
		if (in_line.new_line_no >= 0 && in_line.old_line_no >= 0) {
			_append(in_line, text, text);
		} else if (in_line.new_line_no == -1) {
			_append(in_line, text, "");
		} else if (in_line.old_line_no == -1) {
			_add_new_side(in_line, text);
		}
	}
};

} // namespace

LocalVector<EditorVCSInterface::DiffLine> pair_diff_lines(const List<EditorVCSInterface::DiffLine> &in_lines) {
	LocalVector<EditorVCSInterface::DiffLine> rows;
	SplitRows split(rows);
	for (const EditorVCSInterface::DiffLine &line : in_lines) {
		split.add(line);
	}
	return rows;
}

bool Credentials::is_blank() const {
	return username.strip_edges().is_empty() && password.is_empty() && public_key_path.strip_edges().is_empty() && private_key_path.strip_edges().is_empty() && passphrase.is_empty();
}

} // namespace vcs_rules
