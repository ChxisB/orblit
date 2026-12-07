/**************************************************************************/
/*  editor_toaster.h                                                      */

#pragma once

#include "scene/ui/box_container.h"

class Button;
class PanelContainer;
class StyleBoxFlat;

class EditorToaster : public HBoxContainer {
	ORBLIT_CLASS(EditorToaster, HBoxContainer);
	friend class TestEditorToasterAccessor;

public:
	enum Severity {
		SEVERITY_INFO = 0,
		SEVERITY_WARNING,
		SEVERITY_ERROR,
	};

private:
	ErrorHandlerList eh;

	Ref<StyleBoxFlat> info_panel_style_background;
	Ref<StyleBoxFlat> warning_panel_style_background;
	Ref<StyleBoxFlat> error_panel_style_background;

	Ref<StyleBoxFlat> info_panel_style_progress;
	Ref<StyleBoxFlat> warning_panel_style_progress;
	Ref<StyleBoxFlat> error_panel_style_progress;

	Button *main_button = nullptr;
	PanelContainer *disable_notifications_panel = nullptr;
	Button *disable_notifications_button = nullptr;

	VBoxContainer *vbox_container = nullptr;
	const int max_temporary_count = 5;
	struct Toast {
		Severity severity = SEVERITY_INFO;

		// Timing.
		real_t duration = -1.0;
		real_t remaining_time = 0.0;
		bool popped = false;

		// Buttons
		Button *copy_button = nullptr;
		Button *close_button = nullptr;

		// Messages
		String message;
		String tooltip;
		int count = 0;
		Label *message_label = nullptr;
		Label *message_count_label = nullptr;
	};
	HashMap<Control *, Toast> toasts;

	bool is_processing_error = false; // Makes sure that we don't handle errors that are triggered within the EditorToaster error processing.

	const double default_message_duration = 5.0;

	static void _error_handler(void *in_self, const char *in_func_arg, const char *in_file, int in_line, const char *in_error_arg, const char *in_errorexp, bool in_editor_notify, ErrorHandlerType in_type_arg);
	static void _error_handler_impl(const String &in_file, int in_line, const String &in_error_arg, const String &in_errorexp, bool in_editor_notify, int in_type_arg);
	void _update_vbox_position();
	void _update_disable_notifications_button();
	void _auto_hide_or_free_toasts();

	void _draw_button();
	void _draw_progress(Control *panel);

	void _set_notifications_enabled(bool in_enabled);
	void _repop_old();
	void _popup_str(const String &in_message, Severity in_severity, const String &in_tooltip);
	void _toast_theme_changed(Control *in_control);

protected:
	static void register_members();
	static EditorToaster *singleton;

	void _notification(int in_what);

public:
	static EditorToaster *get_singleton();

	Control *popup(Control *in_control, Severity in_severity = SEVERITY_INFO, double in_time = 0.0, const String &in_tooltip = String());
	void popup_str(const String &in_message, Severity in_severity = SEVERITY_INFO, const String &in_tooltip = String());
	void close(Control *in_control);
	void instant_close(Control *in_control);
	void copy(Control *in_control);

	EditorToaster();
	~EditorToaster();
};

DECLARE_VARIANT_ENUM(EditorToaster::Severity);
