/**************************************************************************/
/*  window_wrapper.cpp                                                    */

#include "window_wrapper.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/progress_dialog.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/panel.h"
#include "scene/ui/popup.h"
#include "systems/display/display_system.h"

// WindowWrapper

Rect2 WindowWrapper::_get_default_window_rect() const {
	// Assume that the control rect is the desired one for the window.
	return wrapped_control->get_screen_rect();
}

Entity *WindowWrapper::_get_wrapped_control_parent() const {
	if (margins) {
		return margins;
	}
	return window;
}

void WindowWrapper::_set_window_enabled_with_rect(bool in_visible, const Rect2 in_rect_arg) {
	RETURN_IF_NULL(wrapped_control);

	if (!is_window_available()) {
		return;
	}

	if (window->is_visible() == in_visible) {
		if (in_visible) {
			window->grab_focus();
		}
		return;
	}

	Entity *parent = _get_wrapped_control_parent();

	if (wrapped_control->get_parent() != parent) {
		// Move the control to the window.
		wrapped_control->reparent(parent, false);

		_set_window_rect(in_rect_arg);
		wrapped_control->set_anchors_and_offsets_preset(PRESET_FULL_RECT);

	} else if (!in_visible) {
		// Remove control from window.
		wrapped_control->reparent(this, false);
	}

	window->set_visible(in_visible);
	if (!in_visible && !override_close_request) {
		emit_signal("window_close_requested");
	}
	emit_signal("window_visibility_changed", in_visible);
}

void WindowWrapper::_set_window_rect(const Rect2 in_rect_arg) {
	// Set the window rect even when the window is maximized to have a good default size
	// when the user remove the maximized mode.
	window->set_position(in_rect_arg.position);
	window->set_size(in_rect_arg.size);

	if (GET_EDITOR_SETTING("interface/multi_window/maximize_window")) {
		window->set_mode(Window::MODE_MAXIMIZED);
	}
}

void WindowWrapper::_window_size_changed() {
	emit_signal(CACHED_NAME("window_size_changed"));
}

void WindowWrapper::_window_close_request() {
	if (override_close_request) {
		emit_signal("window_close_requested");
	} else {
		set_window_enabled(false);
	}
}

void WindowWrapper::register_members() {
	ADD_SIGNAL(MethodInfo("window_visibility_changed", PropertyInfo(Variant::BOOL, "visible")));
	ADD_SIGNAL(MethodInfo("window_close_requested"));
	ADD_SIGNAL(MethodInfo("window_size_changed"));
}

void WindowWrapper::_notification(int in_what) {
	if (!is_window_available()) {
		return;
	}
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			// Grab the focus when WindowWrapper.set_visible(true) is called
			// and the window is showing.
			grab_window_focus();
		} break;
		case NOTIFICATION_START: {
			set_shortcut_input_enabled(true);
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			window_background->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox("PanelForeground", EditorStringName(EditorStyles)));
		} break;
	}
}

void WindowWrapper::shortcut_input(const Ref<InputEvent> &in_event) {
	if (enable_shortcut.is_valid() && enable_shortcut->matches_event(in_event)) {
		set_window_enabled(true);
	}
}

void WindowWrapper::set_wrapped_control(Control *in_control, const Ref<Shortcut> &in_enable_shortcut) {
	RETURN_IF_NULL(in_control);
	RETURN_IF(wrapped_control);

	wrapped_control = in_control;
	enable_shortcut = in_enable_shortcut;
	add_child(in_control);
}

Control *WindowWrapper::get_wrapped_control() const {
	return wrapped_control;
}

Control *WindowWrapper::release_wrapped_control() {
	set_window_enabled(false);
	if (wrapped_control) {
		Control *old_wrapped = wrapped_control;
		wrapped_control->get_parent()->remove_child(wrapped_control);
		wrapped_control = nullptr;

		return old_wrapped;
	}
	return nullptr;
}

