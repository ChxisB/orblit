/**************************************************************************/
/*  resource_importer_scene_animations.cpp                                */

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "editor/import/spatial/resource_importer_scene.h"
#include "scene/animation/animation_player.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace {

using SceneImportRules::CHANNEL_BLEND_SHAPE;
using SceneImportRules::CHANNEL_COUNT;
using SceneImportRules::CHANNEL_POSITION;
using SceneImportRules::CHANNEL_ROTATION;
using SceneImportRules::CHANNEL_SCALE;
using SceneImportRules::TrackMode;

constexpr Animation::TrackType anim_channel_types[CHANNEL_COUNT] = {
	Animation::TYPE_POSITION_3D,
	Animation::TYPE_ROTATION_3D,
	Animation::TYPE_SCALE_3D,
	Animation::TYPE_BLEND_SHAPE,
};

using anim_UsedTracks = HashMap<EntityPath, bool>;

struct anim_Rest final {
	Vector3 position;
	Quaternion rotation;
	Vector3 scale;
};

enum class anim_Verdict {
	KEEP,
	DROP,
	COMPARE,
};

// The rest values of what a track drives, so that keys equal to them can be told from keys that move.
anim_Verdict anim_get_rest(Entity *in_root, const EntityPath &in_path, anim_Rest &out_rest) {
	Entity *target = in_root->get_entity_or_null(in_path);
	if (!target) {
		// A skip import setting removed the node, so nothing is left for the track to drive.
		return anim_Verdict::DROP;
	}
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(target);
	Entity3D *spatial = Object::cast_to<Entity3D>(target);
	if (skeleton && in_path.get_subname_count() > 0) {
		const int bone = skeleton->find_bone(in_path.get_subname(0));
		if (bone == -1) {
			return anim_Verdict::KEEP;
		}
		const Transform3D rest = skeleton->get_bone_rest(bone);
		out_rest.position = rest.origin / skeleton->get_motion_scale();
		out_rest.rotation = rest.basis.get_rotation_quaternion();
		out_rest.scale = rest.basis.get_scale();
		return anim_Verdict::COMPARE;
	}
	if (!spatial) {
		return anim_Verdict::KEEP;
	}
	out_rest.position = spatial->get_position();
	out_rest.rotation = spatial->get_transform().basis.get_rotation_quaternion();
	out_rest.scale = spatial->get_scale();
	return anim_Verdict::COMPARE;
}

bool anim_key_differs(const Animation &in_anim, int in_track, int in_channel, int in_key, const anim_Rest &in_rest) {
	switch (in_channel) {
		case CHANNEL_POSITION: {
			Vector3 value;
			in_anim.position_track_get_key(in_track, in_key, &value);
			return !value.is_equal_approx(in_rest.position);
		}
		case CHANNEL_ROTATION: {
			Quaternion value;
			in_anim.rotation_track_get_key(in_track, in_key, &value);
			return !value.is_equal_approx(in_rest.rotation);
		}
		case CHANNEL_SCALE: {
			Vector3 value;
			in_anim.scale_track_get_key(in_track, in_key, &value);
			return !value.is_equal_approx(in_rest.scale);
		}
		default:
			return false;
	}
}

bool anim_has_moving_key(const Animation &in_anim, int in_track, int in_channel, const anim_Rest &in_rest) {
	for (int key = 0; key < in_anim.track_get_key_count(in_track); key++) {
		if (anim_key_differs(in_anim, in_track, in_channel, key, in_rest)) {
			return true;
		}
	}
	return false;
}

