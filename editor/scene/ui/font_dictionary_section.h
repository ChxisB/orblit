/**************************************************************************/
/*  font_dictionary_section.h                                             */

#pragma once

#include "editor/inspector/editor_inspector.h"

class MarginContainer;
class VBoxContainer;

// The fold out part that the three editors of a font's dictionaries share: a
// button, and while it is pressed, one page of rows below it. The nodes belong
// to the stage tree under the owner.
class FontDictionarySection {
	Button *button = nullptr;
	MarginContainer *panel = nullptr;
	VBoxContainer *rows = nullptr;
	EditorPaginator *paginator = nullptr;
	int page_length = 20;
	int page_index = 0;
	int page_rows = 0;
	bool rebuilding = false;

	void _build_panel(EditorProperty *in_owner, const Callable &in_on_page);

public:
	// Call once, from the constructor of the owner.
	void add_button(EditorProperty *in_owner, const Callable &in_on_pressed);
	void set_title(const String &in_title);
	void show_fold(bool in_unfolded);
	// Records the button in the inspector. A value that is not there yet starts as an empty dictionary.
	void apply_fold(EditorProperty *in_owner);

	// A rebuild empties the rows and points the page bar at `in_count` entries.
	// Every page lists from the first entry: only the number of rows follows the page.
	void begin_rows(EditorProperty *in_owner, int in_count, const Callable &in_on_page);
	[[nodiscard]] int row_count() const { return page_rows; }
	void add(Control *in_row);
	// Adds a row with a button that calls `in_on_remove` with the button and `in_key`.
	void add_removable(EditorProperty *in_row, const Ref<Texture2D> &in_icon, const Callable &in_on_remove, const Variant &in_key);
	void end_rows() { rebuilding = false; }
	void close(EditorProperty *in_owner);

	// The page bar also reports the changes that a rebuild makes to it.
	[[nodiscard]] bool is_rebuilding() const { return rebuilding; }
	void set_page(int in_page) { page_index = in_page; }
};

// What the title, tooltip and signals of one row are.
struct FontRow {
	String label;
	String tooltip;
	Callable on_changed;
	Callable on_object_selected;
};

void setup_font_row(EditorProperty *in_row, const FontRow &in_text);
void popup_menu_below(Control *in_owner, PopupMenu *in_menu);

// Stores an edit of a font dictionary. The stand-in then holds a copy, so that
// the value undo recorded stays as it was.
template <typename T>
void commit_font_dictionary(EditorProperty *in_owner, T *in_object, const Dictionary &in_dict, bool in_changing) {
	in_owner->emit_changed(in_owner->get_edited_property(), in_dict, "", in_changing);
	in_object->set_dict(in_dict.duplicate());
}
