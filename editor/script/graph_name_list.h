/**************************************************************************/
/*  graph_name_list.h                                                     */

#pragma once

#include "core/variant/callable.h"
#include "scene/ui/dialogs.h"

class EditorHelpBit;
class FilterLineEdit;
class ItemList;

// A window that searches a list of names. A pick goes to the callback given with the names. A list of
// types or classes shows their icons, and under the list what the class reference says of the one picked out.
class GraphNameList final : public ConfirmationDialog {
	ORBLIT_CLASS(GraphNameList, ConfirmationDialog);

	PackedStringArray names;
	Callable on_picked;
	// The name the list opens on, so its help shows before a search.
	String current;
	bool documented = false;
	FilterLineEdit *search = nullptr;
	ItemList *list = nullptr;
	EditorHelpBit *help = nullptr;

	void _open(const String &in_title, const PackedStringArray &in_names, const Callable &in_on_picked);
	void _refresh();
	void _show_help();
	void _scroll_to_selected();
	void _pick_selected();

protected:
	void ok_pressed() override;

public:
	void show_names(const String &in_title, const PackedStringArray &in_names, const Callable &in_on_picked);
	void show_classes(const String &in_title, const PackedStringArray &in_names, const String &in_current, const Callable &in_on_picked);

	GraphNameList();
};
