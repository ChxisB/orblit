/**************************************************************************/
/*  skeleton_rest_fix.cpp                                                 */

#include "skeleton_rest_fix.h"

#include "scene/spatial/bone_attachment_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"

SkeletonRestFix::SkeletonRestFix(Entity *p_scene, Skeleton3D *p_skeleton, BoneMap *p_bone_map, const Dictionary &p_options) :
		scene(p_scene), options(p_options), bone_map(p_bone_map), profile(p_bone_map->get_profile()), skeleton(p_skeleton) {
	renamed = bool(options["retarget/bone_renamer/rename_bones"]);
	modifier = int(options["retarget/rest_fixer/retarget_method"]) == 2;

	reference = heap_new(Skeleton3D);
	for (int i = 0; i < profile->get_bone_size(); i++) {
		reference->add_bone(profile->get_bone_name(i));
		reference->set_bone_rest(i, profile->get_reference_pose(i));
	}
	for (int i = 0; i < profile->get_bone_size(); i++) {
		const int parent = profile->find_bone(profile->get_bone_parent(i));
		if (parent >= 0) {
			reference->set_bone_parent(i, parent);
		}
	}
}

SkeletonRestFix::~SkeletonRestFix() {
	heap_delete(reference);
}

void SkeletonRestFix::run() {
	if (bool(options["retarget/rest_fixer/apply_node_transforms"])) {
		_apply_node_transforms();
	}
	_add_missing_rotation_tracks();

	for (int i = 0; i < skeleton->get_bone_count(); i++) {
		unaligned_global_rests.push_back(skeleton->get_bone_global_rest(i));
	}
	alignment_change.resize(skeleton->get_bone_count());
	if (bool(options["retarget/rest_fixer/fix_silhouette/enable"])) {
		_fix_silhouette();
	}

	const bool normalize = bool(options["retarget/rest_fixer/normalize_position_tracks"]);
	if (normalize) {
		_set_motion_scale();
	}
	if (int(options["retarget/rest_fixer/retarget_method"]) > 0 && !_retarget()) {
		return;
	}
	if (normalize) {
		_normalize_position_tracks();
	}
	// A modifier leaves the model's own rests alone, so its bindings still fit.
	if (!modifier && rests_changed) {
		_fix_skins();
		_fix_attachments();
		if (_resets_poses()) {
			skeleton->reset_bone_poses();
		}
	}
}

String SkeletonRestFix::_mapped_name(const StringName &p_profile_bone) const {
	return renamed ? String(p_profile_bone) : String(bone_map->get_skeleton_bone_name(p_profile_bone));
}

int SkeletonRestFix::_mapped_bone(int p_profile_bone) const {
	return skeleton->find_bone(_mapped_name(reference->get_bone_name(p_profile_bone)));
}

StringName SkeletonRestFix::_profile_name(int p_bone) const {
	const StringName name = skeleton->get_bone_name(p_bone);
	return renamed ? name : bone_map->find_profile_bone_name(name);
}

bool SkeletonRestFix::_is_bone_track(const Ref<Animation> &p_animation, int p_track) {
	const Animation::TrackType type = p_animation->track_get_type(p_track);
	return p_animation->track_get_path(p_track).get_subname_count() == 1 &&
			(type == Animation::TYPE_POSITION_3D || type == Animation::TYPE_ROTATION_3D || type == Animation::TYPE_SCALE_3D);
}

Entity *SkeletonRestFix::_track_node(const AnimationPlayer *p_player, const Ref<Animation> &p_animation, int p_track) {
	Entity *root = p_player->get_entity(p_player->get_root_node());
	RETURN_VALUE_IF(!root, nullptr);
	return root->get_entity(EntityPath(String(p_animation->track_get_path(p_track).get_concatenated_names())));
}

// Moves the transforms of the nodes above the skeleton into its bones.
void SkeletonRestFix::_apply_node_transforms() {
	for (Entity *node = skeleton; node; node = node->get_parent()) {
		Entity3D *node_3d = Object::cast_to<Entity3D>(node);
		if (node_3d) {
			node_transform = node_3d->get_transform() * node_transform;
			node_3d->set_transform(Transform3D());
		}
	}
	// A node's translation is not bone animation, so the model stays at the
	// origin.
	node_transform.origin = Vector3();

	_transform_root_bones();
	_scale_bone_offsets();
	_transform_tracks();
	rests_changed = true;
}

void SkeletonRestFix::_transform_root_bones() {
	const Transform3D turn = node_transform.orthonormalized();
	const Quaternion rotation = node_transform.basis.get_rotation_quaternion();
	for (int bone : skeleton->get_parentless_bones()) {
		skeleton->set_bone_rest(bone, turn * skeleton->get_bone_rest(bone));
		skeleton->set_bone_pose_position(bone, turn.xform(skeleton->get_bone_pose_position(bone)));
		skeleton->set_bone_pose_rotation(bone, rotation * skeleton->get_bone_pose_rotation(bone));
		skeleton->set_bone_pose_scale(bone, (turn.basis * Basis().scaled(skeleton->get_bone_pose_scale(bone))).get_scale());
	}
}

