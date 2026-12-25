/**************************************************************************/
/*  stage_editor_sync.cpp                                                 */

// Keeps the rows in step with the edited scene.

#include "core/object/callable_mp.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/stage_editor.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"
#include "scene/stage/timer.h"

namespace {

// True for the scene root and everything below it.
bool _stage_is_in_scene(const Entity *in_scene, const Entity *in_node) {
	return in_scene && (in_node == in_scene || in_scene->is_ancestor_of(in_node));
}

// True for an entity that came from the scene which this one inherits.
bool _stage_is_inherited(const Entity *in_scene, const Entity *in_node) {
	if (in_node == in_scene) {
		return false;
	}
	const Ref<SceneState> base = in_scene->get_scene_inherited_state();
	return base.is_valid() && base->find_node_by_path(in_scene->get_path_to(in_node)) >= 0;
}

} // namespace

void StageEditor::_update_tree(bool in_scroll_to_selected) {
	if (!is_inside_stage()) {
		tree_dirty = false;
		return;
	}

	_adopt_scene(get_scene_node());

	// Left for later while nobody looks, or while a name is being typed.
	if ((!update_when_invisible && !is_visible_in_stage()) || tree->is_editing()) {
		return;
	}

	_rebuild_rows();

	if (!filter.strip_edges().is_empty() || !show_all_nodes) {
		_update_filter(in_scroll_to_selected);
	} else {
		emit_signal(CACHED_NAME("rows_changed"));
	}
}

// Rows of another scene mean nothing here, so a tab switch starts over.
void StageEditor::_adopt_scene(Entity *in_scene) {
	const ObjectID scene_id = in_scene ? in_scene->get_instance_id() : ObjectID();
	if (cache.scene_id == scene_id) {
		return;
	}
	_reset();
	marked.clear();
	cache.scene_id = scene_id;
	cache.force_update = true;
}

void StageEditor::_rebuild_rows() {
	updating_tree = true;
	last_hash = hash_djb2_one_64(0);

	if (cache.scene_id.is_valid()) {
		AnimationPlayerEditor *animation = AnimationPlayerEditor::get_singleton();
		cache.follow_pin(animation->is_pinned(), animation->get_editing_node());
		_update_node_subtree(get_scene_node(), nullptr, cache.force_update);
		_compute_hash(get_scene_node(), last_hash);
		cache.delete_pending();
	}

	updating_tree = false;
	tree_dirty = false;
	cache.force_update = false;
}

void StageEditor::_update_node_subtree(Entity *in_node_arg, TreeItem *in_parent, bool in_force) {
	if (!in_node_arg) {
		return;
	}

	// An entity can make children that it owns by hand, and the editor must not know about those.
	// Those of an instance show only while the instance is open for editing.
	Entity *scene = get_scene_node();
	Entity *owner = in_node_arg->get_owner();
	const bool foreign = !display_foreign && owner != scene && in_node_arg != scene;
	if (foreign && !((show_enabled_subscene || can_open_instance) && owner && scene->is_editable_instance(owner))) {
		cache.remove(in_node_arg, true);
		return;
	}
	const bool part_of_subscene = foreign || _stage_is_inherited(scene, in_node_arg);

	bool is_new = false;
	StageNodeCache::Row *row = _obtain_row(in_node_arg, in_parent, is_new);
	if (!in_force && !row->dirty) {
		return;
	}

	if (is_scene_tree_dock) {
		EditorNode::get_singleton()->update_resource_count(in_node_arg);
	}
	TreeItem *item = row->item;
	_update_node(in_node_arg, item, part_of_subscene);
	row->dirty = false;
	row->can_run = is_scene_tree_dock && in_node_arg->can_run();

	// Children of a new row have never been drawn.
	for (int i = 0; i < in_node_arg->get_child_count(false); i++) {
		_update_node_subtree(in_node_arg->get_child(i, false), item, in_force || is_new);
	}

	_grey_out_if_not_allowed(in_node_arg, item);
}

StageNodeCache::Row *StageEditor::_obtain_row(Entity *in_node_arg, TreeItem *in_parent, bool &r_is_new) {
	r_is_new = false;
	if (StageNodeCache::Row *row = cache.revive(in_node_arg)) {
		// A parent that changed its type has a new item.
		cache.reattach(*row, in_parent);
		if (row->has_moved_children) {
			cache.place_children(*row);
		}
		return row;
	}

	r_is_new = true;
	TreeItem *item = nullptr;
	int index = 0;
	if (in_parent) {
		index = in_node_arg->get_index(false);
		item = tree->create_item(in_parent, index);
	} else {
		// A new scene root takes over the item of the one before it.
		item = tree->get_root() ? tree->get_root() : tree->create_item(nullptr);
	}

	StageNodeCache::Row *row = cache.add(in_node_arg, item);
	row->index = index;
	return row;
}