// Whether the first pass keeps a track. Modes that need every animation also record which paths ever move.
bool anim_keeps_track(const Animation &in_anim, int in_track, Entity *in_root, const TrackMode *in_modes, anim_UsedTracks *io_used) {
	const int channel = SceneImportRules::get_trim_channel(in_anim.track_get_type(in_track));
	if (channel < 0) {
		return true;
	}
	const EntityPath path = in_anim.track_get_path(in_track);
	anim_Rest rest;
	const anim_Verdict verdict = anim_get_rest(in_root, path, rest);
	if (verdict != anim_Verdict::COMPARE) {
		return verdict == anim_Verdict::KEEP;
	}

	const bool for_all = in_modes[channel] == TrackMode::IF_PRESENT_FOR_ALL;
	if (for_all) {
		anim_UsedTracks &seen = io_used[channel];
		if (seen.has(path)) {
			if (seen[path]) {
				return true;
			}
		} else {
			seen.insert(path, false);
		}
	}
	const bool moves = anim_has_moving_key(in_anim, in_track, channel, rest);
	if (moves && for_all) {
		io_used[channel][path] = true;
	}
	return moves || for_all;
}

// Whether the second pass keeps a track. A path that no animation moved is dropped from all of them.
bool anim_keeps_used_track(const Animation &in_anim, int in_track, const TrackMode *in_modes, anim_UsedTracks *io_used) {
	const int channel = SceneImportRules::get_trim_channel(in_anim.track_get_type(in_track));
	if (channel < 0 || in_modes[channel] != TrackMode::IF_PRESENT_FOR_ALL) {
		return true;
	}
	const EntityPath path = in_anim.track_get_path(in_track);
	return !io_used[channel].has(path) || io_used[channel][path];
}

template <typename F>
void anim_trim_tracks(Animation &io_anim, const F &in_keeps) {
	LocalVector<int> kept;
	for (int track = 0; track < io_anim.get_track_count(); track++) {
		if (in_keeps(track)) {
			kept.push_back(track);
		}
	}
	SceneImportRules::keep_tracks(io_anim, kept);
}

// The key at one index of a track, written into a track of another animation at a new time.
void anim_copy_key(const Animation &in_src, int in_track, int in_key, Animation &out_dst, int in_dst_track, float in_time) {
	switch (in_src.track_get_type(in_track)) {
		case Animation::TYPE_POSITION_3D: {
			Vector3 value;
			in_src.position_track_get_key(in_track, in_key, &value);
			out_dst.position_track_insert_key(in_dst_track, in_time, value);
		} break;
		case Animation::TYPE_ROTATION_3D: {
			Quaternion value;
			in_src.rotation_track_get_key(in_track, in_key, &value);
			out_dst.rotation_track_insert_key(in_dst_track, in_time, value);
		} break;
		case Animation::TYPE_SCALE_3D: {
			Vector3 value;
			in_src.scale_track_get_key(in_track, in_key, &value);
			out_dst.scale_track_insert_key(in_dst_track, in_time, value);
		} break;
		case Animation::TYPE_VALUE:
			out_dst.track_insert_key(in_dst_track, in_time, in_src.track_get_key_value(in_track, in_key));
			break;
		case Animation::TYPE_BLEND_SHAPE: {
			float value = 0.0f;
			in_src.blend_shape_track_get_key(in_track, in_key, &value);
			out_dst.blend_shape_track_insert_key(in_dst_track, in_time, value);
		} break;
		default:
			break;
	}
}

// The value of a track at one time, written as a key of another animation at a new time.
void anim_copy_interpolated(const Animation &in_src, int in_track, float in_at, Animation &out_dst, int in_dst_track, float in_time) {
	switch (in_src.track_get_type(in_track)) {
		case Animation::TYPE_POSITION_3D: {
			Vector3 value;
			in_src.try_position_track_interpolate(in_track, in_at, &value);
			out_dst.position_track_insert_key(in_dst_track, in_time, value);
		} break;
		case Animation::TYPE_ROTATION_3D: {
			Quaternion value;
			in_src.try_rotation_track_interpolate(in_track, in_at, &value);
			out_dst.rotation_track_insert_key(in_dst_track, in_time, value);
		} break;
		case Animation::TYPE_SCALE_3D: {
			Vector3 value;
			in_src.try_scale_track_interpolate(in_track, in_at, &value);
			out_dst.scale_track_insert_key(in_dst_track, in_time, value);
		} break;
		case Animation::TYPE_VALUE:
			out_dst.track_insert_key(in_dst_track, in_time, in_src.value_track_interpolate(in_track, in_at));
			break;
		case Animation::TYPE_BLEND_SHAPE: {
			float value = 0.0f;
			in_src.try_blend_shape_track_interpolate(in_track, in_at, &value);
			out_dst.blend_shape_track_insert_key(in_dst_track, in_time, value);
		} break;
		default:
			break;
	}
}

