/**************************************************************************/
/*  editor_audio_bus.cpp                                                  */
/**************************************************************************/

#include "editor_audio_bus.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/audio/audio_bus_drop.h"
#include "editor/audio/audio_bus_rules.h"
#include "editor/audio/editor_audio_buses.h"
#include "editor/audio/editor_audio_signal_map.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"
#include "scene/ui/box_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/panel.h"
#include "scene/ui/popup_menu.h"
#include "systems/audio/audio_system.h"

// The strip at the card's right edge that starts a line to another bus.
static constexpr float SEND_DOT_ZONE = 16;

// The order of the entries in the bus options menu.
enum AudioBusMenuItem {
	AUDIO_BUS_MENU_DUPLICATE,
	AUDIO_BUS_MENU_DELETE,
	AUDIO_BUS_MENU_RESET_VOLUME,
};

void audio_bus_popup_at(PopupMenu *in_menu, const Point2 &in_at) {
	in_menu->set_position(in_at);
	in_menu->reset_size();
	in_menu->popup();
}

// A switch shows its state as a colored line under its icon instead of a filled box.
static void audio_bus_flatten_toggle(Button *in_button) {
	Ref<StyleBoxEmpty> empty;
	empty.instantiate();
	Ref<StyleBoxFlat> underline;
	underline.instantiate();
	underline->set_content_margin_all(0);
	underline->set_bg_color(Color(1, 1, 1, 0));
	underline->set_border_width(Side::SIDE_BOTTOM, Math::round(3 * EDSCALE));

	in_button->begin_bulk_theme_override();
	for (const char *state : { "normal", "hover", "hover_mirrored", "focus", "focus_mirrored" }) {
		in_button->add_theme_style_override(state, empty);
	}
	for (const char *state : { "pressed", "pressed_mirrored", "hover_pressed", "hover_pressed_mirrored" }) {
		in_button->add_theme_style_override(state, underline);
	}
	in_button->end_bulk_theme_override();
}

// The louder side of the loudest channel that is playing.
static float audio_bus_peak_db(int in_bus) {
	const AudioSystem *audio = AudioSystem::get_singleton();
	float peak = -100;
	for (int i = 0; i < audio->get_bus_channels(in_bus); i++) {
		if (audio->is_bus_channel_active(in_bus, i)) {
			peak = MAX(peak, MAX(audio->get_bus_peak_volume_left_db(in_bus, i), audio->get_bus_peak_volume_right_db(in_bus, i)));
		}
	}
	return peak;
}

static const char *audio_bus_level_tone(float in_db) {
	if (in_db > 0) {
		return "error_color";
	}
	return in_db > -6 ? "warning_color" : "success_color";
}

EditorAudioBus::EditorAudioBus(EditorAudioBuses *in_buses, bool in_is_master) {
	buses = in_buses;
	is_master = in_is_master;

	set_tooltip_text(TTR("Drag & drop to rearrange."));
	// Wide enough for "Add effect" beside the three switches.
	set_custom_minimum_size(Size2(260, 0) * EDSCALE);
	set_focus_mode(FOCUS_CLICK);

	// The right margin keeps the send dot clear of the controls.
	MarginContainer *margin = heap_new(MarginContainer);
	margin->add_theme_constant_override("margin_left", 8 * EDSCALE);
	margin->add_theme_constant_override("margin_top", 6 * EDSCALE);
	margin->add_theme_constant_override("margin_right", SEND_DOT_ZONE * EDSCALE);
	margin->add_theme_constant_override("margin_bottom", 6 * EDSCALE);
	add_child(margin);

	VBoxContainer *column = heap_new(VBoxContainer);
	margin->add_child(column);

	_build_header(column);
	_build_volume(column);
	_build_actions(column);
	_build_details(column);
	_build_effect_menu();
	_build_bus_menu();
	_build_delete_effect_menu();
}

