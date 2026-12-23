/**************************************************************************/
/*  skeleton_rest_fix.h                                                   */

#pragma once

#include "scene/animation/animation_player.h"
#include "scene/resources/bone_map.h"
#include "scene/spatial/skeleton_spatial.h"

// One run of the rest fixer over one skeleton of an imported scene.
class SkeletonRestFix {
	// A position, rotation or scale track that drives a bone of some skeleton.
	struct BoneTrack {
		Ref<Animation> animation;
		int index = 0;
		Animation::TrackType type = Animation::TYPE_VALUE;
		const Skeleton3D *skeleton = nullptr;
		StringName bone;
	};

	struct RestChange;

	Entity *scene = nullptr;
	Dictionary options;
	BoneMap *bone_map = nullptr;
	Ref<SkeletonProfile> profile;
	// The skeleton whose rests and tracks are changed. While a modifier is
	// added this is a scratch copy of the model's own.
	Skeleton3D *skeleton = nullptr;
	// The profile's reference pose as a skeleton, so it has global rests.
	Skeleton3D *reference = nullptr;
	// Both stay null unless a modifier is added.
	Skeleton3D *original = nullptr;
	Skeleton3D *proxy = nullptr;
	Transform3D node_transform;
	bool renamed = false;
	bool modifier = false;
	bool rests_changed = false;
	LocalVector<Transform3D> unaligned_global_rests;
	LocalVector<Transform3D> alignment_change;
	LocalVector<Transform3D> old_rests;
	LocalVector<Transform3D> old_global_rests;
	// Bones the profile does not know, with no mapped bone below them.
	HashSet<int> leftovers;

	// The model's name for a profile bone, and the other way round.
	String _mapped_name(const StringName &p_profile_bone) const;
	int _mapped_bone(int p_profile_bone) const;
	StringName _profile_name(int p_bone) const;

	static bool _is_bone_track(const Ref<Animation> &p_animation, int p_track);
	static Entity *_track_node(const AnimationPlayer *p_player, const Ref<Animation> &p_animation, int p_track);

	template <typename Visit>
	void _for_each_animation(Visit p_visit) const;
	template <typename Visit>
	void _for_each_bone_track(Visit p_visit) const;
	template <typename Value, typename Convert>
	static void _convert_keys(const BoneTrack &p_track, Convert p_convert);

	void _apply_node_transforms();
	void _transform_root_bones();
	void _scale_bone_offsets();
	void _transform_tracks();

	String _skeleton_path(const AnimationPlayer *p_player, const Ref<Animation> &p_animation) const;
	void _add_missing_rotation_tracks();
	bool _find_tails(int p_profile_bone, Vector3 &r_wanted, Vector3 &r_actual) const;
	void _align_bone(int p_profile_bone, float p_threshold);
	void _adjust_base_height();
	void _fix_silhouette();

	void _set_motion_scale();
	bool _animates(const Skeleton3D *p_skeleton) const;
	void _normalize_position_tracks();

	bool _retarget();
	bool _add_modifier();
	void _copy_working_skeleton();
	void _build_proxy();
	Vector3 _joint_offset(int p_profile_bone) const;
	void _insert_modifier();
	void _repoint_tracks(const String &p_original_name);
	bool _has_mapped_descendant(int p_bone) const;
	void _find_leftovers();
	Basis _target_basis(int p_bone) const;
	void _overwrite_rests();
	RestChange _rest_change(int p_bone) const;
	bool _convert_tracks();
	bool _resets_poses() const;
	void _convert_poses();

	Transform3D _binding_adjustment(int p_bone) const;
	void _fix_skins();
	void _fix_attachments();

public:
	void run();

	SkeletonRestFix(Entity *p_scene, Skeleton3D *p_skeleton, BoneMap *p_bone_map, const Dictionary &p_options);
	~SkeletonRestFix();
};

// Calls p_visit(player, name, animation) for every animation in the scene.
template <typename Visit>
void SkeletonRestFix::_for_each_animation(Visit p_visit) const {
	TypedArray<Entity> players = scene->find_children("*", "AnimationPlayer");
	while (players.size()) {
		AnimationPlayer *player = Object::cast_to<AnimationPlayer>(players.pop_back());
		CONTINUE_IF(!player);
		for (const StringName &name : player->get_sorted_animation_list()) {
			p_visit(player, name, player->get_animation(name));
		}
	}
}

// Calls p_visit(track) for every bone track in the scene.
template <typename Visit>
void SkeletonRestFix::_for_each_bone_track(Visit p_visit) const {
	_for_each_animation([&](const AnimationPlayer *p_player, const StringName &, const Ref<Animation> &p_animation) {
		for (int i = 0; i < p_animation->get_track_count(); i++) {
			// Imported animations are not compressed yet.
			if (!_is_bone_track(p_animation, i) || p_animation->track_is_compressed(i)) {
				continue;
			}
			Entity *node = _track_node(p_player, p_animation, i);
			CONTINUE_IF(!node);
			const Skeleton3D *found = Object::cast_to<Skeleton3D>(node);
			const StringName bone = p_animation->track_get_path(i).get_subname(0);
			if (found && !bone.is_empty()) {
				p_visit(BoneTrack{ p_animation, i, p_animation->track_get_type(i), found, bone });
			}
		}
	});
}

template <typename Value, typename Convert>
void SkeletonRestFix::_convert_keys(const BoneTrack &p_track, Convert p_convert) {
	for (int key = 0; key < p_track.animation->track_get_key_count(p_track.index); key++) {
		const Value value = p_track.animation->track_get_key_value(p_track.index, key);
		p_track.animation->track_set_key_value(p_track.index, key, p_convert(value));
	}
}
