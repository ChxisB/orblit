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
#include "scene/resources/gradient_texture.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/separator.h"
#include "systems/audio/audio_system.h"

void EditorAudioBus::_update_visible_channels() {
	int i = 0;
	for (; i < cc; i++) {
		if (!channel[i].vu_l->is_visible()) {
			channel[i].vu_l->show();
		}
		if (!channel[i].vu_r->is_visible()) {
			channel[i].vu_r->show();
		}
		if (!channel[i].peak_indicator_l->is_visible()) {
			channel[i].peak_indicator_l->show();
		}
		if (!channel[i].peak_indicator_r->is_visible()) {
			channel[i].peak_indicator_r->show();
		}
	}

	for (; i < CHANNELS_MAX; i++) {
		if (channel[i].vu_l->is_visible()) {
			channel[i].vu_l->hide();
		}
		if (channel[i].vu_r->is_visible()) {
			channel[i].vu_r->hide();
		}
		if (channel[i].peak_indicator_l->is_visible()) {
			channel[i].peak_indicator_l->hide();
		}
		if (channel[i].peak_indicator_r->is_visible()) {
			channel[i].peak_indicator_r->hide();
		}
	}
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

			audio_value_preview_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(SCENE_NAME(font_color), CACHED_NAME("TooltipLabel")));
			audio_value_preview_label->add_theme_color_override("font_shadow_color", get_theme_color(CACHED_NAME("font_shadow_color"), CACHED_NAME("TooltipLabel")));
			audio_value_preview_box->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("TooltipPanel")));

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

			if (get_index() != 0 && hovering_drop) {
				Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
				accent.a *= 0.7;
				draw_rect(Rect2(Point2(), get_size()), accent, false);
			}
		} break;

		case NOTIFICATION_FRAME: {
			if (cc != AudioSystem::get_singleton()->get_bus_channels(get_index())) {
				cc = AudioSystem::get_singleton()->get_bus_channels(get_index());
				_update_visible_channels();
			}

			for (int i = 0; i < cc; i++) {
				float real_peak[2] = { -100, -100 };
				bool activity_found = false;

				if (AudioSystem::get_singleton()->is_bus_channel_active(get_index(), i)) {
					activity_found = true;
					real_peak[0] = MAX(real_peak[0], AudioSystem::get_singleton()->get_bus_peak_volume_left_db(get_index(), i));
					real_peak[1] = MAX(real_peak[1], AudioSystem::get_singleton()->get_bus_peak_volume_right_db(get_index(), i));
				}

				// Checking if equal too to avoid jitters.
				if (real_peak[0] >= channel[i].peak_l) {
					channel[i].peak_l = real_peak[0];
				} else {
					channel[i].peak_l -= get_frame_delta() * 60.0;
				}

				if (real_peak[1] >= channel[i].peak_r) {
					channel[i].peak_r = real_peak[1];
				} else {
					channel[i].peak_r -= get_frame_delta() * 60.0;
				}

				channel[i].vu_l->set_value(_scaled_db_to_normalized_volume(channel[i].peak_l));
				channel[i].vu_r->set_value(_scaled_db_to_normalized_volume(channel[i].peak_r));

				if (!channel[i].indicator_fall_l) {
					channel[i].peak_indicator_l->set_position(Point2(0.0, MIN(channel[i].peak_indicator_l->get_position().height, peak_indicator_range - channel[i].vu_l->get_value() * peak_indicator_range)));
				} else {
					channel[i].peak_indicator_l->set_position(Point2(0.0, MIN(peak_indicator_range, channel[i].peak_indicator_l->get_position().height + get_frame_delta() * 60.0)));
				}
				if (!channel[i].indicator_fall_r) {
					channel[i].peak_indicator_r->set_position(Point2(0.0, MIN(channel[i].peak_indicator_r->get_position().height, peak_indicator_range - channel[i].vu_r->get_value() * peak_indicator_range)));
				} else {
					channel[i].peak_indicator_r->set_position(Point2(0.0, MIN(peak_indicator_range, channel[i].peak_indicator_r->get_position().height + get_frame_delta() * 60.0)));
				}

				double normalized_peak_indicator = (channel[i].peak_indicator_l->get_position().height - peak_indicator_range) / -peak_indicator_range;

				if (channel[i].vu_l->get_value() > normalized_peak_indicator || Math::is_equal_approx(channel[i].vu_l->get_value(), normalized_peak_indicator, 0.01)) {
					if (!channel[i].peak_timer_l->is_paused() || channel[i].indicator_fall_l) {
						channel[i].peak_timer_l->set_paused(true);
						channel[i].indicator_fall_l = false;
					}
				} else if (channel[i].peak_timer_l->is_paused()) {
					channel[i].peak_timer_l->set_paused(false);
					channel[i].peak_timer_l->start();
				}

				peak_indicator_stylebox_l->set_bg_color(active_gradient->get_color_at_offset(normalized_peak_indicator));

				normalized_peak_indicator = (channel[i].peak_indicator_r->get_position().height - peak_indicator_range) / -peak_indicator_range;

				if (channel[i].vu_r->get_value() > normalized_peak_indicator || Math::is_equal_approx(channel[i].vu_r->get_value(), normalized_peak_indicator, 0.01)) {
					if (!channel[i].peak_timer_r->is_paused() || channel[i].indicator_fall_r) {
						channel[i].peak_timer_r->set_paused(true);
						channel[i].indicator_fall_r = false;
					}
				} else if (channel[i].peak_timer_r->is_paused()) {
					channel[i].peak_timer_r->set_paused(false);
					channel[i].peak_timer_r->start();
				}

				peak_indicator_stylebox_r->set_bg_color(active_gradient->get_color_at_offset(normalized_peak_indicator));

				if (activity_found != channel[i].prev_active) {
					if (activity_found) {
						channel[i].vu_l->set_over_texture(Ref<Texture2D>());
						channel[i].vu_r->set_over_texture(Ref<Texture2D>());
					} else {
						channel[i].vu_l->set_over_texture(inactive_bus_texture);
						channel[i].vu_r->set_over_texture(inactive_bus_texture);
					}

					channel[i].prev_active = activity_found;
				}

				if (!activity_found) {
					if (channel[i].peak_indicator_l->get_position().height > (peak_indicator_range - 2.0) && channel[i].peak_indicator_l->is_visible()) {
						channel[i].peak_indicator_l->hide();
					}
					if (channel[i].peak_indicator_r->get_position().height > (peak_indicator_range - 2.0) && channel[i].peak_indicator_r->is_visible()) {
						channel[i].peak_indicator_r->hide();
					}
				} else {
					if (!channel[i].peak_indicator_l->is_visible()) {
						channel[i].peak_indicator_l->show();
					}
					if (!channel[i].peak_indicator_r->is_visible()) {
						channel[i].peak_indicator_r->show();
					}
				}
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			for (int i = 0; i < CHANNELS_MAX; i++) {
				channel[i].peak_l = -100;
				channel[i].peak_r = -100;
			}

			for (int i = 0; i < cc; i++) {
				if (AudioSystem::get_singleton()->is_bus_channel_active(get_index(), i)) {
					channel[i].prev_active = false;
				} else {
					channel[i].prev_active = true;
				}
			}

			set_frame_enabled(is_visible_in_stage());
		} break;

		case NOTIFICATION_MOUSE_EXIT:
		case NOTIFICATION_DRAG_END: {
			if (hovering_drop) {
				hovering_drop = false;
				queue_redraw();
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			active_gradient_colors = { GET_EDITOR_SETTING("editors/audio_buses/active_min_db_color"), GET_EDITOR_SETTING("editors/audio_buses/active_normalized_db_color"), GET_EDITOR_SETTING("editors/audio_buses/active_max_db_color") };
			active_gradient->set_colors(active_gradient_colors);

			inactive_gradient_colors = { GET_EDITOR_SETTING("editors/audio_buses/inactive_min_db_color"), GET_EDITOR_SETTING("editors/audio_buses/inactive_normalized_db_color"), GET_EDITOR_SETTING("editors/audio_buses/inactive_max_db_color") };
			inactive_gradient->set_colors(inactive_gradient_colors);

			for (int i = 0; i < CHANNELS_MAX; i++) {
				channel[i].vu_l->set_tint_under(GET_EDITOR_SETTING("editors/audio_buses/tint_under_color"));
				channel[i].vu_l->set_tint_over(GET_EDITOR_SETTING("editors/audio_buses/tint_over_color"));

				channel[i].vu_r->set_tint_under(GET_EDITOR_SETTING("editors/audio_buses/tint_under_color"));
				channel[i].vu_r->set_tint_over(GET_EDITOR_SETTING("editors/audio_buses/tint_over_color"));
			}
		}
	}
}

