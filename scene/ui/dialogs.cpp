/**************************************************************************/
/*  dialogs.cpp                                                           */

#include "dialogs.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/line_edit.h"
#include "systems/display/accessibility_system.h"

// AcceptDialog

void AcceptDialog::_input_from_window(const Ref<InputEvent> &in_event) {
	if (close_on_escape && in_event->is_action_pressed(CACHED_NAME("ui_close_dialog"), false, true)) {
		_cancel_pressed();
	}
	Window::_input_from_window(in_event);
}

void AcceptDialog::_parent_focused() {
	if (popped_up && !is_exclusive() && get_flag(FLAG_POPUP)) {
		_cancel_pressed();
	}
}

void AcceptDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_DIALOG);
		} break;
		case NOTIFICATION_POST_ENTER_STAGE: {
			if (is_visible()) {
				get_ok_button()->grab_focus();
			}
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				if (get_ok_button()->is_inside_stage()) {
					get_ok_button()->grab_focus();
				}
				_update_child_rects();

				parent_visible = get_parent_visible_window();
				if (parent_visible) {
					parent_visible->connect(SCENE_NAME(focus_entered), member_callable(this, &AcceptDialog::_parent_focused));
				}
			} else {
				popped_up = false;
				if (parent_visible) {
					parent_visible->disconnect(SCENE_NAME(focus_entered), member_callable(this, &AcceptDialog::_parent_focused));
					parent_visible = nullptr;
				}
			}
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_IN: {
			if (!is_in_edited_scene_root()) {
				if (has_focus()) {
					popped_up = true;
				}
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			bg_panel->add_theme_style_override(SCENE_NAME(panel), theme_cache.panel_style);
			footer_panel->add_theme_style_override(SCENE_NAME(panel), theme_cache.footer_style);
			// A theme without the item answers with an empty box, so ask for the item itself.
			footer_themed = has_theme_stylebox(CACHED_NAME("footer"), CACHED_NAME("AcceptDialog"));

			child_controls_changed();
			if (is_visible()) {
				_update_child_rects();
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (parent_visible) {
				parent_visible->disconnect(SCENE_NAME(focus_entered), member_callable(this, &AcceptDialog::_parent_focused));
				parent_visible = nullptr;
			}
		} break;

		case NOTIFICATION_START:
		case NOTIFICATION_WM_SIZE_CHANGED: {
			if (is_visible()) {
				_update_child_rects();
			}
		} break;

		case NOTIFICATION_WM_CLOSE_REQUEST: {
			_cancel_pressed();
		} break;
	}
}

void AcceptDialog::_text_submitted(const String &in_text) {
	if (get_ok_button() && get_ok_button()->is_disabled()) {
		return; // Do not allow submission if OK button is disabled.
	}
	_ok_pressed();
}

void AcceptDialog::_post_popup() {
	Window::_post_popup();
	popped_up = true;
}

void AcceptDialog::_ok_pressed() {
	if (hide_on_ok) {
		popped_up = false;
		set_visible(false);
	}
	ok_pressed();
	emit_signal(SCENE_NAME(confirmed));
	set_input_as_handled();
}

void AcceptDialog::_cancel_pressed() {
	popped_up = false;
	Window *parent_window = parent_visible;
	if (parent_visible) {
		parent_visible->disconnect(SCENE_NAME(focus_entered), member_callable(this, &AcceptDialog::_parent_focused));
		parent_visible = nullptr;
	}

	member_callable((Window *)this, &Window::hide).call_deferred();

	emit_signal(CACHED_NAME("canceled"));

	cancel_pressed();

	if (parent_window) {
		//parent_window->grab_focus();
	}
	set_input_as_handled();
}

String AcceptDialog::get_text() const {
	return message_label->get_text();
}

void AcceptDialog::set_text(String in_text) {
	if (message_label->get_text() == in_text) {
		return;
	}

	message_label->set_text(in_text);

	child_controls_changed();
	if (is_visible()) {
		_update_child_rects();
	}
}

void AcceptDialog::set_hide_on_ok(bool in_hide) {
	hide_on_ok = in_hide;
}

bool AcceptDialog::get_hide_on_ok() const {
	return hide_on_ok;
}