int anim_open_track(const Animation &in_src, int in_track, Animation &out_dst) {
	out_dst.add_track(in_src.track_get_type(in_track));
	const int track = out_dst.get_track_count() - 1;
	out_dst.track_set_path(track, in_src.track_get_path(in_track));
	out_dst.track_set_imported(track, true);
	return track;
}

struct anim_Slice final {
	String name;
	float from = 0.0f;
	float to = 0.0f;
	Animation::LoopMode loop_mode = Animation::LOOP_NONE;
	bool save_to_file = false;
	String save_to_path;
	bool keep_custom_tracks = false;
};

constexpr int ANIM_SLICE_VALUES = 7;

anim_Slice anim_read_slice(const Array &in_slices, int in_first) {
	anim_Slice slice;
	slice.name = in_slices[in_first];
	slice.from = in_slices[in_first + 1];
	slice.to = in_slices[in_first + 2];
	slice.loop_mode = static_cast<Animation::LoopMode>((int)in_slices[in_first + 3]);
	slice.save_to_file = in_slices[in_first + 4];
	slice.save_to_path = in_slices[in_first + 5];
	slice.keep_custom_tracks = in_slices[in_first + 6];
	return slice;
}

// Copies the keys of one track that fall inside the slice, and pins the edges so the slice plays alone.
void anim_slice_track(const Animation &in_src, int in_track, const anim_Slice &in_slice, bool in_bake_all, Animation &out_dst) {
	const float from = in_slice.from;
	const float to = in_slice.to;
	int dst_track = -1;
	for (int key = 0; key < in_src.track_get_key_count(in_track); key++) {
		const float key_time = in_src.track_get_key_time(in_track, key);
		if (key_time >= from && key_time < to) {
			if (dst_track == -1) {
				dst_track = anim_open_track(in_src, in_track, out_dst);
				if (key_time > (from + 0.01) && key > 0) {
					anim_copy_interpolated(in_src, in_track, from, out_dst, dst_track, 0);
				}
			}
			anim_copy_key(in_src, in_track, key, out_dst, dst_track, key_time - from);
		}
		if (dst_track != -1 && key_time >= to) {
			anim_copy_interpolated(in_src, in_track, to, out_dst, dst_track, to - from);
		}
	}

	if (dst_track == -1 && in_bake_all) {
		dst_track = anim_open_track(in_src, in_track, out_dst);
		anim_copy_interpolated(in_src, in_track, from, out_dst, dst_track, 0);
		anim_copy_interpolated(in_src, in_track, to, out_dst, dst_track, to - from);
	}
}

void anim_copy_custom_tracks(const String &in_path, Ref<Animation> &io_anim) {
	// Tracks that were added by hand to an earlier import are kept.
	const Ref<Animation> previous = ResourceLoader::load(in_path, "Animation", ResourceFormatLoader::CACHE_MODE_IGNORE);
	if (previous.is_null()) {
		return;
	}
	for (int i = 0; i < previous->get_track_count(); i++) {
		if (!previous->track_is_imported(i)) {
			previous->copy_track(i, io_anim);
		}
	}
	io_anim->set_loop_mode(previous->get_loop_mode());
}

// Removes the tracks that a mode turns off, and lists the paths that a mode wants in every animation.
void anim_remove_off_tracks(Animation &io_anim, const TrackMode *in_modes, HashMap<EntityPath, uint32_t> *io_passes, bool &io_has_work) {
	for (int track = 0; track < io_anim.get_track_count(); track++) {
		for (int channel = 0; channel < CHANNEL_COUNT; channel++) {
			if (io_anim.track_get_type(track) != anim_channel_types[channel]) {
				continue;
			}
			if (in_modes[channel] == TrackMode::IF_PRESENT_FOR_ALL) {
				io_passes[channel].insert(io_anim.track_get_path(track), 0);
				io_has_work = true;
			} else if (in_modes[channel] == TrackMode::NEVER) {
				// The next track moves into this index, so the index steps back.
				io_anim.remove_track(track);
				track--;
				break;
			}
		}
	}
}