void EditorAudioBus::update_send() {
	send->clear();
	if (is_master) {
		send->set_disabled(true);
		send->add_item(TTRC("Speakers"));
	} else {
		send->set_disabled(false);
		StringName current_send = AudioSystem::get_singleton()->get_bus_send(get_index());
		int current_send_index = 0; //by default to master

		for (int i = 0; i < get_index(); i++) {
			StringName send_name = AudioSystem::get_singleton()->get_bus_name(i);
			send->add_item(send_name);
			if (send_name == current_send) {
				current_send_index = i;
			}
		}

		send->select(current_send_index);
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
	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_effect_count(index); i++) {
		Ref<AudioEffect> afx = AudioSystem::get_singleton()->get_bus_effect(index, i);

		TreeItem *fx = effects->create_item(root);
		fx->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		fx->set_editable(0, true);
		fx->set_checked(0, AudioSystem::get_singleton()->is_bus_effect_enabled(index, i));
		fx->set_text(0, afx->get_name());
		fx->set_metadata(0, i);
	}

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

	// Also set the preview text as a standard Control tooltip.
	// This way, it can be seen when the slider is merely hovered (instead of dragged).
	slider->set_tooltip_text(text);
	audio_value_preview_label->set_text(text);
	const Vector2 slider_size = slider->get_size();
	const Vector2 slider_position = slider->get_global_position();
	const float vert_padding = 10.0f;
	const Size2 box_size = audio_value_preview_label->get_size();
	const Vector2 box_position = Vector2(-box_size.x, (slider_size.y - vert_padding) * (1.0f - slider->get_value()) - vert_padding);
	audio_value_preview_box->set_position(slider_position + box_position);
	audio_value_preview_box->set_size(box_size);
	if (slider->has_focus() && !audio_value_preview_box->is_visible()) {
		audio_value_preview_box->show();
	}
	preview_timer->start();
}

