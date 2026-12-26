/**************************************************************************/
/*  ai_link_panel.cpp                                                     */

#include "ai_link_panel.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/stage/timer.h"
#include "scene/ui/button.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/display_system.h"

namespace {

// Enough to see the last few calls without a long list in a narrow dock.
constexpr int SHOWN_CALLS = 8;
// Passed to the copy button of the row that has no client of its own.
constexpr int ANY_CLIENT = -1;
// Long enough to see a call land, short enough that the panel is not stuck while the assistant thinks.
constexpr double CALL_GLOW_SECONDS = 3.0;

void _clear(Control *in_box_arg) {
	for (int i = in_box_arg->get_child_count() - 1; i >= 0; i--) {
		Entity *child = in_box_arg->get_child(i);
		in_box_arg->remove_child(child);
		child->queue_destroy();
	}
}

} // namespace

Label *AiLinkPanel::_make_note(const String &in_text, const StringName &in_color) const {
	Label *label = heap_new(Label(in_text));
	label->set_theme_type_variation("LabelNoMargin");
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	label->set_h_size_flags(SIZE_EXPAND_FILL);
	if (!in_color.is_empty()) {
		label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(in_color, EditorStringName(Editor)));
	}
	return label;
}

// A name at the left and the one button for it at the right.
Control *AiLinkPanel::_make_row(const String &in_name_arg, Button *in_action_arg) const {
	HBoxContainer *row = heap_new(HBoxContainer);
	Label *name = heap_new(Label(in_name_arg));
	name->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(name);
	row->add_child(in_action_arg);
	return row;
}

Control *AiLinkPanel::_make_call_row(const AiLoggedCall &in_call) const {
	HBoxContainer *row = heap_new(HBoxContainer);
	const Ref<Font> font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
	const int font_size = get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts));
	TextureRect *mark = heap_new(TextureRect);
	mark->set_texture(get_editor_theme_icon(in_call.ok ? CACHED_NAME("StatusSuccess") : CACHED_NAME("StatusError")));
	mark->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	row->add_child(mark);
	Label *at = _make_note(in_call.at, CACHED_NAME("font_placeholder_color"));
	at->set_h_size_flags(SIZE_SHRINK_BEGIN);
	Label *tool = _make_note(in_call.tool, StringName());
	for (Label *label : { at, tool }) {
		label->add_theme_font_override(SCENE_NAME(font), font);
		label->add_theme_font_size_override(SCENE_NAME(font_size), font_size);
		row->add_child(label);
	}
	return row;
}

void AiLinkPanel::_rebuild_clients() {
	_clear(clients_box);
	const Vector<AiClient> all = AiClientConfig::get_clients();
	for (int i = 0; i < all.size(); i++) {
		const bool has_file = !all[i].file.is_empty();
		const String words = has_file ? (clients.is_connected(all[i]) ? TTR("Remove") : TTR("Connect")) : TTR("Copy command");
		Button *action = heap_new(Button(words));
		action->connect(SCENE_NAME(pressed), member_callable(this, has_file ? &AiLinkPanel::_change_client : &AiLinkPanel::_copy_command).bind(i));
		clients_box->add_child(_make_row(all[i].name, action));
	}
	Button *other = heap_new(Button(TTRC("Copy command")));
	other->connect(SCENE_NAME(pressed), member_callable(this, &AiLinkPanel::_copy_command).bind(ANY_CLIENT));
	clients_box->add_child(_make_row(TTR("Any other client"), other));
}

void AiLinkPanel::_rebuild_calls() {
	_clear(calls_box);
	const List<AiLoggedCall> &recent = link.get_log().get_recent();
	if (recent.is_empty()) {
		calls_box->add_child(_make_note(TTR("No calls yet."), CACHED_NAME("font_placeholder_color")));
		return;
	}
	// The newest call is first.
	int shown = 0;
	for (const List<AiLoggedCall>::Element *call = recent.back(); call && shown < SHOWN_CALLS; call = call->prev(), shown++) {
		calls_box->add_child(_make_call_row(call->get()));
	}
}

void AiLinkPanel::_set_fault(const String &in_words) {
	fault->set_text(in_words);
	fault->set_visible(!in_words.is_empty());
}