// What the node holds now, for a track that has to be added.
bool anim_get_pose(Entity *in_node, const EntityPath &in_path, anim_Rest &out_pose) {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node);
	Entity3D *spatial = Object::cast_to<Entity3D>(in_node);
	if (skeleton && in_path.get_subname_count() > 0) {
		const int bone = skeleton->find_bone(in_path.get_subname(0));
		if (bone == -1) {
			return false;
		}
		// Reading the pose first brings the cache of the pose values up to date.
		_ALLOW_DISCARD_ skeleton->get_bone_pose(bone);
		out_pose.position = skeleton->get_bone_pose_position(bone);
		out_pose.rotation = skeleton->get_bone_pose_rotation(bone);
		out_pose.scale = skeleton->get_bone_pose_scale(bone);
		return true;
	}
	if (!spatial) {
		return false;
	}
	out_pose.position = spatial->get_position();
	out_pose.rotation = spatial->get_transform().basis.get_rotation_quaternion();
	out_pose.scale = spatial->get_scale();
	return true;
}

void anim_add_blend_shape_track(Animation &io_anim, Entity *in_parent, const EntityPath &in_path) {
	Entity *target = in_parent->get_entity(in_path);
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(target);
	if (!mesh || in_path.get_subname_count() == 0) {
		return;
	}
	bool valid;
	const float value = mesh->get(in_path.get_subname(0), &valid);
	if (!valid) {
		return;
	}
	const int track = io_anim.add_track(Animation::TYPE_BLEND_SHAPE);
	io_anim.track_set_path(track, in_path);
	io_anim.track_set_imported(track, true);
	io_anim.blend_shape_track_insert_key(track, 0, value);
}

void anim_add_pose_track(Animation &io_anim, Entity *in_parent, const EntityPath &in_path, int in_channel) {
	anim_Rest pose;
	if (!anim_get_pose(in_parent->get_entity(in_path), in_path, pose)) {
		return;
	}

	// New tracks go next to the other tracks of the node, in the order position, rotation, scale.
	const int insert_at = SceneImportRules::get_track_insert_position(io_anim, in_path, anim_channel_types[in_channel]);
	const int track = io_anim.add_track(anim_channel_types[in_channel], insert_at);
	io_anim.track_set_path(track, in_path);
	io_anim.track_set_imported(track, true);
	if (in_channel == CHANNEL_POSITION) {
		io_anim.position_track_insert_key(track, 0, pose.position);
	} else if (in_channel == CHANNEL_ROTATION) {
		io_anim.rotation_track_insert_key(track, 0, pose.rotation);
	} else if (in_channel == CHANNEL_SCALE) {
		io_anim.scale_track_insert_key(track, 0, pose.scale);
	}
}

// Gives the animation a rest key for each path that other animations of the player move and this one lacks.
void anim_fill_channel(Animation &io_anim, Entity *in_parent, int in_channel, HashMap<EntityPath, uint32_t> &io_passes, uint32_t &io_pass) {
	io_pass++;
	for (int track = 0; track < io_anim.get_track_count(); track++) {
		if (io_anim.track_get_type(track) != anim_channel_types[in_channel]) {
			continue;
		}
		const EntityPath path = io_anim.track_get_path(track);
		CONTINUE_IF(!io_passes.has(path)); // Should never happen.
		io_passes[path] = io_pass;
	}

	for (const KeyValue<EntityPath, uint32_t> &entry : io_passes) {
		if (entry.value == io_pass) {
			continue;
		}
		if (in_channel == CHANNEL_BLEND_SHAPE) {
			anim_add_blend_shape_track(io_anim, in_parent, entry.key);
		} else {
			anim_add_pose_track(io_anim, in_parent, entry.key, in_channel);
		}
	}
}

} //namespace