void AcceptDialog::set_close_on_escape(bool in_hide) {
	close_on_escape = in_hide;
}

bool AcceptDialog::get_close_on_escape() const {
	return close_on_escape;
}

void AcceptDialog::set_autowrap(bool in_autowrap) {
	message_label->set_autowrap_mode(in_autowrap ? TextSystem::AUTOWRAP_WORD : TextSystem::AUTOWRAP_OFF);
}

bool AcceptDialog::has_autowrap() {
	return message_label->get_autowrap_mode() != TextSystem::AUTOWRAP_OFF;
}

void AcceptDialog::set_ok_button_text(String in_ok_button_text) {
	ok_text = in_ok_button_text;
	_update_ok_text();
}

String AcceptDialog::get_ok_button_text() const {
	return ok_text;
}

void AcceptDialog::register_text_enter(LineEdit *in_line_edit) {
	RETURN_IF_NULL(in_line_edit);
	in_line_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &AcceptDialog::_text_submitted));
}

void AcceptDialog::_update_child_rects() {
	Size2 dlg_size = Vector2(get_size()) / get_content_scale_factor();
	float h_margins = theme_cache.panel_style->get_margin(SIDE_LEFT) + theme_cache.panel_style->get_margin(SIDE_RIGHT);
	float v_margins = theme_cache.panel_style->get_margin(SIDE_TOP) + theme_cache.panel_style->get_margin(SIDE_BOTTOM);

	// Fill the entire size of the window with the background.
	bg_panel->set_position(Point2());
	bg_panel->set_size(dlg_size);

	_place_buttons(dlg_size);

	// Place the content from the top to fill the rest of the space.
	Point2 content_position = Point2(theme_cache.panel_style->get_margin(SIDE_LEFT), theme_cache.panel_style->get_margin(SIDE_TOP));
	Size2 content_size = Size2(dlg_size.x - h_margins, dlg_size.y - v_margins - _get_footer_height());

	for (int i = 0; i < get_child_count(); i++) {
		Control *c = Object::cast_to<Control>(get_child(i));
		if (!c) {
			continue;
		}
		if (c == buttons_hbox || c == bg_panel || c == footer_panel || c->is_set_as_top_level()) {
			continue;
		}

		c->set_position(content_position);
		c->set_size(content_size);
	}
}

void AcceptDialog::_place_buttons(const Size2 &in_dialog_size) {
	const bool has_footer = _has_footer();
	footer_panel->set_visible(has_footer);

	// A footer packs the row to the end, so no spacer may grow.
	for (int i = 0; i < buttons_hbox->get_child_count(); i++) {
		Control *c = Object::cast_to<Control>(buttons_hbox->get_child(i));
		if (Button *b = Object::cast_to<Button>(c)) {
			b->set_custom_minimum_size(Size2(theme_cache.buttons_min_width, theme_cache.buttons_min_height));
		} else if (c) {
			c->set_h_size_flags(has_footer ? Control::SIZE_FILL : Control::SIZE_EXPAND_FILL);
		}
	}
	buttons_hbox->set_alignment(has_footer ? BoxContainer::ALIGNMENT_END : BoxContainer::ALIGNMENT_BEGIN);

	// Place the buttons from the bottom edge to their minimum required size.
	const Ref<StyleBox> &frame = has_footer ? theme_cache.footer_style : theme_cache.panel_style;
	const float buttons_height = buttons_hbox->get_bound_minimum_size().y;
	// The spacer after the last button adds one separation that the row must not show at its end.
	const float trailing = has_footer ? buttons_hbox->get_theme_constant(CACHED_NAME("separation")) : 0;
	const float margins = frame->get_margin(SIDE_LEFT) + frame->get_margin(SIDE_RIGHT);
	buttons_hbox->set_position(Point2(frame->get_margin(SIDE_LEFT), in_dialog_size.y - frame->get_margin(SIDE_BOTTOM) - buttons_height));
	buttons_hbox->set_size(Size2(in_dialog_size.x - margins + trailing, buttons_height));

	footer_panel->set_position(Point2(0, in_dialog_size.y - _get_footer_height()));
	footer_panel->set_size(Size2(in_dialog_size.x, _get_footer_height()));
}