void EditorAudioBus::_hide_value_preview() {
	audio_value_preview_box->hide();
}

void EditorAudioBus::_enable_indicator_fall() {
	for (int i = 0; i < cc; i++) {
		if (channel[i].peak_timer_l->get_time_left() <= 0.0 && !channel[i].indicator_fall_l && Math::snapped(channel[i].peak_indicator_l->get_position().height, 0.0001) < peak_indicator_range) {
			channel[i].indicator_fall_l = true;
		}
		if (channel[i].peak_timer_r->get_time_left() <= 0.0 && !channel[i].indicator_fall_r && Math::snapped(channel[i].peak_indicator_r->get_position().height, 0.0001) < peak_indicator_range) {
			channel[i].indicator_fall_r = true;
		}
	}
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

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Select Audio Bus Send"));
	ur->add_do_method(AudioSystem::get_singleton(), "set_bus_send", get_index(), send->get_item_text(in_which));
	ur->add_undo_method(AudioSystem::get_singleton(), "set_bus_send", get_index(), AudioSystem::get_singleton()->get_bus_send(get_index()));
	ur->add_do_method(buses, "_update_bus", get_index());
	ur->add_undo_method(buses, "_update_bus", get_index());
	ur->commit_action();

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

bool EditorAudioBus::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	if (get_index() == 0) {
		return false;
	}

	Dictionary d = in_data_arg;
	if (d.has("type") && String(d["type"]) == "move_audio_bus" && (int)d["index"] != get_index()) {
		hovering_drop = true;
		return true;
	}

	return false;
}

