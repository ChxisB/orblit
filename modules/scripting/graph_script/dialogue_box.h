/**************************************************************************/
/*  dialogue_box.h                                                        */

#pragma once

#include "scene/ui/panel_container.h"

class Label;
class VBoxContainer;

// A box that shows one line of dialogue with the choices under it. A Dialogue message step puts
// one on the stage. A game can swap it for a prefab whose root has the same show_message method
// and finished signal.
class DialogueBox : public PanelContainer {
	ORBLIT_CLASS(DialogueBox, PanelContainer);

	Label *speaker_label = nullptr;
	Label *text_label = nullptr;
	VBoxContainer *choice_column = nullptr;
	PackedStringArray choices;
	Dictionary speakers;
	float characters_per_second = 0.0f;
	// Seconds since the line began to type. One clock gives the count, so nothing else drifts from it.
	double typed_for = 0.0;
	bool typing = false;

	void _add_button(const String &in_text, int in_index);
	void _show_speaker(const String &in_speaker);
	void _start_typing();
	void _finish_typing();

protected:
	void _notification(int in_what);
	virtual void unhandled_input(const Ref<InputEvent> &in_event) override;
	static void register_members();

public:
	// Shows the line, with one button per choice or one Continue button when there are none.
	void show_message(const String &in_speaker, const String &in_text, const PackedStringArray &in_choices);
	// Emits finished with the number of a choice, counted from zero, or -1 for Continue.
	void choose(int in_index);
	// Ends the typing and shows the whole line and the choices. Does nothing when no line is typing.
	void skip();
	// Skips while a line types, else continues when no choice is on offer.
	void advance();
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	bool is_typing() const { return typing; }
	int get_revealed_characters() const;

	void set_characters_per_second(float in_rate);
	float get_characters_per_second() const { return characters_per_second; }
	void set_speakers(const Dictionary &in_speakers);
	Dictionary get_speakers() const { return speakers; }

	String get_speaker() const;
	String get_text() const;
	PackedStringArray get_choices() const { return choices; }

	DialogueBox();
};
