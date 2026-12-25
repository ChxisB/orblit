/**************************************************************************/
/*  editor_audio_buses.cpp                                                */

#include "editor_audio_buses.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/font.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/separator.h"
#include "systems/audio/audio_system.h"

// The strip at the card's right edge that starts a line to another bus.
static constexpr float SEND_DOT_ZONE = 16;

void EditorAudioBus::_update_level() {
	AudioSystem *audio = AudioSystem::get_singleton();
	float now = -100;
	for (int i = 0; i < audio->get_bus_channels(get_index()); i++) {
		if (audio->is_bus_channel_active(get_index(), i)) {
			now = MAX(now, MAX(audio->get_bus_peak_volume_left_db(get_index(), i), audio->get_bus_peak_volume_right_db(get_index(), i)));
		}
	}

	// A falling level eases down instead of jumping.
	peak = MAX(now, peak - get_frame_delta() * 60.0);
	const char *tone = peak > 0 ? "error_color" : (peak > -6 ? "warning_color" : "success_color");
	level->show_level(_scaled_db_to_normalized_volume(peak), get_theme_color(tone, EditorStringName(Editor)));
}

void EditorAudioBus::_update_details_icon() {
	effects_button->set_button_icon(get_editor_theme_icon(details->is_visible() ? CACHED_NAME("GuiTreeArrowDown") : CACHED_NAME("GuiTreeArrowRight")));
}

void EditorAudioBus::open_details() {
	effects_button->set_pressed(true);
}

void EditorAudioBus::_details_toggled(bool in_open) {
	buses->set_bus_open(AudioSystem::get_singleton()->get_bus_name(get_index()), in_open);
	details->set_visible(in_open);
	_update_details_icon();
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

void EditorAudioBus::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			bool dark_icon_and_font = EditorThemeManager::is_dark_icon_and_font();
			Color solo_color = dark_icon_and_font ? Color(1.0, 0.89, 0.22) : Color(1.9, 1.74, 0.83);
			Color mute_color = dark_icon_and_font ? Color(1.0, 0.16, 0.16) : Color(2.35, 1.03, 1.03);
			Color bypass_color = dark_icon_and_font ? Color(0.13, 0.8, 1.0) : Color(1.03, 2.04, 2.35);
			float darkening_factor = dark_icon_and_font ? 0.15 : 0.65;
			Color solo_color_darkened = solo_color.darkened(darkening_factor);
			Color mute_color_darkened = mute_color.darkened(darkening_factor);
			Color bypass_color_darkened = bypass_color.darkened(darkening_factor);

			Ref<StyleBoxFlat>(solo->get_theme_stylebox(SCENE_NAME(pressed)))->set_border_color(solo_color_darkened);
			Ref<StyleBoxFlat>(mute->get_theme_stylebox(SCENE_NAME(pressed)))->set_border_color(mute_color_darkened);
			Ref<StyleBoxFlat>(bypass->get_theme_stylebox(SCENE_NAME(pressed)))->set_border_color(bypass_color_darkened);
			Ref<StyleBoxFlat>(solo->get_theme_stylebox("hover_pressed"))->set_border_color(solo_color_darkened);
			Ref<StyleBoxFlat>(mute->get_theme_stylebox("hover_pressed"))->set_border_color(mute_color_darkened);
			Ref<StyleBoxFlat>(bypass->get_theme_stylebox("hover_pressed"))->set_border_color(bypass_color_darkened);

			solo->set_button_icon(get_editor_theme_icon(CACHED_NAME("AudioBusSolo")));
			solo->add_theme_color_override("icon_pressed_color", solo_color);
			solo->add_theme_color_override("icon_hover_pressed_color", solo_color_darkened);
			mute->set_button_icon(get_editor_theme_icon(CACHED_NAME("AudioBusMute")));
			mute->add_theme_color_override("icon_pressed_color", mute_color);
			mute->add_theme_color_override("icon_hover_pressed_color", mute_color_darkened);
			bypass->set_button_icon(get_editor_theme_icon(CACHED_NAME("AudioBusBypass")));
			bypass->add_theme_color_override("icon_pressed_color", bypass_color);
			bypass->add_theme_color_override("icon_hover_pressed_color", bypass_color_darkened);

			bus_options->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));

			_update_details_icon();

			for (int i = 0; i < effect_options->get_item_count(); i++) {
				String class_name = effect_options->get_item_metadata(i);
				Ref<Texture> icon = EditorNode::get_singleton()->get_class_icon(class_name);
				effect_options->set_item_icon(i, icon);
			}
		} break;

		case NOTIFICATION_START: {
			update_bus();
		} break;

		case NOTIFICATION_DRAW: {
			if (is_master) {
				draw_style_box(get_theme_stylebox(CACHED_NAME("master"), CACHED_NAME("EditorAudioBus")), Rect2(Vector2(), get_size()));
			} else if (has_focus()) {
				draw_style_box(get_theme_stylebox(CACHED_NAME("focus"), CACHED_NAME("EditorAudioBus")), Rect2(Vector2(), get_size()));
			} else {
				draw_style_box(get_theme_stylebox(CACHED_NAME("normal"), CACHED_NAME("EditorAudioBus")), Rect2(Vector2(), get_size()));
			}

			if (hovering_drop) {
				Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
				accent.a *= 0.7;
				draw_rect(Rect2(Point2(), get_size()), accent, false);
			}

			if (!is_master) {
				draw_circle(Point2(get_size().width, get_size().height / 2), 5 * EDSCALE, EditorAudioSignalMap::get_bus_color(get_index()));
			}
		} break;

		case NOTIFICATION_FRAME: {
			_update_level();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			peak = -100;
			set_frame_enabled(is_visible_in_stage());
		} break;

		case NOTIFICATION_MOUSE_EXIT:
		case NOTIFICATION_DRAG_END: {
			if (hovering_drop) {
				hovering_drop = false;
				queue_redraw();
			}
		} break;
	}
}

void EditorAudioBus::update_send() {
	send->clear();
	if (is_master) {
		send->set_disabled(true);
		send->add_item(TTRC("Speakers"));
	} else {
		send->set_disabled(false);
		for (int i = 0; i < get_index(); i++) {
			send->add_item(AudioSystem::get_singleton()->get_bus_name(i));
		}
		send->select(EditorAudioSignalMap::get_send_index(get_index()));
	}
}