void EditorAudioBus::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	Dictionary d = in_data_arg;
	emit_signal(CACHED_NAME("dropped"), d["index"], get_index());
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

	VBoxContainer *vb = heap_new(VBoxContainer);
	vb->add_theme_constant_override("separation", 4 * EDSCALE);
	add_child(vb);

	set_v_size_flags(SIZE_EXPAND_FILL);

	track_name = heap_new(LineEdit);
	track_name->set_accessibility_name(TTRC("Track Name"));
	track_name->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorAudioBus::_name_changed));
	track_name->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorAudioBus::_name_focus_exit));
	vb->add_child(track_name);

	HBoxContainer *hbc = heap_new(HBoxContainer);
	vb->add_child(hbc);
	solo = heap_new(Button);
	solo->set_theme_type_variation(SCENE_NAME(FlatButton));
	solo->set_toggle_mode(true);
	solo->set_tooltip_text(TTR("Solo"));
	solo->set_focus_mode(FOCUS_ACCESSIBILITY);
	solo->connect(SCENE_NAME(pressed), member_callable(this, &EditorAudioBus::_solo_toggled));
	hbc->add_child(solo);
	mute = heap_new(Button);
	mute->set_theme_type_variation(SCENE_NAME(FlatButton));
	mute->set_toggle_mode(true);
	mute->set_tooltip_text(TTR("Mute"));
	mute->set_focus_mode(FOCUS_ACCESSIBILITY);
	mute->connect(SCENE_NAME(pressed), member_callable(this, &EditorAudioBus::_mute_toggled));
	hbc->add_child(mute);
	bypass = heap_new(Button);
	bypass->set_theme_type_variation(SCENE_NAME(FlatButton));
	bypass->set_toggle_mode(true);
	bypass->set_tooltip_text(TTR("Bypass"));
	bypass->set_focus_mode(FOCUS_ACCESSIBILITY);
	bypass->connect(SCENE_NAME(pressed), member_callable(this, &EditorAudioBus::_bypass_toggled));
	hbc->add_child(bypass);
	hbc->add_spacer();

	Ref<StyleBoxEmpty> sbempty = heap_new(StyleBoxEmpty);
	for (int i = 0; i < hbc->get_child_count(); i++) {
		Control *child = Object::cast_to<Control>(hbc->get_child(i));
		child->begin_bulk_theme_override();
		child->add_theme_style_override(CoreStringName(normal), sbempty);
		child->add_theme_style_override(SCENE_NAME(hover), sbempty);
		child->add_theme_style_override("hover_mirrored", sbempty);
		child->add_theme_style_override("focus", sbempty);
		child->add_theme_style_override("focus_mirrored", sbempty);

		Ref<StyleBoxFlat> sbflat = heap_new(StyleBoxFlat);
		sbflat->set_content_margin_all(0);
		sbflat->set_bg_color(Color(1, 1, 1, 0));
		sbflat->set_border_width(Side::SIDE_BOTTOM, Math::round(3 * EDSCALE));
		child->add_theme_style_override(SCENE_NAME(pressed), sbflat);
		child->add_theme_style_override("pressed_mirrored", sbflat);
		child->add_theme_style_override("hover_pressed", sbflat);
		child->add_theme_style_override("hover_pressed_mirrored", sbflat);

		child->end_bulk_theme_override();
	}

	HSeparator *separator = heap_new(HSeparator);
	separator->set_mouse_filter(MOUSE_FILTER_PASS);
	vb->add_child(separator);

	Control *spacer_top = heap_new(Control);
	spacer_top->set_custom_minimum_size(Size2(0, 6 * EDSCALE));
	vb->add_child(spacer_top);

	HBoxContainer *hb = heap_new(HBoxContainer);
	vb->add_child(hb);

	Control *spacer_bottom = heap_new(Control);
	spacer_bottom->set_custom_minimum_size(Size2(0, 2 * EDSCALE));
	vb->add_child(spacer_bottom);

	slider = heap_new(VSlider);
	slider->set_min(0.0);
	slider->set_max(1.0);
	slider->set_step(0.0001);
	slider->set_clip_contents(false);
	slider->set_accessibility_name(TTRC("Volume"));

	audio_value_preview_box = heap_new(Panel);
	slider->add_child(audio_value_preview_box);
	audio_value_preview_box->set_as_top_level(true);
	audio_value_preview_box->set_mouse_filter(MOUSE_FILTER_PASS);
	audio_value_preview_box->hide();

	HBoxContainer *audioprev_hbc = heap_new(HBoxContainer);
	audioprev_hbc->set_v_size_flags(SIZE_EXPAND_FILL);
	audioprev_hbc->set_h_size_flags(SIZE_EXPAND_FILL);
	audio_value_preview_box->add_child(audioprev_hbc);

	audio_value_preview_label = heap_new(Label);
	audio_value_preview_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	audio_value_preview_label->set_v_size_flags(SIZE_EXPAND_FILL);
	audio_value_preview_label->set_h_size_flags(SIZE_EXPAND_FILL);
	audio_value_preview_label->set_mouse_filter(MOUSE_FILTER_PASS);
	audioprev_hbc->add_child(audio_value_preview_label);

	preview_timer = heap_new(Timer);
	preview_timer->set_wait_time(0.8f);
	preview_timer->set_one_shot(true);
	add_child(preview_timer);

	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorAudioBus::_volume_changed));
	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorAudioBus::_show_value));
	preview_timer->connect("timeout", member_callable(this, &EditorAudioBus::_hide_value_preview));
	hb->add_child(slider);

	active_bus_texture = heap_new(GradientTexture2D);
	active_gradient = heap_new(Gradient);
	active_gradient->set_offsets(gradient_offsets);
	active_gradient_colors = { GET_EDITOR_SETTING("editors/audio_buses/active_min_db_color"), GET_EDITOR_SETTING("editors/audio_buses/active_normalized_db_color"), GET_EDITOR_SETTING("editors/audio_buses/active_max_db_color") };
	active_gradient->set_colors(active_gradient_colors);
	active_bus_texture->set_gradient(active_gradient);
	active_bus_texture->set_width(vu_width * EDSCALE);
	active_bus_texture->set_height(vu_height * EDSCALE);
	active_bus_texture->set_fill_from(Vector2(0.0, 1.0));
	active_bus_texture->set_fill_to(Vector2(0.0, 0.0));
	inactive_bus_texture = heap_new(GradientTexture2D);
	inactive_gradient = heap_new(Gradient);
	inactive_gradient->set_offsets(gradient_offsets);
	inactive_gradient_colors = { GET_EDITOR_SETTING("editors/audio_buses/inactive_min_db_color"), GET_EDITOR_SETTING("editors/audio_buses/inactive_normalized_db_color"), GET_EDITOR_SETTING("editors/audio_buses/inactive_max_db_color") };
	inactive_gradient->set_colors(inactive_gradient_colors);
	inactive_bus_texture->set_gradient(inactive_gradient);
	inactive_bus_texture->set_width(vu_width * EDSCALE);
	inactive_bus_texture->set_height(vu_height * EDSCALE);
	inactive_bus_texture->set_fill_from(Vector2(0.0, 1.0));
	inactive_bus_texture->set_fill_to(Vector2(0.0, 0.0));

	peak_indicator_stylebox_l = heap_new(StyleBoxFlat);
	peak_indicator_stylebox_l->set_bg_color(Color(1.0, 1.0, 1.0, 0.75));
	peak_indicator_stylebox_r = heap_new(StyleBoxFlat);
	peak_indicator_stylebox_r->set_bg_color(Color(1.0, 1.0, 1.0, 0.75));

	peak_indicator_range = vu_height * EDSCALE - 2.0;

	cc = 0;
	for (int i = 0; i < CHANNELS_MAX; i++) {
		channel[i].vu_l = heap_new(TextureProgressBar);
		channel[i].vu_l->set_fill_mode(TextureProgressBar::FILL_BOTTOM_TO_TOP);
		channel[i].vu_l->set_custom_minimum_size(Size2(vu_width, vu_height) * EDSCALE);
		channel[i].vu_l->set_progress_texture(active_bus_texture);
		channel[i].vu_l->set_under_texture(active_bus_texture);
		channel[i].vu_l->set_over_texture(inactive_bus_texture);
		channel[i].vu_l->set_tint_under(GET_EDITOR_SETTING("editors/audio_buses/tint_under_color"));
		channel[i].vu_l->set_tint_over(GET_EDITOR_SETTING("editors/audio_buses/tint_over_color"));
		hb->add_child(channel[i].vu_l);
		channel[i].vu_l->set_min(0);
		channel[i].vu_l->set_max(1);
		channel[i].vu_l->set_step(0.0001);
		channel[i].vu_l->set_accessibility_name(vformat(TTR("Channel %d, Left VU"), i));

		channel[i].peak_indicator_l = heap_new(Panel);
		channel[i].peak_indicator_l->set_custom_minimum_size(Size2(vu_width * EDSCALE, 2.0));
		channel[i].peak_indicator_l->add_theme_style_override(SCENE_NAME(panel), peak_indicator_stylebox_l);
		channel[i].vu_l->add_child(channel[i].peak_indicator_l);
		channel[i].peak_indicator_l->set_position(Point2(0.0, peak_indicator_range));
		channel[i].peak_timer_l = heap_new(Timer);
		channel[i].peak_timer_l->set_wait_time(1.5f);
		channel[i].peak_timer_l->set_one_shot(true);
		channel[i].peak_timer_l->set_paused(true);
		channel[i].peak_indicator_l->add_child(channel[i].peak_timer_l);
		channel[i].peak_timer_l->connect("timeout", member_callable(this, &EditorAudioBus::_enable_indicator_fall));

		channel[i].vu_r = heap_new(TextureProgressBar);
		channel[i].vu_r->set_fill_mode(TextureProgressBar::FILL_BOTTOM_TO_TOP);
		channel[i].vu_r->set_custom_minimum_size(Size2(vu_width, vu_height) * EDSCALE);
		channel[i].vu_r->set_progress_texture(active_bus_texture);
		channel[i].vu_r->set_under_texture(active_bus_texture);
		channel[i].vu_r->set_over_texture(inactive_bus_texture);
		channel[i].vu_r->set_tint_under(GET_EDITOR_SETTING("editors/audio_buses/tint_under_color"));
		channel[i].vu_r->set_tint_over(GET_EDITOR_SETTING("editors/audio_buses/tint_over_color"));
		hb->add_child(channel[i].vu_r);
		channel[i].vu_r->set_min(0);
		channel[i].vu_r->set_max(1);
		channel[i].vu_r->set_step(0.0001);
		channel[i].vu_r->set_accessibility_name(vformat(TTR("Channel %d, Right VU"), i));

		channel[i].peak_indicator_r = heap_new(Panel);
		channel[i].peak_indicator_r->set_custom_minimum_size(Size2(vu_width * EDSCALE, 2.0));
		channel[i].peak_indicator_r->add_theme_style_override(SCENE_NAME(panel), peak_indicator_stylebox_r);
		channel[i].vu_r->add_child(channel[i].peak_indicator_r);
		channel[i].peak_indicator_r->set_position(Point2(0.0, peak_indicator_range));
		channel[i].peak_timer_r = heap_new(Timer);
		channel[i].peak_timer_r->set_wait_time(1.5f);
		channel[i].peak_timer_r->set_one_shot(true);
		channel[i].peak_timer_r->set_paused(true);
		channel[i].peak_indicator_r->add_child(channel[i].peak_timer_r);
		channel[i].peak_timer_r->connect("timeout", member_callable(this, &EditorAudioBus::_enable_indicator_fall));

		channel[i].peak_l = -100.0f;
		channel[i].peak_r = -100.0f;
	}

	EditorAudioMeterNotches *scale = heap_new(EditorAudioMeterNotches);

	for (float db = 6.0f; db >= -80.0f; db -= 6.0f) {
		bool renderNotch = (db >= -6.0f || db == -24.0f || db == -72.0f);
		scale->add_notch(_scaled_db_to_normalized_volume(db), db, renderNotch);
	}
	scale->set_mouse_filter(MOUSE_FILTER_PASS);
	hb->add_child(scale);

	effects = heap_new(Tree);
	effects->set_accessibility_name(TTRC("Effects"));
	effects->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	effects->set_hide_root(true);
	effects->set_custom_minimum_size(Size2(0, 80) * EDSCALE);
	effects->set_hide_folding(true);
	effects->set_v_size_flags(SIZE_EXPAND_FILL);
	vb->add_child(effects);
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

	send = heap_new(OptionButton);
	send->set_accessibility_name(TTRC("Send"));
	send->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	send->set_clip_text(true);
	send->set_fit_to_longest_item(false);
	send->connect(SCENE_NAME(item_selected), member_callable(this, &EditorAudioBus::_send_selected));
	vb->add_child(send);

	set_focus_mode(FOCUS_CLICK);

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

	bus_options = heap_new(MenuButton);
	bus_options->set_shortcut_context(this);
	bus_options->set_h_size_flags(SIZE_SHRINK_END);
	bus_options->set_anchor(SIDE_RIGHT, 0.0);
	bus_options->set_tooltip_text(TTR("Bus Options"));
	hbc->add_child(bus_options);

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
	for (int i = bus_hb->get_child_count() - 1; i >= 0; i--) {
		EditorAudioBus *audio_bus = Object::cast_to<EditorAudioBus>(bus_hb->get_child(i));
		if (audio_bus) {
			bus_hb->remove_child(audio_bus);
			audio_bus->queue_destroy();
		}
	}

	if (drop_end) {
		bus_hb->remove_child(drop_end);
		drop_end->queue_destroy();
		drop_end = nullptr;
	}

	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_count(); i++) {
		bool is_master = (i == 0);
		EditorAudioBus *audio_bus = heap_new(EditorAudioBus(this, is_master));
		bus_hb->add_child(audio_bus);
		audio_bus->connect("delete_request", member_callable(this, &EditorAudioBuses::_delete_bus).bind(audio_bus), CONNECT_DEFERRED);
		audio_bus->connect("duplicate_request", member_callable(this, &EditorAudioBuses::_duplicate_bus), CONNECT_DEFERRED);
		audio_bus->connect("vol_reset_request", member_callable(this, &EditorAudioBuses::_reset_bus_volume).bind(audio_bus), CONNECT_DEFERRED);
		audio_bus->connect("drop_end_request", member_callable(this, &EditorAudioBuses::_request_drop_end));
		audio_bus->connect("dropped", member_callable(this, &EditorAudioBuses::_drop_at_index), CONNECT_DEFERRED);
	}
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
		} break;

		case NOTIFICATION_START: {
			_rebuild_buses();
		} break;

		case NOTIFICATION_DRAG_END: {
			if (drop_end) {
				bus_hb->remove_child(drop_end);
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
	if (in_index >= bus_hb->get_child_count()) {
		return;
	}

	bus_hb->get_child(in_index)->call("update_bus");
}

void EditorAudioBuses::_update_sends() {
	for (int i = 0; i < bus_hb->get_child_count(); i++) {
		bus_hb->get_child(i)->call("update_send");
	}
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
	if (!drop_end && bus_hb->get_child_count()) {
		drop_end = heap_new(EditorAudioBusDrop);

		bus_hb->add_child(drop_end);
		drop_end->set_custom_minimum_size(Object::cast_to<Control>(bus_hb->get_child(0))->get_size());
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

EditorAudioBuses::EditorAudioBuses() {
	set_name(TTRC("Audio"));
	set_icon_name("AudioStreamPlayer");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_audio_bottom_panel", TTRC("Toggle Audio Dock"), KeyModifierMask::ALT | Key::A));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_ALL);
	set_custom_minimum_size(Vector2(150, 150) * EDSCALE);

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	add_child(main_vb);

	top_hb = heap_new(HBoxContainer);
	main_vb->add_child(top_hb);

	edited_path = GET_PROJECT_SETTING("audio/buses/default_bus_layout");

	Label *layout_label = heap_new(Label(TTRC("Layout:")));
	top_hb->add_child(layout_label);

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
	top_hb->add_child(menu);
	menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorAudioBuses::_menu_option));

	bus_mc = heap_new(MarginContainer);
	bus_mc->set_theme_type_variation("NoBorderPanel");
	bus_mc->set_v_size_flags(SIZE_EXPAND_FILL);
	main_vb->add_child(bus_mc);

	bus_scroll = heap_new(ScrollContainer);
	bus_scroll->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_ALL);
	bus_scroll->set_custom_minimum_size(Size2(0, 40 * EDSCALE));
	bus_mc->add_child(bus_scroll);

	HBoxContainer *bus_parent_hb = heap_new(HBoxContainer);
	bus_parent_hb->set_v_size_flags(SIZE_EXPAND_FILL);
	bus_scroll->add_child(bus_parent_hb);

	bus_hb = heap_new(HBoxContainer);
	bus_parent_hb->add_child(bus_hb);

	PanelContainer *add_bus_container = heap_new(PanelContainer);
	add_bus_container->set_theme_type_variation("EditorAudioBusAddBusPanel");
	add_bus_container->set_custom_minimum_size(Vector2(144 * EDSCALE, 0));
	bus_parent_hb->add_child(add_bus_container);

	add = heap_new(Button);
	add->set_text(TTRC("Add Bus"));
	add->set_tooltip_text(TTRC("Add a new Audio Bus to this layout."));
	add->set_h_size_flags(SIZE_SHRINK_CENTER);
	add->set_v_size_flags(SIZE_SHRINK_CENTER);
	add_bus_container->add_child(add);
	add->connect(SCENE_NAME(pressed), member_callable(this, &EditorAudioBuses::_add_bus));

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
	AudioSystem::get_singleton()->connect("bus_renamed", member_callable(this, &EditorAudioBuses::_rebuild_buses).unbind(3));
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

void EditorAudioMeterNotches::add_notch(float in_normalized_offset, float in_db_value, bool in_render_value) {
	notches.push_back(AudioNotch(in_normalized_offset, in_db_value, in_render_value));
}

Size2 EditorAudioMeterNotches::get_minimum_size() const {
	Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	float font_height = font->get_height(font_size);

	float width = 0;
	float height = 0;

	for (const EditorAudioMeterNotches::AudioNotch &notch : notches) {
		if (notch.render_db_value) {
			char sign = notch.db_value >= 0 ? '+' : '-';
			width = MAX(width, font->get_string_size(sign + String::num(Math::abs(notch.db_value), 0) + " dB", HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x);
			height += font_height;
		}
	}
	width += line_length + label_space;

	return Size2(width, height);
}

void EditorAudioMeterNotches::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.notch_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));

	theme_cache.font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	theme_cache.font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
}

void EditorAudioMeterNotches::register_members() {
	ClassRegistry::bind_method("add_notch", &EditorAudioMeterNotches::add_notch);
	ClassRegistry::bind_method("_draw_audio_notches", &EditorAudioMeterNotches::_draw_audio_notches);
}

void EditorAudioMeterNotches::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			_draw_audio_notches();
		} break;
	}
}

void EditorAudioMeterNotches::_draw_audio_notches() {
	float font_height = theme_cache.font->get_height(theme_cache.font_size);

	for (const AudioNotch &n : notches) {
		draw_line(Vector2(0, (1.0f - n.relative_position) * get_size().y),
				Vector2(line_length * EDSCALE, (1.0f - n.relative_position) * get_size().y),
				theme_cache.notch_color,
				Math::round(EDSCALE));

		if (n.render_db_value) {
			char sign = n.db_value >= 0 ? '+' : '-';
			draw_string(theme_cache.font,
					Vector2((line_length + label_space) * EDSCALE,
							(1.0f - n.relative_position) * get_size().y + (font_height / 4)),
					sign + String::num(Math::abs(n.db_value), 0) + " dB",
					HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size,
					theme_cache.notch_color);
		}
	}
}
