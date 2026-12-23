/**************************************************************************/
/*  vcs_diff_view.h                                                       */

#pragma once

#include "editor/version_control/vcs_diff_render.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"

// The contents of the Version Control dock: the diff of one file or commit,
// shown split or unified.
class VCSDiffView final : public VBoxContainer {
	ORBLIT_CLASS(VCSDiffView, VBoxContainer)

	Label *title = nullptr;
	OptionButton *view_select = nullptr;
	RichTextLabel *text = nullptr;

	// Copies of what is shown, so the view can be redrawn in the other shape.
	List<EditorVCSInterface::DiffFile> files;
	// The commit list may have lost its selection by the time of a redraw.
	vcs_rules::CommitHeader header;
	bool has_header = false;

	void _build_heading();
	void _redraw();

public:
	void show_changes(const String &in_title, const List<EditorVCSInterface::DiffFile> &in_files);
	void show_commit(const String &in_title, const vcs_rules::CommitHeader &in_header, const List<EditorVCSInterface::DiffFile> &in_files);
	void clear();

	VCSDiffView();
};
