/**************************************************************************/
/*  dialogs.h                                                             */

#pragma once

#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/panel.h"
#include "scene/ui/popup.h"

class LineEdit;

class AcceptDialog : public Window {
	ORBLIT_CLASS(AcceptDialog, Window);

	Window *parent_visible = nullptr;

	Panel *bg_panel = nullptr;
	Panel *footer_panel = nullptr;
	Label *message_label = nullptr;
	HBoxContainer *buttons_hbox = nullptr;
	Button *ok_button = nullptr;

	bool popped_up = false;
	bool footer_themed = false;
	String ok_text;
	String default_ok_text;

	bool hide_on_ok = true;
	bool close_on_escape = true;

	struct ThemeCache {
		Ref<StyleBox> panel_style;
		Ref<StyleBox> footer_style;
		int buttons_separation = 0;
		int buttons_min_width = 0;
		int buttons_min_height = 0;
	} theme_cache;

	void _custom_action(const String &in_action_arg);
	void _button_visibility_changed(Button *button);
	void _update_child_rects();
	void _place_buttons(const Size2 &in_dialog_size);
	bool _has_footer() const;
	float _get_footer_height() const;
	void _update_ok_text();

	inline static bool swap_cancel_ok = false;

	void _parent_focused();

protected:
	virtual Size2 _get_contents_minimum_size() const override;
	virtual void _input_from_window(const Ref<InputEvent> &in_event) override;
	virtual void _post_popup() override;

	void _notification(int in_what);
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	virtual void ok_pressed() {}
	virtual void cancel_pressed() {}
	virtual void custom_action(const String &) {}

	void set_default_ok_text(const String &in_text);

	// Not private since used by derived classes signal.
	void _text_submitted(const String &in_text);
	void _ok_pressed();
	void _cancel_pressed();

public:
	Label *get_label() { return message_label; }
	static void set_swap_cancel_ok(bool in_swap);

	void register_text_enter(LineEdit *in_line_edit);

	Button *get_ok_button() { return ok_button; }
	Button *add_button(const String &in_text, bool in_right_arg = false, const String &in_action_arg = "");
	Button *add_cancel_button(const String &in_cancel = "");
	void remove_button(Button *in_button);

	void set_hide_on_ok(bool in_hide);
	bool get_hide_on_ok() const;

	void set_close_on_escape(bool in_enable);
	bool get_close_on_escape() const;

	void set_text(String in_text);
	String get_text() const;

	void set_autowrap(bool in_autowrap);
	bool has_autowrap();

	void set_ok_button_text(String in_ok_button_text);
	String get_ok_button_text() const;

	AcceptDialog();
	~AcceptDialog();
};

class ConfirmationDialog : public AcceptDialog {
	ORBLIT_CLASS(ConfirmationDialog, AcceptDialog);
	Button *cancel = nullptr;

protected:
	static void register_members();

public:
	Button *get_cancel_button();

	void set_cancel_button_text(String in_cancel_button_text);
	String get_cancel_button_text() const;

	ConfirmationDialog();
};