void ResourceImporterScene::_trim_immutable_tracks(AnimationPlayer *in_player, Entity *in_root, const Dictionary &in_node_settings) {
	const TrackMode modes[CHANNEL_COUNT] = {
		TrackMode(int(in_node_settings["import_tracks/position"])),
		TrackMode(int(in_node_settings["import_tracks/rotation"])),
		TrackMode(int(in_node_settings["import_tracks/scale"])),
	};
	anim_UsedTracks used[CHANNEL_COUNT];
	LocalVector<StringName> names;
	in_player->get_animation_list(&names);

	for (const StringName &name : names) {
		const Ref<Animation> anim = in_player->get_animation(name);
		anim_trim_tracks(**anim, [&](int in_track) { return anim_keeps_track(**anim, in_track, in_root, modes, used); });
	}
	for (const StringName &name : names) {
		const Ref<Animation> anim = in_player->get_animation(name);
		anim_trim_tracks(**anim, [&](int in_track) { return anim_keeps_used_track(**anim, in_track, modes, used); });
	}
}

void ResourceImporterScene::_apply_clip_settings(AnimationPlayer *in_player, const StringName &in_name, Dictionary in_clip_data, float in_fps) {
	const Ref<Animation> anim = in_player->get_animation(in_name);
	const Array slices = SceneImportRules::get_animation_slices(in_clip_data, in_fps);
	if (slices.size() > 0) {
		_create_slices(in_player, anim, slices, true);
	}
	_fill_missing_defaults(in_clip_data, INTERNAL_IMPORT_CATEGORY_ANIMATION);

	anim->set_loop_mode(static_cast<Animation::LoopMode>((int)in_clip_data["settings/loop_mode"]));
	const bool save = in_clip_data["save_to_file/enabled"];
	const String path = in_clip_data["save_to_file/path"];
	const bool keep_custom = in_clip_data["save_to_file/keep_custom_tracks"];

	const Ref<Animation> saved = _save_animation_to_file(anim, save, path, keep_custom);
	if (saved != anim) {
		const Ref<AnimationLibrary> library = in_player->get_animation_library(in_player->find_animation_library(anim));
		library->add_animation(in_name, saved);
	}
}

Entity *ResourceImporterScene::_post_fix_animations(Entity *in_node_arg, Entity *in_root, const Dictionary &in_node_data, const Dictionary &in_animation_data, float in_animation_fps, bool in_remove_immutable_tracks) {
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		if (!_post_fix_animations(in_node_arg->get_child(i), in_root, in_node_data, in_animation_data, in_animation_fps, in_remove_immutable_tracks)) {
			i--;
		}
	}

	Dictionary stored;
	const String import_id = _get_import_id(in_node_arg, in_root);
	if (in_node_data.has(import_id)) {
		stored = in_node_data[import_id];
	}
	const Dictionary settings = _make_node_settings(stored, INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE);

	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_node_arg);
	if (!player) {
		return in_node_arg;
	}
	LocalVector<StringName> names;
	player->get_animation_list(&names);
	if (in_remove_immutable_tracks) {
		_trim_immutable_tracks(player, in_root, settings);
	}
	if (bool(settings["optimizer/enabled"])) {
		_optimize_animations(player, settings["optimizer/max_velocity_error"], settings["optimizer/max_angular_error"], settings["optimizer/max_precision_error"]);
	}
	if (bool(settings["compression/enabled"])) {
		_compress_animations(player, settings["compression/page_size"]);
	}

	// Slicing adds animations and removes the original, so the names are those from before.
	for (const StringName &name : names) {
		if (in_animation_data.has(name)) {
			_apply_clip_settings(player, name, in_animation_data[name], in_animation_fps);
		}
	}
	return in_node_arg;
}

