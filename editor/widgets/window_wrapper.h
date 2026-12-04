/**************************************************************************/
/*  window_wrapper.h                                                      */

#pragma once

#include "core/math/rect2.h"
#include "scene/ui/button.h"
#include "scene/ui/margin_container.h"

class HBoxContainer;
class Popup;
class Window;

class WindowWrapper : public MarginContainer {
	ORBLIT_CLASS(WindowWrapper, MarginContainer);

	Control *wrapped_control = nullptr;
	MarginContainer *margins = nullptr;
	Window *window = nullptr;
	ObjectID window_id;

	Panel *window_background = nullptr;

	Ref<Shortcut> enable_shortcut;

	bool override_close_request = false;

	Rect2 _get_default_window_rect() const;
	Entity *_get_wrapped_control_parent() const;

	void _set_window_enabled_with_rect(bool in_visible, const Rect2 in_rect_arg);
	void _set_window_rect(const Rect2 in_rect_arg);
	void _window_size_changed();
	void _window_close_request();

protected:
	static void register_members();
	void _notification(int in_what);

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	void set_wrapped_control(Control *in_control, const Ref<Shortcut> &in_enable_shortcut = Ref<Shortcut>());
	Control *get_wrapped_control() const;
	Control *release_wrapped_control();

	bool is_window_available() const;

	bool get_window_enabled() const;
	void set_window_enabled(bool in_enabled);

	Rect2i get_window_rect() const;
	int get_window_screen() const;

	void restore_window(const Rect2i &in_rect_arg, int in_screen = -1);
	void restore_window_from_saved_position(const Rect2 in_window_rect, int in_screen, const Rect2 in_screen_rect);
	void enable_window_on_screen(int in_screen = -1, bool in_auto_scale = false);

	void set_window_title(const String &in_title);
	void set_margins_enabled(bool in_enabled);
	Size2 get_margins_size();
	Size2 get_margins_top_left();
	void grab_window_focus();

	void set_override_close_request(bool in_enabled);

	WindowWrapper();
	~WindowWrapper();
};

class ScreenSelect : public Button {
	ORBLIT_CLASS(ScreenSelect, Button);

	Popup *popup = nullptr;
	HBoxContainer *screen_list = nullptr;

	void _build_advanced_menu();

	void _emit_screen_signal(int in_screen_idx);
	void _handle_mouse_shortcut(const Ref<InputEvent> &in_event);
	void _show_popup();

protected:
	virtual void pressed() override;
	static void register_members();

	void _notification(int in_what);

public:
	ScreenSelect();
};
