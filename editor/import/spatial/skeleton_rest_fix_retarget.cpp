/**************************************************************************/
/*  skeleton_rest_fix_retarget.cpp                                        */

#include "editor/import/spatial/skeleton_rest_fix.h"
#include "scene/spatial/retarget_modifier_spatial.h"

// Re-expresses a bone transform made against one rest in terms of another.
struct SkeletonRestFix::RestChange {
	Transform3D old_rest;
	Transform3D new_rest;
	Transform3D old_parent;
	Transform3D new_parent;

	auto rotation() const {
		const Quaternion old_parent_q = old_parent.basis.get_rotation_quaternion();
		const Quaternion new_parent_q = new_parent.basis.get_rotation_quaternion();
		const Quaternion old_q = old_rest.basis.get_rotation_quaternion();
		const Quaternion new_q = new_rest.basis.get_rotation_quaternion();
		return [=](const Quaternion &p_value) {
			return new_parent_q.inverse() * old_parent_q * p_value * old_q.inverse() * old_parent_q.inverse() * new_parent_q * new_q;
		};
	}

	auto scale() const {
		const Basis old_inverse = old_rest.basis.inverse();
		const Basis old_parent_inverse = old_parent.basis.inverse();
		const Basis new_parent_inverse = new_parent.basis.inverse();
		return [=, change = *this](const Vector3 &p_value) {
			return (new_parent_inverse * change.old_parent.basis * Basis().scaled(p_value) * old_inverse * old_parent_inverse * change.new_parent.basis * change.new_rest.basis).get_scale();
		};
	}

	Vector3 key_position(const Vector3 &p_value) const {
		return new_parent.basis.xform_inv(old_parent.basis.xform(p_value - old_rest.origin)) + new_rest.origin;
	}

	// Unlike a key, a pose takes only the rotation of the parents.
	Vector3 pose_position(const Vector3 &p_value) const {
		const Quaternion old_parent_q = old_parent.basis.get_rotation_quaternion();
		const Quaternion new_parent_q = new_parent.basis.get_rotation_quaternion();
		return new_parent_q.xform_inv(old_parent_q.xform(p_value - old_rest.origin)) + new_rest.origin;
	}
};

// Changes the rests, and the animations to match. False when a modifier cannot
// be added.
bool SkeletonRestFix::_retarget() {
	for (int i = 0; i < skeleton->get_bone_count(); i++) {
		old_rests.push_back(skeleton->get_bone_rest(i));
		old_global_rests.push_back(skeleton->get_bone_global_rest(i));
	}
	if (modifier && !_add_modifier()) {
		return false;
	}
	_find_leftovers();
	_overwrite_rests();
	const bool extra_bone_animated = _convert_tracks();
	if (extra_bone_animated && bool(options["retarget/rest_fixer/use_global_pose"])) {
		PRINT_EDITOR_WARNING("Animated extra bone between mapped bones detected, consider disabling Use Global Pose option to prevent that the pose origin be overridden by the RetargetModifier3D.");
	}

	if (modifier) {
		heap_delete(skeleton);
		skeleton = proxy;
	} else if (!_resets_poses()) {
		_convert_poses();
	}
	rests_changed = true;
	return true;
}

// Gives the model a skeleton with the profile's bones, which drives the model's
// own through a RetargetModifier3D.
bool SkeletonRestFix::_add_modifier() {
	const String original_name = options["retarget/rest_fixer/original_skeleton_name"];
	const String shared_name = skeleton->get_name();
	RETURN_VALUE_IF_MSG(original_name.is_empty(), false, "Original skeleton name cannot be empty.");
	RETURN_VALUE_IF_MSG(original_name == shared_name, false, "Original skeleton name must be different from unique skeleton name.");
	RETURN_VALUE_IF(!skeleton->get_parent(), false);

	_copy_working_skeleton();

	// The new skeleton takes over the name the animations already use.
	proxy = heap_new(Skeleton3D);
	const bool is_unique = original->is_unique_name_in_owner();
	if (is_unique) {
		original->set_unique_name_in_owner(false);
	}
	original->set_name(original_name);
	proxy->set_name(shared_name);
	if (is_unique) {
		proxy->set_unique_name_in_owner(true);
	}
	_build_proxy();
	_insert_modifier();
	_repoint_tracks(original_name);
	return true;
}

