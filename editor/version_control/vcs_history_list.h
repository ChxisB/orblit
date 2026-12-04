/**************************************************************************/
/*  vcs_history_list.h                                                    */

#pragma once

#include "editor/version_control/editor_vcs_interface.h"
#include "editor/version_control/vcs_rules.h"
#include "scene/ui/box_container.h"
#include "scene/ui/option_button.h"
#include "scene/ui/tree.h"

// The latest commits, one per row, and a choice of how many to show.
class VCSHistoryList final : public VBoxContainer {
	ORBLIT_CLASS(VCSHistoryList, VBoxContainer)

	OptionButton *size_select = nullptr;
	Tree *tree = nullptr;

	void _build_heading();
	[[nodiscard]] Dictionary _selected_details() const;

public:
	[[nodiscard]] OptionButton *page_size_select() const { return size_select; }
	[[nodiscard]] Tree *commits() const { return tree; }
	[[nodiscard]] int page_size() const;

	void clear();
	void add_commit(const EditorVCSInterface::Commit &in_commit);

	// Both read the selected row, so call them only while one is selected.
	[[nodiscard]] String selected_title() const;
	[[nodiscard]] vcs_rules::CommitHeader selected_header() const;

	VCSHistoryList();
};
