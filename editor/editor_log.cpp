/**************************************************************************/
/*  editor_log.cpp                                                        */

#include "editor_log.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/message_queue.h"
#include "core/object/undo_redo.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/version.h"
#include "editor/docks/editor_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/log_problems_view.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_board.h"
#include "scene/resources/font.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "systems/display/display_system.h"

// A rich message is filtered and counted as a standard one, so it has no entry of its own.
static constexpr EditorLog::MessageType FILTERS[] = { EditorLog::MSG_TYPE_ERROR, EditorLog::MSG_TYPE_WARNING, EditorLog::MSG_TYPE_STD, EditorLog::MSG_TYPE_EDITOR };

static EditorLog::MessageType filter_of(EditorLog::MessageType in_type_arg) {
	return in_type_arg == EditorLog::MSG_TYPE_STD_RICH ? EditorLog::MSG_TYPE_STD : in_type_arg;
}

void EditorLog::_error_handler(void *in_self, const char *in_func_arg, const char *in_file, int in_line, const char *in_error_arg, const char *in_errorexp, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	EditorLog *self = static_cast<EditorLog *>(in_self);

	String err_str;
	if (in_errorexp && in_errorexp[0]) {
		err_str = String::utf8(in_errorexp).replace("[", "[lb]");
	} else {
		err_str = vformat("[url]%s:%d[/url] - %s", String::utf8(in_file).replace("[", "[lb]"), in_line, String::utf8(in_error_arg).replace("[", "[lb]"));
	}

	MessageType message_type = in_type_arg == ERR_HANDLER_WARNING ? MSG_TYPE_WARNING : MSG_TYPE_ERROR;

	if (!Thread::is_main_thread()) {
		MessageQueue::get_main_singleton()->push_callable(member_callable(self, &EditorLog::add_message), err_str, message_type);
	} else {
		self->add_message(err_str, message_type);
	}
}

void EditorLog::_update_theme() {
	const Ref<Font> normal_font = get_theme_font(CACHED_NAME("output_source"), EditorStringName(EditorFonts));
	if (normal_font.is_valid()) {
		log->add_theme_font_override("normal_font", normal_font);
	}

	const Ref<Font> bold_font = get_theme_font(CACHED_NAME("output_source_bold"), EditorStringName(EditorFonts));
	if (bold_font.is_valid()) {
		log->add_theme_font_override("bold_font", bold_font);
	}

	const Ref<Font> italics_font = get_theme_font(CACHED_NAME("output_source_italic"), EditorStringName(EditorFonts));
	if (italics_font.is_valid()) {
		log->add_theme_font_override("italics_font", italics_font);
	}

	const Ref<Font> bold_italics_font = get_theme_font(CACHED_NAME("output_source_bold_italic"), EditorStringName(EditorFonts));
	if (bold_italics_font.is_valid()) {
		log->add_theme_font_override("bold_italics_font", bold_italics_font);
	}

	const Ref<Font> mono_font = get_theme_font(CACHED_NAME("output_source_mono"), EditorStringName(EditorFonts));
	if (mono_font.is_valid()) {
		log->add_theme_font_override("mono_font", mono_font);
	}

	// Disable padding for highlighted background/foreground to prevent highlights from overlapping on close lines.
	// This also better matches terminal output, which does not use any form of padding.
	log->add_theme_constant_override("text_highlight_h_padding", 0);
	log->add_theme_constant_override("text_highlight_v_padding", 0);

	const int font_size = get_theme_font_size(CACHED_NAME("output_source_size"), EditorStringName(EditorFonts));
	log->begin_bulk_theme_override();
	log->add_theme_font_size_override("normal_font_size", font_size);
	log->add_theme_font_size_override("bold_font_size", font_size);
	log->add_theme_font_size_override("italics_font_size", font_size);
	log->add_theme_font_size_override("mono_font_size", font_size);
	log->end_bulk_theme_override();

	copy_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ActionCopy")));
	clear_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Clear")));
	search_box->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));

	theme_cache.error_color = get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
	theme_cache.error_icon = get_editor_theme_icon(CACHED_NAME("Error"));
	theme_cache.warning_color = get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
	theme_cache.warning_icon = get_editor_theme_icon(CACHED_NAME("Warning"));
	theme_cache.message_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor)) * Color(1, 1, 1, 0.6);
}