// The model's skeleton keeps its rests. The new ones are worked out on a copy.
void SkeletonRestFix::_copy_working_skeleton() {
	original = skeleton;
	skeleton = heap_new(Skeleton3D);
	for (int i = 0; i < original->get_bone_count(); i++) {
		skeleton->add_bone(original->get_bone_name(i));
		skeleton->set_bone_rest(i, original->get_bone_rest(i));
	}
	for (int i = 0; i < original->get_bone_count(); i++) {
		skeleton->set_bone_parent(i, original->get_bone_parent(i));
	}
}

void SkeletonRestFix::_build_proxy() {
	const int count = profile->get_bone_size();
	for (int i = 0; i < count; i++) {
		proxy->add_bone(profile->get_bone_name(i));
		proxy->set_bone_rest(i, profile->get_reference_pose(i));
	}
	for (int i = 0; i < count; i++) {
		const int parent = proxy->find_bone(profile->get_bone_parent(i));
		if (parent >= 0) {
			proxy->set_bone_parent(i, parent);
		}
	}
	// Each bone takes the model's joint position and the profile's rotation.
	for (int i = 0; i < count; i++) {
		Vector3 origin = _joint_offset(i);
		const int parent = proxy->get_bone_parent(i);
		if (parent >= 0) {
			origin = proxy->get_bone_global_rest(parent).basis.get_rotation_quaternion().xform_inv(origin);
		}
		proxy->set_bone_rest(i, Transform3D(proxy->get_bone_rest(i).basis, origin));
	}
	proxy->set_motion_scale(original->get_motion_scale());
	proxy->reset_bone_poses();
}

// Where a profile bone sits in the model, from its nearest ancestor that the
// model also has.
Vector3 SkeletonRestFix::_joint_offset(int p_profile_bone) const {
	const StringName name = profile->get_bone_name(p_profile_bone);
	const int found = original->find_bone(name);
	if (found < 0) {
		return Vector3();
	}
	const Vector3 origin = original->get_bone_global_rest(found).origin;
	if (name == profile->get_root_bone()) {
		return origin;
	}
	String parent_name = profile->get_bone_parent(p_profile_bone);
	int parent = -1;
	while (parent < 0 && !parent_name.is_empty()) {
		parent = original->find_bone(parent_name);
		parent_name = profile->get_bone_parent(profile->find_bone(parent_name));
	}
	return parent < 0 ? origin : origin - original->get_bone_global_rest(parent).origin;
}

void SkeletonRestFix::_insert_modifier() {
	Entity *owner = original->get_owner();
	original->get_parent()->add_child(proxy);
	proxy->set_owner(owner);

	RetargetModifier3D *retarget = heap_new(RetargetModifier3D);
	proxy->add_child(retarget);
	retarget->set_owner(owner);
	retarget->set_name("RetargetModifier3D");

	original->set_owner(nullptr);
	original->reparent(retarget, false);
	original->set_owner(owner);
	original->set_unique_name_in_owner(true);

	retarget->set_copy_bone_skin_scale(bool(options["retarget/rest_fixer/copy_bone_skin_scale"]));
	retarget->set_use_global_pose(bool(options["retarget/rest_fixer/use_global_pose"]));
	retarget->set_profile(profile);
}

// Tracks for a bone the new skeleton does not have, or for a node below the old
// one, follow the model's skeleton to its new name.
void SkeletonRestFix::_repoint_tracks(const String &p_original_name) {
	const String shared = UNIQUE_NODE_PREFIX + proxy->get_name();
	_for_each_animation([&](const AnimationPlayer *, const StringName &, const Ref<Animation> &p_animation) {
		for (int i = 0; i < p_animation->get_track_count(); i++) {
			const EntityPath path = p_animation->track_get_path(i);
			if (path.get_name_count() == 0 || path.get_name(0) != shared) {
				continue;
			}
			const bool has_subnames = path.get_subname_count() > 0;
			if (has_subnames && proxy->find_bone(path.get_concatenated_subnames()) >= 0) {
				continue;
			}
			String moved = UNIQUE_NODE_PREFIX + p_original_name;
			for (int j = 1; j < path.get_name_count(); j++) {
				moved += "/" + path.get_name(j).string();
			}
			if (has_subnames) {
				moved += String(":") + path.get_concatenated_subnames();
			}
			p_animation->track_set_path(i, moved);
			p_animation->track_set_imported(i, true);
		}
	});
}

bool SkeletonRestFix::_has_mapped_descendant(int p_bone) const {
	Vector<int> below = skeleton->get_bone_children(p_bone);
	for (int i = 0; i < below.size(); i++) {
		const StringName name = _profile_name(below[i]);
		if (name != StringName() && profile->has_bone(name)) {
			return true;
		}
		below.append_array(skeleton->get_bone_children(below[i]));
	}
	return false;
}

