/**************************************************************************/
/*  stage_dock_renames.cpp                                                */

#include "editor/docks/stage_dock.h"
#include "editor/docks/stage_dock_rename_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "scene/animation/animation_player.h"
#include "scene/animation/animation_tree.h"
#include "scene/resources/material.h"

namespace {

using StageRenameRules::RenameMap;

// Undo steps that keep the tracks of one animation pointing at the renamed entities.
class TrackRetargeter final {
	Entity *root;
	EntityPath new_root_path;
	const RenameMap &renames;
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();

	void erase_track(const Ref<Animation> &in_anim, int in_track, int in_shifted_index) {
		const EntityPath path = in_anim->track_get_path(in_track);
		history->add_do_method(in_anim.ptr(), "remove_track", in_shifted_index);
		history->add_undo_method(in_anim.ptr(), "add_track", in_anim->track_get_type(in_track), in_shifted_index);
		history->add_undo_method(in_anim.ptr(), "track_set_path", in_shifted_index, path);
		history->add_undo_method(in_anim.ptr(), "track_set_interpolation_type", in_shifted_index, in_anim->track_get_interpolation_type(in_track));
		for (int key = 0; key < in_anim->track_get_key_count(in_track); key++) {
			history->add_undo_method(in_anim.ptr(), "track_insert_key", in_shifted_index, in_anim->track_get_key_time(in_track, key), in_anim->track_get_key_value(in_track, key), in_anim->track_get_key_transition(in_track, key));
		}
	}

public:
	TrackRetargeter(Entity *in_root, const EntityPath &in_new_root_path, const RenameMap &in_renames) :
			root(in_root), new_root_path(in_new_root_path), renames(in_renames) {}

	// `io_remaining` holds the track indices that still exist. Tracks of removed entities leave it.
	void apply(const Ref<Animation> &in_anim, HashSet<int> &io_remaining) {
		int removed_so_far = 0;
		for (int track = 0; track < in_anim->get_track_count(); track++) {
			if (in_anim->track_is_imported(track)) {
				continue;
			}
			const EntityPath track_path = in_anim->track_get_path(track);
			Entity *target = root->get_entity_or_null(track_path);
			if (!target || !io_remaining.has(track)) {
				continue;
			}

			const RenameMap::ConstIterator moved = renames.find(target);
			if (!moved) {
				continue;
			}
			if (moved->value.is_empty()) {
				erase_track(in_anim, track, track - removed_so_far);
				removed_so_far++;
				io_remaining.erase(track);
				continue;
			}

			const EntityPath relative = new_root_path.rel_path_to(moved->value);
			const EntityPath updated(relative.get_names(), track_path.get_subnames(), false);
			if (updated != track_path) {
				history->add_do_method(in_anim.ptr(), "track_set_path", track, updated);
				history->add_undo_method(in_anim.ptr(), "track_set_path", track, track_path);
			}
		}
	}
};

// Only these types can hold an EntityPath or lead to one.
bool renames_may_hold_paths(const PropertyInfo &in_property) {
	if (!(in_property.usage & (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR))) {
		return false;
	}
	// Avoid otherwise acceptable types if we marked them as irrelevant.
	if (in_property.hint == PROPERTY_HINT_NO_NODEPATH) {
		return false;
	}
	switch (in_property.type) {
		case Variant::OBJECT:
		case Variant::ENTITY_PATH:
		case Variant::ARRAY:
		case Variant::DICTIONARY:
			return true;
		default:
			return false;
	}
}

bool renames_points_to_player(AnimationMixer *in_mixer) {
	const AnimationTree *tree = Object::cast_to<AnimationTree>(in_mixer);
	return tree && Object::cast_to<AnimationPlayer>(tree->get_entity_or_null(tree->get_animation_player()));
}

// Pairs of old and new names for every entity that changes its own name, not only its parents.
void renames_collect_group_renames(const RenameMap &in_renames, LocalVector<Pair<StringName, StringName>> &r_pairs) {
	for (const KeyValue<Entity *, EntityPath> &entry : in_renames) {
		const int name_count = entry.value.get_name_count();
		if (name_count == 0) {
			continue; // The entity will be deleted (empty path), not renamed.
		}
		const StringName old_name = entry.key->get_name();
		const StringName new_name = entry.value.get_name(name_count - 1);
		if (old_name != new_name) {
			r_pairs.push_back(Pair<StringName, StringName>(old_name, new_name));
		}
	}
}

} //namespace

