/**************************************************************************/
/*  editor_log.h                                                          */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/log_digest.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/rich_text_label.h"

class EditorSegments;
class HBoxContainer;
class Label;
class LogProblemsView;
class EditorMoreButton;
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
		// The running game sent it.
		bool from_game = false;
		String clock;

		LogMessage() {}

		LogMessage(const String &in_text, MessageType in_type_arg, bool in_clear) :
				text(in_text),
				type(in_type_arg),
				clear(in_clear) {
		}
	};

	static constexpr int TYPE_COUNT = MSG_TYPE_EDITOR + 1;
	// The menu under the three dots lists message types by their value, and this.
	static constexpr int MENU_COLLAPSE = TYPE_COUNT;

	struct {
		Color error_color;
		Ref<Texture2D> error_icon;

		Color warning_color;
		Ref<Texture2D> warning_icon;

		Color message_color;
	} theme_cache;

	int line_limit = 10000;

	Vector<LogMessage> messages;
	// Indexed by message type. A rich message counts and filters as a standard one.
	bool shown[TYPE_COUNT] = { true, true, true, true, true };
	int counts[TYPE_COUNT] = {};
	LogDigest digest;
	bool view_queued = false;

	RichTextLabel *log = nullptr;

	Label *heading = nullptr;
	EditorSegments *segments = nullptr;
	Button *problems_segment = nullptr;
	HBoxContainer *tools = nullptr;
	Button *copy_button = nullptr;
	Button *clear_button = nullptr;
	EditorMoreButton *more = nullptr;
	LogProblemsView *problems = nullptr;
	bool collapse = false;

	LineEdit *search_box = nullptr;

	// Reusable RichTextLabel for BBCode parsing during search
	RichTextLabel *bbcode_parser = nullptr;

	Timer *save_state_timer = nullptr;

	static void _error_handler(void *in_self, const char *in_func_arg, const char *in_file, int in_line, const char *in_error_arg, const char *in_errorexp, bool in_editor_notify, ErrorHandlerType in_type_arg);

	ErrorHandlerList eh;

	void _meta_clicked(const String &in_meta);
	void _open_place(const String &in_path, int in_line);
	void _clear_request();
	void _copy_request();
	static void _undo_redo_cbk(void *in_self, const String &in_name_arg);

	void _set_collapse(bool in_collapse);
	void _rebuild_log();
	void _add_log_line(LogMessage &in_message, bool in_replace_previous = false);
	bool _check_display_message(LogMessage &in_message);

	void _search_changed(const String &in_text);
	void _fill_menu();
	void _menu_picked(int in_id);

	void _add_lines(const String &in_text, MessageType in_type_arg, bool in_from_game);
	void _process_message(LogMessage in_message);
	void _add_to_digest(LogMessage &in_message, int in_count, bool in_continuation);
	void _rebuild_digest();
	void _queue_view_refresh();
	void _refresh_view();
	void _show_everything();
	void _set_dock_tab_icon(Ref<Texture2D> in_icon);

	void _build_header(Control *in_column);
	void _build_tools();
	void _build_log(Control *in_column);

	void _save_state();
	void _load_state();

	void _update_theme();
	void _editor_settings_changed();

protected:
	void _notification(int in_what);
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	void add_message(const String &in_msg_arg, MessageType in_type_arg = MSG_TYPE_STD);
	// What the running game printed or raised.
	void add_game_message(const String &in_msg_arg, MessageType in_type_arg);
	// The newest messages of the Output panel, oldest first, for the assistant tools.
	[[nodiscard]] Array list_messages(int in_limit) const;
	void register_undo_redo(UndoRedo *in_undo_redo);
	void deinit();

	void clear();

	EditorLog();
	~EditorLog();
};

DECLARE_VARIANT_ENUM(EditorLog::MessageType);
