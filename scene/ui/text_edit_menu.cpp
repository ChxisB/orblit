/**************************************************************************/
/*  text_edit_menu.cpp                                                    */

#include "core/object/callable_mp.h"
#include "scene/ui/text_edit.h"
#include "systems/display/display_system.h"

namespace {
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

void add_radio_rows(PopupMenu *in_menu, Span<MenuRow> in_rows) {
	for (const MenuRow &row : in_rows) {
		in_menu->add_radio_check_item(row.label, row.id);
	}
}

// The characters that the "Insert Control Character" submenu can put into the text.
struct ControlCharacter {
	int menu_item;
	char32_t code_point;
};

constexpr ControlCharacter CONTROL_CHARACTERS[] = {
	{ TextEdit::MENU_INSERT_LRM, 0x200E },
	{ TextEdit::MENU_INSERT_RLM, 0x200F },
	{ TextEdit::MENU_INSERT_LRE, 0x202A },
	{ TextEdit::MENU_INSERT_RLE, 0x202B },
	{ TextEdit::MENU_INSERT_LRO, 0x202D },
	{ TextEdit::MENU_INSERT_RLO, 0x202E },
	{ TextEdit::MENU_INSERT_PDF, 0x202C },
	{ TextEdit::MENU_INSERT_ALM, 0x061C },
	{ TextEdit::MENU_INSERT_LRI, 0x2066 },
	{ TextEdit::MENU_INSERT_RLI, 0x2067 },
	{ TextEdit::MENU_INSERT_FSI, 0x2068 },
	{ TextEdit::MENU_INSERT_PDI, 0x2069 },
	{ TextEdit::MENU_INSERT_ZWJ, 0x200D },
	{ TextEdit::MENU_INSERT_ZWNJ, 0x200C },
	{ TextEdit::MENU_INSERT_WJ, 0x2060 },
	{ TextEdit::MENU_INSERT_SHY, 0x00AD },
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

// The menus are shared between editors that may not have every item, so a missing id is skipped.
void set_menu_item_disabled(PopupMenu *in_menu, int in_id, bool in_disabled) {
	const int index = in_menu->get_item_index(in_id);
	if (index >= 0) {
		in_menu->set_item_disabled(index, in_disabled);
	}
}

void set_menu_item_checked(PopupMenu *in_menu, int in_id, bool in_checked) {
	const int index = in_menu->get_item_index(in_id);
	if (index >= 0) {
		in_menu->set_item_checked(index, in_checked);
	}
}
} // namespace

PopupMenu *TextEdit::get_menu() const {
	if (!menu) {
		const_cast<TextEdit *>(this)->_generate_context_menu();
	}
	return menu;
}

bool TextEdit::is_menu_visible() const {
	return menu && menu->is_visible();
}

void TextEdit::menu_option(int in_option) {
	const char32_t control_character = find_control_character(in_option);
	if (control_character != 0) {
		if (editable) {
			insert_text_at_caret(String::chr(control_character));
		}
		return;
	}

	switch (in_option) {
		case MENU_CUT:
			cut();
			break;
		case MENU_COPY:
			copy();
			break;
		case MENU_PASTE:
			paste();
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
			undo();
			break;
		case MENU_REDO:
			redo();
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
	}
}

void TextEdit::_generate_context_menu() {
	menu = heap_new(PopupMenu);
	add_child(menu, false, INTERNAL_MODE_FRONT);

	menu_dir = heap_new(PopupMenu);
	_fill_text_direction_menu();
	menu_ctl = heap_new(PopupMenu);
	_fill_control_character_menu();
	_fill_main_menu();

	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &TextEdit::menu_option));
	menu_dir->connect(SCENE_NAME(id_pressed), member_callable(this, &TextEdit::menu_option));
	menu_ctl->connect(SCENE_NAME(id_pressed), member_callable(this, &TextEdit::menu_option));
}

void TextEdit::_fill_text_direction_menu() {
	const MenuRow directions[] = {
		{ MENU_DIR_INHERITED, ETR("Same as Layout Direction") },
		{ MENU_DIR_AUTO, ETR("Auto-Detect Direction") },
		{ MENU_DIR_LTR, ETR("Left-to-Right") },
		{ MENU_DIR_RTL, ETR("Right-to-Left") },
	};
	add_radio_rows(menu_dir, directions);
}

