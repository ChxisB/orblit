/**************************************************************************/
/*  line_edit_menu.cpp                                                    */

#include "core/input/input_map.h"
#include "core/object/callable_mp.h"
#include "scene/ui/line_edit.h"
#include "systems/display/display_system.h"

namespace line_edit_menu {

// One entry of a menu that is built from a list.
struct MenuRow {
	int id;
	String label;
};

void add_item_rows(PopupMenu *in_menu, Span<MenuRow> in_rows) {
	for (const MenuRow &row : in_rows) {
		in_menu->add_item(row.label, row.id);
	}
}

// The characters that the "Insert Control Character" submenu puts into the text.
struct ControlCharacter {
	int menu_item;
	char32_t code_point;
};

constexpr ControlCharacter CONTROL_CHARACTERS[] = {
	{ LineEdit::MENU_INSERT_LRM, 0x200E },
	{ LineEdit::MENU_INSERT_RLM, 0x200F },
	{ LineEdit::MENU_INSERT_LRE, 0x202A },
	{ LineEdit::MENU_INSERT_RLE, 0x202B },
	{ LineEdit::MENU_INSERT_LRO, 0x202D },
	{ LineEdit::MENU_INSERT_RLO, 0x202E },
	{ LineEdit::MENU_INSERT_PDF, 0x202C },
	{ LineEdit::MENU_INSERT_ALM, 0x061C },
	{ LineEdit::MENU_INSERT_LRI, 0x2066 },
	{ LineEdit::MENU_INSERT_RLI, 0x2067 },
	{ LineEdit::MENU_INSERT_FSI, 0x2068 },
	{ LineEdit::MENU_INSERT_PDI, 0x2069 },
	{ LineEdit::MENU_INSERT_ZWJ, 0x200D },
	{ LineEdit::MENU_INSERT_ZWNJ, 0x200C },
	{ LineEdit::MENU_INSERT_WJ, 0x2060 },
	{ LineEdit::MENU_INSERT_SHY, 0x00AD },
};

// Returns 0 for a menu item that does not insert a control character.
char32_t find_control_character(int in_menu_item) {
	for (const ControlCharacter &entry : CONTROL_CHARACTERS) {
		if (entry.menu_item == in_menu_item) {
			return entry.code_point;
		}
	}
	return 0;
}

// A menu can lack an item, for example the emoji picker where the platform has none, so a missing id is skipped.
void set_item_disabled(PopupMenu *in_menu, int in_id, bool in_disabled) {
	const int index = in_menu->get_item_index(in_id);
	if (index >= 0) {
		in_menu->set_item_disabled(index, in_disabled);
	}
}

void set_item_checked(PopupMenu *in_menu, int in_id, bool in_checked) {
	const int index = in_menu->get_item_index(in_id);
	if (index >= 0) {
		in_menu->set_item_checked(index, in_checked);
	}
}

void set_item_accelerator(PopupMenu *in_menu, int in_id, Key in_accelerator) {
	const int index = in_menu->get_item_index(in_id);
	if (index >= 0) {
		in_menu->set_item_accelerator(index, in_accelerator);
	}
}

} // namespace line_edit_menu

/* Building the menu. */

PopupMenu *LineEdit::get_menu() const {
	if (!menu) {
		const_cast<LineEdit *>(this)->_generate_context_menu();
	}
	return menu;
}

bool LineEdit::is_menu_visible() const {
	return menu && menu->is_visible();
}

