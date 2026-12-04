/**************************************************************************/
/*  vcs_diff_render.h                                                     */

#pragma once

#include "editor/version_control/editor_vcs_interface.h"
#include "editor/version_control/vcs_rules.h"
#include "scene/ui/rich_text_label.h"

// Writes diffs into a rich text label in the editor's colors and fonts.
namespace vcs_diff_render {

enum ViewType {
	DIFF_VIEW_TYPE_SPLIT = 0,
	DIFF_VIEW_TYPE_UNIFIED = 1,
};

void draw_commit_header(RichTextLabel *in_out, const vcs_rules::CommitHeader &in_header);
// The file name, then each hunk as a table of the chosen shape.
void draw_file(RichTextLabel *in_out, const EditorVCSInterface::DiffFile &in_file, ViewType in_view);

} // namespace vcs_diff_render