void SkeletonRestFix::_scale_bone_offsets() {
	const Vector3 scale = node_transform.basis.get_scale_global();
	for (int bone = 0; bone < skeleton->get_bone_count(); bone++) {
		const Transform3D rest = skeleton->get_bone_rest(bone);
		skeleton->set_bone_rest(bone, Transform3D(rest.basis, rest.origin * scale));
		skeleton->set_bone_pose_position(bone, skeleton->get_bone_pose_position(bone) * scale);
	}
}

void SkeletonRestFix::_transform_tracks() {
	const Vector<int> roots = skeleton->get_parentless_bones();
	const Vector3 scale = node_transform.basis.get_scale_global();
	const Basis turn = node_transform.orthonormalized().basis;
	const Quaternion rotation = node_transform.basis.get_rotation_quaternion();

	_for_each_bone_track([&](const BoneTrack &p_track) {
		if (p_track.skeleton != skeleton) {
			return;
		}
		const bool is_root = roots.has(skeleton->find_bone(p_track.bone));
		if (p_track.type == Animation::TYPE_POSITION_3D) {
			_convert_keys<Vector3>(p_track, [&](const Vector3 &p_value) {
				return is_root ? node_transform.basis.xform(p_value) + node_transform.origin : p_value * scale;
			});
		} else if (is_root && p_track.type == Animation::TYPE_ROTATION_3D) {
			_convert_keys<Quaternion>(p_track, [&](const Quaternion &p_value) { return rotation * p_value; });
		} else if (is_root) {
			_convert_keys<Vector3>(p_track, [&](const Vector3 &p_value) { return (turn * Basis().scaled(p_value)).get_scale(); });
		}
	});
}

// The bone is looked up by the profile's name, so it has to be renamed.
void SkeletonRestFix::_set_motion_scale() {
	const int bone = skeleton->find_bone(profile->get_scale_base_bone());
	if (bone < 0) {
		return;
	}
	const real_t height = std::abs(skeleton->get_bone_global_rest(bone).origin.y);
	if (height > 0) {
		skeleton->set_motion_scale(height);
	}
}

bool SkeletonRestFix::_animates(const Skeleton3D *p_skeleton) const {
	return modifier ? p_skeleton == proxy || p_skeleton == original : p_skeleton == skeleton;
}

// Playback multiplies positions by the motion scale, so the keys drop it.
void SkeletonRestFix::_normalize_position_tracks() {
	_for_each_bone_track([&](const BoneTrack &p_track) {
		if (p_track.type != Animation::TYPE_POSITION_3D || !_animates(p_track.skeleton)) {
			return;
		}
		const real_t factor = 1 / skeleton->get_motion_scale();
		_convert_keys<Vector3>(p_track, [&](const Vector3 &p_value) { return p_value * factor; });
	});
}

// What a skin or attachment bound to the old rest needs to stay where it was.
Transform3D SkeletonRestFix::_binding_adjustment(int p_bone) const {
	Transform3D adjustment = skeleton->get_bone_global_rest(p_bone).affine_inverse() * alignment_change[p_bone].affine_inverse() * unaligned_global_rests[p_bone];
	adjustment.scale(node_transform.basis.get_scale_global());
	return adjustment;
}

void SkeletonRestFix::_fix_skins() {
	HashSet<Ref<Skin>> fixed;
	TypedArray<Entity> meshes = scene->find_children("*", "ImporterMeshInstance3D");
	while (meshes.size()) {
		ImporterMeshInstance3D *mesh = Object::cast_to<ImporterMeshInstance3D>(meshes.pop_back());
		CONTINUE_IF(!mesh);
		Ref<Skin> skin = mesh->get_skin();
		if (skin.is_null() || fixed.has(skin)) {
			continue;
		}
		fixed.insert(skin);

		Entity *node = mesh->get_entity(mesh->get_skeleton_path());
		CONTINUE_IF(!node);
		if (Object::cast_to<Skeleton3D>(node) != skeleton) {
			continue;
		}
		for (int i = 0; i < skin->get_bind_count(); i++) {
			const int bone = skeleton->find_bone(skin->get_bind_name(i));
			if (bone >= 0) {
				skin->set_bind_pose(i, _binding_adjustment(bone) * skin->get_bind_pose(i));
			}
		}
	}
}

void SkeletonRestFix::_fix_attachments() {
	TypedArray<Entity> children = skeleton->get_children();
	while (children.size()) {
		BoneAttachment3D *attachment = Object::cast_to<BoneAttachment3D>(children.pop_back());
		if (!attachment) {
			continue;
		}
		int bone = attachment->get_bone_idx();
		if (bone == -1) {
			bone = skeleton->find_bone(attachment->get_bone_name());
		}
		CONTINUE_IF(bone < 0 || bone >= skeleton->get_bone_count());

		const Transform3D adjustment = _binding_adjustment(bone);
		for (int i = 0; i < attachment->get_child_count(); i++) {
			Entity3D *child = Object::cast_to<Entity3D>(attachment->get_child(i));
			if (child) {
				child->set_transform(adjustment * child->get_transform());
			}
		}
	}
}
