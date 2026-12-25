/**************************************************************************/
/*  editor_tool_shelf.h                                                   */

#pragma once

#include "scene/ui/button.h"

class CheckButton;
class HBoxContainer;
class Label;
class MenuButton;
class PopupPanel;
class TextureRect;
class VBoxContainer;

// The three dots at the end of a toolbar. They open a list of every tool with a switch for each.
// The choice is kept in an editor setting that lists the hidden tools. A hidden tool keeps its
// keyboard shortcut.
class EditorToolShelf final : public Button {
	ORBLIT_CLASS(EditorToolShelf, Button);

public:
	struct Tool {
		String id;
		String name;
		// What the shelf shows and hides, inside an `EditorToolbarGroup`.
		Control *control = nullptr;
		Vector<Button *> buttons;
	};

private:
	struct Row {
		Tool tool;
		TextureRect *icon = nullptr;
		Label *key = nullptr;
		CheckButton *toggle = nullptr;
	};

	String setting;
	Vector<Row> rows;
	Vector<MenuButton *> menus;

	PopupPanel *popup = nullptr;
	HBoxContainer *columns = nullptr;
	VBoxContainer *column = nullptr;
	Label *count = nullptr;

	PackedStringArray _get_hidden() const;
	void _refresh_rows();
	void _toggle_tool(bool in_shown, const String &in_id);
	bool _press_hidden_tool(const Ref<InputEvent> &in_event);
	bool _press_hidden_menu(const Ref<InputEvent> &in_event);

protected:
	void _notification(int in_what);

public:
	explicit EditorToolShelf(const String &in_setting);

	// Columns and sections are filled in the order they are added.
	void add_column();
	void add_section(const String &in_title);
	void add_tool(const Tool &in_tool);
	// The menu button moves into the list. Its shortcuts keep working while the list is closed.
	void add_menu(MenuButton *in_menu);

	// Shows the tools the setting does not hide, and hides a pill with nothing left in it.
	void apply();
	void set_tool_shown(const String &in_id, bool in_shown);
	void reset_to_default();

	[[nodiscard]] int get_shown_count() const;

	virtual void pressed() override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
};
