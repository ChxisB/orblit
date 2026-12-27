/**************************************************************************/
/*  editor_audio_bus_effects.cpp                                          */

#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/audio/audio_bus_rules.h"
#include "editor/audio/editor_audio_bus.h"
#include "editor/audio/editor_audio_buses.h"
#include "editor/editor_node.h"
#include "scene/ui/label.h"
#include "scene/ui/popup_menu.h"

// Containers and keyboard drags pass this instead of a pointer position.
static bool audio_bus_is_keyboard_drag(const Point2 &in_point) {
	return in_point == Vector2(Math::INF, Math::INF);
}

void EditorAudioBus::_fill_effects() {
	AudioSystem *audio = AudioSystem::get_singleton();
	const int bus = get_index();
	effects->clear();

	TreeItem *root = effects->create_item();
	PackedStringArray names;
	for (int i = 0; i < audio->get_bus_effect_count(bus); i++) {
		const Ref<AudioEffect> effect = audio->get_bus_effect(bus, i);

		TreeItem *row = effects->create_item(root);
		row->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		row->set_editable(0, true);
		row->set_checked(0, audio->is_bus_effect_enabled(bus, i));
		row->set_text(0, effect->get_name());
		row->set_metadata(0, i);
		names.push_back(effect->get_name());
	}
	effects_button->set_text(names.is_empty() ? TTR("Add effect") : String(", ").join(names));

	// The last row has no metadata. Editing it opens the menu of effects to add.
	TreeItem *add_row = effects->create_item(root);
	add_row->set_cell_mode(0, TreeItem::CELL_MODE_CUSTOM);
	add_row->set_editable(0, true);
	add_row->set_selectable(0, false);
	add_row->set_text(0, TTR("Add Effect"));
}

TreeItem *EditorAudioBus::_effect_item_at(const Point2 &in_point) const {
	return audio_bus_is_keyboard_drag(in_point) ? effects->get_selected() : effects->get_item_at_position(in_point);
}

int EditorAudioBus::_selected_effect() const {
	const TreeItem *item = effects->get_selected();
	if (!item || item->get_metadata(0).get_type() != Variant::INT) {
		return -1;
	}
	return item->get_metadata(0);
}

void EditorAudioBus::_effect_selected() {
	const int index = _selected_effect();
	if (index < 0) {
		return;
	}

	updating_bus = true;
	Ref<AudioEffect> effect = AudioSystem::get_singleton()->get_bus_effect(get_index(), index);
	if (effect.is_valid()) {
		EditorNode::get_singleton()->push_item(effect.ptr());
	}
	updating_bus = false;
}

void EditorAudioBus::_effect_edited() {
	if (updating_bus) {
		return;
	}

	TreeItem *item = effects->get_edited();
	if (!item) {
		return;
	}

	if (item->get_metadata(0) == Variant()) {
		const Rect2 area = effects->get_item_rect(item);
		audio_bus_popup_at(effect_options, effects->get_screen_position() + area.position + Vector2(0, area.size.y));
		return;
	}

	const int index = item->get_metadata(0);
	updating_bus = true;
	audio_bus_actions::set_effect_enabled(buses, get_index(), index, item->is_checked(0));
	updating_bus = false;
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
	Ref<AudioEffect> effect(afx);
	effect->set_name(effect_options->get_item_text(in_which));

	audio_bus_actions::add_effect(buses, get_index(), effect);
}

void EditorAudioBus::_delete_effect_pressed(int in_option) {
	const int index = _selected_effect();
	if (index >= 0) {
		audio_bus_actions::delete_effect(buses, get_index(), index);
	}
}

void EditorAudioBus::_effect_rmb(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button == MouseButton::RIGHT && _selected_effect() >= 0) {
		audio_bus_popup_at(delete_effect_popup, get_screen_position() + get_local_mouse_position());
	}
}

void EditorAudioBus::_effects_gui_input(Ref<InputEvent> in_event) {
	const Ref<InputEventKey> key = in_event;
	const bool delete_pressed = key.is_valid() && key->is_pressed() && !key->is_echo() && key->get_keycode() == Key::KEY_DELETE;
	if (delete_pressed && _selected_effect() >= 0) {
		_delete_effect_pressed(0);
		accept_event();
	}
}

Variant EditorAudioBus::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	const TreeItem *item = _effect_item_at(in_point);
	if (!item || item->get_metadata(0).get_type() != Variant::INT) {
		return Variant();
	}

	Dictionary drag_data;
	drag_data["type"] = "audio_bus_effect";
	drag_data["bus"] = get_index();
	drag_data["effect"] = item->get_metadata(0);

	Label *preview = heap_new(Label);
	preview->set_focus_mode(FOCUS_ACCESSIBILITY);
	preview->set_text(item->get_text(0));
	preview->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	effects->set_drag_preview(preview);

	return drag_data;
}

bool EditorAudioBus::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	// The card's controls pass bus drags up, so the whole card is a target.
	if (in_from != effects) {
		return can_drop_data(in_point, in_data_arg);
	}

	const Dictionary drag_data = in_data_arg;
	if (!drag_data.has("type") || String(drag_data["type"]) != "audio_bus_effect" || !_effect_item_at(in_point)) {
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

	const Dictionary drag_data = in_data_arg;

	TreeItem *item = _effect_item_at(in_point);
	if (!item) {
		return;
	}
	const Point2 probe = audio_bus_is_keyboard_drag(in_point) ? effects->get_item_rect(item).position : in_point;
	const bool below = effects->get_drop_section_at_position(probe) > 0;

	audio_bus_actions::EffectMove move;
	move.from_bus = drag_data["bus"];
	move.effect = drag_data["effect"];
	move.to_bus = get_index();

	// Dropping on the "Add Effect" row keeps paste_at at -1, which appends.
	const Variant target = item->get_metadata(0);
	if (target.get_type() == Variant::INT) {
		const int vacated = move.from_bus == move.to_bus ? move.effect : -1;
		move.paste_at = audio_bus_rules::effect_drop_position(target, below, vacated);
	}

	audio_bus_actions::move_effect(buses, move);
}