// The footer is a full-width strip behind the buttons. It needs the theme to give one and a button to show.
bool AcceptDialog::_has_footer() const {
	return footer_themed && buttons_hbox->get_bound_minimum_size().y > 0;
}

float AcceptDialog::_get_footer_height() const {
	const float buttons_height = buttons_hbox->get_bound_minimum_size().y;
	return buttons_height + (_has_footer() ? theme_cache.footer_style->get_minimum_size().y : theme_cache.buttons_separation);
}

void AcceptDialog::_update_ok_text() {
	String prev_text = ok_button->get_text();
	String new_text = default_ok_text;

	if (!ok_text.is_empty()) {
		new_text = ok_text;
	}

	if (new_text == prev_text) {
		return;
	}
	ok_button->set_text(new_text);

	child_controls_changed();
	if (is_visible()) {
		_update_child_rects();
	}
}

Size2 AcceptDialog::_get_contents_minimum_size() const {
	// First, we then iterate over the label and any other custom controls
	// to try and find the size that encompasses all content.
	Size2 content_minsize;
	for (int i = 0; i < get_child_count(); i++) {
		Control *c = Object::cast_to<Control>(get_child(i));
		if (!c) {
			continue;
		}

		// Buttons will be included afterwards.
		// The panel only displays the stylebox and doesn't contribute to the size.
		if (c == buttons_hbox || c == bg_panel || c == footer_panel || c->is_set_as_top_level()) {
			continue;
		}

		Size2 child_minsize = c->get_bound_minimum_size();
		content_minsize = child_minsize.max(content_minsize);
	}

	// Then we add buttons. Horizontally we're interested in whichever
	// value is the biggest. Vertically the footer adds to the overall size.
	float buttons_width = buttons_hbox->get_bound_minimum_size().x;
	if (_has_footer()) {
		// The row is padded by the footer margins, not the panel margins added below.
		buttons_width += theme_cache.footer_style->get_minimum_size().x - theme_cache.panel_style->get_minimum_size().x;
	}
	content_minsize.x = MAX(buttons_width, content_minsize.x);
	content_minsize.y += _get_footer_height();

	// Then we take the background panel as it provides the offsets,
	// which are always added to the minimum size.
	if (theme_cache.panel_style.is_valid()) {
		content_minsize += theme_cache.panel_style->get_minimum_size();
	}

	return content_minsize;
}

void AcceptDialog::set_default_ok_text(const String &in_text) {
	if (default_ok_text == in_text) {
		return;
	}
	default_ok_text = in_text;
	_update_ok_text();
	notify_property_list_changed();
}

void AcceptDialog::_custom_action(const String &in_action_arg) {
	emit_signal(CACHED_NAME("custom_action"), in_action_arg);
	custom_action(in_action_arg);
}

void AcceptDialog::_button_visibility_changed(Button *button) {
	Control *bound_spacer = Object::cast_to<Control>(button->get_meta("__bound_spacer"));
	if (bound_spacer) {
		bound_spacer->set_visible(button->is_visible());
	}
}

Button *AcceptDialog::add_button(const String &in_text, bool in_right_arg, const String &in_action_arg) {
	Button *button = heap_new(Button);
	button->set_text(in_text);

	Control *bound_spacer;
	if (in_right_arg) {
		buttons_hbox->add_child(button);
		bound_spacer = buttons_hbox->add_spacer();
	} else {
		buttons_hbox->add_child(button);
		buttons_hbox->move_child(button, 0);
		bound_spacer = buttons_hbox->add_spacer(true);
	}
	button->set_meta("__bound_spacer", bound_spacer);

	button->connect(SCENE_NAME(visibility_changed), member_callable(this, &AcceptDialog::_button_visibility_changed).bind(button));

	child_controls_changed();
	if (is_visible()) {
		_update_child_rects();
	}

	if (!in_action_arg.is_empty()) {
		button->connect(SCENE_NAME(pressed), member_callable(this, &AcceptDialog::_custom_action).bind(in_action_arg));
	}

	return button;
}

