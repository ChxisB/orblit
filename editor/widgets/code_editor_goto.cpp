/**************************************************************************/
/*  code_editor_goto.cpp                                                  */

#include "core/object/callable_mp.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/code_editor.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

void GotoLinePopup::popup_find_line(CodeTextEditor *in_text_editor) {
	text_editor = in_text_editor;
	original_state = text_editor->get_navigation_state();

	// The user interface counts lines from 1, the TextEdit from 0.
	const int shown_line = text_editor->get_text_editor()->get_caret_line() + 1;
	line_input->set_text(itos(shown_line));
	// From here on the editor shows the line that is typed as a preview.
	text_editor->set_preview_navigation_change(true);

	// The popup hangs from the top edge of the editor, in the middle.
	const Rect2i parent_rect = text_editor->get_global_rect();
	const int middle = parent_rect.get_center().x - get_contents_minimum_size().x / 2.0;
	popup_on_parent(Rect2i(Point2i(middle, parent_rect.position.y), Size2()));
	reset_size();
	line_input->grab_focus();
}

void GotoLinePopup::_goto_line() {
	CodeEditorRules::GotoTarget target;
	const int line_count = text_editor->get_text_editor()->get_line_count();
	if (!CodeEditorRules::parse_goto_target(line_input->get_text(), line_count, target)) {
		return;
	}
	text_editor->goto_line_centered(target.line, target.column);
}

void GotoLinePopup::_submit() {
	ScriptEditorNavigationMarker *marker = ScriptEditorNavigationMarker::get_singleton();
	marker->locate_begin();
	_goto_line();
	marker->locate_end();
	hide();
}

void GotoLinePopup::_notification(int in_what) {
	if (in_what != NOTIFICATION_VISIBILITY_CHANGED || is_visible()) {
		return;
	}
	text_editor->set_preview_navigation_change(false);
	text_editor->get_text_editor()->grab_focus();
}

void GotoLinePopup::_input_from_window(const Ref<InputEvent> &in_event) {
	if (in_event->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		// Escape puts the editor back where the popup found it.
		text_editor->set_edit_state(original_state);
	}
	PopupPanel::_input_from_window(in_event);
}

GotoLinePopup::GotoLinePopup() {
	set_title(TTRC("Go to Line"));

	// The column fills the popup and keeps the same space from every edge.
	VBoxContainer *column = heap_new(VBoxContainer);
	const real_t gap = 8 * EDSCALE;
	for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
		const bool far_side = side == SIDE_RIGHT || side == SIDE_BOTTOM;
		column->set_anchor_and_offset(side, far_side ? Control::ANCHOR_END : Control::ANCHOR_BEGIN, far_side ? -gap : gap);
	}
	add_child(column);

	Label *caption = heap_new(Label);
	caption->set_text(TTRC("Line Number:"));
	column->add_child(caption);

	line_input = heap_new(LineEdit);
	line_input->set_custom_minimum_size(Size2(100, 0) * EDSCALE);
	line_input->set_emoji_menu_enabled(false);
	line_input->set_select_all_on_focus(true);
	line_input->set_accessibility_name(TTRC("Line Number:"));
	line_input->connect(SCENE_NAME(text_changed), member_callable(this, &GotoLinePopup::_goto_line).unbind(1));
	line_input->connect(SCENE_NAME(text_submitted), member_callable(this, &GotoLinePopup::_submit).unbind(1));
	column->add_child(line_input);
}