void StageDock::_node_replace_owner(Entity *in_base, Entity *in_node_arg, Entity *in_root, ReplaceOwnerMode in_mode) {
	if (in_node_arg->get_owner() == in_base && in_node_arg != in_root) {
		EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
		if (in_mode == MODE_DO) {
			history->add_do_method(in_node_arg, "set_owner", in_root);
		} else if (in_mode == MODE_UNDO) {
			history->add_undo_method(in_node_arg, "set_owner", in_root);
		} else {
			// A unique name that already exists below the new owner has to be off while the owner changes.
			const bool clash = in_node_arg->is_unique_name_in_owner() && in_root->get_entity_or_null(UNIQUE_NODE_PREFIX + String(in_node_arg->get_name())) != nullptr;
			if (clash) {
				history->add_do_method(in_node_arg, "set_unique_name_in_owner", false);
			}
			history->add_do_method(in_node_arg, "set_owner", in_root);
			history->add_undo_method(in_node_arg, "set_owner", in_base);
			if (clash) {
				history->add_undo_method(in_node_arg, "set_unique_name_in_owner", true);
			}
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_node_replace_owner(in_base, in_node_arg->get_child(i), in_root, in_mode);
	}
}

void StageDock::_node_strip_signal_inheritance(Entity *in_node_arg) {
	List<Object::Connection> signal_links;
	in_node_arg->get_all_signal_connections(&signal_links);

	for (Object::Connection connection : signal_links) {
		connection.signal.disconnect(connection.callable);
		connection.signal.connect(connection.callable, connection.flags & ~CONNECT_INHERITED);
	}
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_node_strip_signal_inheritance(in_node_arg->get_child(i));
	}
}

bool StageDock::_has_tracks_to_delete(Entity *in_node_arg, List<Entity *> &in_to_delete) const {
	const auto is_deleted = [&in_to_delete](const Entity *in_entity) {
		for (const Entity *doomed : in_to_delete) {
			if (doomed == in_entity || doomed->is_ancestor_of(in_entity)) {
				return true;
			}
		}
		return false;
	};

	// A node that goes away with the deletion keeps nothing alive.
	if (is_deleted(in_node_arg)) {
		return false;
	}

	// An AnimationPlayer that survives the deletion may still point into it.
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_node_arg);
	Entity *animation_root = player ? player->get_entity(player->get_root_node()) : nullptr;
	if (animation_root && !in_to_delete.find(animation_root)) {
		for (const StringName &animation_name : player->get_sorted_animation_list()) {
			const Ref<Animation> anim = player->get_animation(animation_name);
			if (anim.is_null()) {
				continue;
			}
			for (int track = 0; track < anim->get_track_count(); track++) {
				const Entity *target = animation_root->get_entity_or_null(anim->track_get_path(track));
				if (target && is_deleted(target)) {
					return true;
				}
			}
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		if (_has_tracks_to_delete(in_node_arg->get_child(i), in_to_delete)) {
			return true;
		}
	}
	return false;
}

void StageDock::fill_path_renames(Entity *in_node_arg, Entity *in_new_parent, HashMap<Entity *, EntityPath> *in_renames) {
	StageRenameRules::collect_move_renames(in_node_arg, in_new_parent, *in_renames);
}

void StageDock::_check_object_properties_recursive(Entity *in_root_node, Object *in_obj, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource) const {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();

	List<PropertyInfo> properties;
	in_obj->get_property_list(&properties);

	for (const PropertyInfo &info : properties) {
		if (!renames_may_hold_paths(info)) {
			continue;
		}

		const StringName property_name = info.name;
		const Variant before = in_obj->get(property_name);
		Variant after = before;
		if (_check_node_path_recursive(in_root_node, after, in_renames, in_inside_resource)) {
			history->add_do_property(in_obj, property_name, after);
			history->add_undo_property(in_obj, property_name, before);
		}
	}
}

bool StageDock::_check_array_paths(Entity *in_root_node, Variant &io_variant, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource) const {
	Array items = io_variant;
	bool changed = false;
	for (int i = 0; i < items.size(); i++) {
		Variant item = items[i];
		if (!_check_node_path_recursive(in_root_node, item, in_renames, in_inside_resource)) {
			continue;
		}
		if (!changed) {
			items = items.duplicate(); // Undo and redo need their own copy of the array.
			changed = true;
		}
		items[i] = item;
	}
	if (changed) {
		io_variant = items;
	}
	return changed;
}

bool StageDock::_check_dictionary_paths(Entity *in_root_node, Variant &io_variant, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource) const {
	Dictionary entries = io_variant;
	bool changed = false;
	for (int i = 0; i < entries.size(); i++) {
		Variant entry = entries.get_value_at_index(i);
		if (!_check_node_path_recursive(in_root_node, entry, in_renames, in_inside_resource)) {
			continue;
		}
		if (!changed) {
			entries = entries.duplicate(); // Undo and redo need their own copy of the dictionary.
			changed = true;
		}
		entries[entries.get_key_at_index(i)] = entry;
	}
	if (changed) {
		io_variant = entries;
	}
	return changed;
}