void EditorAudioBus::update_bus() {
	if (updating_bus) {
		return;
	}

	updating_bus = true;

	int index = get_index();

	float db_value = AudioSystem::get_singleton()->get_bus_volume_db(index);
	slider->set_value(_scaled_db_to_normalized_volume(db_value));
	_show_value(slider->get_value());
	track_name->set_text(AudioSystem::get_singleton()->get_bus_name(index));
	if (is_master) {
		track_name->set_editable(false);
	}

	solo->set_pressed(AudioSystem::get_singleton()->is_bus_solo(index));
	mute->set_pressed(AudioSystem::get_singleton()->is_bus_mute(index));
	bypass->set_pressed(AudioSystem::get_singleton()->is_bus_bypassing_effects(index));
	// effects..
	effects->clear();

	TreeItem *root = effects->create_item();
	PackedStringArray names;
	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_effect_count(index); i++) {
		Ref<AudioEffect> afx = AudioSystem::get_singleton()->get_bus_effect(index, i);

		TreeItem *fx = effects->create_item(root);
		fx->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		fx->set_editable(0, true);
		fx->set_checked(0, AudioSystem::get_singleton()->is_bus_effect_enabled(index, i));
		fx->set_text(0, afx->get_name());
		fx->set_metadata(0, i);
		names.push_back(afx->get_name());
	}
	effects_button->set_text(names.is_empty() ? TTR("Add effect") : String(", ").join(names));

	TreeItem *add = effects->create_item(root);
	add->set_cell_mode(0, TreeItem::CELL_MODE_CUSTOM);
	add->set_editable(0, true);
	add->set_selectable(0, false);
	add->set_text(0, TTR("Add Effect"));

	update_send();

	updating_bus = false;
}

void EditorAudioBus::_name_changed(const String &in_new_name) {
	if (updating_bus) {
		return;
	}
	updating_bus = true;
	track_name->release_focus();

	if (in_new_name == AudioSystem::get_singleton()->get_bus_name(get_index())) {
		updating_bus = false;
		return;
	}

	String attempt = in_new_name;
	int attempts = 1;

	while (true) {
		bool name_free = true;
		for (int i = 0; i < AudioSystem::get_singleton()->get_bus_count(); i++) {
			if (AudioSystem::get_singleton()->get_bus_name(i) == attempt) {
				name_free = false;
				break;
			}
		}

		if (name_free) {
			break;
		}

		attempts++;
		attempt = in_new_name + " " + itos(attempts);
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();

	StringName current = AudioSystem::get_singleton()->get_bus_name(get_index());

	ur->create_action(TTR("Rename Audio Bus"));

	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_name", get_index(), attempt);
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_name", get_index(), current);

	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_count(); i++) {
		if (AudioSystem::get_singleton()->get_bus_send(i) == current) {
			ur->add_do_method(AudioSystem::get_singleton(), "set_bus_send", i, attempt);
			ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_send", i, current);
		}
	}

	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());

	ur->add_do_method(buses, "_update_sends");
	ur->add_undo_method(buses, "_update_sends");

	ur->commit_action();

	updating_bus = false;
}

void EditorAudioBus::_volume_changed(float in_normalized) {
	if (updating_bus) {
		return;
	}

	updating_bus = true;

	const float in_db = _normalized_volume_to_scaled_db(in_normalized);

	if (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
		// Snap the value when holding Ctrl for easier editing.
		// To do so, it needs to be converted back to normalized volume (as the slider uses that unit).
		slider->set_value(_scaled_db_to_normalized_volume(Math::round(in_db)));
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Change Audio Bus Volume"), UndoRedo::MERGE_ENDS);
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_volume_db", get_index(), in_db);
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_volume_db", get_index(), AudioSystem::get_singleton()->get_bus_volume_db(get_index()));
	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());
	ur->commit_action();

	updating_bus = false;
}

float EditorAudioBus::_normalized_volume_to_scaled_db(float normalized) {
	/* There are three different formulas for the conversion from normalized
	 * values to relative decibal values.
	 * One formula is an exponential graph which intends to counteract
	 * the logarithmic nature of human hearing. This is an approximation
	 * of the behavior of a 'logarithmic potentiometer' found on most
	 * musical instruments and also emulated in popular software.
	 * The other two equations are hand-tuned linear tapers that intend to
	 * try to ease the exponential equation in areas where it makes sense.*/

	if (normalized > 0.6f) {
		return 22.22f * normalized - 16.2f;
	} else if (normalized < 0.05f) {
		return 830.72 * normalized - 80.0f;
	} else {
		return 45.0f * Math::pow(normalized - 1.0, 3);
	}
}

float EditorAudioBus::_scaled_db_to_normalized_volume(float db) {
	/* Inversion of equations found in _normalized_volume_to_scaled_db.
	 * IMPORTANT: If one function changes, the other must change to reflect it. */
	if (db > -2.88) {
		return (db + 16.2f) / 22.22f;
	} else if (db < -38.602f) {
		return (db + 80.00f) / 830.72f;
	} else {
		if (db < 0.0) {
			/* To accommodate for NaN on negative numbers for root, we will mirror the
			 * results of the positive db range in order to get the desired numerical
			 * value on the negative side. */
			float positive_x = Math::pow(Math::abs(db) / 45.0f, 1.0f / 3.0f) + 1.0f;
			Vector2 translation = Vector2(1.0f, 0.0f) - Vector2(positive_x, Math::abs(db));
			Vector2 reflected_position = Vector2(1.0, 0.0f) + translation;
			return reflected_position.x;
		} else {
			return Math::pow(db / 45.0f, 1.0f / 3.0f) + 1.0f;
		}
	}
}

void EditorAudioBus::_show_value(float slider_value) {
	float db;
	if (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
		// Display the correct (snapped) value when holding Ctrl
		db = Math::round(_normalized_volume_to_scaled_db(slider_value));
	} else {
		db = _normalized_volume_to_scaled_db(slider_value);
	}

	String text;
	if (Math::is_zero_approx(Math::snapped(db, 0.1))) {
		// Prevent displaying `-0.0 dB` and show ` 0.0 dB` instead.
		// The leading space makes the text visually line up with its positive/negative counterparts.
		text = " 0.0 dB";
	} else {
		// Show an explicit `+` sign if positive.
		text = vformat("%+.1f dB", db);
	}

	slider->set_tooltip_text(text);
	volume_label->set_text(text);
}

void EditorAudioBus::_solo_toggled() {
	updating_bus = true;

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Toggle Audio Bus Solo"));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_solo", get_index(), solo->is_pressed());
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_solo", get_index(), AudioSystem::get_singleton()->is_bus_solo(get_index()));
	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());
	ur->commit_action();

	updating_bus = false;
}