void EditorAudioBus::_build_header(VBoxContainer *in_column) {
	HBoxContainer *header = heap_new(HBoxContainer);
	in_column->add_child(header);

	track_name = heap_new(LineEdit);
	track_name->set_accessibility_name(TTRC("Track Name"));
	track_name->set_flat(true);
	track_name->set_h_size_flags(SIZE_EXPAND_FILL);
	track_name->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorAudioBus::_name_changed));
	track_name->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorAudioBus::_name_focus_exit));
	SET_DRAG_FORWARDING_CD(track_name, EditorAudioBus);
	header->add_child(track_name);

	volume_label = heap_new(Label);
	volume_label->set_theme_type_variation("DockNote");
	volume_label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	header->add_child(volume_label);

	bus_options = heap_new(MenuButton);
	bus_options->set_shortcut_context(this);
	bus_options->set_tooltip_text(TTR("Bus Options"));
	SET_DRAG_FORWARDING_CD(bus_options, EditorAudioBus);
	header->add_child(bus_options);
}

void EditorAudioBus::_build_volume(VBoxContainer *in_column) {
	slider = heap_new(HSlider);
	slider->set_min(0.0);
	slider->set_max(1.0);
	slider->set_step(0.0001);
	slider->set_accessibility_name(TTRC("Volume"));
	// The level behind the slider is its track.
	Ref<StyleBoxEmpty> no_track;
	no_track.instantiate();
	for (const char *part : { "slider", "grabber_area", "grabber_area_highlight" }) {
		slider->add_theme_style_override(part, no_track);
	}
	// The bus takes the value before the label reads it.
	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorAudioBus::_volume_changed));
	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorAudioBus::_show_value));
	SET_DRAG_FORWARDING_CD(slider, EditorAudioBus);
	in_column->add_child(slider);

	level = heap_new(EditorAudioLevel);
	level->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	slider->add_child(level);
}

void EditorAudioBus::_build_actions(VBoxContainer *in_column) {
	HBoxContainer *actions = heap_new(HBoxContainer);
	in_column->add_child(actions);

	effects_button = heap_new(Button);
	effects_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	effects_button->set_toggle_mode(true);
	effects_button->set_h_size_flags(SIZE_EXPAND_FILL);
	effects_button->set_clip_text(true);
	effects_button->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	effects_button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	effects_button->set_tooltip_text(TTR("Show the effects and where this bus goes."));
	effects_button->connect(SCENE_NAME(toggled), member_callable(this, &EditorAudioBus::_details_toggled));
	SET_DRAG_FORWARDING_CD(effects_button, EditorAudioBus);
	actions->add_child(effects_button);

	solo = _build_toggle(actions, TTR("Solo"), member_callable(this, &EditorAudioBus::_solo_toggled));
	mute = _build_toggle(actions, TTR("Mute"), member_callable(this, &EditorAudioBus::_mute_toggled));
	bypass = _build_toggle(actions, TTR("Bypass"), member_callable(this, &EditorAudioBus::_bypass_toggled));
}

Button *EditorAudioBus::_build_toggle(HBoxContainer *in_row, const String &in_tooltip, const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_toggle_mode(true);
	button->set_tooltip_text(in_tooltip);
	button->set_accessibility_name(in_tooltip);
	button->set_focus_mode(FOCUS_ACCESSIBILITY);
	button->connect(SCENE_NAME(pressed), in_pressed);
	SET_DRAG_FORWARDING_CD(button, EditorAudioBus);
	audio_bus_flatten_toggle(button);
	in_row->add_child(button);
	return button;
}

void EditorAudioBus::_build_details(VBoxContainer *in_column) {
	details = heap_new(VBoxContainer);
	details->hide();
	in_column->add_child(details);
	_build_effects_tree(details);
	_build_send_menu(details);
}

