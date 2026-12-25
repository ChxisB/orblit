/**************************************************************************/
/*  stage_editor_filter.cpp                                               */

#include "core/object/callable_mp.h"
#include "editor/editor_data.h"
#include "editor/editor_string_names.h"
#include "editor/scene/stage_editor.h"
#include "editor/scene/stage_rules.h"
#include "scene/stage/entity.h"

void StageEditor::_update_filter(bool in_scroll_to_selected) {
	filter_term_warning.clear();
	TreeItem *root = tree->get_root();
	if (root) {
		TreeItem *last_selected = nullptr;
		_filter_item(root, in_scroll_to_selected, last_selected);
		if (in_scroll_to_selected && last_selected) {
			// The first match scrolls into view from its own row. The last one then frames them all.
			member_callable(this, &StageEditor::_tree_scroll_to_item).call_deferred(last_selected->get_instance_id(), false);
		}
	}
	emit_signal(CACHED_NAME("rows_changed"));
}

// Answers whether the row stays visible where it is, which keeps its parent.
bool StageEditor::_filter_item(TreeItem *in_item, bool in_scroll_to_selected, TreeItem *&out_last_selected) {
	const bool is_root = in_item == tree->get_root();
	const bool keep = _item_matches_terms(in_item, filter.to_lower().split_spaces());
	bool selectable = keep;
	if (keep) {
		Entity *node = _get_node(in_item->get_metadata(0));
		_restore_hidden_children(node, in_item);
		if (!valid_types.is_empty()) {
			selectable = _is_allowed_type(node);
		}
	}

	bool keep_for_children = false;
	for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
		// Only the first child that is kept gets to scroll.
		keep_for_children = _filter_item(child, in_scroll_to_selected && !keep_for_children, out_last_selected) || keep_for_children;
	}

	if (!is_root) {
		in_item->set_visible(keep_for_children || (show_all_nodes ? keep : selectable));
	}

	if (selectable) {
		_show_as_match(in_item);
	} else if (keep_for_children) {
		// The row only leads to matches. It shows grayed out, or its children move up.
		in_item->set_visible(!hide_filtered_out_parents || is_root);
		if (!in_item->is_visible()) {
			_hoist_out_of_filtered(in_item);
			return false;
		}
		_grey_out_filtered(in_item);
	}

	if (is_root) {
		tree->set_hide_root(hide_filtered_out_parents && !selectable);
		if (tree->is_root_hidden()) {
			in_item->set_collapsed(false);
		}
	}

	if (selectable) {
		_note_selected_match(in_item, in_scroll_to_selected, out_last_selected);
	}
	return in_item->is_visible();
}

bool StageEditor::_item_matches_terms(TreeItem *in_item, const PackedStringArray &in_terms) {
	for (const String &term : in_terms) {
		const stage_rules::FilterTerm parsed = stage_rules::parse_filter_term(term);
		bool matches = true;
		if (parsed.parameter.is_empty()) {
			matches = in_item->get_text(0).to_lower().contains(term);
		} else if (parsed.parameter == "type" || parsed.parameter == "t") {
			matches = stage_rules::matches_class_term(_get_node(in_item->get_metadata(0)), parsed.argument);
		} else if (parsed.parameter == "group" || parsed.parameter == "g") {
			matches = stage_rules::matches_group_term(_get_node(in_item->get_metadata(0)), parsed.argument);
		} else if (filter_term_warning.is_empty()) {
			filter_term_warning = vformat(TTR("\"%s\" is not a known filter."), parsed.parameter);
		}
		if (!matches) {
			return false;
		}
	}
	return true;
}

// Rows that moved up while this one was hidden go back under it before it shows again.
void StageEditor::_restore_hidden_children(Entity *in_node_arg, TreeItem *in_item) {
	const bool hidden_root = in_item == tree->get_root() && tree->is_root_hidden();
	if (in_item->is_visible() && !hidden_root) {
		return;
	}

	const StageNodeCache::Row *row = cache.find_live(in_node_arg);
	if (row && row->has_moved_children) {
		_update_node_subtree(row->node, nullptr, true);
	}
}

// The children of a hidden row move up to the nearest ancestor that can be picked, or to the root.
void StageEditor::_hoist_out_of_filtered(TreeItem *in_item) {
	TreeItem *below = in_item;
	TreeItem *above = in_item->get_parent();
	while (above && above != tree->get_root() && !(above->is_selectable(0) && above->is_visible())) {
		below = above;
		above = above->get_parent();
	}
	if (above) {
		_move_items_up(in_item, above, below);
	}
}

void StageEditor::_move_items_up(TreeItem *in_from, TreeItem *in_to, TreeItem *in_after) {
	TreeItem *previous = in_after;
	for (const Variant &child : in_from->get_children()) {
		TreeItem *moved = Object::cast_to<TreeItem>(child);
		const bool was_selected = moved->is_selected(0);
		in_from->remove_child(moved);
		in_to->add_child(moved);
		moved->move_after(previous);
		previous = moved;
		if (was_selected) {
			moved->select(0);
		}

		StageNodeCache::Row *row = cache.find_live(_get_node(in_from->get_metadata(0)));
		if (row) {
			row->has_moved_children = true;
		}
	}
}

void StageEditor::_grey_out_filtered(TreeItem *in_item) {
	in_item->set_custom_color(0, _editor_color(CACHED_NAME("font_disabled_color")));
	in_item->set_selectable(0, false);
}

// Greying out replaced the color of the row, so it comes back from the copy in the metadata.
void StageEditor::_show_as_match(TreeItem *in_item) {
	const Color own = in_item->get_meta(CACHED_NAME("custom_color"), Color(0, 0, 0, 0));
	if (own == Color(0, 0, 0, 0)) {
		in_item->clear_custom_color(0);
	} else {
		in_item->set_custom_color(0, own);
	}
	in_item->set_selectable(0, true);
}

void StageEditor::_note_selected_match(TreeItem *in_item, bool in_scroll_to_selected, TreeItem *&out_last_selected) {
	if (!editor_selection) {
		return;
	}
	Entity *node = _get_node(in_item->get_metadata(0));
	if (!node || !editor_selection->is_selected(node)) {
		return;
	}

	if (in_scroll_to_selected) {
		// Deferred, because the root may only just have changed visibility.
		member_callable(this, &StageEditor::_tree_scroll_to_item).call_deferred(in_item->get_instance_id(), false);
	} else {
		out_last_selected = in_item;
	}
}
