/**************************************************************************/
/*  ai_chat_dock.cpp                                                      */

#include "ai_chat_dock.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/ai/ai_link_panel.h"
#include "editor/ai/ai_status_dot.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/http_request.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/text_edit.h"
#include "scene/ui/texture_rect.h"

namespace {

// A service answers a long reply in one go, and a build can take a minute to think.
constexpr double REQUEST_TIMEOUT = 120.0;

} // namespace

AiChatAsk AiChatDock::_get_ask(String &out_fault) const {
	const AiService service = choice.get_service();
	AiChatAsk ask;
	ask.service = service.id;
	ask.model = choice.get_model(service);
	ask.key = keys.get_key(service);
	if (ask.key.is_empty()) {
		out_fault = vformat(TTR("%s has no key. Paste one in the chat settings, or set %s."), service.name, service.key_variable);
	}
	return ask;
}

AiChatPorts AiChatDock::_make_ports() {
	AiChatPorts ports;
	ports.get_ask = [this](String &out_fault) { return _get_ask(out_fault); };
	ports.send = [this](const AiHttpRequest &in_request, const std::function<void(const AiHttpReply &)> &in_done) { _send_request(in_request, in_done); };
	ports.cancel = [this]() {
		http->cancel_request();
		on_done = nullptr;
	};
	ports.on_changed = [this]() { _on_session_changed(); };
	return ports;
}

void AiChatDock::_send_request(const AiHttpRequest &in_request, const std::function<void(const AiHttpReply &)> &in_done) {
	on_done = in_done;
	if (http->request(in_request.url, in_request.headers, HTTPClient::METHOD_POST, in_request.body) != OK) {
		AiHttpReply reply;
		reply.outcome = AiHttpReply::UNREACHABLE;
		_finish_request(reply);
	}
}

void AiChatDock::_finish_request(const AiHttpReply &in_reply) {
	// The callback is cleared first, because the session may send the next request from inside it.
	const std::function<void(const AiHttpReply &)> done = on_done;
	on_done = nullptr;
	if (done) {
		done(in_reply);
	}
}

void AiChatDock::_on_request_completed(int in_result, int in_code_arg, const PackedStringArray &in_headers, const PackedByteArray &in_body) {
	AiHttpReply reply;
	if (in_result == HTTPRequest::RESULT_TIMEOUT) {
		reply.outcome = AiHttpReply::TIMED_OUT;
	} else if (in_result != HTTPRequest::RESULT_SUCCESS) {
		reply.outcome = AiHttpReply::UNREACHABLE;
	} else {
		reply.status = in_code_arg;
		reply.body = String::utf8(reinterpret_cast<const char *>(in_body.ptr()), in_body.size());
	}
	_finish_request(reply);
}

Label *AiChatDock::_make_note(const String &in_text, const StringName &in_color) const {
	Label *label = heap_new(Label(in_text));
	label->set_theme_type_variation("LabelNoMargin");
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	label->set_h_size_flags(SIZE_EXPAND_FILL);
	if (!in_color.is_empty()) {
		label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(in_color, EditorStringName(Editor)));
	}
	return label;
}

Control *AiChatDock::_make_person_line(const String &in_text) const {
	PanelContainer *bubble = heap_new(PanelContainer);
	bubble->set_theme_type_variation("PanelForeground");
	Label *label = heap_new(Label(in_text));
	label->set_theme_type_variation("LabelNoMargin");
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	bubble->add_child(label);
	return bubble;
}

Control *AiChatDock::_make_assistant_line(const String &in_text) const {
	// Selectable, so a reply can be copied.
	RichTextLabel *label = heap_new(RichTextLabel);
	label->set_fit_content(true);
	label->set_selection_enabled(true);
	label->set_context_menu_enabled(true);
	label->set_scroll_active(false);
	label->add_text(in_text);
	return label;
}

Control *AiChatDock::_make_tool_line(const AiChatLine &in_line) const {
	HBoxContainer *row = heap_new(HBoxContainer);
	TextureRect *mark = heap_new(TextureRect);
	mark->set_texture(get_editor_theme_icon(in_line.ok ? CACHED_NAME("StatusSuccess") : CACHED_NAME("StatusError")));
	mark->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	row->add_child(mark);
	Label *label = _make_note(in_line.text, in_line.ok ? StringName() : CACHED_NAME("error_color"));
	label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts)));
	label->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts)));
	row->add_child(label);
	return row;
}

