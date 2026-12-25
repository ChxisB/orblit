/**************************************************************************/
/*  editor_audio_bus.cpp                                                  */

#include "editor_audio_bus.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/audio/audio_bus_drop.h"
#include "editor/audio/audio_bus_rules.h"
#include "editor/audio/audio_meter_notches.h"
#include "editor/audio/editor_audio_buses.h"
#include "editor/editor_node.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/separator.h"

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

// The toggle buttons show their state as a colored underline instead of a filled box.
static void audio_bus_flatten_toggle_row(HBoxContainer *in_row) {
	Ref<StyleBoxEmpty> empty;
	empty.instantiate();
	for (int i = 0; i < in_row->get_child_count(); i++) {
		Control *child = Object::cast_to<Control>(in_row->get_child(i));
		child->begin_bulk_theme_override();
		child->add_theme_style_override(CoreStringName(normal), empty);
		child->add_theme_style_override(SCENE_NAME(hover), empty);
		child->add_theme_style_override("hover_mirrored", empty);
		child->add_theme_style_override("focus", empty);
		child->add_theme_style_override("focus_mirrored", empty);

		Ref<StyleBoxFlat> underline;
		underline.instantiate();
		underline->set_content_margin_all(0);
		underline->set_bg_color(Color(1, 1, 1, 0));
		underline->set_border_width(Side::SIDE_BOTTOM, Math::round(3 * EDSCALE));
		child->add_theme_style_override(SCENE_NAME(pressed), underline);
		child->add_theme_style_override("pressed_mirrored", underline);
		child->add_theme_style_override("hover_pressed", underline);
		child->add_theme_style_override("hover_pressed_mirrored", underline);

		child->end_bulk_theme_override();
	}
}

static void audio_bus_add_gap(VBoxContainer *in_column, int in_height) {
	Control *gap = heap_new(Control);
	gap->set_custom_minimum_size(Size2(0, in_height * EDSCALE));
	in_column->add_child(gap);
}

EditorAudioBus::EditorAudioBus(EditorAudioBuses *in_buses, bool in_is_master) {
	buses = in_buses;
	is_master = in_is_master;

	set_tooltip_text(TTR("Drag & drop to rearrange."));

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", 4 * EDSCALE);
	add_child(column);

	set_v_size_flags(SIZE_EXPAND_FILL);
	_build_name_field(column);

	HBoxContainer *toggles = heap_new(HBoxContainer);
	column->add_child(toggles);
	solo = _build_toggle(toggles, TTR("Solo"), member_callable(this, &EditorAudioBus::_solo_toggled));
	mute = _build_toggle(toggles, TTR("Mute"), member_callable(this, &EditorAudioBus::_mute_toggled));
	bypass = _build_toggle(toggles, TTR("Bypass"), member_callable(this, &EditorAudioBus::_bypass_toggled));
	toggles->add_spacer();
	audio_bus_flatten_toggle_row(toggles);

	HSeparator *separator = heap_new(HSeparator);
	separator->set_mouse_filter(MOUSE_FILTER_PASS);
	column->add_child(separator);

	audio_bus_add_gap(column, 6);
	HBoxContainer *volume_row = heap_new(HBoxContainer);
	column->add_child(volume_row);
	audio_bus_add_gap(column, 2);
	_build_volume_row(volume_row);

	_build_effects_tree(column);
	_build_send_menu(column);

	set_focus_mode(FOCUS_CLICK);

	_build_effect_menu();
	_build_bus_menu(toggles);
	_build_delete_effect_menu();
}

void EditorAudioBus::_build_name_field(VBoxContainer *in_column) {
	track_name = heap_new(LineEdit);
	track_name->set_accessibility_name(TTRC("Track Name"));
	track_name->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorAudioBus::_name_changed));
	track_name->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorAudioBus::_name_focus_exit));
	in_column->add_child(track_name);
}

Button *EditorAudioBus::_build_toggle(HBoxContainer *in_row, const String &in_tooltip, const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_toggle_mode(true);
	button->set_tooltip_text(in_tooltip);
	button->set_focus_mode(FOCUS_ACCESSIBILITY);
	button->connect(SCENE_NAME(pressed), in_pressed);
	in_row->add_child(button);
	return button;
}

void EditorAudioBus::_build_volume_row(HBoxContainer *in_row) {
	slider = heap_new(VSlider);
	slider->set_min(0.0);
	slider->set_max(1.0);
	slider->set_step(0.0001);
	slider->set_clip_contents(false);
	slider->set_accessibility_name(TTRC("Volume"));

	_build_value_preview();
	// The bus takes the value before the preview reads it.
	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorAudioBus::_volume_changed));
	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorAudioBus::_show_value));
	in_row->add_child(slider);

	_build_meters(in_row);
	_build_scale(in_row);
}