void LineEdit::_generate_context_menu() {
	menu = heap_new(PopupMenu);
	add_child(menu, false, INTERNAL_MODE_FRONT);

	menu_dir = heap_new(PopupMenu);
	const line_edit_menu::MenuRow direction_rows[] = {
		{ MENU_DIR_INHERITED, ETR("Same as Layout Direction") },
		{ MENU_DIR_AUTO, ETR("Auto-Detect Direction") },
		{ MENU_DIR_LTR, ETR("Left-to-Right") },
		{ MENU_DIR_RTL, ETR("Right-to-Left") },
	};
	for (const line_edit_menu::MenuRow &row : direction_rows) {
		menu_dir->add_radio_check_item(row.label, row.id);
	}

	menu_ctl = heap_new(PopupMenu);
	const line_edit_menu::MenuRow marks_and_embeddings[] = {
		{ MENU_INSERT_LRM, ETR("Left-to-Right Mark (LRM)") },
		{ MENU_INSERT_RLM, ETR("Right-to-Left Mark (RLM)") },
		{ MENU_INSERT_LRE, ETR("Start of Left-to-Right Embedding (LRE)") },
		{ MENU_INSERT_RLE, ETR("Start of Right-to-Left Embedding (RLE)") },
		{ MENU_INSERT_LRO, ETR("Start of Left-to-Right Override (LRO)") },
		{ MENU_INSERT_RLO, ETR("Start of Right-to-Left Override (RLO)") },
		{ MENU_INSERT_PDF, ETR("Pop Direction Formatting (PDF)") },
	};
	const line_edit_menu::MenuRow isolates[] = {
		{ MENU_INSERT_ALM, ETR("Arabic Letter Mark (ALM)") },
		{ MENU_INSERT_LRI, ETR("Left-to-Right Isolate (LRI)") },
		{ MENU_INSERT_RLI, ETR("Right-to-Left Isolate (RLI)") },
		{ MENU_INSERT_FSI, ETR("First Strong Isolate (FSI)") },
		{ MENU_INSERT_PDI, ETR("Pop Direction Isolate (PDI)") },
	};
	const line_edit_menu::MenuRow joiners[] = {
		{ MENU_INSERT_ZWJ, ETR("Zero-Width Joiner (ZWJ)") },
		{ MENU_INSERT_ZWNJ, ETR("Zero-Width Non-Joiner (ZWNJ)") },
		{ MENU_INSERT_WJ, ETR("Word Joiner (WJ)") },
		{ MENU_INSERT_SHY, ETR("Soft Hyphen (SHY)") },
	};
	line_edit_menu::add_item_rows(menu_ctl, marks_and_embeddings);
	menu_ctl->add_separator();
	line_edit_menu::add_item_rows(menu_ctl, isolates);
	menu_ctl->add_separator();
	line_edit_menu::add_item_rows(menu_ctl, joiners);

	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_EMOJI_AND_SYMBOL_PICKER)) {
		menu->add_item(ETR("Emoji & Symbols"), MENU_EMOJI_AND_SYMBOL);
		menu->add_separator();
	}

	const line_edit_menu::MenuRow clipboard_rows[] = {
		{ MENU_CUT, ETR("Cut") },
		{ MENU_COPY, ETR("Copy") },
		{ MENU_PASTE, ETR("Paste") },
	};
	const line_edit_menu::MenuRow selection_rows[] = {
		{ MENU_SELECT_ALL, ETR("Select All") },
		{ MENU_CLEAR, ETR("Clear") },
	};
	const line_edit_menu::MenuRow history_rows[] = {
		{ MENU_UNDO, ETR("Undo") },
		{ MENU_REDO, ETR("Redo") },
	};
	line_edit_menu::add_item_rows(menu, clipboard_rows);
	menu->add_separator();
	line_edit_menu::add_item_rows(menu, selection_rows);
	menu->add_separator();
	line_edit_menu::add_item_rows(menu, history_rows);
	menu->add_separator();
	menu->add_submenu_entity_item(ETR("Text Writing Direction"), menu_dir, MENU_SUBMENU_TEXT_DIR);
	menu->add_separator();
	menu->add_check_item(ETR("Display Control Characters"), MENU_DISPLAY_UCC);
	menu->add_submenu_entity_item(ETR("Insert Control Character"), menu_ctl, MENU_SUBMENU_INSERT_UCC);

	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &LineEdit::menu_option));
	menu_dir->connect(SCENE_NAME(id_pressed), member_callable(this, &LineEdit::menu_option));
	menu_ctl->connect(SCENE_NAME(id_pressed), member_callable(this, &LineEdit::menu_option));

	menu->connect(SCENE_NAME(focus_entered), member_callable(this, &LineEdit::_validate_caret_can_draw));
	menu->connect(SCENE_NAME(focus_exited), member_callable(this, &LineEdit::_validate_caret_can_draw));
}

/* Showing the menu. */

// The key that the first event of an action uses, or Key::NONE when the action has none.
Key LineEdit::_get_menu_action_accelerator(const String &in_action_arg) {
	const List<Ref<InputEvent>> *events = InputMap::get_singleton()->action_get_events(in_action_arg);
	if (!events || !events->front()) {
		return Key::NONE;
	}

	const Ref<InputEventKey> event = events->front()->get();
	if (event.is_null()) {
		return Key::NONE;
	}

	// The physical key wins when the event names one.
	if (event->get_physical_keycode() != Key::NONE) {
		return event->get_physical_keycode_with_modifiers();
	}
	return event->get_keycode_with_modifiers();
}

