/**************************************************************************/
/*  vcs_diff_view.cpp                                                     */

#include "vcs_diff_view.h"

#include "core/object/callable_mp.h"
#include "editor/version_control/vcs_widgets.h"
#include "scene/scene_string_names.h"

VCSDiffView::VCSDiffView() {
	_build_heading();

	text = heap_new(RichTextLabel);
	text->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	text->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	text->set_use_bbcode(true);
	text->set_selection_enabled(true);
	text->set_context_menu_enabled(true);
	add_child(text);
}

void VCSDiffView::_build_heading() {
	HBoxContainer *heading = vcs_widgets::add_row(this);
	heading->set_tooltip_text(TTR("View file diffs before committing them to the latest version"));

	title = vcs_widgets::add_caption(heading, "");
	title->set_focus_mode(Control::FOCUS_ACCESSIBILITY);

	Label *view_label = heap_new(Label);
	view_label->set_text(TTR("View:"));
	heading->add_child(view_label);

	view_select = heap_new(OptionButton);
	view_select->set_accessibility_name(TTRC("View:"));
	view_select->add_item(TTR("Split"), vcs_diff_render::DIFF_VIEW_TYPE_SPLIT);
	view_select->add_item(TTR("Unified"), vcs_diff_render::DIFF_VIEW_TYPE_UNIFIED);
	view_select->connect(SCENE_NAME(item_selected), member_callable(this, &VCSDiffView::_redraw).unbind(1));
	heading->add_child(view_select);
}

void VCSDiffView::_redraw() {
	const vcs_diff_render::ViewType view = vcs_diff_render::ViewType(view_select->get_selected());

	text->clear();
	if (has_header) {
		vcs_diff_render::draw_commit_header(text, header);
	}
	for (const EditorVCSInterface::DiffFile &file : files) {
		vcs_diff_render::draw_file(text, file, view);
	}
}

void VCSDiffView::show_changes(const String &in_title, const List<EditorVCSInterface::DiffFile> &in_files) {
	has_header = false;
	title->set_text(in_title);
	files = in_files;
	_redraw();
}

void VCSDiffView::show_commit(const String &in_title, const vcs_rules::CommitHeader &in_header, const List<EditorVCSInterface::DiffFile> &in_files) {
	header = in_header;
	has_header = true;
	title->set_text(in_title);
	files = in_files;
	_redraw();
}

void VCSDiffView::clear() {
	text->clear();
	files.clear();
	title->set_text("");
	has_header = false;
}