void EditorAudioBus::_mute_toggled() {
	updating_bus = true;

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Toggle Audio Bus Mute"));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_mute", get_index(), mute->is_pressed());
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_mute", get_index(), AudioSystem::get_singleton()->is_bus_mute(get_index()));
	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());
	ur->commit_action();

	updating_bus = false;
}

void EditorAudioBus::_bypass_toggled() {
	updating_bus = true;

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Toggle Audio Bus Bypass Effects"));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_bypass_effects", get_index(), bypass->is_pressed());
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_bypass_effects", get_index(), AudioSystem::get_singleton()->is_bus_bypassing_effects(get_index()));
	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());
	ur->commit_action();

	updating_bus = false;
}

void EditorAudioBus::_send_selected(int in_which) {
	updating_bus = true;
	buses->set_send(get_index(), send->get_item_text(in_which));
	updating_bus = false;
}

void EditorAudioBus::_effect_selected() {
	TreeItem *effect = effects->get_selected();
	if (!effect) {
		return;
	}
	updating_bus = true;

	if (effect->get_metadata(0) != Variant()) {
		int index = effect->get_metadata(0);
		Ref<AudioEffect> effect2 = AudioSystem::get_singleton()->get_bus_effect(get_index(), index);
		if (effect2.is_valid()) {
			EditorNode::get_singleton()->push_item(effect2.ptr());
		}
	}

	updating_bus = false;
}

void EditorAudioBus::_effect_edited() {
	if (updating_bus) {
		return;
	}

	TreeItem *effect = effects->get_edited();
	if (!effect) {
		return;
	}

	if (effect->get_metadata(0) == Variant()) {
		Rect2 area = effects->get_item_rect(effect);

		effect_options->set_position(effects->get_screen_position() + area.position + Vector2(0, area.size.y));
		effect_options->reset_size();
		effect_options->popup();
		//add effect
	} else {
		int index = effect->get_metadata(0);
		updating_bus = true;

		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(TTR("Select Audio Bus Send"));
		ur->add_do_method(AudioSystem::get_singleton(), "set_bus_effect_enabled", get_index(), index, effect->is_checked(0));
		ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_effect_enabled", get_index(), index, AudioSystem::get_singleton()->is_bus_effect_enabled(get_index(), index));
		ur->add_do_method(buses, "_update_bus", get_index());
		ur->add_undo_method(buses, "_update_bus", get_index());
		ur->commit_action();

		updating_bus = false;
	}
}

void EditorAudioBus::_effect_add(int in_which) {
	if (updating_bus) {
		return;
	}

	StringName name = effect_options->get_item_metadata(in_which);

	Object *fx = ClassRegistry::instantiate(name);
	RETURN_IF_NULL(fx);
	AudioEffect *afx = Object::cast_to<AudioEffect>(fx);
	RETURN_IF_NULL(afx);
	Ref<AudioEffect> afxr = Ref<AudioEffect>(afx);

	afxr->set_name(effect_options->get_item_text(in_which));

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Add Audio Bus Effect"));
	ur->add_do_method(AudioSystem::get_singleton(), "add_bus_effect", get_index(), afxr, -1);
	ur->add_undo_method(AudioSystem::get_singleton(), "remove_bus_effect", get_index(), AudioSystem::get_singleton()->get_bus_effect_count(get_index()));
	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());
	ur->commit_action();
}

void EditorAudioBus::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::RIGHT && mb->is_pressed()) {
		bus_popup->set_position(get_screen_position() + mb->get_position());
		bus_popup->reset_size();
		bus_popup->popup();
	}

	Ref<InputEventKey> k = in_event;
	if (k.is_valid() && k->is_pressed() && k->is_action("ui_menu", true)) {
		bus_popup->set_position(get_screen_position());
		bus_popup->reset_size();
		bus_popup->popup();

		accept_event();
	}
}

void EditorAudioBus::_effects_gui_input(Ref<InputEvent> in_event) {
	Ref<InputEventKey> k = in_event;
	if (k.is_valid() && k->is_pressed() && !k->is_echo() && k->get_keycode() == Key::KEY_DELETE) {
		TreeItem *current_effect = effects->get_selected();
		if (current_effect && current_effect->get_metadata(0).get_type() == Variant::INT) {
			_delete_effect_pressed(0);
			accept_event();
		}
	}
}

void EditorAudioBus::_bus_popup_pressed(int in_option) {
	if (in_option == 2) {
		// Reset volume
		emit_signal(CACHED_NAME("vol_reset_request"));
	} else if (in_option == 1) {
		emit_signal(CACHED_NAME("delete_request"));
	} else if (in_option == 0) {
		//duplicate
		emit_signal(CACHED_NAME("duplicate_request"), get_index());
	}
}

Variant EditorAudioBus::get_drag_data(const Point2 &in_point) {
	if (get_index() == 0) {
		return Variant();
	}
	if (_is_on_send_dot(in_point)) {
		return _get_send_drag_data();
	}

	Control *c = heap_new(Control);
	Panel *p = heap_new(Panel);
	c->add_child(p);
	p->set_modulate(Color(1, 1, 1, 0.7));
	p->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("focus"), CACHED_NAME("Button")));
	p->set_size(get_size());
	p->set_position((in_point == Vector2(Math::INF, Math::INF)) ? Vector2() : -in_point);
	set_drag_preview(c);
	Dictionary d;
	d["type"] = "move_audio_bus";
	d["index"] = get_index();

	if (get_index() < AudioSystem::get_singleton()->get_bus_count() - 1) {
		emit_signal(CACHED_NAME("drop_end_request"));
	}

	return d;
}

Variant EditorAudioBus::_get_send_drag_data() {
	Label *preview = heap_new(Label);
	preview->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	preview->set_text(vformat(TTR("%s goes into..."), track_name->get_text()));
	set_drag_preview(preview);

	Dictionary data;
	data["type"] = "send_audio_bus";
	data["index"] = get_index();
	return data;
}

bool EditorAudioBus::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	const Dictionary d = in_data_arg;
	const String type = d.get("type", String());
	const int from = d.get("index", -1);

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
	const Dictionary d = in_data_arg;
	if (String(d["type"]) == "send_audio_bus") {
		buses->set_send(d["index"], AudioSystem::get_singleton()->get_bus_name(get_index()));
	} else {
		emit_signal(CACHED_NAME("dropped"), d["index"], get_index());
	}
}