void EditorLog::_editor_settings_changed() {
	int new_line_limit = int(GET_EDITOR_SETTING("run/output/max_lines"));
	if (new_line_limit != line_limit) {
		line_limit = new_line_limit;
		_rebuild_log();
	}
}

void EditorLog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_load_state();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (!save_state_timer->is_stopped()) {
				_save_state();
				save_state_timer->stop();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			member_callable(this, &EditorLog::_update_theme).call_deferred();
			member_callable(this, &EditorLog::_rebuild_log).call_deferred();
		} break;
	}
}

void EditorLog::shortcut_input(const Ref<InputEvent> &in_event) {
	Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo()) {
		if (ED_IS_SHORTCUT("editor/open_search", in_event)) {
			// The search box hides while there is nothing to show but the engine's own lines.
			if (!tools->is_visible()) {
				segments->set_current(1);
				_refresh_view();
			}
			search_box->grab_focus();
			search_box->select_all();
			accept_event();
		}
	}
}

void EditorLog::_set_collapse(bool in_collapse) {
	collapse = in_collapse;
	save_state_timer->start();
	_rebuild_log();
}

void EditorLog::_save_state() {
	for (const MessageType type : FILTERS) {
		EditorSettings::get_singleton()->set_setting("_editor_log_filter_" + itos(type), shown[type]);
	}
	EditorSettings::get_singleton()->set_setting("_editor_log_collapse", collapse);
	EditorSettings::save();
}

void EditorLog::_load_state() {
	for (const MessageType type : FILTERS) {
		shown[type] = DEFINE_EDITOR_SETTING("_editor_log_filter_" + itos(type), true);
	}
	collapse = DEFINE_EDITOR_SETTING("_editor_log_collapse", false);
}

void EditorLog::_meta_clicked(const String &in_meta) {
	if (!in_meta.contains_char(':')) {
		return;
	}
	const PackedStringArray parts = in_meta.rsplit(":", true, 1);
	String path = parts[0];
	const int line = parts[1].to_int() - 1;

	if (path.begins_with("res://")) {
		_open_place(path, line + 1);
	} else if (path.has_extension("cpp") || path.has_extension("h") || path.has_extension("mm") || path.has_extension("hpp")) {
		// Orblit source file. Try to open it in external editor.
		if (path.begins_with("./") || path.begins_with(".\\")) {
			// Relative path. Convert to absolute, using executable path as reference.
			path = path.trim_prefix("./").trim_prefix(".\\");
			const String absolute_path = OS::get_singleton()->get_executable_path().get_base_dir().get_base_dir().path_join(path);
			if (FileAccess::exists(absolute_path)) {
				path = absolute_path;
			}
		}

		if (!FileAccess::exists(path)) {
			// The file does not exist. Try on GitHub instead.
			String branch = "master";
			if (str_compare(ORBLIT_VERSION_BUILD, "official") == 0) {
				// In official builds it's safe to use specific commit hash, so the line number is more accurate.
				branch = ORBLIT_VERSION_HASH;
			}
			OS::get_singleton()->shell_open(vformat("https://github.com/ChxisB/orblit/blob/%s/%s#L%d", branch, path, line + 1));
			return;
		}

		if (!ScriptEditorPlugin::open_in_external_editor(path, line, -1, true)) {
			OS::get_singleton()->shell_open(path);
		}
	} else {
		OS::get_singleton()->shell_open(in_meta);
	}
}

// A graph script's place is a function and a step. Any other is a line, counted from one.
void EditorLog::_open_place(const String &in_path, int in_line) {
	const String function = problem_function(in_path);
	const String path = problem_file(in_path);
	if (!ResourceLoader::exists(path)) {
		return;
	}
	const Ref<Resource> res = ResourceLoader::load(path);
	ScriptEditor *scripts = ScriptEditor::get_singleton();
	scripts->edit(res, function.is_empty() ? in_line - 1 : -1, 0);
	EditorNode *editor_node = EditorNode::get_singleton();
	if (res.is_valid() && editor_node->get_editor_selection_history()->get_current() != res->get_instance_id()) {
		// Avoid re-editing the current script without the clicked line number.
		editor_node->push_item(res.ptr(), "", true);
	}
	scripts->focus_script_editor(res);
	GraphScriptEditor *graph = Object::cast_to<GraphScriptEditor>(scripts->get_current_editor());
	if (graph && !function.is_empty()) {
		graph->show_step(function, in_line);
	}
}

