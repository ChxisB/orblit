/**************************************************************************/
/*  stage_node_cache.cpp                                                  */

#include "editor/scene/stage_node_cache.h"

#include "core/math/math_funcs.h"
#include "editor/editor_node.h"
#include "scene/stage/entity.h"
#include "scene/ui/tree.h"

StageNodeCache::Row *StageNodeCache::add(Entity *in_node_arg, TreeItem *in_item) {
	if (!in_node_arg) {
		return nullptr;
	}

	Row row;
	row.node = in_node_arg;
	row.item = in_item;
	return &rows.insert(in_node_arg, row)->value;
}

StageNodeCache::Row *StageNodeCache::find_live(Entity *in_node_arg) {
	Row *row = in_node_arg ? rows.getptr(in_node_arg) : nullptr;
	return row && row->queued_pass == Row::NOT_QUEUED ? row : nullptr;
}

StageNodeCache::Row *StageNodeCache::revive(Entity *in_node_arg) {
	Row *row = in_node_arg ? rows.getptr(in_node_arg) : nullptr;
	if (!row || row->queued_pass == Row::NOT_QUEUED) {
		return row;
	}

	queued.erase(row);
	row->queued_pass = Row::NOT_QUEUED;
	// The entity may have been renamed while it was out of the stage, and its children with it.
	mark_dirty(in_node_arg);
	mark_children_dirty(in_node_arg);
	return row;
}

TreeItem *StageNodeCache::item_of(Entity *in_node_arg) const {
	const Row *row = rows.getptr(in_node_arg);
	return row ? row->item : nullptr;
}

void StageNodeCache::remove(Entity *in_node_arg, bool in_recursive) {
	if (!in_node_arg) {
		return;
	}

	if (in_node_arg == selected) {
		selected = nullptr;
	}
	if (in_node_arg == pinned_node) {
		pinned_node = nullptr;
		pinned_state = false;
	}
	marked.erase(in_node_arg);

	Row *row = rows.getptr(in_node_arg);
	if (!row) {
		return;
	}
	if (counts_resources) {
		EditorNode::get_singleton()->update_resource_count(in_node_arg, true);
	}
	if (in_recursive) {
		const int child_count = in_node_arg->get_child_count(false);
		for (int i = 0; i < child_count; i++) {
			remove(in_node_arg->get_child(i, false), true);
		}
	}

	if (scene_id == in_node_arg->get_instance_id()) {
		// The root keeps its TreeItem, and the next root takes it over.
		rows.erase(in_node_arg);
		return;
	}
	// The item leaves the Tree control later. See delete_pending().
	row->item->deselect(0);
	row->queued_pass = pass;
	row->index = -1;
	queued.insert(row);
}

void StageNodeCache::mark_dirty(Entity *in_node_arg) {
	for (Entity *node = in_node_arg; node; node = node->get_parent()) {
		if (Row *row = rows.getptr(node)) {
			row->dirty = true;
		}
	}
}

void StageNodeCache::mark_children_dirty(Entity *in_node_arg) {
	if (!in_node_arg) {
		return;
	}

	const int child_count = in_node_arg->get_child_count(false);
	for (int i = 0; i < child_count; i++) {
		Entity *child = in_node_arg->get_child(i, false);
		if (Row *row = rows.getptr(child)) {
			row->dirty = true;
			mark_children_dirty(child);
		}
	}
}

void StageNodeCache::_mark_dirty_if_live(Entity *in_node_arg) {
	if (find_live(in_node_arg)) {
		mark_dirty(in_node_arg);
	}
}

// The player can be a deleted entity, so only a live row is safe to walk up from.
void StageNodeCache::follow_pin(bool in_pinned, Entity *in_player) {
	if (in_pinned != pinned_state) {
		pinned_state = in_pinned;
		_mark_dirty_if_live(in_player);
	}
	if (pinned_node != in_player) {
		_mark_dirty_if_live(in_player);
		_mark_dirty_if_live(pinned_node);
		pinned_node = in_player;
	}
}

void StageNodeCache::reattach(Row &in_row, TreeItem *in_parent) {
	TreeItem *current_parent = in_row.item->get_parent();
	if (!in_parent || in_parent == current_parent) {
		return;
	}

	if (current_parent) {
		current_parent->remove_child(in_row.item);
	}
	in_parent->add_child(in_row.item);
	in_row.detached = false;
	_place(in_row, in_parent, nullptr);
}

void StageNodeCache::place_children(Row &in_row) {
	TreeItem *previous = nullptr;
	const int child_count = in_row.node->get_child_count(false);
	for (int i = 0; i < child_count; i++) {
		Row *child = revive(in_row.node->get_child(i, false));
		if (child) {
			_place(*child, in_row.item, previous);
		}
		previous = child ? child->item : nullptr;
	}
	in_row.has_moved_children = false;
}

// `in_previous` is the item of the sibling before, when the caller knows it. Comparing with it is
// cheaper than asking the item for its index.
void StageNodeCache::_place(Row &in_row, TreeItem *in_parent, TreeItem *in_previous) {
	if (!in_parent) {
		return;
	}

	const int wanted = in_row.node->get_index(false);
	TreeItem *item = in_row.item;
	int appended_at = -1;
	if (item->get_parent() != in_parent) {
		if (TreeItem *old_parent = item->get_parent()) {
			old_parent->remove_child(item);
		}
		in_parent->add_child(item);
		in_row.detached = false;
		appended_at = in_parent->get_child_count() - 1;
		in_row.index = appended_at;
	}
	if (in_row.index == wanted) {
		return;
	}
	in_row.index = wanted;

	if (appended_at >= 0) {
		if (appended_at == wanted) {
			return;
		}
	} else if (in_previous ? item->get_prev() == in_previous : item->get_index() == wanted) {
		return;
	}

	if (wanted == 0) {
		// Another item is there, or this one would already be in place.
		item->move_before(in_parent->get_first_child());
	} else {
		item->move_after(in_previous ? in_previous : in_parent->get_child(CLAMP(wanted - 1, 0, in_parent->get_child_count() - 1)));
	}
}

void StageNodeCache::delete_pending() {
	for (HashSet<Row *>::Iterator E = queued.begin(); E; ++E) {
		Row *row = *E;
		// A move or a type change takes an entity out and puts it straight back, so wait two passes.
		if (Math::abs(row->queued_pass - pass) >= 2) {
			heap_delete(row->item);
			Entity *key = row->node;
			queued.remove(E);
			rows.erase(key);
		} else if (!row->detached) {
			// Items leave the Tree late. A @tool script can delete a selected entity, and the editor
			// then scrolls to its item, which needs a parent. Rapid undo can have detached it already.
			row->item->get_parent()->remove_child(row->item);
			row->detached = true;
		}
	}
	++pass;
}

void StageNodeCache::clear() {
	for (Row *row : queued) {
		if (row->detached) {
			heap_delete(row->item);
		}
	}
	rows.clear();
	queued.clear();
	pinned_node = nullptr;
	pinned_state = false;
}
