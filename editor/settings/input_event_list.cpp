/**************************************************************************/
/*  input_event_list.cpp                                                  */

#include "editor/settings/input_event_list.h"

#include "core/os/keyboard.h"
#include "editor/settings/event_listener_line_edit.h"
#include "editor/settings/input_event_rules.h"
#include "scene/stage/window.h"
#include "scene/ui/tree.h"

namespace {

struct ListedMouseButton {
	MouseButton button;
	const char *icon;
};

constexpr ListedMouseButton LISTED_MOUSE_BUTTONS[InputEventList::MOUSE_BUTTON_COUNT] = {
	{ MouseButton::LEFT, "MouseButtonLeft" },
	{ MouseButton::RIGHT, "MouseButtonRight" },
	{ MouseButton::MIDDLE, "MouseButtonMiddle" },
	{ MouseButton::WHEEL_UP, "MouseButtonWheelUp" },
	{ MouseButton::WHEEL_DOWN, "MouseButtonWheelDown" },
	{ MouseButton::WHEEL_LEFT, "MouseButtonWheelLeft" },
	{ MouseButton::WHEEL_RIGHT, "MouseButtonWheelRight" },
	{ MouseButton::MB_XBUTTON1, "MouseButtonXButton1" },
	{ MouseButton::MB_XBUTTON2, "MouseButtonXButton2" },
};

struct InputListBuilder {
	Tree *tree = nullptr;
	TreeItem *root = nullptr;
	String search;

	bool wants(const String &p_text) const {
		return search.is_empty() || p_text.containsn(search);
	}

	// Categories start folded until a search narrows them.
	TreeItem *category(const String &p_title, const Ref<Texture2D> &p_icon, InputType p_type) const {
		TreeItem *item = tree->create_item(root);
		item->set_text(0, p_title);
		item->set_icon(0, p_icon);
		item->set_collapsed(search.is_empty());
		item->set_meta("__type", p_type);
		return item;
	}

	TreeItem *entry(TreeItem *p_category, const String &p_text) const {
		TreeItem *item = tree->create_item(p_category);
		item->set_text(0, p_text);
		return item;
	}
};

void list_keys(const InputListBuilder &p_list, const InputEventList::Icons &p_icons) {
	TreeItem *category = p_list.category(TTR("Keyboard Keys"), p_icons.keyboard, INPUT_KEY);
	// The key table names some codes more than once.
	HashSet<int> listed;
	for (int i = 0; i < keycode_get_count(); i++) {
		const String name = keycode_get_name_by_index(i);
		const int keycode = keycode_get_value_by_index(i);
		if (listed.has(keycode) || !p_list.wants(name)) {
			continue;
		}
		p_list.entry(category, name)->set_meta("__keycode", keycode);
		listed.insert(keycode);
	}
}

void list_mouse_buttons(const InputListBuilder &p_list, const InputEventList::Icons &p_icons) {
	TreeItem *category = p_list.category(TTR("Mouse Buttons"), p_icons.mouse, INPUT_MOUSE_BUTTON);
	for (int i = 0; i < InputEventList::MOUSE_BUTTON_COUNT; i++) {
		Ref<InputEventMouseButton> button;
		button.instantiate();
		button->set_button_index(LISTED_MOUSE_BUTTONS[i].button);
		const String text = EventListenerLineEdit::get_event_text(button, false);
		if (!p_list.wants(text)) {
			continue;
		}
		TreeItem *item = p_list.entry(category, text);
		item->set_icon(0, p_icons.mouse_buttons[i]);
		item->set_meta("__index", LISTED_MOUSE_BUTTONS[i].button);
	}
}

void list_joypad_buttons(const InputListBuilder &p_list, const InputEventList::Icons &p_icons) {
	TreeItem *category = p_list.category(TTR("Joypad Buttons"), p_icons.joypad_button, INPUT_JOY_BUTTON);
	for (int i = 0; i < (int)JoyButton::MAX; i++) {
		const String text = EventListenerLineEdit::get_event_text(InputEventJoypadButton::create_reference((JoyButton)i), false);
		if (p_list.wants(text)) {
			p_list.entry(category, text)->set_meta("__index", i);
		}
	}
}

void list_joypad_axes(const InputListBuilder &p_list, const InputEventList::Icons &p_icons) {
	TreeItem *category = p_list.category(TTR("Joypad Axes"), p_icons.joypad_axis, INPUT_JOY_MOTION);
	// Each axis is listed twice, negative first.
	for (int i = 0; i < (int)JoyAxis::MAX * 2; i++) {
		const int axis = i / 2;
		const int direction = i % 2 == 0 ? -1 : 1;
		Ref<InputEventJoypadMotion> motion;
		motion.instantiate();
		motion->set_axis((JoyAxis)axis);
		motion->set_axis_value(direction);
		const String text = EventListenerLineEdit::get_event_text(motion, false);
		if (!p_list.wants(text)) {
			continue;
		}
		TreeItem *item = p_list.entry(category, text);
		item->set_meta("__axis", axis);
		item->set_meta("__value", direction);
	}
}

// The event and the entry are of the same InputType.
bool stands_for(const TreeItem *p_entry, const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		const Variant listed = p_entry->get_meta("__keycode");
		return Variant(key->get_keycode()) == listed || Variant(key->get_physical_keycode()) == listed;
	}
	const Ref<InputEventMouseButton> mouse = p_event;
	if (mouse.is_valid()) {
		return Variant(mouse->get_button_index()) == p_entry->get_meta("__index");
	}
	const Ref<InputEventJoypadButton> button = p_event;
	if (button.is_valid()) {
		return Variant(button->get_button_index()) == p_entry->get_meta("__index");
	}
	const Ref<InputEventJoypadMotion> motion = p_event;
	return Variant(motion->get_axis()) == p_entry->get_meta("__axis") && motion->get_axis_value() == (float)p_entry->get_meta("__value");
}