void EditorAudioBus::_build_effects_tree(VBoxContainer *in_column) {
	effects = heap_new(Tree);
	effects->set_accessibility_name(TTRC("Effects"));
	effects->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	effects->set_hide_root(true);
	effects->set_hide_folding(true);
	effects->set_v_scroll_enabled(false);
	in_column->add_child(effects);
	effects->connect("item_edited", member_callable(this, &EditorAudioBus::_effect_edited));
	effects->connect("cell_selected", member_callable(this, &EditorAudioBus::_effect_selected));
	effects->connect(SCENE_NAME(focus_exited), member_callable(effects, &Tree::deselect_all));
	effects->set_edit_checkbox_cell_only_when_checkbox_is_pressed(true);
	SET_DRAG_FORWARDING_GCD(effects, EditorAudioBus);
	effects->connect("item_mouse_selected", member_callable(this, &EditorAudioBus::_effect_rmb));
	effects->set_allow_rmb_select(true);
	effects->set_focus_mode(FOCUS_CLICK);
	effects->set_allow_reselect(true);
	effects->set_theme_type_variation("EditorAudioBusEffectsTree");
	effects->connect(SCENE_NAME(gui_input), member_callable(this, &EditorAudioBus::_effects_gui_input));
}

void EditorAudioBus::_build_send_menu(VBoxContainer *in_column) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_column->add_child(row);

	Label *into = heap_new(Label(TTRC("Goes into")));
	into->set_theme_type_variation("DockNote");
	row->add_child(into);

	send = heap_new(OptionButton);
	send->set_accessibility_name(TTRC("Send"));
	send->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	send->set_clip_text(true);
	send->set_fit_to_longest_item(false);
	send->set_h_size_flags(SIZE_EXPAND_FILL);
	send->connect(SCENE_NAME(item_selected), member_callable(this, &EditorAudioBus::_send_selected));
	row->add_child(send);
}

void EditorAudioBus::_build_effect_menu() {
	effect_options = heap_new(PopupMenu);
	effect_options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // Class names stay untranslated.
	effect_options->connect("index_pressed", member_callable(this, &EditorAudioBus::_effect_add));
	add_child(effect_options);

	LocalVector<StringName> classes;
	ClassRegistry::get_inheriters_from_class("AudioEffect", classes);
	// These two are bases of the real filters and do nothing useful alone.
	classes.erase("AudioEffectEQ");
	classes.erase("AudioEffectFilter");
	classes.sort_custom<StringName::AlphCompare>();
	for (const StringName &effect_class : classes) {
		if (!ClassRegistry::can_instantiate(effect_class) || ClassRegistry::is_virtual(effect_class)) {
			continue;
		}
		effect_options->add_item(effect_class.string().replace("AudioEffect", ""));
		effect_options->set_item_metadata(-1, effect_class);
	}
}

void EditorAudioBus::_build_bus_menu() {
	bus_popup = bus_options->get_popup();
	bus_popup->add_shortcut(ED_SHORTCUT("audio_bus_editor/duplicate_selected_bus", TTRC("Duplicate Bus"), KeyModifierMask::CMD_OR_CTRL | Key::D));
	bus_popup->add_shortcut(ED_SHORTCUT("audio_bus_editor/delete_selected_bus", TTRC("Delete Bus"), Key::KEY_DELETE));
	bus_popup->set_item_disabled(AUDIO_BUS_MENU_DELETE, is_master);
	bus_popup->add_item(TTR("Reset Volume"));
	bus_popup->connect("index_pressed", member_callable(this, &EditorAudioBus::_bus_popup_pressed));
}

void EditorAudioBus::_build_delete_effect_menu() {
	delete_effect_popup = heap_new(PopupMenu);
	delete_effect_popup->add_item(TTR("Delete Effect"));
	add_child(delete_effect_popup);
	delete_effect_popup->connect("index_pressed", member_callable(this, &EditorAudioBus::_delete_effect_pressed));
}

void EditorAudioBus::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;

		case NOTIFICATION_START: {
			update_bus();
		} break;

		case NOTIFICATION_DRAW: {
			_draw_frame();
		} break;

		case NOTIFICATION_FRAME: {
			_update_level();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			peak_db = -100;
			set_frame_enabled(is_visible_in_stage());
		} break;

		case NOTIFICATION_MOUSE_EXIT:
		case NOTIFICATION_DRAG_END: {
			_clear_drop_hover();
		} break;
	}
}