bool StageDock::_check_node_path_recursive(Entity *in_root_node, Variant &out_variant, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource) const {
	switch (out_variant.get_type()) {
		case Variant::ENTITY_PATH: {
			EntityPath path = out_variant;
			// Resources may hold paths to entities that are not in the scene, so skip those.
			if (in_inside_resource && !in_root_node->has_entity(path)) {
				return false;
			}
			if (path.is_empty() || !StageRenameRules::update_entity_path(scene_root, in_root_node, path, *in_renames)) {
				return false;
			}
			out_variant = path;
			return true;
		}
		case Variant::ARRAY:
			return _check_array_paths(in_root_node, out_variant, in_renames, in_inside_resource);
		case Variant::DICTIONARY:
			return _check_dictionary_paths(in_root_node, out_variant, in_renames, in_inside_resource);
		case Variant::OBJECT: {
			Resource *resource = Object::cast_to<Resource>(out_variant);
			// Animations have their own editor. Materials are assumed to hold no paths, which
			// saves time. External resources are none of the scene's business.
			const bool skipped = !resource || Object::cast_to<Animation>(resource) || Object::cast_to<Material>(resource) || !resource->is_built_in();
			if (!skipped) {
				_check_object_properties_recursive(in_root_node, resource, in_renames, true);
			}
			return false;
		}
		default:
			return false;
	}
}

void StageDock::_rename_mixer_tracks(AnimationMixer *in_mixer, const RenameArgs &in_args) {
	Entity *animation_root = in_mixer->get_entity(in_mixer->get_root_node());
	if (!animation_root) {
		return;
	}
	const auto moved_root = in_args.renames->find(animation_root);
	const EntityPath new_root_path = moved_root ? moved_root->value : animation_root->get_path();
	// A deleted animation root leaves nothing to rename.
	if (new_root_path.is_empty()) {
		return;
	}

	TrackRetargeter retargeter(animation_root, new_root_path, *in_args.renames);
	for (const StringName &animation_name : in_mixer->get_sorted_animation_list()) {
		Ref<Animation> anim = in_mixer->get_animation(animation_name);
		if (!in_args.remaining->has(anim)) {
			HashSet<int> all_tracks;
			for (int track = 0; track < anim->get_track_count(); track++) {
				all_tracks.insert(track);
			}
			in_args.remaining->insert(anim, all_tracks);
		}
		if (anim.is_null() || EditorNode::get_singleton()->is_resource_read_only(anim)) {
			continue;
		}
		retargeter.apply(anim, in_args.remaining->find(anim)->value);

		// A parent rename must not reset the fold state of an editable child.
		const bool owns_names = in_args.base == edited_scene || (in_args.base->get_owner() == edited_scene && in_args.base->get_scene_file_path().is_empty());
		if (!owns_names) {
			continue;
		}
		for (const Pair<StringName, StringName> &group : *in_args.group_renames) {
			if (anim->editor_is_group_folded(group.first)) {
				anim->editor_set_group_folded(group.second, true);
				anim->editor_set_group_folded(group.first, false);
			}
		}
	}
}

void StageDock::perform_node_renames(Entity *in_base, HashMap<Entity *, EntityPath> *in_renames, HashMap<Ref<Animation>, HashSet<int>> *out_rem_anims, LocalVector<Pair<StringName, StringName>> *out_folded_group_renames) {
	if (!in_base) {
		in_base = edited_scene;
	}
	if (!in_base) {
		return;
	}

	// A deleted base has nothing to rename.
	const RenameMap::Iterator moved_base = in_renames->find(in_base);
	if (moved_base && moved_base->value.is_empty()) {
		return;
	}

	HashMap<Ref<Animation>, HashSet<int>> local_remaining;
	LocalVector<Pair<StringName, StringName>> local_groups;
	const bool retarget_tracks = bool(GET_EDITOR_SETTING("editors/animation/autorename_animation_tracks"));
	if (!out_folded_group_renames && retarget_tracks) {
		renames_collect_group_renames(*in_renames, local_groups);
	}

	RenameArgs args;
	args.base = in_base;
	args.renames = in_renames;
	args.remaining = out_rem_anims ? out_rem_anims : &local_remaining;
	args.group_renames = out_folded_group_renames ? out_folded_group_renames : &local_groups;

	AnimationMixer *mixer = Object::cast_to<AnimationMixer>(in_base);
	// An AnimationTree that drives another AnimationPlayer must keep its tracks.
	if (retarget_tracks && mixer && !renames_points_to_player(mixer)) {
		_rename_mixer_tracks(mixer, args);
	}

	// Renaming node paths used in node properties.
	_check_object_properties_recursive(in_base, in_base, in_renames);

	for (int i = 0; i < in_base->get_child_count(); i++) {
		perform_node_renames(in_base->get_child(i), in_renames, args.remaining, args.group_renames);
	}
}

void StageDock::_node_prerenamed(Entity *in_node_arg, const String &in_new_name) {
	RenameMap renames;
	StageRenameRules::collect_name_change(in_node_arg, in_new_name, renames);
	perform_node_renames(nullptr, &renames);
}
