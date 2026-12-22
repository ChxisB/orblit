/**************************************************************************/
/*  script_editor_rules.h                                                 */

#pragma once

#include "core/containers/list.h"
#include "core/string/ustring.h"

// Rules of the script editor that need no widget: how the flags of an external editor become arguments,
// and how repeated stretches are found in the tab history.
namespace ScriptEditorRules {

// Turns the flags of an external editor into arguments. Quotes keep a part together. {file} becomes the
// file and {project} the project folder. The flag is true when some argument held {file}.
List<String> expand_external_editor_flags(const String &in_flags, const String &in_file, const String &in_project_dir, bool *out_has_file_flag);

struct HistoryRepeat {
	int first = 0;
	int length = 0;
};

// Looks from the newest entry back for two equal blocks that follow each other. The caller says
// whether the entries at two indices are the same place.
template <typename SamePlace>
bool find_history_repeat(int in_count, SamePlace in_same_place, HistoryRepeat *out_repeat) {
	for (int block_end = in_count - 1; block_end >= 1; block_end--) {
		for (int length = 1; length <= (block_end + 1) / 2; length++) {
			const int second = block_end - length + 1;
			bool equal = true;
			for (int offset = 0; offset < length && equal; offset++) {
				equal = in_same_place(second - length + offset, second + offset);
			}
			if (equal) {
				out_repeat->first = second - length;
				out_repeat->length = length;
				return true;
			}
		}
	}
	return false;
}

// Where the current position lands after the block [first, first + length) leaves the history. A position
// inside the block moves to the entry that now stands where the block began.
int position_after_removal(int in_pos, int in_first, int in_length);

// Keeps a position inside the history, or -1 when the history is empty.
int clamp_history_position(int in_pos, int in_count);

} //namespace ScriptEditorRules
