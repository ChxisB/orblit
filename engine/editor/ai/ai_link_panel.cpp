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
// Long enough to see a call land, short enough that the dot is not stuck while the assistant thinks.
constexpr double CALL_GLOW_SECONDS = 3.0;

void _clear(Control *p_box) {
	for (int i = p_box->get_child_count() - 1; i >= 0; i--) {
		Entity *child = p_box->get_child(i);
		p_box->remove_child(child);
		child->queue_destroy();
	}
}

} // namespace

Label *AiLinkPanel::_make_note(const String &p_text, const StringName &p_color) const {
	Label *label = memnew(Label(p_text));
	label->set_theme_type_variation("LabelNoMargin");
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	label->set_h_size_flags(SIZE_EXPAND_FILL);
	if (!p_color.is_empty()) {
		label->add_theme_color_override(SceneStringName(font_color), get_theme_color(p_color, EditorStringName(Editor)));
	}
	return label;
}

// A name at the left and the one button for it at the right.
Control *AiLinkPanel::_make_row(const String &p_name, Button *p_action) const {
	HBoxContainer *row = memnew(HBoxContainer);
	Label *name = memnew(Label(p_name));
	name->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(name);
	row->add_child(p_action);
	return row;
}

Control *AiLinkPanel::_make_call_row(const AiLoggedCall &p_call) const {
	HBoxContainer *row = memnew(HBoxContainer);
	const Ref<Font> font = get_theme_font(SNAME("source"), EditorStringName(EditorFonts));
	const int font_size = get_theme_font_size(SNAME("source_size"), EditorStringName(EditorFonts));
	TextureRect *mark = memnew(TextureRect);
	mark->set_texture(get_editor_theme_icon(p_call.ok ? SNAME("StatusSuccess") : SNAME("StatusError")));
	mark->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	row->add_child(mark);
	Label *at = _make_note(p_call.at, SNAME("font_placeholder_color"));
	at->set_h_size_flags(SIZE_SHRINK_BEGIN);
	Label *tool = _make_note(p_call.tool, StringName());
	for (Label *label : { at, tool }) {
		label->add_theme_font_override(SceneStringName(font), font);
		label->add_theme_font_size_override(SceneStringName(font_size), font_size);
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
		Button *action = memnew(Button(words));
		action->connect(SceneStringName(pressed), callable_mp(this, has_file ? &AiLinkPanel::_change_client : &AiLinkPanel::_copy_command).bind(i));
		clients_box->add_child(_make_row(all[i].name, action));
	}
	Button *other = memnew(Button(TTRC("Copy command")));
	other->connect(SceneStringName(pressed), callable_mp(this, &AiLinkPanel::_copy_command).bind(ANY_CLIENT));
	clients_box->add_child(_make_row(TTR("Any other client"), other));
}

void AiLinkPanel::_rebuild_calls() {
	_clear(calls_box);
	const List<AiLoggedCall> &recent = link.get_log().get_recent();
	if (recent.is_empty()) {
		calls_box->add_child(_make_note(TTR("No calls yet."), SNAME("font_placeholder_color")));
		return;
	}
	// The newest call is first.
	int shown = 0;
	for (const List<AiLoggedCall>::Element *call = recent.back(); call && shown < SHOWN_CALLS; call = call->prev(), shown++) {
		calls_box->add_child(_make_call_row(call->get()));
	}
}

void AiLinkPanel::_set_fault(const String &p_words) {
	fault->set_text(p_words);
	fault->set_visible(!p_words.is_empty());
}

// The colors come from the editor theme, which a panel outside the tree cannot read yet.
void AiLinkPanel::_paint_notes() {
	const Color quiet = get_theme_color(SNAME("font_placeholder_color"), EditorStringName(Editor));
	state->add_theme_color_override(SceneStringName(font_color), quiet);
	footnote->add_theme_color_override(SceneStringName(font_color), quiet);
	fault->add_theme_color_override(SceneStringName(font_color), get_theme_color(SNAME("error_color"), EditorStringName(Editor)));
}

String AiLinkPanel::get_state_words(AiLinkState p_state) {
	switch (p_state) {
		case AiLinkState::OFF:
			return TTR("Off. No assistant can reach this editor.");
		case AiLinkState::LISTENING:
			return TTR("On. An assistant on this computer can connect.");
		case AiLinkState::CALLING:
			return TTR("On. An assistant is working in this editor now.");
		case AiLinkState::WAITING:
			return TTR("The chat waits for your answer.");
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
	if (on_changed) {
		on_changed();
	}
}

void AiLinkPanel::_on_call_added() {
	_rebuild_calls();
	// A panel outside the tree has no timer to end the glow, and nobody sees the dot there.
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

void AiLinkPanel::_on_switch_toggled(bool p_on) {
	calling = false;
	const Error changed = link.set_on(p_on);
	_set_fault(changed == OK ? String() : (p_on ? TTR("The AI link could not start.") : TTR("The setting could not be saved.")));
	refresh();
}

void AiLinkPanel::_change_client(int p_index) {
	const AiClient client = AiClientConfig::get_clients()[p_index];
	_set_fault(clients.is_connected(client) ? clients.disconnect(client) : clients.connect(client));
	_rebuild_clients();
}

void AiLinkPanel::_copy_command(int p_index) {
	const bool is_any = p_index == ANY_CLIENT;
	const AiClient client = is_any ? AiClient() : AiClientConfig::get_clients()[p_index];
	DisplaySystem::get_singleton()->clipboard_set(is_any ? clients.get_command_line() : clients.get_paste_text(client));
	EditorToaster::get_singleton()->popup_str(vformat(TTR("Copied the command for %s."), is_any ? TTR("any client") : client.name));
}

void AiLinkPanel::refresh() {
	on_switch->set_pressed_no_signal(link.is_on());
	_draw_state();
	_rebuild_clients();
	_rebuild_calls();
}

void AiLinkPanel::_notification(int p_what) {
	if (p_what == NOTIFICATION_THEME_CHANGED) {
		_paint_notes();
		refresh();
	}
}

AiLinkPanel::AiLinkPanel(AiLinkService &p_link, AiClientConfig &p_clients) :
		link(p_link), clients(p_clients) {
	HBoxContainer *header = memnew(HBoxContainer);
	add_child(header);
	VBoxContainer *title = memnew(VBoxContainer);
	title->set_h_size_flags(SIZE_EXPAND_FILL);
	header->add_child(title);
	title->add_child(memnew(Label(TTRC("AI link"))));
	state = _make_note(String(), StringName());
	title->add_child(state);
	on_switch = memnew(CheckButton);
	on_switch->connect(SceneStringName(toggled), callable_mp(this, &AiLinkPanel::_on_switch_toggled));
	header->add_child(on_switch);

	fault = _make_note(String(), StringName());
	fault->set_visible(false);
	add_child(fault);
	add_child(memnew(Label(TTRC("Connect an assistant"))));
	clients_box = memnew(VBoxContainer);
	add_child(clients_box);
	add_child(memnew(Label(TTRC("Recent calls"))));
	calls_box = memnew(VBoxContainer);
	add_child(calls_box);
	footnote = _make_note(TTR("Only programs on this computer can call. The log keeps tool names and nothing you typed."), StringName());
	add_child(footnote);

	settle = memnew(Timer);
	settle->set_one_shot(true);
	settle->set_wait_time(CALL_GLOW_SECONDS);
	settle->connect("timeout", callable_mp(this, &AiLinkPanel::_on_settled));
	add_child(settle);

	link.get_log().set_on_added([this]() { _on_call_added(); });
}
