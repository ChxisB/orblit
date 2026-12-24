/**************************************************************************/
/*  stage_node_cache.h                                                    */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/object/object_id.h"

class Entity;
class TreeItem;

// The rows of the scene tree, one for each entity that has been shown. A row outlives its entity by
// a pass or two, so a move or a type change gets the same TreeItem back.
class StageNodeCache final {
public:
	struct Row {
		static constexpr uint16_t NOT_QUEUED = UINT16_MAX;

		Entity *node = nullptr;
		TreeItem *item = nullptr;
		int index = -1; // Where the entity last sat among its siblings.
		bool dirty = true;
		bool has_moved_children = false;
		bool detached = false; // Out of the Tree control, so the cache has to free the item.
		uint16_t queued_pass = NOT_QUEUED; // Wider than the pass counter, so no pass can equal it.
		bool can_run = false;
	};

	ObjectID scene_id;
	bool force_update = false;
	bool counts_resources = false; // Only the dock keeps the resource counts.

	StageNodeCache(Entity *&r_selected, HashSet<Entity *> &r_marked) :
			selected(r_selected), marked(r_marked) {}
	~StageNodeCache() { clear(); }
	// The cache owns the detached items, so a copy would free them twice.
	StageNodeCache(const StageNodeCache &) = delete;
	StageNodeCache &operator=(const StageNodeCache &) = delete;

	// Null for a null entity.
	Row *add(Entity *in_node_arg, TreeItem *in_item);
	// Null when the entity has no row, or only one that waits to be freed.
	[[nodiscard]] Row *find_live(Entity *in_node_arg);
	// Takes the row back from the queue if it waits there. It answers with the row too, so callers
	// look it up once.
	Row *revive(Entity *in_node_arg);
	// Queued rows count, so this finds the item of an entity that is on its way out.
	[[nodiscard]] TreeItem *item_of(Entity *in_node_arg) const;

	void remove(Entity *in_node_arg, bool in_recursive = false);
	// The entity and every parent of it.
	void mark_dirty(Entity *in_node_arg);
	// Every descendant that is reachable through rows.
	void mark_children_dirty(Entity *in_node_arg);
	// Redraws the rows that gain or lose the pinned mark of the animation player.
	void follow_pin(bool in_pinned, Entity *in_player);

	// Follows a parent row that was built again, which happens on a type change.
	void reattach(Row &in_row, TreeItem *in_parent);
	// Puts the child items back in the order of the entities.
	void place_children(Row &in_row);

	// Ends a pass. Frees the rows that stayed queued and detaches the rest.
	void delete_pending();
	// Call this after Tree::clear(), which frees every item still attached.
	void clear();

private:
	Entity *&selected;
	HashSet<Entity *> &marked;

	HashMap<Entity *, Row> rows; // A row never moves, so `queued` can point at it.
	HashSet<Row *> queued;
	Entity *pinned_node = nullptr;
	bool pinned_state = false;
	uint8_t pass = 0;

	void _place(Row &in_row, TreeItem *in_parent, TreeItem *in_previous);
	void _mark_dirty_if_live(Entity *in_node_arg);
};