void EditorAudioBus::_build_value_preview() {
	audio_value_preview_box = heap_new(Panel);
	slider->add_child(audio_value_preview_box);
	audio_value_preview_box->set_as_top_level(true);
	audio_value_preview_box->set_mouse_filter(MOUSE_FILTER_PASS);
	audio_value_preview_box->hide();

	HBoxContainer *box_row = heap_new(HBoxContainer);
	box_row->set_v_size_flags(SIZE_EXPAND_FILL);
	box_row->set_h_size_flags(SIZE_EXPAND_FILL);
	audio_value_preview_box->add_child(box_row);

	audio_value_preview_label = heap_new(Label);
	audio_value_preview_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	audio_value_preview_label->set_v_size_flags(SIZE_EXPAND_FILL);
	audio_value_preview_label->set_h_size_flags(SIZE_EXPAND_FILL);
	audio_value_preview_label->set_mouse_filter(MOUSE_FILTER_PASS);
	box_row->add_child(audio_value_preview_label);

	preview_timer = heap_new(Timer);
	preview_timer->set_wait_time(0.8f);
	preview_timer->set_one_shot(true);
	add_child(preview_timer);
	preview_timer->connect("timeout", member_callable(this, &EditorAudioBus::_hide_value_preview));
}

void EditorAudioBus::_build_meters(HBoxContainer *in_row) {
	meter_look.create();
	const Callable hold_expired = member_callable(this, &EditorAudioBus::_enable_indicator_fall);
	for (int i = 0; i < CHANNELS_MAX; i++) {
		meters[i].build(in_row, i, meter_look, hold_expired);
	}
}

void EditorAudioBus::_build_scale(HBoxContainer *in_row) {
	EditorAudioMeterNotches *scale = heap_new(EditorAudioMeterNotches);
	for (float db = 6.0f; db >= -80.0f; db -= 6.0f) {
		scale->add_notch(audio_bus_rules::db_to_normalized(db), db, audio_bus_rules::is_labeled_notch(db));
	}
	scale->set_mouse_filter(MOUSE_FILTER_PASS);
	in_row->add_child(scale);
}

void EditorAudioBus::_build_effects_tree(VBoxContainer *in_column) {
	effects = heap_new(Tree);
	effects->set_accessibility_name(TTRC("Effects"));
	effects->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	effects->set_hide_root(true);
	effects->set_custom_minimum_size(Size2(0, 80) * EDSCALE);
	effects->set_hide_folding(true);
	effects->set_v_size_flags(SIZE_EXPAND_FILL);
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
	send = heap_new(OptionButton);
	send->set_accessibility_name(TTRC("Send"));
	send->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	send->set_clip_text(true);
	send->set_fit_to_longest_item(false);
	send->connect(SCENE_NAME(item_selected), member_callable(this, &EditorAudioBus::_send_selected));
	in_column->add_child(send);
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

void EditorAudioBus::_build_bus_menu(HBoxContainer *in_row) {
	bus_options = heap_new(MenuButton);
	bus_options->set_shortcut_context(this);
	bus_options->set_h_size_flags(SIZE_SHRINK_END);
	bus_options->set_anchor(SIDE_RIGHT, 0.0);
	bus_options->set_tooltip_text(TTR("Bus Options"));
	in_row->add_child(bus_options);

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
			_process_meters();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_restart_meters();
		} break;

		case NOTIFICATION_MOUSE_EXIT:
		case NOTIFICATION_DRAG_END: {
			_clear_drop_hover();
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			meter_look.load_colors();
			for (AudioBusMeter &meter : meters) {
				meter.apply_tints();
			}
		} break;
	}
}

void EditorAudioBus::_apply_theme() {
	const bool dark = EditorThemeManager::is_dark_icon_and_font();
	_apply_toggle_theme(solo, get_editor_theme_icon(CACHED_NAME("AudioBusSolo")), dark ? Color(1.0, 0.89, 0.22) : Color(1.9, 1.74, 0.83));
	_apply_toggle_theme(mute, get_editor_theme_icon(CACHED_NAME("AudioBusMute")), dark ? Color(1.0, 0.16, 0.16) : Color(2.35, 1.03, 1.03));
	_apply_toggle_theme(bypass, get_editor_theme_icon(CACHED_NAME("AudioBusBypass")), dark ? Color(0.13, 0.8, 1.0) : Color(1.03, 2.04, 2.35));

	bus_options->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));

	audio_value_preview_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(SCENE_NAME(font_color), CACHED_NAME("TooltipLabel")));
	audio_value_preview_label->add_theme_color_override("font_shadow_color", get_theme_color(CACHED_NAME("font_shadow_color"), CACHED_NAME("TooltipLabel")));
	audio_value_preview_box->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("TooltipPanel")));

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

	// Nothing can be dropped in front of the master bus.
	if (get_index() != 0 && hovering_drop) {
		audio_bus_draw_drop_outline(this);
	}
}