Button *AcceptDialog::add_cancel_button(const String &in_cancel) {
	String c = in_cancel;
	if (in_cancel.is_empty()) {
		c = ETR("Cancel");
	}

	Button *b = swap_cancel_ok ? add_button(c, true) : add_button(c);
	// A theme may style the cancel action apart from the confirm action. Without the variation it falls back to Button.
	b->set_theme_type_variation("DialogCancelButton");

	b->connect(SCENE_NAME(pressed), member_callable(this, &AcceptDialog::_cancel_pressed));

	return b;
}

void AcceptDialog::remove_button(Button *in_button) {
	RETURN_IF_NULL(in_button);
	RETURN_IF_MSG(in_button->get_parent() != buttons_hbox, vformat("Cannot remove button %s as it does not belong to this dialog.", in_button->get_name()));
	RETURN_IF_MSG(in_button == ok_button, "Cannot remove dialog's OK button.");

	Control *bound_spacer = Object::cast_to<Control>(in_button->get_meta("__bound_spacer"));
	if (bound_spacer) {
		RETURN_IF_MSG(bound_spacer->get_parent() != buttons_hbox, vformat("Cannot remove button %s as its associated spacer does not belong to this dialog.", in_button->get_name()));
	}

	in_button->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &AcceptDialog::_button_visibility_changed));
	if (in_button->is_connected(SCENE_NAME(pressed), member_callable(this, &AcceptDialog::_custom_action))) {
		in_button->disconnect(SCENE_NAME(pressed), member_callable(this, &AcceptDialog::_custom_action));
	}
	if (in_button->is_connected(SCENE_NAME(pressed), member_callable(this, &AcceptDialog::_cancel_pressed))) {
		in_button->disconnect(SCENE_NAME(pressed), member_callable(this, &AcceptDialog::_cancel_pressed));
	}

	if (bound_spacer) {
		buttons_hbox->remove_child(bound_spacer);
		in_button->remove_meta("__bound_spacer");
		bound_spacer->queue_destroy();
	}
	buttons_hbox->remove_child(in_button);

	child_controls_changed();
	if (is_visible()) {
		_update_child_rects();
	}
}

void AcceptDialog::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_ok_button"), &AcceptDialog::get_ok_button);
	ClassRegistry::bind_method(D_METHOD("get_label"), &AcceptDialog::get_label);
	ClassRegistry::bind_method(D_METHOD("set_hide_on_ok", "enabled"), &AcceptDialog::set_hide_on_ok);
	ClassRegistry::bind_method(D_METHOD("get_hide_on_ok"), &AcceptDialog::get_hide_on_ok);
	ClassRegistry::bind_method(D_METHOD("set_close_on_escape", "enabled"), &AcceptDialog::set_close_on_escape);
	ClassRegistry::bind_method(D_METHOD("get_close_on_escape"), &AcceptDialog::get_close_on_escape);
	ClassRegistry::bind_method(D_METHOD("add_button", "text", "right", "action"), &AcceptDialog::add_button, DEFVAL(false), DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("add_cancel_button", "name"), &AcceptDialog::add_cancel_button);
	ClassRegistry::bind_method(D_METHOD("remove_button", "button"), &AcceptDialog::remove_button);
	ClassRegistry::bind_method(D_METHOD("register_text_enter", "line_edit"), &AcceptDialog::register_text_enter);
	ClassRegistry::bind_method(D_METHOD("set_text", "text"), &AcceptDialog::set_text);
	ClassRegistry::bind_method(D_METHOD("get_text"), &AcceptDialog::get_text);
	ClassRegistry::bind_method(D_METHOD("set_autowrap", "autowrap"), &AcceptDialog::set_autowrap);
	ClassRegistry::bind_method(D_METHOD("has_autowrap"), &AcceptDialog::has_autowrap);
	ClassRegistry::bind_method(D_METHOD("set_ok_button_text", "text"), &AcceptDialog::set_ok_button_text);
	ClassRegistry::bind_method(D_METHOD("get_ok_button_text"), &AcceptDialog::get_ok_button_text);

	ADD_SIGNAL(MethodInfo("confirmed"));
	ADD_SIGNAL(MethodInfo("canceled"));
	ADD_SIGNAL(MethodInfo("custom_action", PropertyInfo(Variant::STRING_NAME, "action")));

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "ok_button_text"), "set_ok_button_text", "get_ok_button_text");

	ADD_GROUP("Dialog", "dialog_");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "dialog_text", PROPERTY_HINT_MULTILINE_TEXT), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "dialog_hide_on_ok"), "set_hide_on_ok", "get_hide_on_ok");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "dialog_close_on_escape"), "set_close_on_escape", "get_close_on_escape");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "dialog_autowrap"), "set_autowrap", "has_autowrap");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, AcceptDialog, panel_style, "panel");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, AcceptDialog, footer_style, "footer");
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, AcceptDialog, buttons_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, AcceptDialog, buttons_min_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, AcceptDialog, buttons_min_height);

	ADD_CLASS_DEPENDENCY("Button");
}