Variant EditorAudioBus::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	TreeItem *item = (in_point == Vector2(Math::INF, Math::INF)) ? effects->get_selected() : effects->get_item_at_position(in_point);
	if (!item) {
		return Variant();
	}

	Variant md = item->get_metadata(0);
	if (md.get_type() == Variant::INT) {
		Dictionary fxd;
		fxd["type"] = "audio_bus_effect";
		fxd["bus"] = get_index();
		fxd["effect"] = md;

		Label *l = heap_new(Label);
		l->set_focus_mode(FOCUS_ACCESSIBILITY);
		l->set_text(item->get_text(0));
		l->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		effects->set_drag_preview(l);

		return fxd;
	}

	return Variant();
}

bool EditorAudioBus::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	// The card's controls pass bus drags up, so the whole card is a target.
	if (in_from != effects) {
		return can_drop_data(in_point, in_data_arg);
	}

	Dictionary d = in_data_arg;
	if (!d.has("type") || String(d["type"]) != "audio_bus_effect") {
		return false;
	}

	TreeItem *item = (in_point == Vector2(Math::INF, Math::INF)) ? effects->get_selected() : effects->get_item_at_position(in_point);
	if (!item) {
		return false;
	}

	effects->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN);

	return true;
}

void EditorAudioBus::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (in_from != effects) {
		drop_data(in_point, in_data_arg);
		return;
	}

	Dictionary d = in_data_arg;

	TreeItem *item = (in_point == Vector2(Math::INF, Math::INF)) ? effects->get_selected() : effects->get_item_at_position(in_point);
	if (!item) {
		return;
	}
	int pos = (in_point == Vector2(Math::INF, Math::INF)) ? effects->get_drop_section_at_position(effects->get_item_rect(item).position) : effects->get_drop_section_at_position(in_point);
	Variant md = item->get_metadata(0);

	int paste_at;
	int bus = d["bus"];
	int effect = d["effect"];

	if (md.get_type() == Variant::INT) {
		paste_at = md;
		if (pos > 0) {
			paste_at++;
		}

		if (bus == get_index() && paste_at > effect) {
			paste_at--;
		}
	} else {
		paste_at = -1;
	}

	bool enabled = AudioSystem::get_singleton()->is_bus_effect_enabled(bus, effect);

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Move Bus Effect"));
	ur->add_do_method(AudioSystem::get_singleton(), "remove_bus_effect", bus, effect);
	ur->add_do_method(AudioSystem::get_singleton(), "add_bus_effect", get_index(), AudioSystem::get_singleton()->get_bus_effect(bus, effect), paste_at);

	if (paste_at == -1) {
		paste_at = AudioSystem::get_singleton()->get_bus_effect_count(get_index());
		if (bus == get_index()) {
			paste_at--;
		}
	}
	if (!enabled) {
		ur->add_do_method(AudioSystem::get_singleton(), "set_bus_effect_enabled", get_index(), paste_at, false);
	}

	ur->add_undo_method(AudioSystem::get_singleton(), "remove_bus_effect", get_index(), paste_at);
	ur->add_undo_method(AudioSystem::get_singleton(), "add_bus_effect", bus, AudioSystem::get_singleton()->get_bus_effect(bus, effect), effect);
	if (!enabled) {
		ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_effect_enabled", bus, effect, false);
	}

	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());
	if (get_index() != bus) {
		ur->add_do_method(buses, "_update_bus", bus);
		ur->add_undo_method(buses, "_update_bus", bus);
	}
	ur->commit_action();
}

void EditorAudioBus::_delete_effect_pressed(int in_option) {
	TreeItem *item = effects->get_selected();
	if (!item) {
		return;
	}

	if (item->get_metadata(0).get_type() != Variant::INT) {
		return;
	}

	int index = item->get_metadata(0);

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Delete Bus Effect"));
	ur->add_do_method(AudioSystem::get_singleton(), "remove_bus_effect", get_index(), index);
	ur->add_undo_method(AudioSystem::get_singleton(), "add_bus_effect", get_index(), AudioSystem::get_singleton()->get_bus_effect(get_index(), index), index);
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_effect_enabled", get_index(), index, AudioSystem::get_singleton()->is_bus_effect_enabled(get_index(), index));
	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());
	ur->commit_action();
}

void EditorAudioBus::_effect_rmb(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT) {
		return;
	}

	TreeItem *item = effects->get_selected();
	if (!item) {
		return;
	}

	if (item->get_metadata(0).get_type() != Variant::INT) {
		return;
	}

	delete_effect_popup->set_position(get_screen_position() + get_local_mouse_position());
	delete_effect_popup->reset_size();
	delete_effect_popup->popup();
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

	VBoxContainer *vb = heap_new(VBoxContainer);
	margin->add_child(vb);

	_build_header(vb);
	_build_volume(vb);
	_build_actions(vb);
	_build_details(vb);
	_build_menus();
}

void EditorAudioBus::_build_header(VBoxContainer *in_box) {
	HBoxContainer *header = heap_new(HBoxContainer);
	in_box->add_child(header);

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

void EditorAudioBus::_build_volume(VBoxContainer *in_box) {
	slider = heap_new(HSlider);
	slider->set_min(0.0);
	slider->set_max(1.0);
	slider->set_step(0.0001);
	slider->set_accessibility_name(TTRC("Volume"));
	// The level behind the slider is its track.
	Ref<StyleBoxEmpty> no_track = heap_new(StyleBoxEmpty);
	slider->add_theme_style_override("slider", no_track);
	slider->add_theme_style_override("grabber_area", no_track);
	slider->add_theme_style_override("grabber_area_highlight", no_track);
	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorAudioBus::_volume_changed));
	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorAudioBus::_show_value));
	SET_DRAG_FORWARDING_CD(slider, EditorAudioBus);
	in_box->add_child(slider);

	level = heap_new(EditorAudioLevel);
	level->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	slider->add_child(level);
}

void EditorAudioBus::_build_actions(VBoxContainer *in_box) {
	HBoxContainer *actions = heap_new(HBoxContainer);
	in_box->add_child(actions);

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

	solo = _add_switch(actions, TTR("Solo"), member_callable(this, &EditorAudioBus::_solo_toggled));
	mute = _add_switch(actions, TTR("Mute"), member_callable(this, &EditorAudioBus::_mute_toggled));
	bypass = _add_switch(actions, TTR("Bypass"), member_callable(this, &EditorAudioBus::_bypass_toggled));
}