bool WindowWrapper::is_window_available() const {
	return window != nullptr;
}

bool WindowWrapper::get_window_enabled() const {
	return is_window_available() ? window->is_visible() : false;
}

void WindowWrapper::set_window_enabled(bool in_enabled) {
	_set_window_enabled_with_rect(in_enabled, _get_default_window_rect());
}

Rect2i WindowWrapper::get_window_rect() const {
	RETURN_VALUE_IF(!get_window_enabled(), Rect2i());
	return Rect2i(window->get_position(), window->get_size());
}

int WindowWrapper::get_window_screen() const {
	RETURN_VALUE_IF(!get_window_enabled(), -1);
	return window->get_current_screen();
}

void WindowWrapper::restore_window(const Rect2i &in_rect_arg, int in_screen) {
	RETURN_IF(!is_window_available());
	RETURN_IF_BAD_INDEX(in_screen, DisplaySystem::get_singleton()->get_screen_count());

	_set_window_enabled_with_rect(true, in_rect_arg);
	window->set_current_screen(in_screen);
}

void WindowWrapper::restore_window_from_saved_position(const Rect2 in_window_rect, int in_screen, const Rect2 in_screen_rect) {
	RETURN_IF(!is_window_available());

	Rect2 window_rect = in_window_rect;
	int screen = in_screen;
	Rect2 restored_screen_rect = in_screen_rect;

	if (screen < 0 || screen >= DisplaySystem::get_singleton()->get_screen_count()) {
		// Fallback to the main window screen if the saved screen is not available.
		screen = get_window()->get_window_id();
	}

	Rect2i real_screen_rect = DisplaySystem::get_singleton()->screen_get_usable_rect(screen);

	if (restored_screen_rect == Rect2i()) {
		// Fallback to the target screen rect.
		restored_screen_rect = real_screen_rect;
	}

	if (window_rect == Rect2i()) {
		// Fallback to a standard rect.
		window_rect = Rect2i(restored_screen_rect.position + restored_screen_rect.size / 4, restored_screen_rect.size / 2);
	}

	// Adjust the window rect size in case the resolution changes.
	Vector2 screen_ratio = Vector2(real_screen_rect.size) / Vector2(restored_screen_rect.size);

	// The screen positioning may change, so remove the original screen position.
	window_rect.position -= restored_screen_rect.position;
	window_rect = Rect2i(window_rect.position * screen_ratio, window_rect.size * screen_ratio);
	window_rect.position += real_screen_rect.position;

	// Make sure to restore the window if the user minimized it the last time it was displayed.
	if (window->get_mode() == Window::MODE_MINIMIZED) {
		window->set_mode(Window::MODE_WINDOWED);
	}

	// All good, restore the window.
	window->set_current_screen(in_screen);
	if (window->is_visible()) {
		_set_window_rect(window_rect);
	} else {
		_set_window_enabled_with_rect(true, window_rect);
	}
}

void WindowWrapper::enable_window_on_screen(int in_screen, bool in_auto_scale) {
	int current_screen = Object::cast_to<Window>(get_viewport())->get_current_screen();
	int screen = in_screen < 0 ? current_screen : in_screen;

	bool auto_scale = in_auto_scale && !GET_EDITOR_SETTING("interface/multi_window/maximize_window");

	if (auto_scale && current_screen != screen) {
		Rect2 control_rect = _get_default_window_rect();

		Rect2i source_screen_rect = DisplaySystem::get_singleton()->screen_get_usable_rect(current_screen);
		Rect2i dest_screen_rect = DisplaySystem::get_singleton()->screen_get_usable_rect(screen);

		// Adjust the window rect size in case the resolution changes.
		Vector2 screen_ratio = Vector2(source_screen_rect.size) / Vector2(dest_screen_rect.size);

		// The screen positioning may change, so remove the original screen position.
		control_rect.position -= source_screen_rect.position;
		control_rect = Rect2i(control_rect.position * screen_ratio, control_rect.size * screen_ratio);
		control_rect.position += dest_screen_rect.position;

		restore_window(control_rect, in_screen);
	} else {
		window->set_current_screen(in_screen);
		set_window_enabled(true);
	}
}