void SkeletonRestFix::_find_leftovers() {
	for (int bone = 0; bone < skeleton->get_bone_count(); bone++) {
		const StringName name = _profile_name(bone);
		if (name != StringName() && !profile->has_bone(name) && !_has_mapped_descendant(bone)) {
			leftovers.insert(bone);
		}
	}
}

// The rotation a bone's rest should have, relative to its parent's new one.
Basis SkeletonRestFix::_target_basis(int p_bone) const {
	const StringName name = _profile_name(p_bone);
	if (name == StringName()) {
		return Basis();
	}
	const int parent = skeleton->get_bone_parent(p_bone);
	const Basis parent_basis = parent >= 0 ? skeleton->get_bone_global_rest(parent).basis : Basis();
	const int profile_bone = profile->find_bone(name);
	if (profile_bone >= 0) {
		return parent_basis.inverse() * reference->get_bone_global_rest(profile_bone).basis;
	}
	if (bool(options["retarget/rest_fixer/keep_global_rest_on_leftovers"]) && leftovers.has(p_bone)) {
		return parent_basis.inverse() * old_global_rests[p_bone].basis;
	}
	return Basis();
}

// Turns every bone to its target rotation while the joints stay where they are.
void SkeletonRestFix::_overwrite_rests() {
	LocalVector<Basis> changes;
	changes.resize(skeleton->get_bone_count());
	Vector<int> order = skeleton->get_parentless_bones();
	for (int i = 0; i < order.size(); i++) {
		const int bone = order[i];
		order.append_array(skeleton->get_bone_children(bone));

		const int parent = skeleton->get_bone_parent(bone);
		const Basis parent_change = parent >= 0 ? changes[parent] : Basis();
		const Basis target = _target_basis(bone);
		const Transform3D rest = skeleton->get_bone_rest(bone);
		changes[bone] = target.inverse() * parent_change * rest.basis;
		skeleton->set_bone_rest(bone, Transform3D(target, parent_change.xform(rest.origin)));
	}
}

SkeletonRestFix::RestChange SkeletonRestFix::_rest_change(int p_bone) const {
	const int parent = skeleton->get_bone_parent(p_bone);
	if (parent < 0) {
		return { old_rests[p_bone], skeleton->get_bone_rest(p_bone), Transform3D(), Transform3D() };
	}
	return { old_rests[p_bone], skeleton->get_bone_rest(p_bone), old_global_rests[parent], skeleton->get_bone_global_rest(parent) };
}

// Rewrites keys made against the old rests. True when a modifier will meet an
// animated bone that has nothing mapped below it.
bool SkeletonRestFix::_convert_tracks() {
	bool extra_bone_animated = false;
	_for_each_bone_track([&](const BoneTrack &p_track) {
		if (!_animates(p_track.skeleton)) {
			return;
		}
		const int bone = skeleton->find_bone(p_track.bone);
		// Under a modifier the model's own bones keep their rests.
		if (bone < 0 || (modifier && profile->find_bone(p_track.bone) < 0)) {
			return;
		}
		extra_bone_animated = extra_bone_animated || (modifier && leftovers.has(bone));

		const RestChange change = _rest_change(bone);
		if (p_track.type == Animation::TYPE_ROTATION_3D) {
			_convert_keys<Quaternion>(p_track, change.rotation());
		} else if (p_track.type == Animation::TYPE_SCALE_3D) {
			_convert_keys<Vector3>(p_track, change.scale());
		} else {
			_convert_keys<Vector3>(p_track, [&](const Vector3 &p_value) { return change.key_position(p_value); });
		}
	});
	return extra_bone_animated;
}

bool SkeletonRestFix::_resets_poses() const {
	return bool(options.get("retarget/rest_fixer/reset_all_bone_poses_after_import", true));
}

// Keeps the imported pose looking the same under the new bone rolls.
void SkeletonRestFix::_convert_poses() {
	for (int bone = 0; bone < skeleton->get_bone_count(); bone++) {
		const RestChange change = _rest_change(bone);
		skeleton->set_bone_pose_rotation(bone, change.rotation()(skeleton->get_bone_pose_rotation(bone)));
		skeleton->set_bone_pose_scale(bone, change.scale()(skeleton->get_bone_pose_scale(bone)));
		skeleton->set_bone_pose_position(bone, change.pose_position(skeleton->get_bone_pose_position(bone)));
	}
}
