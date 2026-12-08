/**************************************************************************/
/*  graph_name_list.cpp                                                   */

#include "graph_name_list.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/item_list.h"
#include "scene/ui/line_edit.h"

void GraphNameList::_refresh() {
	list->clear();
	const String filter = search->get_text();
	for (const String &name : names) {
		// An empty text is in no string, so with no search every name shows.
		if (filter.is_empty() || name.containsn(filter)) {
			list->add_item(name);
		}
	}
	if (list->get_item_count() > 0) {
		list->select(0);
	}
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

void GraphNameList::show_names(const PackedStringArray &in_names, const Point2i &in_screen_position, const Callable &in_on_picked) {
	names = in_names;
	on_picked = in_on_picked;
	search->clear();
	_refresh();
	popup(Rect2i(in_screen_position, Size2i(300, 360) * EDSCALE));
	search->grab_focus();
}

GraphNameList::GraphNameList() {
	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	search = heap_new(LineEdit);
	search->set_placeholder(TTR("Search names"));
	search->set_clear_button_enabled(true);
	search->connect(SCENE_NAME(text_changed), member_callable(this, &GraphNameList::_refresh).unbind(1));
	search->connect(SCENE_NAME(text_submitted), member_callable(this, &GraphNameList::_pick_selected).unbind(1));
	column->add_child(search);

	list = heap_new(ItemList);
	list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	list->connect(CACHED_NAME("item_activated"), member_callable(this, &GraphNameList::_pick_selected).unbind(1));
	column->add_child(list);
}