Button *EditorAudioBus::_add_switch(HBoxContainer *in_row, const String &in_tooltip, const Callable &in_on_pressed) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_toggle_mode(true);
	button->set_tooltip_text(in_tooltip);
	button->set_accessibility_name(in_tooltip);
	button->set_focus_mode(FOCUS_ACCESSIBILITY);
	button->connect(SCENE_NAME(pressed), in_on_pressed);
	SET_DRAG_FORWARDING_CD(button, EditorAudioBus);

	// Only a line under the icon marks a switch as on.
	Ref<StyleBoxEmpty> off = heap_new(StyleBoxEmpty);
	for (const StringName &name : { CoreStringName(normal), SCENE_NAME(hover), StringName("hover_mirrored"), StringName("focus"), StringName("focus_mirrored") }) {
		button->add_theme_style_override(name, off);
	}
	Ref<StyleBoxFlat> on = heap_new(StyleBoxFlat);
	on->set_content_margin_all(0);
	on->set_bg_color(Color(1, 1, 1, 0));
	on->set_border_width(Side::SIDE_BOTTOM, Math::round(3 * EDSCALE));
	for (const StringName &name : { SCENE_NAME(pressed), StringName("pressed_mirrored"), StringName("hover_pressed"), StringName("hover_pressed_mirrored") }) {
		button->add_theme_style_override(name, on);
	}

	in_row->add_child(button);
	return button;
}

void EditorAudioBus::_build_details(VBoxContainer *in_box) {
	details = heap_new(VBoxContainer);
	details->hide();
	in_box->add_child(details);

	_build_effects_tree();

	HBoxContainer *send_row = heap_new(HBoxContainer);
	details->add_child(send_row);

	Label *into = heap_new(Label(TTRC("Goes into")));
	into->set_theme_type_variation("DockNote");
	send_row->add_child(into);

	send = heap_new(OptionButton);
	send->set_accessibility_name(TTRC("Send"));
	send->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	send->set_clip_text(true);
	send->set_fit_to_longest_item(false);
	send->set_h_size_flags(SIZE_EXPAND_FILL);
	send->connect(SCENE_NAME(item_selected), member_callable(this, &EditorAudioBus::_send_selected));
	send_row->add_child(send);
}

void EditorAudioBus::_build_effects_tree() {
	effects = heap_new(Tree);
	effects->set_accessibility_name(TTRC("Effects"));
	effects->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	effects->set_hide_root(true);
	effects->set_hide_folding(true);
	effects->set_v_scroll_enabled(false);
	details->add_child(effects);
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

void EditorAudioBus::_build_menus() {
	effect_options = heap_new(PopupMenu);
	effect_options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // Don't translate class names.
	effect_options->connect("index_pressed", member_callable(this, &EditorAudioBus::_effect_add));
	add_child(effect_options);
	LocalVector<StringName> effect_list;
	ClassRegistry::get_inheriters_from_class("AudioEffect", effect_list);
	// TODO Orblit 5.0: AudioEffectEQ and AudioEffectFilter should be abstract
	effect_list.erase("AudioEffectEQ"); // Base classes, shouldn't be used directly.
	effect_list.erase("AudioEffectFilter");
	effect_list.sort_custom<StringName::AlphCompare>();
	for (const StringName &E : effect_list) {
		if (!ClassRegistry::can_instantiate(E) || ClassRegistry::is_virtual(E)) {
			continue;
		}

		String name = E.string().replace("AudioEffect", "");
		effect_options->add_item(name);
		effect_options->set_item_metadata(-1, E);
	}

	bus_popup = bus_options->get_popup();
	bus_popup->add_shortcut(ED_SHORTCUT("audio_bus_editor/duplicate_selected_bus", TTRC("Duplicate Bus"), KeyModifierMask::CMD_OR_CTRL | Key::D));
	bus_popup->add_shortcut(ED_SHORTCUT("audio_bus_editor/delete_selected_bus", TTRC("Delete Bus"), Key::KEY_DELETE));
	bus_popup->set_item_disabled(1, is_master);
	bus_popup->add_item(TTR("Reset Volume"));
	bus_popup->connect("index_pressed", member_callable(this, &EditorAudioBus::_bus_popup_pressed));

	delete_effect_popup = heap_new(PopupMenu);
	delete_effect_popup->add_item(TTR("Delete Effect"));
	add_child(delete_effect_popup);
	delete_effect_popup->connect("index_pressed", member_callable(this, &EditorAudioBus::_delete_effect_pressed));
}

void EditorAudioBusDrop::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			draw_style_box(get_theme_stylebox(CoreStringName(normal), CACHED_NAME("Button")), Rect2(Vector2(), get_size()));

			if (hovering_drop) {
				Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
				accent.a *= 0.7;
				draw_rect(Rect2(Point2(), get_size()), accent, false);
			}
		} break;

		case NOTIFICATION_MOUSE_ENTER: {
			if (!hovering_drop) {
				hovering_drop = true;
				queue_redraw();
			}
		} break;

		case NOTIFICATION_MOUSE_EXIT:
		case NOTIFICATION_DRAG_END: {
			if (hovering_drop) {
				hovering_drop = false;
				queue_redraw();
			}
		} break;
	}
}

bool EditorAudioBusDrop::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	Dictionary d = in_data_arg;
	return (d.has("type") && String(d["type"]) == "move_audio_bus");
}

void EditorAudioBusDrop::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	Dictionary d = in_data_arg;
	emit_signal(CACHED_NAME("dropped"), d["index"], AudioSystem::get_singleton()->get_bus_count());
}

void EditorAudioBusDrop::register_members() {
	ADD_SIGNAL(MethodInfo("dropped"));
}

void EditorAudioBuses::_update_file_label() {
	const String filename = ResourceUID::ensure_path(edited_path).get_file();
	file->set_text(filename);
	file->set_tooltip_text(filename);

	if (is_visible_in_stage()) {
		_update_file_label_size();
	}
}

void EditorAudioBuses::_update_file_label_size() {
	int label_min_width = file->get_minimum_size().x + file->get_character_bounds(0).size.x;
	file->set_custom_minimum_size(Size2(label_min_width, 0));
}

void EditorAudioBuses::_rebuild_buses() {
	for (int i = signal_map->get_child_count() - 1; i >= 0; i--) {
		EditorAudioBus *audio_bus = Object::cast_to<EditorAudioBus>(signal_map->get_child(i));
		if (audio_bus) {
			signal_map->remove_child(audio_bus);
			audio_bus->queue_destroy();
		}
	}

	if (drop_end) {
		signal_map->remove_child(drop_end);
		drop_end->queue_destroy();
		drop_end = nullptr;
	}

	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_count(); i++) {
		bool is_master = (i == 0);
		EditorAudioBus *audio_bus = heap_new(EditorAudioBus(this, is_master));
		signal_map->add_child(audio_bus);
		audio_bus->connect("delete_request", member_callable(this, &EditorAudioBuses::_delete_bus).bind(audio_bus), CONNECT_DEFERRED);
		audio_bus->connect("duplicate_request", member_callable(this, &EditorAudioBuses::_duplicate_bus), CONNECT_DEFERRED);
		audio_bus->connect("vol_reset_request", member_callable(this, &EditorAudioBuses::_reset_bus_volume).bind(audio_bus), CONNECT_DEFERRED);
		audio_bus->connect("drop_end_request", member_callable(this, &EditorAudioBuses::_request_drop_end));
		audio_bus->connect("dropped", member_callable(this, &EditorAudioBuses::_drop_at_index), CONNECT_DEFERRED);
		if (open_buses.has(AudioSystem::get_singleton()->get_bus_name(i))) {
			audio_bus->open_details();
		}
	}
}