Ref<Animation> ResourceImporterScene::_save_animation_to_file(Ref<Animation> anim, bool in_save_to_file, const String &in_save_to_path, bool in_keep_custom_tracks) {
	String res_path = ResourceUID::ensure_path(in_save_to_path);
	if (!in_save_to_file || !res_path.is_resource_file()) {
		return anim;
	}

	if (FileAccess::exists(res_path) && in_keep_custom_tracks) {
		anim_copy_custom_tracks(res_path, anim);
	}

	if (ResourceCache::has(res_path)) {
		Ref<Animation> cached = ResourceCache::get_ref(res_path);
		if (cached.is_valid()) {
			cached->copy_from(anim);
			anim = cached;
		}
	}
	anim->set_path(res_path, true); // Set path to save externally.
	Error err = ResourceSaver::save(anim, res_path, ResourceSaver::FLAG_CHANGE_PATH);

	RETURN_VALUE_IF_MSG(err != OK, anim, "Saving of animation failed: " + res_path);
	if (in_save_to_path.begins_with("uid://")) {
		// slow
		ResourceSaver::set_uid(res_path, ResourceUID::get_singleton()->text_to_id(in_save_to_path));
	}
	return anim;
}

void ResourceImporterScene::_create_slices(AnimationPlayer *ap, Ref<Animation> anim, const Array &in_clips, bool in_bake_all) {
	const Ref<AnimationLibrary> library = ap->get_animation_library(ap->find_animation_library(anim));

	for (int i = 0; i < in_clips.size(); i += ANIM_SLICE_VALUES) {
		const anim_Slice slice = anim_read_slice(in_clips, i);
		if (slice.from >= slice.to) {
			continue;
		}

		Ref<Animation> clip = heap_new(Animation);
		for (int track = 0; track < anim->get_track_count(); track++) {
			anim_slice_track(**anim, track, slice, in_bake_all, **clip);
		}
		clip->set_name(slice.name);
		clip->set_loop_mode(slice.loop_mode);
		clip->set_length(slice.to - slice.from);
		clip->set_step(anim->get_step());

		library->add_animation(slice.name, clip);
		const Ref<Animation> saved = _save_animation_to_file(clip, slice.save_to_file, slice.save_to_path, slice.keep_custom_tracks);
		if (saved != clip) {
			library->add_animation(slice.name, saved);
		}
	}

	library->remove_animation(ap->find_animation(anim)); // The original is no longer needed.
}

void ResourceImporterScene::_optimize_animations(AnimationPlayer *anim, float in_max_vel_error, float in_max_ang_error, int in_prc_error) {
	LocalVector<StringName> names;
	anim->get_animation_list(&names);
	for (const StringName &name : names) {
		anim->get_animation(name)->optimize(in_max_vel_error, in_max_ang_error, in_prc_error);
	}
}

void ResourceImporterScene::_compress_animations(AnimationPlayer *anim, int in_page_size_kb) {
	LocalVector<StringName> names;
	anim->get_animation_list(&names);
	for (const StringName &name : names) {
		anim->get_animation(name)->compress(in_page_size_kb * 1024);
	}
}

void ResourceImporterScene::_optimize_track_usage(AnimationPlayer *in_player, SceneImportRules::TrackMode *in_track_actions) {
	Entity *parent = in_player->get_parent();
	RETURN_IF_NULL(parent);
	LocalVector<StringName> names;
	in_player->get_animation_list(&names);

	HashMap<EntityPath, uint32_t> passes[CHANNEL_COUNT];
	bool needs_fill = false;
	for (const StringName &name : names) {
		anim_remove_off_tracks(**in_player->get_animation(name), in_track_actions, passes, needs_fill);
	}
	if (!needs_fill) {
		return;
	}

	uint32_t pass = 0;
	for (const StringName &name : names) {
		const Ref<Animation> anim = in_player->get_animation(name);
		for (int channel = 0; channel < CHANNEL_COUNT; channel++) {
			if (in_track_actions[channel] == TrackMode::IF_PRESENT_FOR_ALL) {
				anim_fill_channel(**anim, parent, channel, passes[channel], pass);
			}
		}
	}
}
