/**************************************************************************/
/*  graph_name_list.cpp                                                   */

#include "graph_name_list.h"

#include "core/object/callable_mp.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/box_container.h"
#include "scene/ui/item_list.h"

void GraphNameList::_refresh() {
	list->clear();
	const String filter = search->get_text();
	int selected = 0;
	for (const String &name : names) {
		// An empty text is in no string, so with no search every name shows.
		if (!filter.is_empty() && !name.containsn(filter)) {
			continue;
		}
		Ref<Texture2D> icon;
		if (documented) {
			icon = get_editor_theme_icon(has_theme_icon(name, EditorStringName(EditorIcons)) ? StringName(name) : SNAME("Object"));
		}
		if (name == current) {
			selected = list->get_item_count();
		}
		list->add_item(name, icon);
	}
	if (list->get_item_count() > 0) {
		list->select(selected);
		_scroll_to_selected();
	}
	get_ok_button()->set_disabled(list->get_item_count() == 0);
	_show_help();
}

// The class reference loads with the editor, so a list shown before it has loaded has no help to give.
void GraphNameList::_show_help() {
	if (!documented || !EditorHelp::get_doc_data()) {
		return;
	}
	const Vector<int> selected = list->get_selected_items();
	if (selected.is_empty()) {
		help->set_custom_text(String(), String(), TTR("Nothing matches the search."));
		return;
	}
	help->parse_symbol("class|" + list->get_item_text(selected[0]) + "|");
}

// From the top, the selection is scrolled only as far as it must go, so the names above it stay in view.
// The list first draws before the window has its size, so this runs again on each resize.
void GraphNameList::_scroll_to_selected() {
	list->get_v_scroll_bar()->set_value(0);
	list->ensure_current_is_visible();
}

void GraphNameList::_pick_selected() {
	const Vector<int> selected = list->get_selected_items();
	if (selected.is_empty()) {
		return;
	}
	const String name = list->get_item_text(selected[0]);
	hide();
	on_picked.call(name);
}

// The class is not registered, so it cannot connect to its own confirmed signal by name.
void GraphNameList::ok_pressed() {
	_pick_selected();
}

void GraphNameList::_open(const String &p_title, const PackedStringArray &p_names, const Callable &p_on_picked) {
	names = p_names;
	on_picked = p_on_picked;
	set_title(p_title);
	help->set_visible(documented);
	search->clear();
	_refresh();
	// The window keeps inside the screen however long the list is, and the list scrolls.
	popup_centered_clamped(Size2(440, 560) * EDSCALE, 0.8);
	search->grab_focus();
}

void GraphNameList::show_names(const String &p_title, const PackedStringArray &p_names, const Callable &p_on_picked) {
	documented = false;
	current = String();
	_open(p_title, p_names, p_on_picked);
}

void GraphNameList::show_classes(const String &p_title, const PackedStringArray &p_names, const String &p_current, const Callable &p_on_picked) {
	documented = true;
	current = p_current;
	_open(p_title, p_names, p_on_picked);
}

GraphNameList::GraphNameList() {
	set_ok_button_text(TTR("Pick"));

	VBoxContainer *column = memnew(VBoxContainer);
	add_child(column);

	search = memnew(FilterLineEdit);
	search->set_placeholder(TTR("Search"));
	search->connect(SceneStringName(text_changed), callable_mp(this, &GraphNameList::_refresh).unbind(1));
	search->connect(SceneStringName(text_submitted), callable_mp(this, &GraphNameList::_pick_selected).unbind(1));
	column->add_child(search);

	list = memnew(ItemList);
	list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	list->connect(SNAME("item_activated"), callable_mp(this, &GraphNameList::_pick_selected).unbind(1));
	list->connect(SceneStringName(item_selected), callable_mp(this, &GraphNameList::_show_help).unbind(1));
	list->connect(SceneStringName(resized), callable_mp(this, &GraphNameList::_scroll_to_selected));
	column->add_child(list);
	search->set_forward_control(list);

	help = memnew(EditorHelpBit);
	help->set_content_height_limits(80 * EDSCALE, 80 * EDSCALE);
	column->add_child(help);
}
