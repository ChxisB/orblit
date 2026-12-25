/**************************************************************************/
/*  editor_log.h                                                          */

#pragma once

#include "core/os/thread.h"
#include "editor/docks/editor_dock.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/rich_text_label.h"

class Label;
class Timer;
class UndoRedo;

class EditorLog : public EditorDock {
	ORBLIT_CLASS(EditorLog, EditorDock);

public:
	enum MessageType {
		MSG_TYPE_STD,
		MSG_TYPE_ERROR,
		MSG_TYPE_STD_RICH,
		MSG_TYPE_WARNING,
		MSG_TYPE_EDITOR,
	};

private:
	struct LogMessage {
		String text;
		MessageType type;
		int count = 1;
		bool clear = true;
		// When the message was last written, as HH:MM:SS.
		String time;

		LogMessage() {}

		LogMessage(const String &in_text, MessageType in_type_arg, bool in_clear) :
				text(in_text),
				type(in_type_arg),
				clear(in_clear) {
		}
	};

	struct {
		Ref<Texture2D> error_icon;
		Ref<Texture2D> warning_icon;
		Ref<Texture2D> info_icon;

		Color message_color;
		Color time_color;
	} theme_cache;

	// Encapsulates all data and functionality regarding filters.
	struct LogFilter {
	private:
		// Force usage of set method since it has functionality built-in.
		int message_count = 0;
		bool active = true;
		// The chip shows this word before the count.
		String label;

		String _chip_text() const {
			return vformat("%s %d", TTR(label), message_count);
		}

	public:
		MessageType type;
		Button *toggle_button = nullptr;

		void initialize_button(const String &in_label, const String &in_name_arg, const String &in_tooltip, Callable in_toggled_callback) {
			label = in_label;
			toggle_button = heap_new(Button);
			toggle_button->set_toggle_mode(true);
			toggle_button->set_pressed(true);
			toggle_button->set_text(_chip_text());
			toggle_button->set_accessibility_name(in_name_arg);
			toggle_button->set_tooltip_text(in_tooltip);
			toggle_button->set_focus_mode(FOCUS_ACCESSIBILITY);
			toggle_button->set_theme_type_variation("EditorLogFilterButton");
			// When toggled call the callback and pass the MessageType this button is for.
			toggle_button->connect(SCENE_NAME(toggled), in_toggled_callback.bind(type));
		}

		int get_message_count() {
			return message_count;
		}

		// The widest text the chip shows, so it does not resize as the count grows.
		String get_wide_text() const {
			return vformat("%s 0000", TTR(label));
		}

		void set_message_count(int in_count) {
			message_count = in_count;
			toggle_button->set_text(_chip_text());
		}

		bool is_active() {
			return active;
		}

		void set_active(bool in_active) {
			toggle_button->set_pressed(in_active);
			active = in_active;
		}

		LogFilter(MessageType in_type_arg) :
				type(in_type_arg) {
		}
	};

	int line_limit = 10000;

	Vector<LogMessage> messages;
	// Maps MessageTypes to LogFilters for convenient access and storage (don't need 1 member per filter).
	HashMap<MessageType, LogFilter *> type_filter_map;

	RichTextLabel *log = nullptr;

	Button *copy_button = nullptr;
	Button *clear_button = nullptr;
	Label *count_label = nullptr;

	Button *collapse_button = nullptr;
	bool collapse = false;

	LineEdit *search_box = nullptr;

	// Reusable RichTextLabel for BBCode parsing during search
	RichTextLabel *bbcode_parser = nullptr;

	bool is_loading_state = false; // Used to disable saving requests while loading (some signals from buttons will try to trigger a save, which happens during loading).
	Timer *save_state_timer = nullptr;

	static void _error_handler(void *in_self, const char *in_func_arg, const char *in_file, int in_line, const char *in_error_arg, const char *in_errorexp, bool in_editor_notify, ErrorHandlerType in_type_arg);

	ErrorHandlerList eh;

	//void _dragged(const Point2& in_ofs);
	void _meta_clicked(const String &in_meta);
	void _clear_request();
	static void _undo_redo_cbk(void *in_self, const String &in_name_arg);

	void _copy_request();
	String _get_plain_text(const LogMessage &in_message);
	RichTextLabel *_get_bbcode_parser();
	void _update_count();
	void _add_icon(const Ref<Texture2D> &in_icon, const Color &in_modulate, const String &in_alt_text);
	void _add_line_start(const LogMessage &in_message);

	void _rebuild_log();
	void _add_log_line(LogMessage &in_message, bool in_replace_previous = false);
	bool _check_display_message(LogMessage &in_message);

	void _set_filter_active(bool in_active, MessageType in_message_type);
	void _search_changed(const String &in_text);

	void _process_message(const String &in_msg_arg, MessageType in_type_arg, bool in_clear);
	void _reset_message_counts();
	void _set_dock_tab_icon(Ref<Texture2D> in_icon);

	void _set_collapse(bool in_collapse);

	void _start_state_save_timer();
	void _save_state();
	void _load_state();

	void _update_theme();
	void _editor_settings_changed();

protected:
	void _notification(int in_what);
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	// One message as it reads when copied out of the log.
	static String get_plain_line(const String &in_time, MessageType in_type_arg, const String &in_text, int in_count);

	void add_message(const String &in_msg_arg, MessageType in_type_arg = MSG_TYPE_STD);
	void register_undo_redo(UndoRedo *in_undo_redo);
	void deinit();

	void clear();

	EditorLog();
	~EditorLog();
};

DECLARE_VARIANT_ENUM(EditorLog::MessageType);
