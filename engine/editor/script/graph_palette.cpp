/**************************************************************************/
/*  graph_palette.cpp                                                     */

#include "graph_palette.h"

#include "core/containers/hash_map.h"
#include "core/io/json.h"
#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/tree.h"

void GraphPalette::_refresh() {
	tree->clear();
	TreeItem *root = tree->create_item();
	const String json = script->call("find_steps", search->get_text(), filter.side, filter.type, filter.sort);
	entries = JSON::parse_string(json);

	HashMap<String, TreeItem *> groups;
	for (int i = 0; i < MIN(entries.size(), MAX_SHOWN); i++) {
		const Dictionary entry = entries[i];
		const String group = entry["group"];
		if (!groups.has(group)) {
			TreeItem *heading = tree->create_item(root);
			heading->set_text(0, group);
			heading->set_selectable(0, false);
			groups[group] = heading;
		}
		TreeItem *item = tree->create_item(groups[group]);
		item->set_text(0, entry["label"]);
		item->set_metadata(0, i);
	}
	if (TreeItem *first_group = root->get_first_child()) {
		first_group->get_first_child()->select(0);
	}
}

void GraphPalette::_pick_selected() {
	const TreeItem *item = tree->get_selected();
	if (!item || item->get_metadata(0).get_type() != Variant::INT) {
		return;
	}
	const Dictionary entry = entries[int(item->get_metadata(0))];
	hide();
	on_picked.call(entry);
}

void GraphPalette::show_for(const Ref<Resource> &p_script, const GraphPaletteFilter &p_filter, const Point2i &p_screen_position) {
	script = p_script;
	filter = p_filter;
	search->clear();
	_refresh();
	popup(Rect2i(p_screen_position, Size2i(360, 420) * EDSCALE));
	search->grab_focus();
}

GraphPalette::GraphPalette(const Callable &p_on_picked) {
	on_picked = p_on_picked;

	VBoxContainer *column = memnew(VBoxContainer);
	add_child(column);

	search = memnew(LineEdit);
	search->set_placeholder(TTR("Search steps"));
	search->set_clear_button_enabled(true);
	search->connect(SceneStringName(text_changed), callable_mp(this, &GraphPalette::_refresh).unbind(1));
	search->connect(SceneStringName(text_submitted), callable_mp(this, &GraphPalette::_pick_selected).unbind(1));
	column->add_child(search);

	tree = memnew(Tree);
	tree->set_hide_root(true);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->connect(SNAME("item_activated"), callable_mp(this, &GraphPalette::_pick_selected));
	column->add_child(tree);
}