void EditorAudioBuses::set_bus_open(const StringName &in_name, bool in_open) {
	if (in_open) {
		open_buses.insert(in_name);
	} else {
		open_buses.erase(in_name);
	}
}

void EditorAudioBuses::_bus_renamed(int in_bus, const StringName &in_old_name, const StringName &in_new_name) {
	if (open_buses.erase(in_old_name)) {
		open_buses.insert(in_new_name);
	}
	_rebuild_buses();
}

EditorAudioBuses *EditorAudioBuses::register_editor() {
	EditorAudioBuses *audio_buses = heap_new(EditorAudioBuses);
	EditorDockManager::get_singleton()->add_dock(audio_buses);
	return audio_buses;
}

void EditorAudioBuses::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			menu->set_button_icon(get_editor_theme_icon("GuiTabMenuHl"));
			menu->get_popup()->set_item_icon((int)MenuOption::CREATE, get_editor_theme_icon("New"));
			menu->get_popup()->set_item_icon((int)MenuOption::LOAD, get_editor_theme_icon("Load"));
			menu->get_popup()->set_item_icon((int)MenuOption::SAVE_AS, get_editor_theme_icon("Save"));

			bus_scroll->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")));
			if (is_visible_in_stage()) {
				_update_file_label_size();
			}
			add->set_button_icon(get_editor_theme_icon("Add"));
			save->set_button_icon(get_editor_theme_icon("Save"));
			load->set_button_icon(get_editor_theme_icon("Load"));
		} break;

		case NOTIFICATION_START: {
			_rebuild_buses();
		} break;

		case NOTIFICATION_DRAG_END: {
			if (drop_end) {
				signal_map->remove_child(drop_end);
				drop_end->queue_destroy();
				drop_end = nullptr;
			}
		} break;

		case NOTIFICATION_FRAME: {
			// Check if anything was edited.
			bool edited = AudioSystem::get_singleton()->is_edited();
			for (int i = 0; i < AudioSystem::get_singleton()->get_bus_count(); i++) {
				for (int j = 0; j < AudioSystem::get_singleton()->get_bus_effect_count(i); j++) {
					Ref<AudioEffect> effect = AudioSystem::get_singleton()->get_bus_effect(i, j);
					if (effect->is_edited()) {
						edited = true;
						effect->set_edited(false);
					}
				}
			}

			if (edited) {
				AudioSystem::get_singleton()->set_edited(false);
				save_timer->start();
			}
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage()) {
				_update_file_label();
			}
			set_frame_enabled(is_visible_in_stage());
		} break;
	}
}

void EditorAudioBuses::_add_bus() {
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();

	ur->create_action(TTR("Add Audio Bus"));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_count", AudioSystem::get_singleton()->get_bus_count() + 1);
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_count", AudioSystem::get_singleton()->get_bus_count());
	ur->commit_action();
}

void EditorAudioBuses::_update_bus(int in_index) {
	if (in_index >= signal_map->get_child_count()) {
		return;
	}

	signal_map->get_child(in_index)->call("update_bus");
	signal_map->refresh();
}

void EditorAudioBuses::_update_sends() {
	for (int i = 0; i < signal_map->get_child_count(); i++) {
		signal_map->get_child(i)->call("update_send");
	}
	signal_map->refresh();
}

void EditorAudioBuses::set_send(int in_bus, const StringName &in_target) {
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Select Audio Bus Send"));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_send", in_bus, in_target);
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_send", in_bus, AudioSystem::get_singleton()->get_bus_send(in_bus));
	ur->add_do_method(this, "_update_bus", in_bus);
	ur->add_undo_method(this, "_update_bus", in_bus);
	ur->commit_action();
}

void EditorAudioBuses::_delete_bus(Object *in_which) {
	EditorAudioBus *bus = Object::cast_to<EditorAudioBus>(in_which);
	int index = bus->get_index();
	if (index == 0) {
		EditorNode::get_singleton()->show_warning(TTR("Master bus can't be deleted!"));
		return;
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();

	ur->create_action(TTR("Delete Audio Bus"));
	ur->add_do_method(AudioSystem::get_singleton(), "remove_bus", index);
	ur->add_undo_method(AudioSystem::get_singleton(), "add_bus", index);
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_name", index, AudioSystem::get_singleton()->get_bus_name(index));
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_volume_db", index, AudioSystem::get_singleton()->get_bus_volume_db(index));
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_send", index, AudioSystem::get_singleton()->get_bus_send(index));
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_solo", index, AudioSystem::get_singleton()->is_bus_solo(index));
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_mute", index, AudioSystem::get_singleton()->is_bus_mute(index));
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_bypass_effects", index, AudioSystem::get_singleton()->is_bus_bypassing_effects(index));
	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_effect_count(index); i++) {
		ur->add_undo_method(AudioSystem::get_singleton(), "add_bus_effect", index, AudioSystem::get_singleton()->get_bus_effect(index, i));
		ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_effect_enabled", index, i, AudioSystem::get_singleton()->is_bus_effect_enabled(index, i));
	}
	ur->commit_action();
}

void EditorAudioBuses::_duplicate_bus(int in_which) {
	int add_at_pos = in_which + 1;
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Duplicate Audio Bus"));
	ur->add_do_method(AudioSystem::get_singleton(), "add_bus", add_at_pos);
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_name", add_at_pos, AudioSystem::get_singleton()->get_bus_name(in_which) + " Copy");
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_volume_db", add_at_pos, AudioSystem::get_singleton()->get_bus_volume_db(in_which));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_send", add_at_pos, AudioSystem::get_singleton()->get_bus_send(in_which));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_solo", add_at_pos, AudioSystem::get_singleton()->is_bus_solo(in_which));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_mute", add_at_pos, AudioSystem::get_singleton()->is_bus_mute(in_which));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_bypass_effects", add_at_pos, AudioSystem::get_singleton()->is_bus_bypassing_effects(in_which));
	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_effect_count(in_which); i++) {
		ur->add_do_method(AudioSystem::get_singleton(), "add_bus_effect", add_at_pos, AudioSystem::get_singleton()->get_bus_effect(in_which, i));
		ur->add_do_method(AudioSystem::get_singleton(), "set_bus_effect_enabled", add_at_pos, i, AudioSystem::get_singleton()->is_bus_effect_enabled(in_which, i));
	}
	ur->add_do_method(this, "_update_bus", add_at_pos);
	ur->add_undo_method(AudioSystem::get_singleton(), "remove_bus", add_at_pos);
	ur->commit_action();
}

