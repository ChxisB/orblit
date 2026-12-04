/**************************************************************************/
/*  skeleton_rest_fix_silhouette.cpp                                      */

#include "editor/import/spatial/skeleton_rest_fix.h"

namespace {

// Bones in breadth first order, so a parent always comes before its children.
Vector<int> rest_fix_parents_first(const Skeleton3D *p_skeleton) {
	Vector<int> order = p_skeleton->get_parentless_bones();
	for (int i = 0; i < order.size(); i++) {
		order.append_array(p_skeleton->get_bone_children(order[i]));
	}
	return order;
}

} // namespace

// The path this animation's tracks use for the skeleton, or empty.
String SkeletonRestFix::_skeleton_path(const AnimationPlayer *p_player, const Ref<Animation> &p_animation) const {
	for (int i = 0; i < p_animation->get_track_count(); i++) {
		if (_is_bone_track(p_animation, i) && Object::cast_to<Skeleton3D>(_track_node(p_player, p_animation, i)) == skeleton) {
			return String(p_animation->track_get_path(i).get_concatenated_names());
		}
	}
	return String();
}

// Keys a rotation for every mapped bone an animation leaves alone, because the
// rest it would fall back to differs between models.
void SkeletonRestFix::_add_missing_rotation_tracks() {
	_for_each_animation([&](const AnimationPlayer *p_player, const StringName &p_name, const Ref<Animation> &p_animation) {
		// Libraries the importer makes are left alone.
		if (String(p_name).contains_char('/')) {
			return;
		}
		const String path = _skeleton_path(p_player, p_animation);
		if (path.is_empty()) {
			return;
		}
		for (int i = 0; i < reference->get_bone_count(); i++) {
			const String name = _mapped_name(reference->get_bone_name(i));
			const int bone = name.is_empty() ? -1 : skeleton->find_bone(name);
			const String track_path = path + ":" + name;
			if (bone == -1 || p_animation->find_track(track_path, Animation::TYPE_ROTATION_3D) != -1) {
				continue;
			}
			const int track = p_animation->add_track(Animation::TYPE_ROTATION_3D);
			p_animation->track_set_path(track, track_path);
			p_animation->track_set_imported(track, true);
			p_animation->rotation_track_insert_key(track, 0, skeleton->get_bone_rest(bone).basis.get_rotation_quaternion());
		}
	});
}

// Where the reference and the model say this bone points. False when the bone
// has no tail to compare.
bool SkeletonRestFix::_find_tails(int p_profile_bone, Vector3 &r_wanted, Vector3 &r_actual) const {
	Vector<int> targets;
	switch (profile->get_tail_direction(p_profile_bone)) {
		case SkeletonProfile::TAIL_DIRECTION_AVERAGE_CHILDREN: {
			targets = reference->get_bone_children(p_profile_bone);
		} break;
		case SkeletonProfile::TAIL_DIRECTION_SPECIFIC_CHILD: {
			const int child = reference->find_bone(profile->get_bone_tail(p_profile_bone));
			if (child >= 0) {
				targets.push_back(child);
			}
		} break;
		default:
			break;
	}
	for (int target : targets) {
		const int bone = _mapped_bone(target);
		if (bone < 0) {
			return false;
		}
		r_wanted += reference->get_bone_global_rest(target).origin;
		r_actual += skeleton->get_bone_global_rest(bone).origin;
	}
	if (targets.is_empty()) {
		return false;
	}
	r_wanted /= targets.size();
	r_actual /= targets.size();
	return true;
}

// Turns a bone until it points where the reference pose points.
void SkeletonRestFix::_align_bone(int p_profile_bone, float p_threshold) {
	const int bone = _mapped_bone(p_profile_bone);
	Vector3 wanted_tail;
	Vector3 actual_tail;
	if (bone < 0 || !_find_tails(p_profile_bone, wanted_tail, actual_tail)) {
		return;
	}
	Vector3 wanted = wanted_tail - reference->get_bone_global_rest(p_profile_bone).origin;
	Vector3 actual = actual_tail - skeleton->get_bone_global_rest(bone).origin;
	if (Math::is_zero_approx(wanted.length_squared()) || Math::is_zero_approx(actual.length_squared())) {
		return;
	}
	wanted.normalize();
	actual.normalize();
	if (Math::abs(Math::rad_to_deg(actual.angle_to(wanted))) > p_threshold) {
		// The turn is found in skeleton space and applied in the parent's.
		const int parent = skeleton->get_bone_parent(bone);
		const Basis parent_basis = parent >= 0 ? skeleton->get_bone_global_rest(parent).basis : Basis();
		const Basis turn = Basis(Quaternion(actual, wanted));
		const Transform3D rest = skeleton->get_bone_rest(bone);
		skeleton->set_bone_rest(bone, Transform3D(parent_basis.inverse() * turn * parent_basis * rest.basis, rest.origin));
	}
}

// Raises or lowers the bone that position tracks are scaled from. It is looked
// up by the profile's name, so it has to be renamed.
void SkeletonRestFix::_adjust_base_height() {
	const float height = options["retarget/rest_fixer/fix_silhouette/base_height_adjustment"];
	const StringName base = profile->get_scale_base_bone();
	const int bone = skeleton->find_bone(base);
	if (Math::is_zero_approx(height) || bone < 0) {
		return;
	}
	Vector3 lift = Vector3(0, height, 0);
	const int parent = skeleton->get_bone_parent(bone);
	if (parent >= 0) {
		lift = skeleton->get_bone_global_rest(parent).basis.get_rotation_quaternion().xform_inv(lift);
	}
	const Transform3D rest = skeleton->get_bone_rest(bone);
	skeleton->set_bone_rest(bone, Transform3D(rest.basis, rest.origin + lift));

	_for_each_bone_track([&](const BoneTrack &p_track) {
		if (p_track.skeleton == skeleton && p_track.type == Animation::TYPE_POSITION_3D && p_track.bone == base) {
			_convert_keys<Vector3>(p_track, [&](const Vector3 &p_value) { return p_value + lift; });
		}
	});
}

void SkeletonRestFix::_fix_silhouette() {
	const Array filter = options["retarget/rest_fixer/fix_silhouette/filter"];
	const float threshold = options["retarget/rest_fixer/fix_silhouette/threshold"];
	for (int bone : rest_fix_parents_first(reference)) {
		if (!filter.has(reference->get_bone_name(bone))) {
			_align_bone(bone, threshold);
		}
	}
	_adjust_base_height();

	for (int i = 0; i < skeleton->get_bone_count(); i++) {
		alignment_change[i] = unaligned_global_rests[i] * skeleton->get_bone_global_rest(i).affine_inverse();
	}
	rests_changed = true;
}