void AcceptDialog::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "ok_button_text") {
		in_property.hint = PROPERTY_HINT_PLACEHOLDER_TEXT;
		in_property.hint_string = default_ok_text;
	}
}

void AcceptDialog::set_swap_cancel_ok(bool in_swap) {
	swap_cancel_ok = in_swap;
}

AcceptDialog::AcceptDialog() {
	set_wrap_controls(true);
	set_visible(false);
	set_transient(true);
	set_exclusive(true);
	set_clamp_to_embedder(true);
	set_keep_title_visible(true);

	set_flag(FLAG_MINIMIZE_DISABLED, true);
	set_flag(FLAG_MAXIMIZE_DISABLED, true);

	bg_panel = heap_new(Panel);
	add_child(bg_panel, false, INTERNAL_MODE_FRONT);

	footer_panel = heap_new(Panel);
	add_child(footer_panel, false, INTERNAL_MODE_FRONT);

	buttons_hbox = heap_new(HBoxContainer);

	message_label = heap_new(Label);
	message_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	message_label->set_anchor(SIDE_RIGHT, Control::ANCHOR_END);
	message_label->set_anchor(SIDE_BOTTOM, Control::ANCHOR_END);
	add_child(message_label, false, INTERNAL_MODE_FRONT);

	add_child(buttons_hbox, false, INTERNAL_MODE_BACK);

	buttons_hbox->add_spacer();
	ok_button = heap_new(Button);
	// The editor theme draws this as the primary action. A theme without the variation falls back to Button.
	ok_button->set_theme_type_variation("DialogOkButton");
	set_default_ok_text(ETR("OK"));
	buttons_hbox->add_child(ok_button);
	// Ensure hiding OK button will hide one of the initial spacers.
	Control *bound_spacer = buttons_hbox->add_spacer();
	ok_button->set_meta("__bound_spacer", bound_spacer);
	ok_button->connect(SCENE_NAME(visibility_changed), member_callable(this, &AcceptDialog::_button_visibility_changed).bind(ok_button));

	ok_button->connect(SCENE_NAME(pressed), member_callable(this, &AcceptDialog::_ok_pressed));

	set_default_title(ETR("Alert!"));
}

AcceptDialog::~AcceptDialog() {
}

// ConfirmationDialog

void ConfirmationDialog::set_cancel_button_text(String in_cancel_button_text) {
	cancel->set_text(in_cancel_button_text);
}

String ConfirmationDialog::get_cancel_button_text() const {
	return cancel->get_text();
}

void ConfirmationDialog::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_cancel_button"), &ConfirmationDialog::get_cancel_button);
	ClassRegistry::bind_method(D_METHOD("set_cancel_button_text", "text"), &ConfirmationDialog::set_cancel_button_text);
	ClassRegistry::bind_method(D_METHOD("get_cancel_button_text"), &ConfirmationDialog::get_cancel_button_text);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "cancel_button_text"), "set_cancel_button_text", "get_cancel_button_text");

	ADD_CLASS_DEPENDENCY("Button");
}

Button *ConfirmationDialog::get_cancel_button() {
	return cancel;
}

ConfirmationDialog::ConfirmationDialog() {
	set_default_title(ETR("Please Confirm..."));
	set_min_size(Size2(200, 70));

	cancel = add_cancel_button();
}