Control *AiChatDock::_make_line(const AiChatLine &in_line) const {
	switch (in_line.kind) {
		case AiChatLine::PERSON:
			return _make_person_line(in_line.text);
		case AiChatLine::ASSISTANT:
			return _make_assistant_line(in_line.text);
		case AiChatLine::TOOL:
			return _make_tool_line(in_line);
		case AiChatLine::FAULT:
			return _make_note(in_line.text, CACHED_NAME("error_color"));
		case AiChatLine::NOTICE:
			break;
	}
	return _make_note(in_line.text, CACHED_NAME("font_placeholder_color"));
}

void AiChatDock::_on_session_changed() {
	const Vector<AiChatLine> &lines = session.get_lines();
	const int count = lines.size();
	if (count < shown) {
		for (int i = lines_box->get_child_count() - 1; i >= 0; i--) {
			Entity *line = lines_box->get_child(i);
			lines_box->remove_child(line);
			line->queue_destroy();
		}
		shown = 0;
	}
	for (; shown < count; shown++) {
		lines_box->add_child(_make_line(lines[shown]));
	}
	empty_hint->set_visible(count == 0);
	scroll->set_visible(count > 0);
	confirm_row->set_visible(session.is_asking());
	confirm_label->set_text(vformat(TTR("Allow %s?"), session.get_question()));
	send_button->set_disabled(session.is_busy());
	stop_button->set_visible(session.is_busy());
	new_button->set_disabled(session.is_busy() || count == 0);
	_update_dot();
}

void AiChatDock::_update_dot() {
	const AiLinkState state = session.is_asking() ? AiLinkState::WAITING : link_panel->get_state();
	status_dot->set_state(state);
	status_dot->set_tooltip_text(AiLinkPanel::get_state_words(state));
}

void AiChatDock::_on_scroll_range_changed() {
	if (follow) {
		VScrollBar *bar = scroll->get_v_scroll_bar();
		bar->set_value(bar->get_max());
	}
}

void AiChatDock::_on_scroll_value_changed(double in_value) {
	const VScrollBar *bar = scroll->get_v_scroll_bar();
	follow = in_value + bar->get_page() >= bar->get_max() - 1.0;
}

void AiChatDock::_on_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo() || key->is_shift_pressed()) {
		return;
	}
	if (key->get_keycode() == Key::ENTER || key->get_keycode() == Key::KP_ENTER) {
		input->accept_event();
		_send();
	}
}

void AiChatDock::_send() {
	if (session.send(input->get_text())) {
		input->clear();
		follow = true;
	}
}

void AiChatDock::_new_chat() {
	session.clear();
}

void AiChatDock::_answer(bool in_allow) {
	session.answer(in_allow);
}

void AiChatDock::_stop() {
	session.stop();
}

void AiChatDock::_toggle_settings(bool in_open) {
	chat_page->set_visible(!in_open);
	settings_scroll->set_visible(in_open);
	if (in_open) {
		_refresh_settings();
	}
}

void AiChatDock::_build_confirm_row() {
	confirm_row = heap_new(HBoxContainer);
	confirm_row->set_visible(false);
	chat_page->add_child(confirm_row);
	confirm_label = heap_new(Label);
	confirm_label->set_h_size_flags(SIZE_EXPAND_FILL);
	confirm_label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	confirm_row->add_child(confirm_label);
	Button *decline = heap_new(Button(TTRC("Decline")));
	decline->connect(SCENE_NAME(pressed), member_callable(this, &AiChatDock::_answer).bind(false));
	confirm_row->add_child(decline);
	Button *allow = heap_new(Button(TTRC("Allow")));
	allow->connect(SCENE_NAME(pressed), member_callable(this, &AiChatDock::_answer).bind(true));
	confirm_row->add_child(allow);
}

