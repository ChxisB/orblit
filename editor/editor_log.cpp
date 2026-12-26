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
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/font.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/panel_container.h"
#include "systems/display/display_system.h"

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

	const auto set_chip_icon = [this](MessageType in_type_arg, const StringName &in_icon) {
		LogFilter *filter = type_filter_map[in_type_arg];
		Button *button = filter->toggle_button;
		button->set_button_icon(get_editor_theme_icon(in_icon));
		button->set_custom_minimum_size(Vector2(button->get_minimum_size_for_text_and_icon(filter->get_wide_text(), button->get_button_icon()).x, 0));
	};
	set_chip_icon(MSG_TYPE_STD, CACHED_NAME("Popup"));
	set_chip_icon(MSG_TYPE_ERROR, CACHED_NAME("StatusError"));
	set_chip_icon(MSG_TYPE_WARNING, CACHED_NAME("StatusWarning"));
	set_chip_icon(MSG_TYPE_EDITOR, CACHED_NAME("Edit"));

	copy_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ActionCopy")));
	clear_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Clear")));
	collapse_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("CombineLines")));
	search_box->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));

	theme_cache.error_icon = get_editor_theme_icon(CACHED_NAME("Error"));
	theme_cache.warning_icon = get_editor_theme_icon(CACHED_NAME("Warning"));
	theme_cache.info_icon = get_editor_theme_icon(CACHED_NAME("Info"));
	theme_cache.message_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor)) * Color(1, 1, 1, 0.6);
	theme_cache.time_color = get_theme_color(CACHED_NAME("font_placeholder_color"), EditorStringName(Editor));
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
			search_box->grab_focus();
			search_box->select_all();
			accept_event();
		}
	}
}

void EditorLog::_set_collapse(bool in_collapse) {
	collapse = in_collapse;
	_start_state_save_timer();
	_rebuild_log();
}

void EditorLog::_start_state_save_timer() {
	if (!is_loading_state) {
		save_state_timer->start();
	}
}

void EditorLog::_save_state() {
	for (const KeyValue<MessageType, LogFilter *> &E : type_filter_map) {
		EditorSettings::get_singleton()->set_setting("_editor_log_filter_" + itos(E.key), E.value->is_active());
	}
	EditorSettings::get_singleton()->set_setting("_editor_log_collapse", collapse);
	EditorSettings::save();
}

void EditorLog::_load_state() {
	is_loading_state = true;

	for (const KeyValue<MessageType, LogFilter *> &E : type_filter_map) {
		E.value->set_active(DEFINE_EDITOR_SETTING("_editor_log_filter_" + itos(E.key), true));
	}
	collapse_button->set_pressed(DEFINE_EDITOR_SETTING("_editor_log_collapse", false));

	is_loading_state = false;
}