void EditorLog::_clear_request() {
	log->clear();
	messages.clear();
	for (int &count : counts) {
		count = 0;
	}
	_rebuild_digest();
	_set_dock_tab_icon(Ref<Texture2D>());
}

void EditorLog::_copy_request() {
	DisplaySystem::get_singleton()->clipboard_set(log->get_parsed_text());
}

Array EditorLog::list_messages(int in_limit) const {
	static const char *TYPE_NAMES[] = { "output", "error", "output", "warning", "editor" };
	Array found;
	for (int i = MAX(0, messages.size() - in_limit); i < messages.size(); i++) {
		const LogMessage &message = messages[i];
		Dictionary entry;
		entry["type"] = TYPE_NAMES[message.type];
		entry["text"] = message.text;
		if (message.count > 1) {
			entry["count"] = message.count;
		}
		found.push_back(entry);
	}
	return found;
}

void EditorLog::clear() {
	_clear_request();
}

void EditorLog::_process_message(LogMessage in_message) {
	const int last = messages.size() - 1;
	const bool continuation = last >= 0 && !messages[last].clear;
	if (last >= 0 && messages[last].text == in_message.text && messages[last].type == in_message.type && messages[last].from_game == in_message.from_game) {
		// If previous message is the same as the new one, increase previous count rather than adding another
		// instance to the messages list.
		LogMessage &previous = messages.write[last];
		previous.count++;
		previous.clock = in_message.clock;

		_add_log_line(previous, collapse);
	} else {
		// Different message to the previous one received.
		_add_log_line(in_message);
		messages.push_back(in_message);
	}

	counts[filter_of(in_message.type)]++;
	_add_to_digest(in_message, 1, continuation);
	_queue_view_refresh();
}

void EditorLog::_add_lines(const String &in_text, MessageType in_type_arg, bool in_from_game) {
	// Make text split by new lines their own message.
	// See #41321 for reasoning. At time of writing, multiple print()'s in running projects
	// get grouped together and sent to the editor log as one message. This can mess with the
	// search functionality (see the comments on the PR above for more details). This behavior
	// also matches that of other IDE's.
	const Vector<String> lines = in_text.split("\n", true);
	const String clock = Time::get_singleton()->get_time_string_from_system();

	for (int i = 0; i < lines.size(); i++) {
		LogMessage message(lines[i], in_type_arg, i == lines.size() - 1);
		message.from_game = in_from_game;
		message.clock = clock;
		_process_message(message);
	}
}

void EditorLog::add_message(const String &in_msg_arg, MessageType in_type_arg) {
	_add_lines(in_msg_arg, in_type_arg, false);
}

void EditorLog::add_game_message(const String &in_msg_arg, MessageType in_type_arg) {
	_add_lines(in_msg_arg, in_type_arg, true);
}

void EditorLog::_add_to_digest(LogMessage &in_message, int in_count, bool in_continuation) {
	if (!_check_display_message(in_message)) {
		return;
	}
	LogEntry entry;
	entry.text = in_message.text;
	entry.clock = in_message.clock;
	if (in_message.type == MSG_TYPE_ERROR) {
		entry.severity = LogSeverity::ERROR;
	} else if (in_message.type == MSG_TYPE_WARNING) {
		entry.severity = LogSeverity::WARNING;
	}
	entry.from_game = in_message.from_game;
	entry.rich = in_message.type == MSG_TYPE_STD_RICH;
	entry.continuation = in_continuation;
	entry.count = in_count;
	digest.add(entry);
}

void EditorLog::_rebuild_digest() {
	digest = LogDigest();
	problems->reset();
	bool continuation = false;
	for (int i = 0; i < messages.size(); i++) {
		_add_to_digest(messages.write[i], messages[i].count, continuation);
		continuation = !messages[i].clear;
	}
	_queue_view_refresh();
}

