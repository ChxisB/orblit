/**************************************************************************/
/*  editor_board.h                                                        */
/**************************************************************************/

#pragma once

#include "scene/ui/center_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"

class Button;
class ButtonGroup;
class HBoxContainer;
class HFlowContainer;
class Label;
class TextureRect;
class VBoxContainer;

// The pieces the bottom panels are made of.

// A switch between a few views. One segment is down at a time.
class EditorSegments final : public PanelContainer {
	ORBLIT_CLASS(EditorSegments, PanelContainer);

	HBoxContainer *row = nullptr;
	Ref<ButtonGroup> group;

protected:
	static void register_members() {}

public:
	// The first segment added is the one down. The caller connects to the button it gets back.
	Button *add_segment(const String &in_text);
	void set_current(int in_index);
	[[nodiscard]] int get_current() const;

	EditorSegments();
};

// A raised box with a title over its contents.
class EditorCard final : public PanelContainer {
	ORBLIT_CLASS(EditorCard, PanelContainer);

	HBoxContainer *head = nullptr;
	Label *title = nullptr;
	VBoxContainer *body = nullptr;

protected:
	static void register_members() {}

public:
	void set_title(const String &in_title);
	[[nodiscard]] String get_title() const;
	// Where controls beside the title go.
	[[nodiscard]] HBoxContainer *get_head() const { return head; }
	[[nodiscard]] VBoxContainer *get_body() const { return body; }

	explicit EditorCard(const String &in_title);
};

// What a panel shows when it has nothing else to show: an icon, one line that says what to do, a note
// under it and the buttons that do it.
class EditorEmptyState final : public CenterContainer {
	ORBLIT_CLASS(EditorEmptyState, CenterContainer);

	StringName icon_name;
	VBoxContainer *column = nullptr;
	TextureRect *icon = nullptr;
	Label *title = nullptr;
	Label *note = nullptr;
	HFlowContainer *actions = nullptr;

protected:
	void _notification(int in_what);
	static void register_members() {}

public:
	void set_title(const String &in_title);
	[[nodiscard]] String get_title() const;
	void set_note(const String &in_note);
	[[nodiscard]] String get_note() const;
	// Buttons sit side by side under the note.
	void add_action(Control *in_control);
	// Anything more goes under the buttons.
	[[nodiscard]] VBoxContainer *get_column() const { return column; }

	EditorEmptyState(const StringName &in_icon, const String &in_title, const String &in_note);
};

// The three dots that hold what a panel does not show on its face.
class EditorMoreButton final : public MenuButton {
	ORBLIT_CLASS(EditorMoreButton, MenuButton);

protected:
	void _notification(int in_what);
	static void register_members() {}

public:
	EditorMoreButton();
};