// The colors come from the editor theme, which a panel outside the tree cannot read yet.
void AiLinkPanel::_paint_notes() {
	const Color quiet = get_theme_color(CACHED_NAME("font_placeholder_color"), EditorStringName(Editor));
	state->add_theme_color_override(SCENE_NAME(font_color), quiet);
	footnote->add_theme_color_override(SCENE_NAME(font_color), quiet);
	fault->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
}

String AiLinkPanel::get_state_words(AiLinkState in_state_arg) {
	switch (in_state_arg) {
		case AiLinkState::OFF:
			return TTR("Off. No assistant can reach this editor.");
		case AiLinkState::LISTENING:
			return TTR("On. An assistant on this computer can connect.");
		case AiLinkState::CALLING:
			return TTR("On. An assistant is working in this editor now.");
	}
	return String();
}

AiLinkState AiLinkPanel::get_state() const {
	if (!link.is_on()) {
		return AiLinkState::OFF;
	}
	return calling ? AiLinkState::CALLING : AiLinkState::LISTENING;
}

void AiLinkPanel::_draw_state() {
	state->set_text(get_state_words(get_state()));
}

void AiLinkPanel::_on_call_added() {
	_rebuild_calls();
	// A panel outside the tree has no timer to end the glow, and nobody sees it there.
	if (is_inside_stage()) {
		calling = true;
		settle->start();
	}
	_draw_state();
}

void AiLinkPanel::_on_settled() {
	calling = false;
	_draw_state();
}

void AiLinkPanel::_on_switch_toggled(bool in_on) {
	calling = false;
	const Error changed = link.set_on(in_on);
	_set_fault(changed == OK ? String() : (in_on ? TTR("The AI link could not start.") : TTR("The setting could not be saved.")));
	refresh();
}

void AiLinkPanel::_change_client(int in_index) {
	const AiClient client = AiClientConfig::get_clients()[in_index];
	_set_fault(clients.is_connected(client) ? clients.disconnect(client) : clients.connect(client));
	_rebuild_clients();
}

void AiLinkPanel::_copy_command(int in_index) {
	const bool is_any = in_index == ANY_CLIENT;
	const AiClient client = is_any ? AiClient() : AiClientConfig::get_clients()[in_index];
	DisplaySystem::get_singleton()->clipboard_set(is_any ? clients.get_command_line() : clients.get_paste_text(client));
	EditorToaster::get_singleton()->popup_str(vformat(TTR("Copied the command for %s."), is_any ? TTR("any client") : client.name));
}

void AiLinkPanel::refresh() {
	on_switch->set_pressed_no_signal(link.is_on());
	_draw_state();
	_rebuild_clients();
	_rebuild_calls();
}

void AiLinkPanel::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_paint_notes();
		refresh();
	}
	// A client can be installed or connected while the panel is hidden.
	if (in_what == NOTIFICATION_VISIBILITY_CHANGED && is_visible_in_stage()) {
		refresh();
	}
}

AiLinkPanel::AiLinkPanel(AiLinkService &in_link, AiClientConfig &in_clients) :
		link(in_link), clients(in_clients) {
	HBoxContainer *header = heap_new(HBoxContainer);
	add_child(header);
	VBoxContainer *title = heap_new(VBoxContainer);
	title->set_h_size_flags(SIZE_EXPAND_FILL);
	header->add_child(title);
	title->add_child(heap_new(Label(TTRC("AI link"))));
	state = _make_note(String(), StringName());
	title->add_child(state);
	on_switch = heap_new(CheckButton);
	on_switch->connect(SCENE_NAME(toggled), member_callable(this, &AiLinkPanel::_on_switch_toggled));
	header->add_child(on_switch);

	fault = _make_note(String(), StringName());
	fault->set_visible(false);
	add_child(fault);
	add_child(heap_new(Label(TTRC("Connect an assistant"))));
	clients_box = heap_new(VBoxContainer);
	add_child(clients_box);
	add_child(heap_new(Label(TTRC("Recent calls"))));
	calls_box = heap_new(VBoxContainer);
	add_child(calls_box);
	footnote = _make_note(TTR("Only programs on this computer can call. The log keeps tool names and nothing you typed."), StringName());
	add_child(footnote);

	settle = heap_new(Timer);
	settle->set_one_shot(true);
	settle->set_wait_time(CALL_GLOW_SECONDS);
	settle->connect("timeout", member_callable(this, &AiLinkPanel::_on_settled));
	add_child(settle);

	link.get_log().set_on_added([this]() { _on_call_added(); });
}