// A game can print many times a frame, so the panel is drawn once after them.
void EditorLog::_queue_view_refresh() {
	if (view_queued) {
		return;
	}
	view_queued = true;
	member_callable(this, &EditorLog::_refresh_view).call_deferred();
}

void EditorLog::_refresh_view() {
	view_queued = false;
	// The theme is read while drawing, and only a panel in the tree has it.
	if (!is_inside_stage()) {
		return;
	}
	const bool everything = segments->get_current() == 1;
	const int count = digest.problems.size();
	// With nothing to sort through, the header is the name alone.
	const bool quiet = !everything && count == 0 && digest.said.is_empty() && search_box->get_text().is_empty();
	heading->set_visible(quiet);
	segments->set_visible(!quiet);
	tools->set_visible(!quiet);
	if (count == 0) {
		problems_segment->set_text(TTR("Problems"));
	} else {
		problems_segment->set_text(vformat(digest.unlisted > 0 ? TTR("Problems %d+") : TTR("Problems %d"), count));
	}
	log->set_visible(everything);
	problems->set_visible(!everything);
	if (!everything) {
		problems->show_digest(digest, !shown[MSG_TYPE_ERROR] || !shown[MSG_TYPE_WARNING]);
	}
}

void EditorLog::_show_everything() {
	segments->set_current(1);
	_queue_view_refresh();
}

void EditorLog::_set_dock_tab_icon(Ref<Texture2D> in_icon) {
	set_dock_icon(in_icon);
	set_force_show_icon(in_icon.is_valid());
}

void EditorLog::register_undo_redo(UndoRedo *in_undo_redo) {
	in_undo_redo->set_commit_notify_callback(_undo_redo_cbk, this);
}

void EditorLog::_undo_redo_cbk(void *in_self, const String &in_name_arg) {
	EditorLog *self = static_cast<EditorLog *>(in_self);
	self->add_message(in_name_arg, EditorLog::MSG_TYPE_EDITOR);
}

void EditorLog::_rebuild_log() {
	_rebuild_digest();
	if (messages.is_empty()) {
		return;
	}

	log->clear();

	int line_count = 0;
	int start_message_index = 0;
	int initial_skip = 0;

	// Search backward for starting place.
	for (start_message_index = messages.size() - 1; start_message_index >= 0; start_message_index--) {
		LogMessage msg = messages[start_message_index];
		if (collapse) {
			if (_check_display_message(msg)) {
				line_count++;
			}
		} else {
			// If not collapsing, log each instance on a line.
			for (int i = 0; i < msg.count; i++) {
				if (_check_display_message(msg)) {
					line_count++;
				}
			}
		}
		if (line_count >= line_limit) {
			initial_skip = line_count - line_limit;
			break;
		}
		if (start_message_index == 0) {
			break;
		}
	}

	for (int msg_idx = start_message_index; msg_idx < messages.size(); msg_idx++) {
		LogMessage msg = messages[msg_idx];

		if (collapse) {
			// If collapsing, only log one instance of the message.
			_add_log_line(msg);
		} else {
			// If not collapsing, log each instance on a line.
			for (int i = initial_skip; i < msg.count; i++) {
				initial_skip = 0;
				_add_log_line(msg);
			}
		}
	}
}

bool EditorLog::_check_display_message(LogMessage &in_message) {
	const bool filter_active = shown[filter_of(in_message.type)];
	String search_text = search_box->get_text();

	if (search_text.is_empty()) {
		return filter_active;
	}

	bool search_match = in_message.text.containsn(search_text);

	// If not found and message contains BBCode tags, also check the parsed text
	if (!search_match && in_message.text.contains_char('[')) {
		// Lazy initialize the BBCode parser
		if (!bbcode_parser) {
			bbcode_parser = heap_new(RichTextLabel);
			bbcode_parser->set_use_bbcode(true);
		}

		// Ensure clean state for each message
		bbcode_parser->clear();
		bbcode_parser->parse_bbcode(in_message.text);
		String parsed_text = bbcode_parser->get_parsed_text();
		search_match = parsed_text.containsn(search_text);
	}

	return filter_active && search_match;
}

