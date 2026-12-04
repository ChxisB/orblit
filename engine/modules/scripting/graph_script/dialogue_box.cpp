/**************************************************************************/
/*  dialogue_box.cpp                                                      */

#include "dialogue_box.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/scene_string_names.h"
#include "scene/stage/viewport.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"

namespace {

constexpr int CONTINUE = -1;
constexpr float WIDTH = 480;
// A reader stops for a moment at the end of a sentence.
constexpr double SENTENCE_PAUSE = 0.25;

// A full stop, question mark or exclamation mark ends a sentence when a space or the end follows.
// "3.5" and "e.g" go on without a pause.
bool ends_sentence(const String &p_text, int p_index) {
	const char32_t c = p_text[p_index];
	if (c != '.' && c != '?' && c != '!') {
		return false;
	}
	return p_index + 1 == p_text.length() || is_whitespace(p_text[p_index + 1]);
}

// How many characters of a line of p_total show after the given seconds. Each takes one step, and a
// sentence end holds the next one back. The total is the shown line, which a translation can make
// longer or shorter than p_text, so the pauses come from p_text only where it reaches.
int characters_shown(const String &p_text, int p_total, double p_seconds, float p_rate) {
	// A rate of 0 means no typing and never gets here. The floor keeps a stray 0 from dividing.
	const double step = 1.0 / MAX(p_rate, 0.001f);
	double due = 0.0;
	for (int i = 0; i < p_total; i++) {
		due += step;
		if (due > p_seconds) {
			return i;
		}
		if (i < p_text.length() && ends_sentence(p_text, i)) {
			due += SENTENCE_PAUSE;
		}
	}
	return p_total;
}

} // namespace

void DialogueBox::register_members() {
	ClassRegistry::bind_method(D_METHOD("show_message", "speaker", "text", "choices"), &DialogueBox::show_message);
	ClassRegistry::bind_method(D_METHOD("choose", "index"), &DialogueBox::choose);
	ClassRegistry::bind_method(D_METHOD("get_speaker"), &DialogueBox::get_speaker);
	ClassRegistry::bind_method(D_METHOD("get_text"), &DialogueBox::get_text);
	ClassRegistry::bind_method(D_METHOD("get_choices"), &DialogueBox::get_choices);
	ClassRegistry::bind_method(D_METHOD("skip"), &DialogueBox::skip);
	ClassRegistry::bind_method(D_METHOD("advance"), &DialogueBox::advance);
	ClassRegistry::bind_method(D_METHOD("is_typing"), &DialogueBox::is_typing);
	ClassRegistry::bind_method(D_METHOD("get_revealed_characters"), &DialogueBox::get_revealed_characters);
	ClassRegistry::bind_method(D_METHOD("set_characters_per_second", "rate"), &DialogueBox::set_characters_per_second);
	ClassRegistry::bind_method(D_METHOD("get_characters_per_second"), &DialogueBox::get_characters_per_second);
	ClassRegistry::bind_method(D_METHOD("set_speakers", "speakers"), &DialogueBox::set_speakers);
	ClassRegistry::bind_method(D_METHOD("get_speakers"), &DialogueBox::get_speakers);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "characters_per_second", PROPERTY_HINT_RANGE, "0,200,0.1,or_greater,suffix:chars/s"), "set_characters_per_second", "get_characters_per_second");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "speakers"), "set_speakers", "get_speakers");
	ADD_SIGNAL(MethodInfo("finished", PropertyInfo(Variant::INT, "index")));
	ADD_SIGNAL(MethodInfo("finished_typing"));
}

void DialogueBox::_notification(int p_what) {
	if (p_what == NOTIFICATION_FRAME) {
		typed_for += get_frame_delta();
		const int total = text_label->get_total_character_count();
		const int shown = characters_shown(text_label->get_text(), total, typed_for, characters_per_second);
		if (shown >= total) {
			_finish_typing();
		} else {
			text_label->set_visible_characters(shown);
		}
	}
}

void DialogueBox::_add_button(const String &p_text, int p_index) {
	Button *button = memnew(Button);
	button->set_text(p_text);
	button->connect(SceneStringName(pressed), callable_mp(this, &DialogueBox::choose).bind(p_index));
	choice_column->add_child(button);
}

