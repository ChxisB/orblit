/**************************************************************************/
/*  rich_text_label_construct.cpp                                         */

#include "core/object/callable_mp.h"
#include "scene/stage/timer.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_bar.h"

/* The root frame is the top of the item tree. It starts with one empty
 * paragraph and nothing to lay out yet. */
void RichTextLabel::_create_main_frame() {
	main = heap_new(ItemFrame);
	main->index = 0;
	main->lines.resize(1);
	main->lines[0].from = nullptr;
	main->first_invalid_line.store(0);
	main->first_resized_line.store(0);
	main->first_invalid_font_line.store(0);
	current = main;
	current_frame = main;
}

void RichTextLabel::_create_scroll_bar() {
	vscroll = heap_new(VScrollBar);
	add_child(vscroll, false, INTERNAL_MODE_FRONT);
	vscroll->set_drag_node(String(".."));
	vscroll->set_step(1);
	// The bar runs along the right edge from top to bottom.
	vscroll->set_anchor_and_offset(SIDE_TOP, ANCHOR_BEGIN, 0);
	vscroll->set_anchor_and_offset(SIDE_BOTTOM, ANCHOR_END, 0);
	vscroll->set_anchor_and_offset(SIDE_RIGHT, ANCHOR_END, 0);
	vscroll->set_use_parent_material(true);
	vscroll->connect(SCENE_NAME(value_changed), member_callable(this, &RichTextLabel::_scroll_changed));
	vscroll->hide();
}

/* Extends a selection while the mouse button is held outside the text. */
void RichTextLabel::_create_selection_timer() {
	click_select_held = heap_new(Timer);
	add_child(click_select_held, false, INTERNAL_MODE_FRONT);
	click_select_held->set_wait_time(0.05);
	click_select_held->connect("timeout", member_callable(this, &RichTextLabel::_update_selection));
}

RichTextLabel::RichTextLabel(const String &in_text) {
	connect(SCENE_NAME(maximum_size_changed), member_callable(this, &RichTextLabel::_maximum_size_changed));

	_create_main_frame();
	_create_scroll_bar();

	set_focus_mode(FOCUS_ACCESSIBILITY);
	set_text(in_text);
	updating.store(false);
	validating.store(false);
	stop_thread.store(false);
	parsing_bbcode.store(false);

	set_clip_contents(true);
	_create_selection_timer();
}

RichTextLabel::~RichTextLabel() {
	_stop_thread();
	heap_delete(main);
}