void EditorLog::_add_log_line(LogMessage &in_message, bool in_replace_previous) {
	if (!is_inside_stage()) {
		// The log will be built all at once when it enters the tree and has its theme items.
		return;
	}

	if (unlikely(log->is_updating())) {
		// The new message arrived during log RTL text processing/redraw (invalid BiDi control characters / font error), ignore it to avoid RTL data corruption.
		return;
	}

	// Only add the message to the log if it passes the filters.
	if (!_check_display_message(in_message)) {
		return;
	}

	if (in_replace_previous) {
		// Remove last line if replacing, as it will be replace by the next added line.
		// Why "- 2"? RichTextLabel is weird. When you add a line with add_newline(), it also adds an element to the list of lines which is null/blank,
		// but it still counts as a line. So if you remove the last line (count - 1) you are actually removing nothing...
		log->remove_paragraph(log->get_paragraph_count() - 2);
	}

	switch (in_message.type) {
		case MSG_TYPE_STD: {
		} break;
		case MSG_TYPE_STD_RICH: {
		} break;
		case MSG_TYPE_ERROR: {
			log->push_color(theme_cache.error_color);
			Ref<Texture2D> icon = theme_cache.error_icon;
			log->add_image(icon);
			log->push_bold();
			log->add_text(U" ERROR: ");
			log->pop(); // bold
			_set_dock_tab_icon(icon);
		} break;
		case MSG_TYPE_WARNING: {
			log->push_color(theme_cache.warning_color);
			Ref<Texture2D> icon = theme_cache.warning_icon;
			log->add_image(icon);
			log->push_bold();
			log->add_text(U" WARNING: ");
			log->pop(); // bold
			_set_dock_tab_icon(icon);
		} break;
		case MSG_TYPE_EDITOR: {
			// Distinguish editor messages from messages printed by the project
			log->push_color(theme_cache.message_color);
		} break;
	}

	// If collapsing, add the count of this message in bold at the start of the line.
	if (collapse && in_message.count > 1) {
		log->push_bold();
		log->add_text(vformat("(%s) ", itos(in_message.count)));
		log->pop();
	}

	// Note that errors and warnings only support BBCode in the file part of the message.
	if (in_message.type == MSG_TYPE_STD_RICH || in_message.type == MSG_TYPE_ERROR || in_message.type == MSG_TYPE_WARNING) {
		log->append_text(in_message.text);
	} else {
		log->add_text(in_message.text);
	}
	if (in_message.clear || in_message.type != MSG_TYPE_STD_RICH) {
		log->pop_all(); // Pop all unclosed tags.
	}
	log->add_newline();

	if (in_replace_previous) {
		// Force sync last line update (skip if number of unprocessed log messages is too large to avoid editor lag).
		if (log->get_pending_paragraphs() < 100) {
			log->wait_until_finished();
		}
	}

	while (log->get_paragraph_count() > line_limit + 1) {
		log->remove_paragraph(0, true);
	}
}

void EditorLog::_search_changed(const String &in_text) {
	_rebuild_log();
}

void EditorLog::_fill_menu() {
	static constexpr const char *LABELS[] = { TTRC("Errors"), TTRC("Warnings"), TTRC("Messages"), TTRC("Editor Messages") };
	PopupMenu *menu = more->get_popup();
	menu->clear();
	for (int i = 0; i < 4; i++) {
		menu->add_check_item(vformat("%s %d", TTR(LABELS[i]), counts[FILTERS[i]]), FILTERS[i]);
		menu->set_item_checked(-1, shown[FILTERS[i]]);
	}
	menu->add_separator();
	menu->add_check_item(TTRC("Collapse Duplicates"), MENU_COLLAPSE);
	menu->set_item_checked(-1, collapse);
}

void EditorLog::_menu_picked(int in_id) {
	if (in_id == MENU_COLLAPSE) {
		_set_collapse(!collapse);
		return;
	}
	shown[in_id] = !shown[in_id];
	save_state_timer->start();
	_rebuild_log();
}