void TextEdit::_fill_control_character_menu() {
	// The groups are marks and embeddings, isolates, and joiners.
	const MenuRow marks_and_embeddings[] = {
		{ MENU_INSERT_LRM, ETR("Left-to-Right Mark (LRM)") },
		{ MENU_INSERT_RLM, ETR("Right-to-Left Mark (RLM)") },
		{ MENU_INSERT_LRE, ETR("Start of Left-to-Right Embedding (LRE)") },
		{ MENU_INSERT_RLE, ETR("Start of Right-to-Left Embedding (RLE)") },
		{ MENU_INSERT_LRO, ETR("Start of Left-to-Right Override (LRO)") },
		{ MENU_INSERT_RLO, ETR("Start of Right-to-Left Override (RLO)") },
		{ MENU_INSERT_PDF, ETR("Pop Direction Formatting (PDF)") },
	};
	const MenuRow isolates[] = {
		{ MENU_INSERT_ALM, ETR("Arabic Letter Mark (ALM)") },
		{ MENU_INSERT_LRI, ETR("Left-to-Right Isolate (LRI)") },
		{ MENU_INSERT_RLI, ETR("Right-to-Left Isolate (RLI)") },
		{ MENU_INSERT_FSI, ETR("First Strong Isolate (FSI)") },
		{ MENU_INSERT_PDI, ETR("Pop Direction Isolate (PDI)") },
	};
	const MenuRow joiners[] = {
		{ MENU_INSERT_ZWJ, ETR("Zero-Width Joiner (ZWJ)") },
		{ MENU_INSERT_ZWNJ, ETR("Zero-Width Non-Joiner (ZWNJ)") },
		{ MENU_INSERT_WJ, ETR("Word Joiner (WJ)") },
		{ MENU_INSERT_SHY, ETR("Soft Hyphen (SHY)") },
	};
	add_item_rows(menu_ctl, marks_and_embeddings);
	menu_ctl->add_separator();
	add_item_rows(menu_ctl, isolates);
	menu_ctl->add_separator();
	add_item_rows(menu_ctl, joiners);
}

void TextEdit::_fill_main_menu() {
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_EMOJI_AND_SYMBOL_PICKER)) {
		menu->add_item(ETR("Emoji & Symbols"), MENU_EMOJI_AND_SYMBOL);
		menu->add_separator();
	}

	const MenuRow clipboard[] = {
		{ MENU_CUT, ETR("Cut") },
		{ MENU_COPY, ETR("Copy") },
		{ MENU_PASTE, ETR("Paste") },
	};
	const MenuRow selection[] = {
		{ MENU_SELECT_ALL, ETR("Select All") },
		{ MENU_CLEAR, ETR("Clear") },
	};
	const MenuRow history[] = {
		{ MENU_UNDO, ETR("Undo") },
		{ MENU_REDO, ETR("Redo") },
	};
	add_item_rows(menu, clipboard);
	menu->add_separator();
	add_item_rows(menu, selection);
	menu->add_separator();
	add_item_rows(menu, history);
	menu->add_separator();
	menu->add_submenu_entity_item(ETR("Text Writing Direction"), menu_dir, MENU_SUBMENU_TEXT_DIR);
	menu->add_separator();
	menu->add_check_item(ETR("Display Control Characters"), MENU_DISPLAY_UCC);
	menu->add_submenu_entity_item(ETR("Insert Control Character"), menu_ctl, MENU_SUBMENU_INSERT_UCC);
}

void TextEdit::_update_context_menu() {
	if (!menu) {
		_generate_context_menu();
	}

	// Shortcuts show only while the editor handles them itself.
	_set_menu_item_shortcut(MENU_CUT, "ui_cut");
	_set_menu_item_shortcut(MENU_COPY, "ui_copy");
	_set_menu_item_shortcut(MENU_PASTE, "ui_paste");
	_set_menu_item_shortcut(MENU_SELECT_ALL, "ui_text_select_all");
	_set_menu_item_shortcut(MENU_UNDO, "ui_undo");
	_set_menu_item_shortcut(MENU_REDO, "ui_redo");

	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_EMOJI_AND_SYMBOL_PICKER)) {
		set_menu_item_disabled(menu, MENU_EMOJI_AND_SYMBOL, !editable || !emoji_menu_enabled);
	}
	set_menu_item_disabled(menu, MENU_CUT, !editable);
	set_menu_item_disabled(menu, MENU_PASTE, !editable);
	set_menu_item_disabled(menu, MENU_SELECT_ALL, !selecting_enabled);
	set_menu_item_disabled(menu, MENU_CLEAR, !editable);
	set_menu_item_disabled(menu, MENU_UNDO, !editable || !has_undo());
	set_menu_item_disabled(menu, MENU_REDO, !editable || !has_redo());
	set_menu_item_disabled(menu, MENU_SUBMENU_INSERT_UCC, !editable);

	_update_text_direction_checks();
	set_menu_item_checked(menu, MENU_DISPLAY_UCC, draw_control_chars);
}

void TextEdit::_set_menu_item_shortcut(int in_id, const char *action_name) {
	const int index = menu->get_item_index(in_id);
	if (index >= 0) {
		menu->set_item_accelerator(index, shortcut_keys_enabled ? _get_menu_action_accelerator(action_name) : Key::NONE);
	}
}

void TextEdit::_update_text_direction_checks() {
	if (!menu_dir) {
		return;
	}
	set_menu_item_checked(menu_dir, MENU_DIR_INHERITED, text_direction == TEXT_DIRECTION_INHERITED);
	set_menu_item_checked(menu_dir, MENU_DIR_AUTO, text_direction == TEXT_DIRECTION_AUTO);
	set_menu_item_checked(menu_dir, MENU_DIR_LTR, text_direction == TEXT_DIRECTION_LTR);
	set_menu_item_checked(menu_dir, MENU_DIR_RTL, text_direction == TEXT_DIRECTION_RTL);
}
