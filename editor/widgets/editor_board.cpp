/**************************************************************************/
/*  editor_board.cpp                                                      */
/**************************************************************************/

#include "editor/widgets/editor_board.h"

#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

// Spacing runs on a grid of four.
static constexpr int BOARD_GAP = 8;
static constexpr int NOTE_WIDTH = 360;
static constexpr int BOARD_ICON_SIZE = 20;

Button *EditorSegments::add_segment(const String &in_text) {
	Button *segment = heap_new(Button);
	segment->set_text(in_text);
	segment->set_theme_type_variation("SwitcherSegment");
	segment->set_toggle_mode(true);
	segment->set_button_group(group);
	segment->set_pressed_no_signal(row->get_child_count() == 0);
	row->add_child(segment);
	return segment;
}

void EditorSegments::set_current(int in_index) {
	// -1 leaves none down, for when the panel shows something no segment names.
	if (in_index == -1) {
		for (int i = 0; i < row->get_child_count(); i++) {
			Object::cast_to<Button>(row->get_child(i))->set_pressed(false);
		}
		return;
	}
	RETURN_IF_BAD_INDEX(in_index, row->get_child_count());
	Object::cast_to<Button>(row->get_child(in_index))->set_pressed(true);
}

int EditorSegments::get_current() const {
	for (int i = 0; i < row->get_child_count(); i++) {
		if (Object::cast_to<Button>(row->get_child(i))->is_pressed()) {
			return i;
		}
	}
	return -1;
}

EditorSegments::EditorSegments() {
	set_theme_type_variation("SwitcherSegments");
	set_h_size_flags(SIZE_SHRINK_BEGIN);
	set_v_size_flags(SIZE_SHRINK_CENTER);
	group.instantiate();
	row = heap_new(HBoxContainer);
	row->add_theme_constant_override("separation", 0);
	add_child(row);
}

void EditorCard::set_title(const String &in_title) {
	title->set_text(in_title);
}

String EditorCard::get_title() const {
	return title->get_text();
}

EditorCard::EditorCard(const String &in_title) {
	set_theme_type_variation("BoardCard");
	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", BOARD_GAP * EDSCALE);
	add_child(column);

	head = heap_new(HBoxContainer);
	column->add_child(head);
	title = heap_new(Label(in_title));
	title->set_theme_type_variation("BoardCardTitle");
	title->set_h_size_flags(SIZE_EXPAND_FILL);
	title->set_clip_text(true);
	head->add_child(title);

	body = heap_new(VBoxContainer);
	body->set_v_size_flags(SIZE_EXPAND_FILL);
	column->add_child(body);
}

void EditorEmptyState::set_title(const String &in_title) {
	title->set_text(in_title);
}

String EditorEmptyState::get_title() const {
	return title->get_text();
}

void EditorEmptyState::set_note(const String &in_note) {
	note->set_text(in_note);
}

String EditorEmptyState::get_note() const {
	return note->get_text();
}

void EditorEmptyState::add_action(Control *in_control) {
	actions->add_child(in_control);
}

void EditorEmptyState::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		icon->set_texture(get_editor_theme_icon(icon_name));
	}
}

EditorEmptyState::EditorEmptyState(const StringName &in_icon, const String &in_title, const String &in_note) {
	icon_name = in_icon;
	set_h_size_flags(SIZE_EXPAND_FILL);
	set_v_size_flags(SIZE_EXPAND_FILL);

	column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", BOARD_GAP * EDSCALE);
	add_child(column);

	PanelContainer *ring = heap_new(PanelContainer);
	ring->set_theme_type_variation("BoardIconRing");
	ring->set_h_size_flags(SIZE_SHRINK_CENTER);
	column->add_child(ring);
	icon = heap_new(TextureRect);
	icon->set_custom_minimum_size(Size2(BOARD_ICON_SIZE, BOARD_ICON_SIZE) * EDSCALE);
	icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	ring->add_child(icon);

	title = heap_new(Label(in_title));
	title->set_theme_type_variation("BoardTitle");
	title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	column->add_child(title);

	note = heap_new(Label(in_note));
	note->set_theme_type_variation("BoardNote");
	note->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	note->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	note->set_custom_minimum_size(Size2(NOTE_WIDTH * EDSCALE, 0));
	column->add_child(note);

	actions = heap_new(HFlowContainer);
	actions->set_alignment(FlowContainer::ALIGNMENT_CENTER);
	column->add_child(actions);
}

void EditorMoreButton::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
	}
}

EditorMoreButton::EditorMoreButton() {
	set_flat(true);
	set_tooltip_text(TTRC("More"));
	set_accessibility_name(TTRC("More"));
	set_v_size_flags(SIZE_SHRINK_CENTER);
}