void WindowWrapper::set_window_title(const String &in_title) {
	if (!is_window_available()) {
		return;
	}
	window->set_title(in_title);
}

void WindowWrapper::set_margins_enabled(bool in_enabled) {
	if (!is_window_available()) {
		return;
	}

	if (!in_enabled && margins) {
		margins->queue_destroy();
		margins = nullptr;
	} else if (in_enabled && !margins) {
		Size2 borders = Size2(4, 4) * EDSCALE;
		margins = heap_new(MarginContainer);
		margins->add_theme_constant_override("margin_right", borders.width);
		margins->add_theme_constant_override("margin_top", borders.height);
		margins->add_theme_constant_override("margin_left", borders.width);
		margins->add_theme_constant_override("margin_bottom", borders.height);

		window->add_child(margins);
		margins->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	}
}

Size2 WindowWrapper::get_margins_size() {
	if (!margins) {
		return Size2();
	}

	return Size2(margins->get_margin_size(SIDE_LEFT) + margins->get_margin_size(SIDE_RIGHT), margins->get_margin_size(SIDE_TOP) + margins->get_margin_size(SIDE_RIGHT));
}

Size2 WindowWrapper::get_margins_top_left() {
	if (!margins) {
		return Size2();
	}

	return Size2(margins->get_margin_size(SIDE_LEFT), margins->get_margin_size(SIDE_TOP));
}

void WindowWrapper::grab_window_focus() {
	if (get_window_enabled() && is_visible()) {
		window->grab_focus();
	}
}

void WindowWrapper::set_override_close_request(bool in_enabled) {
	override_close_request = in_enabled;
}

WindowWrapper::WindowWrapper() {
	if (!EditorNode::get_singleton()->is_multi_window_enabled()) {
		return;
	}

	window = heap_new(Window);
	window_id = window->get_instance_id();
	window->set_wrap_controls(true);
	window->set_propagate_shortcuts_to_parent(true);
	window->hide();

	window->connect("close_requested", member_callable(this, &WindowWrapper::_window_close_request));
	window->connect("size_changed", member_callable(this, &WindowWrapper::_window_size_changed));
	window->connect("files_dropped", member_callable(EditorNode::get_singleton(), &EditorNode::_dropped_files));

	window_background = heap_new(Panel);
	window_background->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	window->add_child(window_background);

	add_child(window);

	ProgressDialog::get_singleton()->add_host_window(window_id);
}

WindowWrapper::~WindowWrapper() {
	if (ProgressDialog::get_singleton()) {
		ProgressDialog::get_singleton()->remove_host_window(window_id);
	}
}

// ScreenSelect

void ScreenSelect::_build_advanced_menu() {
	// Clear old screen list.
	while (screen_list->get_child_count(false) > 0) {
		Entity *child = screen_list->get_child(0);
		screen_list->remove_child(child);
		child->queue_destroy();
	}

	// Populate screen list.
	const real_t height = real_t(get_theme_font_size(SCENE_NAME(font_size))) * 1.5;

	int current_screen = get_window()->get_current_screen();
	for (int i = 0; i < DisplaySystem::get_singleton()->get_screen_count(); i++) {
		Button *button = heap_new(Button);

		Size2 screen_size = Size2(DisplaySystem::get_singleton()->screen_get_size(i));
		Size2 button_size = Size2(height * (screen_size.x / screen_size.y), height);
		button->set_custom_minimum_size(button_size);
		screen_list->add_child(button);

		button->set_text(itos(i));
		button->set_text_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		button->set_tooltip_text(vformat(TTR("Make this panel floating in the screen %d."), i));

		if (i == current_screen) {
			Color accent_color = get_theme_color("accent_color", EditorStringName(Editor));
			button->add_theme_color_override(SCENE_NAME(font_color), accent_color);
		}

		button->connect(SCENE_NAME(pressed), member_callable(this, &ScreenSelect::_emit_screen_signal).bind(i));
		button->connect(SCENE_NAME(pressed), member_callable(static_cast<BaseButton *>(this), &ScreenSelect::set_pressed).bind(false));
		button->connect(SCENE_NAME(pressed), member_callable(static_cast<Window *>(popup), &Popup::hide));
	}
}