void StageEditor::_grey_out_if_not_allowed(Entity *in_node_arg, TreeItem *in_item) {
	if (valid_types.is_empty() || _is_allowed_type(in_node_arg)) {
		return;
	}
	_set_item_custom_color(in_item, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	in_item->set_selectable(0, false);
	in_item->deselect(0);
	if (selected == in_node_arg) {
		selected = nullptr;
	}
}

// Rows carry the path of their entity, which a rename changes for the whole branch.
void StageEditor::_update_node_path(Entity *in_node_arg) {
	if (!in_node_arg) {
		return;
	}
	const StageNodeCache::Row *row = cache.revive(in_node_arg);
	if (!row) {
		return;
	}
	row->item->set_metadata(0, _get_node_path(in_node_arg));

	const int child_count = in_node_arg->get_child_count(false);
	for (int i = 0; i < child_count; i++) {
		_update_node_path(in_node_arg->get_child(i, false));
	}
}

// Many changes in one frame make one update.
void StageEditor::_update_if_clean() {
	if (tree_dirty) {
		return;
	}
	member_callable(this, &StageEditor::_update_tree).call_deferred(false);
	tree_dirty = true;
}

// Covers which entities there are and their order.
void StageEditor::_compute_hash(Entity *in_node_arg, uint64_t &hash) {
	hash = hash_djb2_one_64((ptrdiff_t)in_node_arg, hash);
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_compute_hash(in_node_arg->get_child(i), hash);
	}
}

void StageEditor::_reset() {
	// A waiting tooltip update holds an item that is about to go.
	update_node_tooltip_delay->stop();
	tree->clear();
	cache.clear();
}

void StageEditor::_test_update_tree() {
	pending_test_update = false;
	if (!is_inside_stage() || tree_dirty) {
		return;
	}

	uint64_t hash = hash_djb2_one_64(0);
	if (get_scene_node()) {
		_compute_hash(get_scene_node(), hash);
	}
	if (hash != last_hash) {
		_update_if_clean();
	}
}

// The stage says often that it changed, so the hash is compared once per frame at most.
void StageEditor::_stage_changed() {
	if (EditorNode::get_singleton()->is_exiting() || pending_test_update || tree_dirty) {
		return;
	}
	member_callable(this, &StageEditor::_test_update_tree).call_deferred();
	pending_test_update = true;
}

void StageEditor::_stage_run_mode_changed() {
	member_callable(this, &StageEditor::_update_tree).call_deferred(false);
	tree_dirty = true;
}

void StageEditor::_node_child_order_changed(Entity *in_node_arg) {
	// An entity that is queued for removal keeps its children as they were.
	if (StageNodeCache::Row *row = cache.find_live(in_node_arg)) {
		cache.mark_dirty(in_node_arg);
		row->has_moved_children = true;
	}
	_update_if_clean();
}

void StageEditor::_node_editor_state_changed(Entity *in_node_arg) {
	cache.mark_dirty(in_node_arg);
	const StageNodeCache::Row *row = cache.find_live(in_node_arg);
	// The children change their process mode along with it.
	if (row && in_node_arg->is_inside_stage() && in_node_arg->can_run() != row->can_run) {
		cache.mark_children_dirty(in_node_arg);
	}
	_update_if_clean();
}

void StageEditor::_node_script_changed(Entity *in_node_arg) {
	// The signal stays connected across tab switches, so the entity may belong to another tab.
	if (cache.find_live(in_node_arg)) {
		cache.mark_dirty(in_node_arg);
		_update_if_clean();
	}
}

void StageEditor::_node_added(Entity *in_node_arg) {
	if (_stage_is_in_scene(get_scene_node(), in_node_arg)) {
		cache.mark_dirty(in_node_arg);
		_update_if_clean();
	}
}

void StageEditor::_node_removed(Entity *in_node_arg) {
	// The rows are thrown away on exit and on a tab switch, so there is nothing to track.
	if (EditorNode::get_singleton()->is_exiting() || EditorNode::get_singleton()->is_changing_scene()) {
		return;
	}
	if (_stage_is_in_scene(get_scene_node(), in_node_arg)) {
		cache.remove(in_node_arg);
		_update_if_clean();
	}
}

void StageEditor::_node_renamed(Entity *in_node_arg) {
	if (!_stage_is_in_scene(get_scene_node(), in_node_arg)) {
		return;
	}
	cache.mark_dirty(in_node_arg);
	_update_node_path(in_node_arg);
	emit_signal(CACHED_NAME("entity_renamed"));
	_update_if_clean();
}

void StageEditor::update_warning() {
	_warning_changed(nullptr);
}

// The timer gathers several warnings into one update.
void StageEditor::_warning_changed(Entity *in_for_node) {
	cache.mark_dirty(in_for_node);
	update_timer->start();
}