void EditorLog::_build_header(Control *in_column) {
	HFlowContainer *header = heap_new(HFlowContainer);
	in_column->add_child(header);

	HBoxContainer *left = heap_new(HBoxContainer);
	left->set_h_size_flags(SIZE_EXPAND_FILL);
	header->add_child(left);

	heading = heap_new(Label(TTRC("Output")));
	heading->set_theme_type_variation("HeaderSmall");
	heading->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	left->add_child(heading);

	segments = heap_new(EditorSegments);
	problems_segment = segments->add_segment(TTRC("Problems"));
	for (Button *segment : { problems_segment, segments->add_segment(TTRC("Everything")) }) {
		segment->connect(SCENE_NAME(pressed), member_callable(this, &EditorLog::_queue_view_refresh));
	}
	left->add_child(segments);

	tools = heap_new(HBoxContainer);
	header->add_child(tools);
	_build_tools();

	more = heap_new(EditorMoreButton);
	more->connect("about_to_popup", member_callable(this, &EditorLog::_fill_menu));
	more->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorLog::_menu_picked));
	header->add_child(more);
}

void EditorLog::_build_tools() {
	search_box = heap_new(LineEdit);
	search_box->set_custom_minimum_size(Vector2(180 * EDSCALE, 0));
	search_box->set_placeholder(TTRC("Search messages"));
	search_box->set_accessibility_name(TTRC("Search messages"));
	search_box->set_clear_button_enabled(true);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &EditorLog::_search_changed));
	tools->add_child(search_box);

	copy_button = heap_new(Button);
	copy_button->set_accessibility_name(TTRC("Copy All Messages"));
	copy_button->set_tooltip_text(TTRC("Copy All Messages"));
	copy_button->set_theme_type_variation("BottomPanelButton");
	copy_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	copy_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorLog::_copy_request));
	tools->add_child(copy_button);

	clear_button = heap_new(Button);
	clear_button->set_accessibility_name(TTRC("Clear Log"));
	clear_button->set_theme_type_variation("BottomPanelButton");
	clear_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	clear_button->set_shortcut(ED_SHORTCUT("editor/clear_output", TTRC("Clear Output"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | Key::K));
	clear_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorLog::_clear_request));
	tools->add_child(clear_button);
}

void EditorLog::_build_log(Control *in_column) {
	log = heap_new(RichTextLabel);
	log->set_threaded(true);
	log->set_use_bbcode(true);
	log->set_scroll_follow(true);
	log->set_selection_enabled(true);
	log->set_context_menu_enabled(true);
	log->set_focus_mode(FOCUS_CLICK);
	log->set_v_size_flags(SIZE_EXPAND_FILL);
	log->set_h_size_flags(SIZE_EXPAND_FILL);
	log->set_deselect_on_focus_loss_enabled(false);
	log->connect("meta_clicked", member_callable(this, &EditorLog::_meta_clicked));
	log->hide();
	in_column->add_child(log);
}

EditorLog::EditorLog() {
	set_name(TTRC("Output"));
	set_icon_name("Output");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_output_bottom_panel", TTRC("Toggle Output Dock"), KeyModifierMask::ALT | Key::O));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_shortcut_input_enabled(true);
	set_shortcut_context(this);

	save_state_timer = heap_new(Timer);
	save_state_timer->set_wait_time(2);
	save_state_timer->set_one_shot(true);
	save_state_timer->connect("timeout", member_callable(this, &EditorLog::_save_state));
	add_child(save_state_timer);

	line_limit = int(GET_EDITOR_SETTING("run/output/max_lines"));
	EditorSettings::get_singleton()->connect("settings_changed", member_callable(this, &EditorLog::_editor_settings_changed));

	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_custom_minimum_size(Size2(0, 90 * EDSCALE));
	add_child(column);

	_build_header(column);
	problems = heap_new(LogProblemsView(member_callable(this, &EditorLog::_open_place)));
	problems->set_v_size_flags(SIZE_EXPAND_FILL);
	problems->get_engine_line()->connect(SCENE_NAME(pressed), member_callable(this, &EditorLog::_show_everything));
	column->add_child(problems);
	_build_log(column);

	add_message(ORBLIT_VERSION_FULL_NAME " (c) 2026-present Orblit Engine contributors.");

	eh.errfunc = _error_handler;
	eh.userdata = this;
	add_error_handler(&eh);
}

void EditorLog::deinit() {
	remove_error_handler(&eh);
}

EditorLog::~EditorLog() {
	heap_delete(bbcode_parser);
}