void ScreenSelect::_emit_screen_signal(int in_screen_idx) {
	if (!is_disabled()) {
		emit_signal("request_open_in_screen", in_screen_idx);
	}
}

void ScreenSelect::register_members() {
	ADD_SIGNAL(MethodInfo("request_open_in_screen", PropertyInfo(Variant::INT, "screen")));
}

void ScreenSelect::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			connect(SCENE_NAME(gui_input), member_callable(this, &ScreenSelect::_handle_mouse_shortcut));
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			set_button_icon(get_editor_theme_icon("MakeFloating"));

			const real_t popup_height = real_t(get_theme_font_size(SCENE_NAME(font_size))) * 2.0;
			popup->set_min_size(Size2(0, popup_height * 3));
		} break;
	}
}

void ScreenSelect::_handle_mouse_shortcut(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> mouse_button = in_event;
	if (mouse_button.is_valid()) {
		if (mouse_button->is_pressed() && mouse_button->get_button_index() == MouseButton::LEFT) {
			_emit_screen_signal(get_window()->get_current_screen());
			accept_event();
		}
	}
}

void ScreenSelect::_show_popup() {
	// Adapted from /scene/ui/menu_button.cpp::show_popup
	if (!get_viewport()) {
		return;
	}

	Size2 size = get_size() * get_viewport()->get_canvas_transform().get_scale();

	popup->set_size(Size2(size.width, 0));
	Point2 gp = get_screen_position();
	gp.y += size.y;
	if (is_layout_rtl()) {
		gp.x += size.width - popup->get_size().width;
	}
	popup->set_position(gp);
	popup->popup();
}

void ScreenSelect::pressed() {
	if (popup->is_visible()) {
		popup->hide();
		return;
	}

	_build_advanced_menu();
	_show_popup();
}

ScreenSelect::ScreenSelect() {
	set_button_mask(MouseButtonMask::RIGHT);
	set_theme_type_variation(SCENE_NAME(FlatButton));
	set_toggle_mode(true);
	set_focus_mode(FOCUS_NONE);
	set_action_mode(ACTION_MODE_BUTTON_PRESS);

	if (!EditorNode::get_singleton()->is_multi_window_enabled()) {
		set_disabled(true);
		set_tooltip_text(EditorNode::get_singleton()->get_multiwindow_support_tooltip_text());
	} else {
		set_tooltip_text(TTR("Make this panel floating.") + "\n" + TTR("Right-click to open the screen selector."));
	}

	// Create the popup.
	const Size2 borders = Size2(4, 4) * EDSCALE;

	popup = heap_new(PopupPanel);
	popup->connect("popup_hide", member_callable(static_cast<BaseButton *>(this), &ScreenSelect::set_pressed).bind(false));
	add_child(popup);

	MarginContainer *popup_root = heap_new(MarginContainer);
	popup_root->add_theme_constant_override("margin_right", borders.width);
	popup_root->add_theme_constant_override("margin_top", borders.height);
	popup_root->add_theme_constant_override("margin_left", borders.width);
	popup_root->add_theme_constant_override("margin_bottom", borders.height);
	popup->add_child(popup_root);

	VBoxContainer *vb = heap_new(VBoxContainer);
	vb->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	popup_root->add_child(vb);

	Label *description = heap_new(Label(TTR("Select Screen")));
	description->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	vb->add_child(description);

	screen_list = heap_new(HBoxContainer);
	screen_list->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	vb->add_child(screen_list);

	popup_root->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
}