TreeItem *find_entry(TreeItem *p_category, const Ref<InputEvent> &p_event) {
	for (TreeItem *entry = p_category->get_first_child(); entry; entry = entry->get_next()) {
		if (stands_for(entry, p_event)) {
			return entry;
		}
	}
	return nullptr;
}

} // namespace

namespace InputEventList {

void Icons::load(const Window *p_owner) {
	keyboard = p_owner->get_editor_theme_icon(CACHED_NAME("Keyboard"));
	mouse = p_owner->get_editor_theme_icon(CACHED_NAME("Mouse"));
	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++) {
		mouse_buttons[i] = p_owner->get_editor_theme_icon(LISTED_MOUSE_BUTTONS[i].icon);
	}
	joypad_button = p_owner->get_editor_theme_icon(CACHED_NAME("JoyButton"));
	joypad_axis = p_owner->get_editor_theme_icon(CACHED_NAME("JoyAxis"));
}

void fill(Tree *p_tree, const Filter &p_filter, const Icons &p_icons) {
	p_tree->clear();
	const InputListBuilder list{ p_tree, p_tree->create_item(), p_filter.search };
	if (p_filter.types & INPUT_KEY) {
		list_keys(list, p_icons);
	}
	if (p_filter.types & INPUT_MOUSE_BUTTON) {
		list_mouse_buttons(list, p_icons);
	}
	if (p_filter.types & INPUT_JOY_BUTTON) {
		list_joypad_buttons(list, p_icons);
	}
	if (p_filter.types & INPUT_JOY_MOTION) {
		list_joypad_axes(list, p_icons);
	}
}

void reveal(Tree *p_tree, const Ref<InputEvent> &p_event) {
	const int type = InputEventRules::type_of(p_event);
	for (TreeItem *category = p_tree->get_root()->get_first_child(); category; category = category->get_next()) {
		const bool searchable = category->get_first_child() && int(category->get_meta("__type", 0)) == type;
		TreeItem *found = searchable ? find_entry(category, p_event) : nullptr;
		if (found) {
			category->set_collapsed(false);
			found->select(0);
			p_tree->ensure_cursor_is_visible();
			return;
		}
		category->set_collapsed(true);
	}
}

Ref<InputEvent> event_of(const TreeItem *p_entry) {
	switch ((int)p_entry->get_parent()->get_meta("__type")) {
		case INPUT_KEY: {
			const Key keycode = (Key)(int)p_entry->get_meta("__keycode");
			Ref<InputEventKey> key;
			key.instantiate();
			key->set_physical_keycode(keycode);
			key->set_keycode(keycode);
			key->set_key_label(keycode);
			return key;
		}
		case INPUT_MOUSE_BUTTON: {
			Ref<InputEventMouseButton> button;
			button.instantiate();
			button->set_button_index((MouseButton)(int)p_entry->get_meta("__index"));
			return button;
		}
		case INPUT_JOY_BUTTON: {
			return InputEventJoypadButton::create_reference((JoyButton)(int)p_entry->get_meta("__index"));
		}
		case INPUT_JOY_MOTION: {
			Ref<InputEventJoypadMotion> motion;
			motion.instantiate();
			motion->set_axis((JoyAxis)(int)p_entry->get_meta("__axis"));
			motion->set_axis_value((int)p_entry->get_meta("__value"));
			return motion;
		}
	}
	return Ref<InputEvent>();
}

} // namespace InputEventList