void EditorAudioBus::_apply_theme() {
	const bool dark = EditorThemeManager::is_dark_icon_and_font();
	_apply_toggle_theme(solo, get_editor_theme_icon(CACHED_NAME("AudioBusSolo")), dark ? Color(1.0, 0.89, 0.22) : Color(1.9, 1.74, 0.83));
	_apply_toggle_theme(mute, get_editor_theme_icon(CACHED_NAME("AudioBusMute")), dark ? Color(1.0, 0.16, 0.16) : Color(2.35, 1.03, 1.03));
	_apply_toggle_theme(bypass, get_editor_theme_icon(CACHED_NAME("AudioBusBypass")), dark ? Color(0.13, 0.8, 1.0) : Color(1.03, 2.04, 2.35));

	bus_options->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
	_update_details_icon();

	for (int i = 0; i < effect_options->get_item_count(); i++) {
		const String class_name = effect_options->get_item_metadata(i);
		effect_options->set_item_icon(i, EditorNode::get_singleton()->get_class_icon(class_name));
	}
}

void EditorAudioBus::_apply_toggle_theme(Button *in_button, const Ref<Texture2D> &in_icon, const Color &in_color) {
	const Color darkened = in_color.darkened(EditorThemeManager::is_dark_icon_and_font() ? 0.15 : 0.65);

	Ref<StyleBoxFlat>(in_button->get_theme_stylebox(SCENE_NAME(pressed)))->set_border_color(darkened);
	Ref<StyleBoxFlat>(in_button->get_theme_stylebox("hover_pressed"))->set_border_color(darkened);

	in_button->set_button_icon(in_icon);
	in_button->add_theme_color_override("icon_pressed_color", in_color);
	in_button->add_theme_color_override("icon_hover_pressed_color", darkened);
}

void EditorAudioBus::_draw_frame() {
	Ref<StyleBox> frame;
	if (is_master) {
		frame = get_theme_stylebox(CACHED_NAME("master"), CACHED_NAME("EditorAudioBus"));
	} else if (has_focus()) {
		frame = get_theme_stylebox(CACHED_NAME("focus"), CACHED_NAME("EditorAudioBus"));
	} else {
		frame = get_theme_stylebox(CACHED_NAME("normal"), CACHED_NAME("EditorAudioBus"));
	}
	draw_style_box(frame, Rect2(Vector2(), get_size()));

	if (hovering_drop) {
		audio_bus_draw_drop_outline(this);
	}
	if (!is_master) {
		draw_circle(Point2(get_size().width, get_size().height / 2), 5 * EDSCALE, EditorAudioSignalMap::get_bus_color(get_index()));
	}
}

void EditorAudioBus::_update_level() {
	// A falling level eases down instead of jumping.
	peak_db = MAX(audio_bus_peak_db(get_index()), peak_db - float(get_frame_delta()) * 60.0f);
	const Color tone = get_theme_color(audio_bus_level_tone(peak_db), EditorStringName(Editor));
	level->show_level(audio_bus_rules::db_to_normalized(peak_db), tone);
}

void EditorAudioBus::_update_details_icon() {
	effects_button->set_button_icon(get_editor_theme_icon(details->is_visible() ? CACHED_NAME("GuiTreeArrowDown") : CACHED_NAME("GuiTreeArrowRight")));
}

void EditorAudioBus::_details_toggled(bool in_open) {
	buses->set_bus_open(AudioSystem::get_singleton()->get_bus_name(get_index()), in_open);
	details->set_visible(in_open);
	_update_details_icon();
}

void EditorAudioBus::open_details() {
	effects_button->set_pressed(true);
}

void EditorAudioBus::_clear_drop_hover() {
	if (hovering_drop) {
		hovering_drop = false;
		queue_redraw();
	}
}

void EditorAudioBus::update_send() {
	const AudioSystem *audio = AudioSystem::get_singleton();
	send->clear();
	send->set_disabled(is_master);
	if (is_master) {
		send->add_item(TTRC("Speakers"));
		return;
	}

	// A bus can only send to the buses before it.
	for (int i = 0; i < get_index(); i++) {
		send->add_item(audio->get_bus_name(i));
	}
	send->select(EditorAudioSignalMap::get_send_index(get_index()));
}