void EditorAudioBuses::_reset_bus_volume(Object *in_which) {
	EditorAudioBus *bus = Object::cast_to<EditorAudioBus>(in_which);
	int index = bus->get_index();

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Reset Bus Volume"));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_volume_db", index, 0.f);
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_volume_db", index, AudioSystem::get_singleton()->get_bus_volume_db(index));
	ur->add_do_method(this, "_update_bus", index);
	ur->add_undo_method(this, "_update_bus", index);
	ur->commit_action();
}

void EditorAudioBuses::_request_drop_end() {
	if (!drop_end && signal_map->get_child_count()) {
		drop_end = heap_new(EditorAudioBusDrop);

		signal_map->add_child(drop_end);
		drop_end->set_custom_minimum_size(Object::cast_to<Control>(signal_map->get_child(0))->get_size());
		drop_end->connect("dropped", member_callable(this, &EditorAudioBuses::_drop_at_index), CONNECT_DEFERRED);
	}
}

void EditorAudioBuses::_drop_at_index(int in_bus, int in_index) {
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Move Audio Bus"));

	ur->add_do_method(AudioSystem::get_singleton(), "move_bus", in_bus, in_index);
	int real_bus = in_index > in_bus ? in_bus : in_bus + 1;
	int real_index = in_index > in_bus ? in_index - 1 : in_index;
	ur->add_undo_method(AudioSystem::get_singleton(), "move_bus", real_index, real_bus);

	ur->commit_action();
}

void EditorAudioBuses::_server_save() {
	if (!EditorNode::get_singleton()->is_editor_ready()) {
		// UIDs are unknown before the first scan ends, so the save waits for it.
		save_timer->start();
		return;
	}

	Ref<AudioBusLayout> state = AudioSystem::get_singleton()->generate_bus_layout();
	if (edited_path.is_empty()) {
		ResourceSaver::save(state, "res://default_bus_layout.ores");
		edited_path = ResourceUID::path_to_uid("res://default_bus_layout.ores");
		ProjectSettings::get_singleton()->set_setting("audio/buses/default_bus_layout", edited_path);
		_update_file_label();
	} else if (!edited_path.begins_with("uid://")) {
		ResourceSaver::save(state, edited_path);
		edited_path = ResourceUID::path_to_uid(edited_path);
		ProjectSettings::get_singleton()->set_setting("audio/buses/default_bus_layout", edited_path);
	} else {
		ResourceSaver::save(state, ResourceUID::ensure_path(edited_path));
	}
}

void EditorAudioBuses::_file_moved(const String &in_old_path, const String &in_new_path) {
	if (is_visible_in_stage() && !edited_path.is_empty()) {
		member_callable(this, &EditorAudioBuses::_update_file_label).call_deferred();
	}
}

void EditorAudioBuses::_file_removed(const String &in_file) {
	if (edited_path.is_empty()) {
		return;
	}
	// The removed file may have lost its UID already, so an unknown UID counts as removed.
	const String current = ResourceUID::ensure_path_nocheck(edited_path);
	if (!current.is_empty() && current != in_file) {
		return;
	}
	edited_path = String();
	_update_file_label();
}

void EditorAudioBuses::_select_layout() {
	FileSystemDock::get_singleton()->navigate_to_path(ResourceUID::ensure_path(edited_path));
}

void EditorAudioBuses::_save_as_layout() {
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_dialog->set_title(TTR("Save Audio Bus Layout As..."));
	file_dialog->set_current_path(ResourceUID::ensure_path(edited_path));
	file_dialog->popup_file_dialog();
	new_layout = false;
}

void EditorAudioBuses::_new_layout() {
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_dialog->set_title(TTR("Location for New Layout..."));
	file_dialog->set_current_path("new_bus_layout.ores");
	file_dialog->popup_file_dialog();
	new_layout = true;
}

void EditorAudioBuses::_menu_option(int in_option) {
	switch ((MenuOption)in_option) {
		case MenuOption::LOAD: {
			_load_layout();
		} break;

		case MenuOption::SAVE_AS: {
			_save_as_layout();
		} break;

		case MenuOption::LOAD_DEFAULT: {
			_load_default_layout();
		} break;

		case MenuOption::CREATE: {
			_new_layout();
		} break;
	}
}

void EditorAudioBuses::_load_layout() {
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	file_dialog->set_title(TTR("Open Audio Bus Layout"));
	file_dialog->set_current_path(ResourceUID::ensure_path(edited_path));
	file_dialog->popup_file_dialog();
	new_layout = false;
}

void EditorAudioBuses::_load_default_layout() {
	open_layout(GET_PROJECT_SETTING("audio/buses/default_bus_layout"));
}

void EditorAudioBuses::_file_dialog_callback(const String &in_string_arg) {
	if (file_dialog->get_file_mode() == EditorFileDialog::FILE_MODE_SAVE_FILE) {
		if (new_layout) {
			Ref<AudioBusLayout> empty_state;
			empty_state.instantiate();
			AudioSystem::get_singleton()->set_bus_layout(empty_state);
		}

		Error err = ResourceSaver::save(AudioSystem::get_singleton()->generate_bus_layout(), in_string_arg);
		if (err != OK) {
			EditorNode::get_singleton()->show_warning(vformat(TTR("Error saving file: %s"), in_string_arg));
			return;
		}
	}
	open_layout(ResourceUID::path_to_uid(in_string_arg));
}

void EditorAudioBuses::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	if (in_slot != EditorDock::DOCK_SLOT_BOTTOM) {
		bus_mc->set_theme_type_variation("NoBorderBottomPanel");
		bus_scroll->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_TOP_AND_LEFT);
	} else {
		bus_mc->set_theme_type_variation("NoBorderPanel");
		bus_scroll->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_ALL);
	}
}

void EditorAudioBuses::register_members() {
	ClassRegistry::bind_method("_update_bus", &EditorAudioBuses::_update_bus);
	ClassRegistry::bind_method("_update_sends", &EditorAudioBuses::_update_sends);
}

