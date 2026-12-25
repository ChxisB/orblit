/**************************************************************************/
/*  editor_animation_guide.cpp                                            */

#include "editor_animation_guide.h"

#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

EditorAnimationGuide::Step EditorAnimationGuide::get_next_step(bool in_has_player, const Ref<Animation> &in_animation) {
	if (!in_has_player) {
		return STEP_PLAYER;
	}
	if (in_animation.is_null()) {
		return STEP_ANIMATION;
	}
	if (in_animation->get_track_count() == 0) {
		return STEP_TRACK;
	}
	// Nothing moves until one track has two keys to move between.
	for (int i = 0; i < in_animation->get_track_count(); i++) {
		if (in_animation->track_get_key_count(i) > 1) {
			return STEP_DONE;
		}
	}
	return STEP_POSES;
}

void EditorAnimationGuide::show_step(Step in_step, bool in_can_act) {
	step = in_step;
	set_visible(step <= STEP_TRACK);
	if (step > STEP_TRACK) {
		return;
	}

	static const char *buttons[LINE_COUNT] = { TTRC("Add animation player"), TTRC("New animation"), TTRC("Add something to move") };
	button->set_text(buttons[step]);
	button->set_disabled(!in_can_act);

	static const char *notes[LINE_COUNT] = {
		TTRC("Already have one? Click it in the Scene dock."),
		TTRC("One animation is one movement, such as a door opening."),
		TTRC("Pick the thing, then a setting such as Position."),
	};
	static const char *blocked[LINE_COUNT] = {
		TTRC("Open or create a scene first."),
		TTRC("This player's animations are read-only."),
		TTRC("This animation is read-only."),
	};
	note->set_text(in_can_act ? notes[step] : blocked[step]);
	_update_lines();
}

EditorAnimationGuide::Step EditorAnimationGuide::get_step() const {
	return step;
}

Button *EditorAnimationGuide::get_button() const {
	return button;
}

String EditorAnimationGuide::get_note() const {
	return note->get_text();
}

void EditorAnimationGuide::_update_lines() {
	for (int i = 0; i < LINE_COUNT; i++) {
		lines[i]->set_theme_type_variation(i == step ? "HeaderSmall" : "DockNote");
	}
	if (!is_inside_stage()) {
		return;
	}
	for (int i = 0; i < LINE_COUNT; i++) {
		Ref<Texture2D> mark;
		if (i < step) {
			mark = get_editor_theme_icon(CACHED_NAME("ImportCheck"));
		} else if (i == step) {
			mark = get_editor_theme_icon(CACHED_NAME("GuiTreeArrowRight"));
		}
		marks[i]->set_texture(mark);
		marks[i]->set_self_modulate(get_theme_color(i < step ? CACHED_NAME("success_color") : CACHED_NAME("accent_color"), EditorStringName(Editor)));
	}
}

void EditorAnimationGuide::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_update_lines();
	}
}

void EditorAnimationGuide::_add_line(VBoxContainer *in_list, int in_index, const String &in_text) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_list->add_child(row);

	marks[in_index] = heap_new(TextureRect);
	marks[in_index]->set_custom_minimum_size(Size2(16, 16) * EDSCALE);
	marks[in_index]->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	marks[in_index]->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	row->add_child(marks[in_index]);

	lines[in_index] = heap_new(Label);
	lines[in_index]->set_text(in_text);
	lines[in_index]->set_focus_mode(FOCUS_ACCESSIBILITY);
	row->add_child(lines[in_index]);
}

EditorAnimationGuide::EditorAnimationGuide() {
	set_theme_type_variation("DockCard");
	// Only the card takes clicks, so the time line behind it stays usable.
	set_h_size_flags(SIZE_SHRINK_CENTER);
	set_v_size_flags(SIZE_SHRINK_CENTER);

	HBoxContainer *columns = heap_new(HBoxContainer);
	columns->add_theme_constant_override("separation", 32 * EDSCALE);
	add_child(columns);

	VBoxContainer *list = heap_new(VBoxContainer);
	columns->add_child(list);

	Label *title = heap_new(Label);
	title->set_theme_type_variation("HeaderSmall");
	title->set_text(TTRC("Make something move"));
	list->add_child(title);

	_add_line(list, STEP_PLAYER, TTRC("1. Add an animation player"));
	_add_line(list, STEP_ANIMATION, TTRC("2. Make a new animation"));
	_add_line(list, STEP_TRACK, TTRC("3. Pick what moves"));

	VBoxContainer *action = heap_new(VBoxContainer);
	action->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	columns->add_child(action);

	button = heap_new(Button);
	button->set_theme_type_variation("DockPrimaryButton");
	button->set_h_size_flags(SIZE_SHRINK_CENTER);
	action->add_child(button);

	note = heap_new(Label);
	note->set_theme_type_variation("DockNote");
	note->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	action->add_child(note);

	show_step(STEP_PLAYER, true);
}