void EditorAudioBus::update_bus() {
	if (updating_bus) {
		return;
	}
	updating_bus = true;

	const AudioSystem *audio = AudioSystem::get_singleton();
	const int index = get_index();
	slider->set_value(audio_bus_rules::db_to_normalized(audio->get_bus_volume_db(index)));
	// A slider that keeps its value emits nothing, and the label starts empty.
	_show_value(slider->get_value());
	track_name->set_text(audio->get_bus_name(index));
	if (is_master) {
		track_name->set_editable(false);
	}
	solo->set_pressed(audio->is_bus_solo(index));
	mute->set_pressed(audio->is_bus_mute(index));
	bypass->set_pressed(audio->is_bus_bypassing_effects(index));
	_fill_effects();
	update_send();

	updating_bus = false;
}

void EditorAudioBus::_name_changed(const String &in_new_name) {
	if (updating_bus) {
		return;
	}
	updating_bus = true;
	track_name->release_focus();

	const AudioSystem *audio = AudioSystem::get_singleton();
	if (in_new_name != audio->get_bus_name(get_index())) {
		LocalVector<String> taken;
		for (int i = 0; i < audio->get_bus_count(); i++) {
			taken.push_back(audio->get_bus_name(i));
		}
		audio_bus_actions::rename(buses, get_index(), audio_bus_rules::unused_bus_name(in_new_name, taken));
	}

	updating_bus = false;
}

void EditorAudioBus::_volume_changed(float in_normalized) {
	if (updating_bus) {
		return;
	}
	updating_bus = true;

	const float db = audio_bus_rules::normalized_to_db(in_normalized);
	if (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
		// Ctrl snaps the slider to whole decibels. The bus still takes the unsnapped value.
		slider->set_value(audio_bus_rules::db_to_normalized(Math::round(db)));
	}
	audio_bus_actions::set_volume(buses, get_index(), db);

	updating_bus = false;
}

void EditorAudioBus::_show_value(float in_normalized) {
	float db = audio_bus_rules::normalized_to_db(in_normalized);
	if (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
		db = Math::round(db);
	}
	const String text = audio_bus_rules::volume_text(db);
	slider->set_tooltip_text(text);
	volume_label->set_text(text);
}

void EditorAudioBus::_commit_flag(audio_bus_actions::BusFlag in_flag, const Button *in_button) {
	updating_bus = true;
	audio_bus_actions::set_flag(buses, get_index(), in_flag, in_button->is_pressed());
	updating_bus = false;
}

void EditorAudioBus::_solo_toggled() {
	_commit_flag(audio_bus_actions::BusFlag::SOLO, solo);
}

void EditorAudioBus::_mute_toggled() {
	_commit_flag(audio_bus_actions::BusFlag::MUTE, mute);
}

void EditorAudioBus::_bypass_toggled() {
	_commit_flag(audio_bus_actions::BusFlag::BYPASS, bypass);
}

void EditorAudioBus::_send_selected(int in_which) {
	updating_bus = true;
	audio_bus_actions::set_send(buses, get_index(), send->get_item_text(in_which));
	updating_bus = false;
}

void EditorAudioBus::_open_bus_menu(const Point2 &in_at) {
	audio_bus_popup_at(bus_popup, in_at);
}

void EditorAudioBus::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::RIGHT && button->is_pressed()) {
		_open_bus_menu(get_screen_position() + button->get_position());
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed() && key->is_action("ui_menu", true)) {
		_open_bus_menu(get_screen_position());
		accept_event();
	}
}

void EditorAudioBus::_bus_popup_pressed(int in_option) {
	switch (in_option) {
		case AUDIO_BUS_MENU_DUPLICATE: {
			emit_signal(CACHED_NAME("duplicate_request"), get_index());
		} break;
		case AUDIO_BUS_MENU_DELETE: {
			emit_signal(CACHED_NAME("delete_request"));
		} break;
		case AUDIO_BUS_MENU_RESET_VOLUME: {
			emit_signal(CACHED_NAME("vol_reset_request"));
		} break;
	}
}