void EditorAudioBuses::_build_toolbar(VBoxContainer *in_box) {
	top_hb = heap_new(HBoxContainer);
	in_box->add_child(top_hb);

	add = heap_new(Button);
	add->set_theme_type_variation("DockPrimaryButton");
	add->set_text(TTRC("Add Bus"));
	add->set_tooltip_text(TTRC("Add a new Audio Bus to this layout."));
	add->connect(SCENE_NAME(pressed), member_callable(this, &EditorAudioBuses::_add_bus));
	top_hb->add_child(add);

	save = heap_new(Button);
	save->set_text(TTRC("Save Layout"));
	save->set_tooltip_text(TTRC("Save these buses to a layout file."));
	save->connect(SCENE_NAME(pressed), member_callable(this, &EditorAudioBuses::_save_as_layout));
	top_hb->add_child(save);

	load = heap_new(Button);
	load->set_text(TTRC("Load"));
	load->set_tooltip_text(TTRC("Open a saved bus layout."));
	load->connect(SCENE_NAME(pressed), member_callable(this, &EditorAudioBuses::_load_layout));
	top_hb->add_child(load);

	top_hb->add_child(heap_new(VSeparator));
	top_hb->add_child(heap_new(Label(TTRC("Layout:"))));

	file = heap_new(Label);
	file->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	file->set_mouse_filter(MOUSE_FILTER_PASS);
	file->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	file->set_h_size_flags(SIZE_EXPAND_FILL);
	top_hb->add_child(file);

	menu = heap_new(MenuButton);
	menu->get_popup()->add_item(TTRC("New Layout..."), (int)MenuOption::CREATE);
	menu->get_popup()->add_item(TTRC("Load..."), (int)MenuOption::LOAD);
	menu->get_popup()->add_item(TTRC("Load Default Layout"), (int)MenuOption::LOAD_DEFAULT);
	menu->get_popup()->add_item(TTRC("Save As..."), (int)MenuOption::SAVE_AS);
	menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorAudioBuses::_menu_option));
	top_hb->add_child(menu);
}

void EditorAudioBuses::_build_map(VBoxContainer *in_box) {
	bus_mc = heap_new(MarginContainer);
	bus_mc->set_theme_type_variation("NoBorderPanel");
	bus_mc->set_v_size_flags(SIZE_EXPAND_FILL);
	in_box->add_child(bus_mc);

	bus_scroll = heap_new(ScrollContainer);
	bus_scroll->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_ALL);
	bus_scroll->set_custom_minimum_size(Size2(0, 40 * EDSCALE));
	bus_mc->add_child(bus_scroll);

	signal_map = heap_new(EditorAudioSignalMap);
	signal_map->set_h_size_flags(SIZE_EXPAND_FILL);
	signal_map->set_v_size_flags(SIZE_EXPAND_FILL);
	bus_scroll->add_child(signal_map);

	Label *hint = heap_new(Label(TTRC("Drag the dot on a bus onto another bus to change where it goes.")));
	hint->set_theme_type_variation("DockNote");
	hint->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	in_box->add_child(hint);
}

EditorAudioBuses::EditorAudioBuses() {
	set_name(TTRC("Audio"));
	set_icon_name("AudioStreamPlayer");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_audio_bottom_panel", TTRC("Toggle Audio Dock"), KeyModifierMask::ALT | Key::A));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_ALL);
	set_custom_minimum_size(Vector2(150, 150) * EDSCALE);

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	add_child(main_vb);

	edited_path = GET_PROJECT_SETTING("audio/buses/default_bus_layout");
	_build_toolbar(main_vb);
	_build_map(main_vb);

	save_timer = heap_new(Timer);
	save_timer->set_wait_time(0.8);
	save_timer->set_one_shot(true);
	main_vb->add_child(save_timer);
	save_timer->connect("timeout", member_callable(this, &EditorAudioBuses::_server_save));

	set_v_size_flags(SIZE_EXPAND_FILL);

	file_dialog = heap_new(EditorFileDialog);
	List<String> ext;
	ResourceLoader::get_recognized_extensions_for_type("AudioBusLayout", &ext);
	for (const String &E : ext) {
		file_dialog->add_filter("*." + E, TTR("Audio Bus Layout"));
	}
	add_child(file_dialog);
	file_dialog->connect("file_selected", member_callable(this, &EditorAudioBuses::_file_dialog_callback));

	AudioSystem::get_singleton()->connect("bus_layout_changed", member_callable(this, &EditorAudioBuses::_rebuild_buses));
	AudioSystem::get_singleton()->connect("bus_renamed", member_callable(this, &EditorAudioBuses::_bus_renamed));
	FileSystemDock::get_singleton()->connect("files_moved", member_callable(this, &EditorAudioBuses::_file_moved));
	FileSystemDock::get_singleton()->connect("file_removed", member_callable(this, &EditorAudioBuses::_file_removed));
}

void EditorAudioBuses::open_layout(const String &in_path) {
	make_visible();

	const String path = ResourceUID::ensure_path(in_path);
	if (!ResourceLoader::exists(path)) {
		EditorNode::get_singleton()->show_warning(vformat(TTR(R"(Can't open audio bus layout: "%s" doesn't exist.)"), path));
		return;
	}

	Ref<AudioBusLayout> state = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	if (state.is_null()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR(R"(Can't open audio bus layout: "%s" is not a valid audio bus layout.)"), path));
		return;
	}

	edited_path = ResourceUID::path_to_uid(in_path);
	_update_file_label();

	AudioSystem::get_singleton()->set_bus_layout(state);
	_rebuild_buses();
	EditorUndoRedoManager::get_singleton()->clear_history(EditorUndoRedoManager::GLOBAL_HISTORY);
	member_callable(this, &EditorAudioBuses::_select_layout).call_deferred();
}

void AudioBusesEditorPlugin::edit(Object *in_node_arg) {
	Ref<AudioBusLayout> bus_layout(in_node_arg);
	if (bus_layout.is_null()) {
		return;
	}
	const String path = bus_layout->get_path();
	if (path.is_resource_file()) {
		audio_bus_editor->open_layout(ResourceUID::path_to_uid(path));
	}
}

bool AudioBusesEditorPlugin::handles(Object *in_node_arg) const {
	return (Object::cast_to<AudioBusLayout>(in_node_arg) != nullptr);
}

void AudioBusesEditorPlugin::make_visible(bool in_visible) {
}

AudioBusesEditorPlugin::AudioBusesEditorPlugin(EditorAudioBuses *in_node_arg) {
	audio_bus_editor = in_node_arg;
}