void AiChatDock::_build_chat_page(VBoxContainer *in_column) {
	chat_page = heap_new(VBoxContainer);
	chat_page->set_v_size_flags(SIZE_EXPAND_FILL);
	in_column->add_child(chat_page);

	empty_hint = _make_note(TTR("Ask for a scene or a graph. Enter sends and Shift+Enter adds a line. Your messages go to the service you chose and nowhere else."), StringName());
	empty_hint->set_v_size_flags(SIZE_EXPAND_FILL);
	chat_page->add_child(empty_hint);

	scroll = heap_new(ScrollContainer);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	scroll->set_visible(false);
	scroll->get_v_scroll_bar()->connect("changed", member_callable(this, &AiChatDock::_on_scroll_range_changed));
	scroll->get_v_scroll_bar()->connect("value_changed", member_callable(this, &AiChatDock::_on_scroll_value_changed));
	chat_page->add_child(scroll);

	lines_box = heap_new(VBoxContainer);
	lines_box->set_h_size_flags(SIZE_EXPAND_FILL);
	scroll->add_child(lines_box);

	_build_confirm_row();

	input = heap_new(TextEdit);
	input->set_placeholder(TTR("Ask for a change"));
	input->set_line_wrapping_mode(TextEdit::LINE_WRAPPING_BOUNDARY);
	input->set_custom_minimum_size(Size2(0, 64 * EDSCALE));
	input->connect(SCENE_NAME(gui_input), member_callable(this, &AiChatDock::_on_input));
	chat_page->add_child(input);

	HBoxContainer *buttons = heap_new(HBoxContainer);
	buttons->set_alignment(BoxContainer::ALIGNMENT_END);
	chat_page->add_child(buttons);
	stop_button = heap_new(Button(TTRC("Stop")));
	stop_button->set_visible(false);
	stop_button->connect(SCENE_NAME(pressed), member_callable(this, &AiChatDock::_stop));
	buttons->add_child(stop_button);
	send_button = heap_new(Button(TTRC("Send")));
	send_button->connect(SCENE_NAME(pressed), member_callable(this, &AiChatDock::_send));
	buttons->add_child(send_button);
}

void AiChatDock::_add_key_row(const AiService &in_service) {
	Label *label = heap_new(Label(vformat(TTR("%s key"), in_service.name)));
	label->set_theme_type_variation("LabelNoMargin");
	settings_page->add_child(label);

	HBoxContainer *row = heap_new(HBoxContainer);
	settings_page->add_child(row);
	LineEdit *edit = heap_new(LineEdit);
	edit->set_secret(true);
	edit->set_h_size_flags(SIZE_EXPAND_FILL);
	// Saved when the person leaves the box or presses Enter, so a half typed key is never stored.
	edit->connect(SCENE_NAME(text_submitted), member_callable(this, &AiChatDock::_save_key).bind(in_service.id).unbind(1));
	edit->connect(SCENE_NAME(focus_exited), member_callable(this, &AiChatDock::_save_key).bind(in_service.id));
	row->add_child(edit);
	CheckBox *show = heap_new(CheckBox(TTRC("Show")));
	show->connect(SCENE_NAME(toggled), member_callable(this, &AiChatDock::_show_key).bind(in_service.id));
	row->add_child(show);
	Button *clear = heap_new(Button(TTRC("Clear")));
	clear->connect(SCENE_NAME(pressed), member_callable(this, &AiChatDock::_clear_key).bind(in_service.id));
	row->add_child(clear);

	KeyRow key_row;
	key_row.service = in_service.id;
	key_row.edit = edit;
	key_rows.push_back(key_row);
}

void AiChatDock::_build_settings_page(VBoxContainer *in_column) {
	settings_scroll = heap_new(ScrollContainer);
	settings_scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	settings_scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	settings_scroll->set_visible(false);
	in_column->add_child(settings_scroll);
	settings_page = heap_new(VBoxContainer);
	settings_page->set_h_size_flags(SIZE_EXPAND_FILL);
	settings_scroll->add_child(settings_page);

	settings_page->add_child(heap_new(Label(TTRC("Service"))));
	service_picker = heap_new(OptionButton);
	for (const AiService &service : AiServices::get_all()) {
		service_picker->add_item(service.name);
	}
	service_picker->connect(SCENE_NAME(item_selected), member_callable(this, &AiChatDock::_on_service_selected));
	settings_page->add_child(service_picker);

	settings_page->add_child(heap_new(Label(TTRC("Model"))));
	model_edit = heap_new(LineEdit);
	model_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &AiChatDock::_save_model).unbind(1));
	model_edit->connect(SCENE_NAME(focus_exited), member_callable(this, &AiChatDock::_save_model));
	settings_page->add_child(model_edit);

	for (const AiService &service : AiServices::get_all()) {
		_add_key_row(service);
	}
	settings_note = _make_note(TTR("A key is never written to the project. A variable such as ANTHROPIC_API_KEY fills an empty box and is never saved."), StringName());
	settings_page->add_child(settings_note);
	settings_fault = _make_note(String(), StringName());
	settings_page->add_child(settings_fault);
	settings_page->add_child(heap_new(HSeparator));
	settings_page->add_child(link_panel);
}