bool EditorAudioBus::_is_on_send_dot(const Point2 &in_point) const {
	// A keyboard drag has no position, so it falls outside and reorders.
	return !is_master && in_point.x >= get_size().width - SEND_DOT_ZONE * EDSCALE && in_point.x <= get_size().width;
}

Control::CursorShape EditorAudioBus::get_cursor_shape(const Point2 &in_pos_arg) const {
	return _is_on_send_dot(in_pos_arg) ? CURSOR_CROSS : PanelContainer::get_cursor_shape(in_pos_arg);
}

String EditorAudioBus::get_tooltip(const Point2 &in_pos_arg) const {
	return _is_on_send_dot(in_pos_arg) ? TTR("Drag onto another bus to change where this one goes.") : PanelContainer::get_tooltip(in_pos_arg);
}

Variant EditorAudioBus::get_drag_data(const Point2 &in_point) {
	if (get_index() == 0) {
		return Variant();
	}
	return _is_on_send_dot(in_point) ? _drag_send() : _drag_bus(in_point);
}

Variant EditorAudioBus::_drag_send() {
	Label *preview = heap_new(Label);
	preview->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	preview->set_text(vformat(TTR("%s goes into..."), track_name->get_text()));
	set_drag_preview(preview);

	Dictionary drag_data;
	drag_data["type"] = "send_audio_bus";
	drag_data["index"] = get_index();
	return drag_data;
}

Variant EditorAudioBus::_drag_bus(const Point2 &in_point) {
	Control *preview = heap_new(Control);
	Panel *ghost = heap_new(Panel);
	preview->add_child(ghost);
	ghost->set_modulate(Color(1, 1, 1, 0.7));
	ghost->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("focus"), CACHED_NAME("Button")));
	ghost->set_size(get_size());
	ghost->set_position((in_point == Vector2(Math::INF, Math::INF)) ? Vector2() : -in_point);
	set_drag_preview(preview);

	Dictionary drag_data;
	drag_data["type"] = "move_audio_bus";
	drag_data["index"] = get_index();

	// The last card has nothing behind it, so it needs no end target.
	if (get_index() < AudioSystem::get_singleton()->get_bus_count() - 1) {
		emit_signal(CACHED_NAME("drop_end_request"));
	}

	return drag_data;
}

bool EditorAudioBus::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	const Dictionary drag_data = in_data_arg;
	const String type = drag_data.get("type", String());
	const int from = drag_data.get("index", -1);

	bool accepts = false;
	if (type == "send_audio_bus") {
		accepts = EditorAudioSignalMap::can_send(from, get_index(), EditorAudioSignalMap::get_send_index(from));
	} else if (type == "move_audio_bus") {
		accepts = !is_master && from != get_index();
	}

	if (accepts && !hovering_drop) {
		hovering_drop = true;
		// The engine asks through a const hook, yet the highlight needs a redraw.
		const_cast<EditorAudioBus *>(this)->queue_redraw();
	}
	return accepts;
}

void EditorAudioBus::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	const Dictionary drag_data = in_data_arg;
	if (String(drag_data["type"]) == "send_audio_bus") {
		audio_bus_actions::set_send(buses, drag_data["index"], AudioSystem::get_singleton()->get_bus_name(get_index()));
	} else {
		emit_signal(CACHED_NAME("dropped"), drag_data["index"], get_index());
	}
}

void EditorAudioBus::register_members() {
	ClassRegistry::bind_method("update_bus", &EditorAudioBus::update_bus);
	ClassRegistry::bind_method("update_send", &EditorAudioBus::update_send);

	ADD_SIGNAL(MethodInfo("duplicate_request"));
	ADD_SIGNAL(MethodInfo("delete_request"));
	ADD_SIGNAL(MethodInfo("vol_reset_request"));
	ADD_SIGNAL(MethodInfo("drop_end_request"));
	ADD_SIGNAL(MethodInfo("dropped"));
}