void EditorLog::_meta_clicked(const String &in_meta) {
	if (!in_meta.contains_char(':')) {
		return;
	}
	const PackedStringArray parts = in_meta.rsplit(":", true, 1);
	String path = parts[0];
	const int line = parts[1].to_int() - 1;

	if (path.begins_with("res://")) {
		if (ResourceLoader::exists(path)) {
			const Ref<Resource> res = ResourceLoader::load(path);
			ScriptEditor::get_singleton()->edit(res, line, 0);
			EditorNode *editor_node = EditorNode::get_singleton();
			if (res.is_valid() && editor_node->get_editor_selection_history()->get_current() != res->get_instance_id()) {
				// Avoid re-editing the current script without the clicked line number.
				editor_node->push_item(res.ptr(), "", true);
			}
			ScriptEditor::get_singleton()->focus_script_editor(res);
		}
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

void EditorLog::_clear_request() {
	log->clear();
	messages.clear();
	_reset_message_counts();
	_set_dock_tab_icon(Ref<Texture2D>());
}

void EditorLog::clear() {
	_clear_request();
}

void EditorLog::_process_message(const String &in_msg_arg, MessageType in_type_arg, bool in_clear) {
	if (messages.size() > 0 && messages[messages.size() - 1].text == in_msg_arg && messages[messages.size() - 1].type == in_type_arg) {
		// If previous message is the same as the new one, increase previous count rather than adding another
		// instance to the messages list.
		LogMessage &previous = messages.write[messages.size() - 1];
		previous.count++;
		// shortcut: with joining off, a rebuilt log gives every repeat the latest time. Keep a list if that matters.
		previous.time = Time::get_singleton()->get_time_string_from_system();

		_add_log_line(previous, collapse);
	} else {
		// Different message to the previous one received.
		LogMessage message(in_msg_arg, in_type_arg, in_clear);
		message.time = Time::get_singleton()->get_time_string_from_system();
		_add_log_line(message);
		messages.push_back(message);
	}

	type_filter_map[in_type_arg]->set_message_count(type_filter_map[in_type_arg]->get_message_count() + 1);
	_update_count();
}

void EditorLog::add_message(const String &in_msg_arg, MessageType in_type_arg) {
	// Make text split by new lines their own message.
	// See #41321 for reasoning. At time of writing, multiple print()'s in running projects
	// get grouped together and sent to the editor log as one message. This can mess with the
	// search functionality (see the comments on the PR above for more details). This behavior
	// also matches that of other IDE's.
	Vector<String> lines = in_msg_arg.split("\n", true);
	int line_count = lines.size();

	for (int i = 0; i < line_count; i++) {
		_process_message(lines[i], in_type_arg, i == line_count - 1);
	}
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
	bool filter_active = type_filter_map[in_message.type]->is_active();
	String search_text = search_box->get_text();

	if (search_text.is_empty()) {
		return filter_active;
	}

	bool search_match = in_message.text.containsn(search_text);

	// If not found and message contains BBCode tags, also check the parsed text
	if (!search_match && in_message.text.contains_char('[')) {
		RichTextLabel *parser = _get_bbcode_parser();
		// Ensure clean state for each message
		parser->clear();
		parser->parse_bbcode(in_message.text);
		String parsed_text = parser->get_parsed_text();
		search_match = parsed_text.containsn(search_text);
	}

	return filter_active && search_match;
}

RichTextLabel *EditorLog::_get_bbcode_parser() {
	if (!bbcode_parser) {
		bbcode_parser = heap_new(RichTextLabel);
		bbcode_parser->set_use_bbcode(true);
	}
	return bbcode_parser;
}

String EditorLog::_get_plain_text(const LogMessage &in_message) {
	// Only these are written as BBCode. In the others a bracket is just a bracket.
	const bool rich = in_message.type == MSG_TYPE_STD_RICH || in_message.type == MSG_TYPE_ERROR || in_message.type == MSG_TYPE_WARNING;
	if (!rich || !in_message.text.contains_char('[')) {
		return in_message.text;
	}
	RichTextLabel *parser = _get_bbcode_parser();
	parser->clear();
	parser->parse_bbcode(in_message.text);
	return parser->get_parsed_text();
}

String EditorLog::get_plain_line(const String &in_time, MessageType in_type_arg, const String &in_text, int in_count) {
	String line = in_time + "  ";
	if (in_type_arg == MSG_TYPE_ERROR) {
		line += "ERROR: ";
	} else if (in_type_arg == MSG_TYPE_WARNING) {
		line += "WARNING: ";
	}
	line += in_text;
	if (in_count > 1) {
		line += String(U"  ×") + itos(in_count);
	}
	return line;
}

void EditorLog::_copy_request() {
	PackedStringArray lines;
	for (LogMessage message : messages) {
		if (!_check_display_message(message)) {
			continue;
		}
		const int copies = collapse ? 1 : message.count;
		const String line = get_plain_line(message.time, message.type, _get_plain_text(message), collapse ? message.count : 1);
		for (int i = 0; i < copies; i++) {
			lines.push_back(line);
		}
	}
	// The log drops its oldest lines past the limit, so a copy does too.
	lines = lines.slice(MAX(0, lines.size() - line_limit));
	DisplaySystem::get_singleton()->clipboard_set(String("\n").join(lines));
}

void EditorLog::_update_count() {
	int total = 0;
	for (const KeyValue<MessageType, LogFilter *> &E : type_filter_map) {
		// Rich messages share the filter of standard ones, so it is counted once.
		if (E.key != MSG_TYPE_STD_RICH) {
			total += E.value->get_message_count();
		}
	}
	count_label->set_text(vformat(TTRN("%d message", "%d messages", total), total));
}

void EditorLog::_add_icon(const Ref<Texture2D> &in_icon, const Color &in_modulate, const String &in_alt_text) {
	// Icons arrive a frame after startup, and the log is redrawn then.
	if (in_icon.is_null()) {
		return;
	}
	log->add_image(in_icon, 0, 0, in_modulate, INLINE_ALIGNMENT_CENTER, Rect2(), Variant(), false, String(), RichTextLabel::IMAGE_UNIT_PIXEL, RichTextLabel::IMAGE_UNIT_PIXEL, in_alt_text);
}

// The icon and time that every line starts with.
void EditorLog::_add_line_start(const LogMessage &in_message) {
	switch (in_message.type) {
		case MSG_TYPE_ERROR: {
			_add_icon(theme_cache.error_icon, Color(1, 1, 1), TTR("Error"));
			_set_dock_tab_icon(theme_cache.error_icon);
		} break;
		case MSG_TYPE_WARNING: {
			_add_icon(theme_cache.warning_icon, Color(1, 1, 1), TTR("Warning"));
			_set_dock_tab_icon(theme_cache.warning_icon);
		} break;
		case MSG_TYPE_EDITOR: {
			_add_icon(theme_cache.info_icon, Color(1, 1, 1, 0.4), TTR("Editor message"));
		} break;
		default: {
			_add_icon(theme_cache.info_icon, Color(1, 1, 1), TTR("Message"));
		} break;
	}

	log->push_color(theme_cache.time_color);
	log->add_text(" " + in_message.time + "  ");
	log->pop();

	// Selected text leaves the icon behind, so a problem is also named in words.
	if (in_message.type == MSG_TYPE_ERROR || in_message.type == MSG_TYPE_WARNING) {
		log->push_bold();
		log->add_text(in_message.type == MSG_TYPE_ERROR ? "ERROR: " : "WARNING: ");
		log->pop();
	}

	// Distinguish editor messages from messages printed by the project.
	if (in_message.type == MSG_TYPE_EDITOR) {
		log->push_color(theme_cache.message_color);
	}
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

	_add_line_start(in_message);

	// Note that errors and warnings only support BBCode in the file part of the message.
	if (in_message.type == MSG_TYPE_STD_RICH || in_message.type == MSG_TYPE_ERROR || in_message.type == MSG_TYPE_WARNING) {
		log->append_text(in_message.text);
	} else {
		log->add_text(in_message.text);
	}
	if (collapse && in_message.count > 1) {
		log->push_color(theme_cache.time_color);
		log->push_bold();
		log->add_text(String(U"  ×") + itos(in_message.count));
		log->pop(); // bold
		log->pop(); // color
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

void EditorLog::_set_filter_active(bool in_active, MessageType in_message_type) {
	type_filter_map[in_message_type]->set_active(in_active);
	_start_state_save_timer();
	_rebuild_log();
}

void EditorLog::_search_changed(const String &in_text) {
	_rebuild_log();
}

void EditorLog::_reset_message_counts() {
	for (const KeyValue<MessageType, LogFilter *> &E : type_filter_map) {
		E.value->set_message_count(0);
	}
	_update_count();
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

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	main_vb->set_custom_minimum_size(Size2(0, 90 * EDSCALE));
	add_child(main_vb);

	HFlowContainer *header_hf = heap_new(HFlowContainer);
	main_vb->add_child(header_hf);

	// Search box
	search_box = heap_new(LineEdit);
	search_box->set_custom_minimum_size(Vector2(220 * EDSCALE, 0));
	search_box->set_placeholder(TTRC("Filter Messages"));
	search_box->set_accessibility_name(TTRC("Filter Messages"));
	search_box->set_clear_button_enabled(true);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &EditorLog::_search_changed));
	header_hf->add_child(search_box);

	HBoxContainer *hbox = heap_new(HBoxContainer);
	header_hf->add_child(hbox);

	// Message Type Filters.
	LogFilter *error_filter = heap_new(LogFilter(MSG_TYPE_ERROR));
	error_filter->initialize_button(TTRC("Errors"), TTRC("Errors"), TTRC("Toggle visibility of errors."), member_callable(this, &EditorLog::_set_filter_active));
	hbox->add_child(error_filter->toggle_button);
	type_filter_map.insert(MSG_TYPE_ERROR, error_filter);

	LogFilter *warning_filter = heap_new(LogFilter(MSG_TYPE_WARNING));
	warning_filter->initialize_button(TTRC("Warnings"), TTRC("Warnings"), TTRC("Toggle visibility of warnings."), member_callable(this, &EditorLog::_set_filter_active));
	hbox->add_child(warning_filter->toggle_button);
	type_filter_map.insert(MSG_TYPE_WARNING, warning_filter);

	LogFilter *std_filter = heap_new(LogFilter(MSG_TYPE_STD));
	std_filter->initialize_button(TTRC("Messages"), TTRC("Standard Messages"), TTRC("Toggle visibility of standard output messages."), member_callable(this, &EditorLog::_set_filter_active));
	hbox->add_child(std_filter->toggle_button);
	type_filter_map.insert(MSG_TYPE_STD, std_filter);
	type_filter_map.insert(MSG_TYPE_STD_RICH, std_filter);

	LogFilter *editor_filter = heap_new(LogFilter(MSG_TYPE_EDITOR));
	editor_filter->initialize_button(TTRC("Editor"), TTRC("Editor Messages"), TTRC("Toggle visibility of editor messages."), member_callable(this, &EditorLog::_set_filter_active));
	hbox->add_child(editor_filter->toggle_button);
	type_filter_map.insert(MSG_TYPE_EDITOR, editor_filter);

	Control *gap = heap_new(Control);
	gap->set_h_size_flags(SIZE_EXPAND_FILL);
	header_hf->add_child(gap);

	copy_button = heap_new(Button);
	copy_button->set_accessibility_name(TTRC("Copy Log"));
	copy_button->set_tooltip_text(TTRC("Copy the messages shown."));
	copy_button->set_theme_type_variation("BottomPanelButton");
	copy_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	copy_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorLog::_copy_request));
	header_hf->add_child(copy_button);

	// Clear.
	clear_button = heap_new(Button);
	clear_button->set_accessibility_name(TTRC("Clear Log"));
	clear_button->set_theme_type_variation("BottomPanelButton");
	clear_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	clear_button->set_shortcut(ED_SHORTCUT("editor/clear_output", TTRC("Clear Output"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | Key::K));
	clear_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorLog::_clear_request));
	header_hf->add_child(clear_button);

	PanelContainer *card = heap_new(PanelContainer);
	card->set_theme_type_variation("DockCard");
	card->set_v_size_flags(SIZE_EXPAND_FILL);
	main_vb->add_child(card);

	// Log - Rich Text Label.
	log = heap_new(RichTextLabel);
	log->set_theme_type_variation("DockCardText");
	log->set_threaded(true);
	log->set_use_bbcode(true);
	log->set_scroll_follow(true);
	log->set_selection_enabled(true);
	log->set_context_menu_enabled(true);
	log->set_focus_mode(FOCUS_CLICK);
	log->set_deselect_on_focus_loss_enabled(false);
	log->connect("meta_clicked", member_callable(this, &EditorLog::_meta_clicked));
	card->add_child(log);

	HBoxContainer *footer = heap_new(HBoxContainer);
	main_vb->add_child(footer);

	// Collapse.
	collapse_button = heap_new(Button);
	collapse_button->set_text(TTRC("Join repeated messages"));
	collapse_button->set_theme_type_variation("EditorLogFilterButton");
	collapse_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	collapse_button->set_tooltip_text(TTR("Collapse duplicate messages into one log entry. Shows number of occurrences."));
	collapse_button->set_toggle_mode(true);
	collapse_button->set_pressed(false);
	collapse_button->connect(SCENE_NAME(toggled), member_callable(this, &EditorLog::_set_collapse));
	footer->add_child(collapse_button);

	count_label = heap_new(Label);
	count_label->set_theme_type_variation("DockNote");
	count_label->set_h_size_flags(SIZE_EXPAND_FILL);
	count_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	footer->add_child(count_label);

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

	for (const KeyValue<MessageType, LogFilter *> &E : type_filter_map) {
		// MSG_TYPE_STD_RICH is connected to the std_filter button, so we do this
		// to avoid it from being deleted twice, causing a crash on closing.
		if (E.key != MSG_TYPE_STD_RICH) {
			heap_delete(E.value);
		}
	}
}