void LineEdit::_update_context_menu() {
	if (!menu) {
		_generate_context_menu();
	}

	const auto show_accelerator = [this](int in_id, const char *in_action) {
		line_edit_menu::set_item_accelerator(menu, in_id, shortcut_keys_enabled ? _get_menu_action_accelerator(in_action) : Key::NONE);
	};

	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_EMOJI_AND_SYMBOL_PICKER)) {
		line_edit_menu::set_item_disabled(menu, MENU_EMOJI_AND_SYMBOL, !editable || !emoji_menu_enabled);
	}

	show_accelerator(MENU_CUT, "ui_cut");
	line_edit_menu::set_item_disabled(menu, MENU_CUT, !editable);
	show_accelerator(MENU_COPY, "ui_copy");
	show_accelerator(MENU_PASTE, "ui_paste");
	line_edit_menu::set_item_disabled(menu, MENU_PASTE, !editable);
	show_accelerator(MENU_SELECT_ALL, "ui_text_select_all");
	line_edit_menu::set_item_disabled(menu, MENU_SELECT_ALL, !selecting_enabled);
	line_edit_menu::set_item_disabled(menu, MENU_CLEAR, !editable);
	show_accelerator(MENU_UNDO, "ui_undo");
	line_edit_menu::set_item_disabled(menu, MENU_UNDO, !editable || !has_undo());
	show_accelerator(MENU_REDO, "ui_redo");
	line_edit_menu::set_item_disabled(menu, MENU_REDO, !editable || !has_redo());

	line_edit_menu::set_item_checked(menu_dir, MENU_DIR_INHERITED, text_direction == TEXT_DIRECTION_INHERITED);
	line_edit_menu::set_item_checked(menu_dir, MENU_DIR_AUTO, text_direction == TEXT_DIRECTION_AUTO);
	line_edit_menu::set_item_checked(menu_dir, MENU_DIR_LTR, text_direction == TEXT_DIRECTION_LTR);
	line_edit_menu::set_item_checked(menu_dir, MENU_DIR_RTL, text_direction == TEXT_DIRECTION_RTL);
	line_edit_menu::set_item_checked(menu, MENU_DISPLAY_UCC, draw_control_chars);
	line_edit_menu::set_item_disabled(menu, MENU_SUBMENU_INSERT_UCC, !editable);
}

void LineEdit::_popup_context_menu(const Point2 &in_screen_position) {
	_update_context_menu();
	menu->set_position(in_screen_position);
	menu->reset_size();
	menu->popup();
}

/* Choosing an item. */

void LineEdit::menu_option(int in_option) {
	const char32_t control_character = line_edit_menu::find_control_character(in_option);
	if (control_character != 0) {
		if (editable) {
			const int previous_length = text.length();
			insert_text_at_caret(String::chr(control_character));
			// Mirror paste and drag: announce the change once per frame.
			_queue_text_changed(text.length() != previous_length);
		}
		return;
	}

	switch (in_option) {
		case MENU_CUT:
			if (editable) {
				cut_text();
			}
			break;
		case MENU_COPY:
			copy_text();
			break;
		case MENU_PASTE:
			if (editable) {
				paste_text();
			}
			break;
		case MENU_CLEAR:
			if (editable) {
				clear();
			}
			break;
		case MENU_SELECT_ALL:
			select_all();
			break;
		case MENU_UNDO:
			if (editable) {
				undo();
			}
			break;
		case MENU_REDO:
			if (editable) {
				redo();
			}
			break;
		case MENU_DIR_INHERITED:
			set_text_direction(TEXT_DIRECTION_INHERITED);
			break;
		case MENU_DIR_AUTO:
			set_text_direction(TEXT_DIRECTION_AUTO);
			break;
		case MENU_DIR_LTR:
			set_text_direction(TEXT_DIRECTION_LTR);
			break;
		case MENU_DIR_RTL:
			set_text_direction(TEXT_DIRECTION_RTL);
			break;
		case MENU_DISPLAY_UCC:
			set_draw_control_chars(!get_draw_control_chars());
			break;
		case MENU_EMOJI_AND_SYMBOL:
			show_emoji_and_symbol_picker();
			break;
		default:
			break;
	}
}