void DialogueBox::_show_speaker(const String &p_speaker) {
	const Variant entry = speakers.get(p_speaker, Variant());
	const Dictionary known = entry.get_type() == Variant::DICTIONARY ? Dictionary(entry) : Dictionary();
	const Variant name = known.get("name", Variant());
	const String shown = name.get_type() == Variant::STRING && !String(name).is_empty() ? String(name) : p_speaker;
	speaker_label->set_text(shown);
	speaker_label->set_visible(!shown.is_empty());
	const Variant color = known.get("color", Variant());
	if (color.get_type() == Variant::COLOR) {
		speaker_label->add_theme_color_override(SceneStringName(font_color), color);
	} else {
		speaker_label->remove_theme_color_override(SceneStringName(font_color));
	}
}

// The choices wait until the line has typed, so nobody picks one before reading.
void DialogueBox::_start_typing() {
	typed_for = 0.0;
	typing = characters_per_second > 0.0f && !text_label->get_text().is_empty();
	text_label->set_visible_characters(typing ? 0 : -1);
	choice_column->set_visible(!typing);
	set_frame_enabled(typing);
}

void DialogueBox::_finish_typing() {
	typing = false;
	text_label->set_visible_characters(-1);
	choice_column->set_visible(true);
	set_frame_enabled(false);
	emit_signal("finished_typing");
}

void DialogueBox::show_message(const String &p_speaker, const String &p_text, const PackedStringArray &p_choices) {
	_show_speaker(p_speaker);
	text_label->set_text(p_text);
	choices = p_choices;
	for (int i = choice_column->get_child_count() - 1; i >= 0; i--) {
		Entity *old = choice_column->get_child(i);
		choice_column->remove_child(old);
		old->queue_destroy();
	}
	if (p_choices.is_empty()) {
		_add_button("Continue", CONTINUE);
	}
	for (int i = 0; i < p_choices.size(); i++) {
		_add_button(p_choices[i], i);
	}
	_start_typing();
}

void DialogueBox::choose(int p_index) {
	emit_signal("finished", p_index);
}

void DialogueBox::skip() {
	if (typing) {
		_finish_typing();
	}
}

void DialogueBox::advance() {
	if (typing) {
		skip();
	} else if (choices.is_empty()) {
		choose(CONTINUE);
	}
}

void DialogueBox::gui_input(const Ref<InputEvent> &p_event) {
	const Ref<InputEventMouseButton> click = p_event;
	if (click.is_valid() && click->is_pressed() && click->get_button_index() == MouseButton::LEFT) {
		accept_event();
		advance();
	}
}

// A focused choice button takes the accept action before this runs, so this sees it only when no button has
// focus. With a choice to make and nothing typing, the action is left for the game.
void DialogueBox::unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("ui_accept") && (typing || choices.is_empty())) {
		get_viewport()->set_input_as_handled();
		advance();
	}
}

int DialogueBox::get_revealed_characters() const {
	return typing ? text_label->get_visible_characters() : text_label->get_text().length();
}

void DialogueBox::set_characters_per_second(float p_rate) {
	characters_per_second = MAX(p_rate, 0.0f);
	if (characters_per_second <= 0.0f) {
		skip();
	}
}

void DialogueBox::set_speakers(const Dictionary &p_speakers) {
	speakers = p_speakers;
}

String DialogueBox::get_speaker() const {
	return speaker_label->get_text();
}

String DialogueBox::get_text() const {
	return text_label->get_text();
}

// The column and its labels are internal children, so packing a box into a prefab keeps only the box.
// shortcut: a fixed width at the bottom center with the default theme. A game that needs more
// makes its own prefab.
DialogueBox::DialogueBox() {
	// A line still types, and a click still skips it, while the game is paused behind the box.
	set_run_mode(RUN_MODE_ALWAYS);
	set_unhandled_input_enabled(true);
	set_anchors_preset(PRESET_CENTER_BOTTOM);
	set_h_grow_direction(GROW_DIRECTION_BOTH);
	set_v_grow_direction(GROW_DIRECTION_BEGIN);
	set_custom_minimum_size(Size2(WIDTH, 0));

	VBoxContainer *column = memnew(VBoxContainer);
	add_child(column, false, INTERNAL_MODE_FRONT);
	speaker_label = memnew(Label);
	column->add_child(speaker_label);
	text_label = memnew(Label);
	text_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	column->add_child(text_label);
	choice_column = memnew(VBoxContainer);
	column->add_child(choice_column);
}