void AiChatDock::_refresh_settings() {
	const AiService current = choice.get_service();
	const Vector<AiService> all = AiServices::get_all();
	for (int i = 0; i < all.size(); i++) {
		if (all[i].id == current.id) {
			service_picker->select(i);
		}
	}
	model_edit->set_text(choice.get_model(current));
	for (const KeyRow &row : key_rows) {
		const AiService service = AiServices::find(row.service);
		row.edit->set_text(keys.get_stored_key(service));
		row.edit->set_placeholder(keys.is_using_variable(service) ? vformat(TTR("Using %s"), service.key_variable) : TTR("Paste a key"));
	}
	settings_fault->set_text(String());
	link_panel->refresh();
}

void AiChatDock::_set_settings_fault(Error in_error_arg) {
	settings_fault->set_text(in_error_arg == OK ? String() : TTR("The setting could not be saved."));
}

void AiChatDock::_on_service_selected(int in_index) {
	_set_settings_fault(choice.set_service(AiServices::get_all()[in_index]));
	_refresh_settings();
}

void AiChatDock::_save_model() {
	const AiService service = choice.get_service();
	const String model = AiKeys::clean(model_edit->get_text());
	// A model that is the default is kept as no choice, so a newer default is picked up later.
	_set_settings_fault(choice.set_model(service, model == service.default_model ? String() : model));
}

void AiChatDock::_save_key(const String &in_service) {
	for (const KeyRow &row : key_rows) {
		if (row.service == in_service) {
			const AiService service = AiServices::find(in_service);
			_set_settings_fault(keys.set_key(service, row.edit->get_text()));
		}
	}
}

void AiChatDock::_show_key(bool in_show, const String &in_service) {
	for (const KeyRow &row : key_rows) {
		if (row.service == in_service) {
			row.edit->set_secret(!in_show);
		}
	}
}

void AiChatDock::_clear_key(const String &in_service) {
	_set_settings_fault(keys.set_key(AiServices::find(in_service), String()));
	_refresh_settings();
}

void AiChatDock::_build_header(VBoxContainer *in_column) {
	HBoxContainer *header = heap_new(HBoxContainer);
	header->set_alignment(BoxContainer::ALIGNMENT_END);
	in_column->add_child(header);
	new_button = heap_new(Button(TTRC("New chat")));
	new_button->set_flat(true);
	new_button->set_disabled(true);
	new_button->connect(SCENE_NAME(pressed), member_callable(this, &AiChatDock::_new_chat));
	header->add_child(new_button);
	status_dot = heap_new(AiStatusDot);
	status_dot->set_v_size_flags(SIZE_SHRINK_CENTER);
	status_dot->set_mouse_filter(MOUSE_FILTER_PASS);
	header->add_child(status_dot);
	settings_button = heap_new(Button);
	settings_button->set_flat(true);
	settings_button->set_toggle_mode(true);
	settings_button->set_tooltip_text(TTRC("Chat settings"));
	settings_button->connect(SCENE_NAME(toggled), member_callable(this, &AiChatDock::_toggle_settings));
	header->add_child(settings_button);
}

// The colors come from the editor theme, which a dock outside the tree cannot read yet.
void AiChatDock::_paint_notes() {
	const Color quiet = get_theme_color(CACHED_NAME("font_placeholder_color"), EditorStringName(Editor));
	empty_hint->add_theme_color_override(SCENE_NAME(font_color), quiet);
	settings_note->add_theme_color_override(SCENE_NAME(font_color), quiet);
	settings_fault->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
}

void AiChatDock::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_paint_notes();
		settings_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Tools")));
	}
}

AiChatDock::AiChatDock(AiCatalogue &in_catalogue, AiKeys &in_keys, AiChoice &in_choice, AiLinkPanel *in_link_panel) :
		keys(in_keys), choice(in_choice), session(in_catalogue, _make_ports()), link_panel(in_link_panel) {
	set_name(TTRC("Chat"));
	set_icon_name("Edit");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("docks/open_ai_chat", TTRC("Open Chat Dock")));
	set_default_slot(EditorDock::DOCK_SLOT_RIGHT_UL);
	set_available_layouts(EditorDock::DOCK_LAYOUT_VERTICAL | EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);

	http = heap_new(HTTPRequest);
	http->set_https_proxy(GET_EDITOR_SETTING("network/http_proxy/host"), GET_EDITOR_SETTING("network/http_proxy/port"));
	http->set_timeout(REQUEST_TIMEOUT);
	add_child(http);
	http->connect("request_completed", member_callable(this, &AiChatDock::_on_request_completed));

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);
	_build_header(column);
	_build_chat_page(column);
	_build_settings_page(column);
	link_panel->set_on_changed([this]() { _update_dot(); });
	_update_dot();
}