void EditorAudioBus::_clear_drop_hover() {
	if (hovering_drop) {
		hovering_drop = false;
		queue_redraw();
	}
}

void EditorAudioBus::_show_channels() {
	for (int i = 0; i < CHANNELS_MAX; i++) {
		meters[i].set_shown(i < channel_count);
	}
}

static AudioBusReading audio_bus_read(int in_bus, int in_channel) {
	const AudioSystem *audio = AudioSystem::get_singleton();
	AudioBusReading reading;
	if (audio->is_bus_channel_active(in_bus, in_channel)) {
		reading.active = true;
		reading.db[0] = MAX(reading.db[0], audio->get_bus_peak_volume_left_db(in_bus, in_channel));
		reading.db[1] = MAX(reading.db[1], audio->get_bus_peak_volume_right_db(in_bus, in_channel));
	}
	return reading;
}

void EditorAudioBus::_process_meters() {
	const int channels = AudioSystem::get_singleton()->get_bus_channels(get_index());
	if (channel_count != channels) {
		channel_count = channels;
		_show_channels();
	}

	const double delta = get_frame_delta();
	for (int i = 0; i < channel_count; i++) {
		meters[i].advance(audio_bus_read(get_index(), i), delta, meter_look);
	}
}

void EditorAudioBus::_restart_meters() {
	for (AudioBusMeter &meter : meters) {
		meter.silence();
	}
	for (int i = 0; i < channel_count; i++) {
		// The opposite of the real state, so the next frame applies the real one.
		meters[i].assume_active(!AudioSystem::get_singleton()->is_bus_channel_active(get_index(), i));
	}
	set_frame_enabled(is_visible_in_stage());
}

void EditorAudioBus::_enable_indicator_fall() {
	for (int i = 0; i < channel_count; i++) {
		meters[i].release_holds(meter_look.travel);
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

	// A bus can only send to the buses before it. Master is the fallback.
	const StringName current = audio->get_bus_send(get_index());
	int selected = 0;
	for (int i = 0; i < get_index(); i++) {
		const StringName name = audio->get_bus_name(i);
		send->add_item(name);
		if (name == current) {
			selected = i;
		}
	}
	send->select(selected);
}

void EditorAudioBus::update_bus() {
	if (updating_bus) {
		return;
	}
	updating_bus = true;

	const AudioSystem *audio = AudioSystem::get_singleton();
	const int index = get_index();
	slider->set_value(audio_bus_rules::db_to_normalized(audio->get_bus_volume_db(index)));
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

	// The tooltip shows the value on hover, when nothing is dragged.
	slider->set_tooltip_text(text);
	audio_value_preview_label->set_text(text);
	_place_value_preview();
}

void EditorAudioBus::_place_value_preview() {
	const Vector2 slider_size = slider->get_size();
	const float padding = 10.0f;
	const Size2 box_size = audio_value_preview_label->get_size();
	const Vector2 offset(-box_size.x, (slider_size.y - padding) * (1.0f - slider->get_value()) - padding);
	audio_value_preview_box->set_position(slider->get_global_position() + offset);
	audio_value_preview_box->set_size(box_size);
	if (slider->has_focus()) {
		audio_value_preview_box->show();
	}
	preview_timer->start();
}

void EditorAudioBus::_hide_value_preview() {
	audio_value_preview_box->hide();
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

Variant EditorAudioBus::get_drag_data(const Point2 &in_point) {
	if (get_index() == 0) {
		return Variant();
	}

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

	// The last strip has nothing behind it, so it needs no end target.
	if (get_index() < AudioSystem::get_singleton()->get_bus_count() - 1) {
		emit_signal(CACHED_NAME("drop_end_request"));
	}

	return drag_data;
}

bool EditorAudioBus::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	if (get_index() == 0) {
		return false;
	}

	const Dictionary drag_data = in_data_arg;
	if (!drag_data.has("type") || String(drag_data["type"]) != "move_audio_bus" || (int)drag_data["index"] == get_index()) {
		return false;
	}
	hovering_drop = true;
	return true;
}

void EditorAudioBus::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	const Dictionary drag_data = in_data_arg;
	emit_signal(CACHED_NAME("dropped"), drag_data["index"], get_index());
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
