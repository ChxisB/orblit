/**************************************************************************/
/*  retarget_modifier_spatial.cpp                                              */

#include "retarget_modifier_spatial.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

PackedStringArray RetargetModifier3D::get_configuration_warnings() const {
	PackedStringArray warnings = SkeletonModifier3D::get_configuration_warnings();
	if (child_skeletons.is_empty()) {
		warnings.push_back(RTR("There is no child Skeleton3D!"));
	}
	return warnings;
}

/// Caching

void RetargetModifier3D::_profile_changed(Ref<SkeletonProfile> in_old, Ref<SkeletonProfile> in_new) {
	if (in_old.is_valid() && in_old->is_connected(CACHED_NAME("profile_updated"), member_callable(this, &RetargetModifier3D::cache_rests_with_reset))) {
		in_old->disconnect(CACHED_NAME("profile_updated"), member_callable(this, &RetargetModifier3D::cache_rests_with_reset));
	}
	profile = in_new;
	if (in_new.is_valid() && !in_new->is_connected(CACHED_NAME("profile_updated"), member_callable(this, &RetargetModifier3D::cache_rests_with_reset))) {
		in_new->connect(CACHED_NAME("profile_updated"), member_callable(this, &RetargetModifier3D::cache_rests_with_reset));
	}
	cache_rests_with_reset();
}

void RetargetModifier3D::_skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) {
	if (in_old && in_old->is_connected(CACHED_NAME("rest_updated"), member_callable(this, &RetargetModifier3D::cache_rests))) {
		in_old->disconnect(CACHED_NAME("rest_updated"), member_callable(this, &RetargetModifier3D::cache_rests));
	}
	if (in_new && !in_new->is_connected(CACHED_NAME("rest_updated"), member_callable(this, &RetargetModifier3D::cache_rests))) {
		in_new->connect(CACHED_NAME("rest_updated"), member_callable(this, &RetargetModifier3D::cache_rests));
	}
	cache_rests();
}

void RetargetModifier3D::cache_rests_with_reset() {
	_reset_child_skeleton_poses();
	cache_rests();
}

void RetargetModifier3D::cache_rests() {
	source_bone_ids.clear();

	Skeleton3D *source_skeleton = get_skeleton();
	if (profile.is_null() || !source_skeleton) {
		return;
	}

	PackedStringArray bone_names = profile->get_bone_names();
	for (const String &E : bone_names) {
		source_bone_ids.push_back(source_skeleton->find_bone(E));
	}

	for (int i = 0; i < child_skeletons.size(); i++) {
		_update_child_skeleton_rests(i);
	}
}

Vector<RetargetModifier3D::RetargetBoneInfo> RetargetModifier3D::cache_bone_global_rests(Skeleton3D *in_skeleton) {
	// Retarget global pose in model space:
	// tgt_global_pose.basis = src_global_pose.basis * src_rest.basis.inv * src_parent_global_rest.basis.inv * tgt_parent_global_rest.basis * tgt_rest.basis
	// tgt_global_pose.origin = src_global_pose.origin
	Skeleton3D *source_skeleton = get_skeleton();
	Vector<RetargetBoneInfo> bone_rests;
	if (profile.is_null() || !source_skeleton) {
		return bone_rests;
	}
	PackedStringArray bone_names = profile->get_bone_names();
	for (const String &E : bone_names) {
		RetargetBoneInfo rbi;
		int source_bone_id = source_skeleton->find_bone(E);
		if (source_bone_id >= 0) {
			Transform3D parent_global_rest;
			int bone_parent = source_skeleton->get_bone_parent(source_bone_id);
			if (bone_parent >= 0) {
				parent_global_rest = source_skeleton->get_bone_global_rest(bone_parent);
			}
			rbi.post_basis = source_skeleton->get_bone_rest(source_bone_id).basis.inverse() * parent_global_rest.basis.inverse();
		}
		int target_bone_id = in_skeleton->find_bone(E);
		rbi.bone_id = target_bone_id;
		if (target_bone_id >= 0) {
			Transform3D parent_global_rest;
			int bone_parent = in_skeleton->get_bone_parent(target_bone_id);
			if (bone_parent >= 0) {
				parent_global_rest = in_skeleton->get_bone_global_rest(bone_parent);
			}
			rbi.post_basis = rbi.post_basis * parent_global_rest.basis * in_skeleton->get_bone_rest(target_bone_id).basis;
		}
		bone_rests.push_back(rbi);
	}
	return bone_rests;
}

Vector<RetargetModifier3D::RetargetBoneInfo> RetargetModifier3D::cache_bone_rests(Skeleton3D *in_skeleton) {
	// Retarget pose in model space:
	// tgt_pose.basis = tgt_parent_global_rest.basis.inv * src_parent_global_rest.basis * src_pose.basis * src_rest.basis.inv * src_parent_global_rest.basis.inv * tgt_parent_global_rest.basis * tgt_rest.basis
	// tgt_pose.origin = tgt_parent_global_rest.basis.inv.xform(src_parent_global_rest.basis.xform(src_pose.origin - src_rest.origin)) + tgt_rest.origin
	Skeleton3D *source_skeleton = get_skeleton();
	Vector<RetargetBoneInfo> bone_rests;
	if (profile.is_null() || !source_skeleton) {
		return bone_rests;
	}
	PackedStringArray bone_names = profile->get_bone_names();
	for (const String &E : bone_names) {
		RetargetBoneInfo rbi;
		int source_bone_id = source_skeleton->find_bone(E);
		if (source_bone_id >= 0) {
			Transform3D parent_global_rest;
			int bone_parent = source_skeleton->get_bone_parent(source_bone_id);
			if (bone_parent >= 0) {
				parent_global_rest = source_skeleton->get_bone_global_rest(bone_parent);
			}
			rbi.pre_basis = parent_global_rest.basis;
			rbi.post_basis = source_skeleton->get_bone_rest(source_bone_id).basis.inverse() * parent_global_rest.basis.inverse();
		}

		int target_bone_id = in_skeleton->find_bone(E);
		rbi.bone_id = target_bone_id;
		if (target_bone_id >= 0) {
			Transform3D parent_global_rest;
			int bone_parent = in_skeleton->get_bone_parent(target_bone_id);
			if (bone_parent >= 0) {
				parent_global_rest = in_skeleton->get_bone_global_rest(bone_parent);
			}
			rbi.pre_basis = parent_global_rest.basis.inverse() * rbi.pre_basis;
			rbi.post_basis = rbi.post_basis * parent_global_rest.basis * in_skeleton->get_bone_rest(target_bone_id).basis;
		}
		bone_rests.push_back(rbi);
	}
	return bone_rests;
}

void RetargetModifier3D::_update_child_skeleton_rests(int in_child_skeleton_idx) {
	RETURN_IF_BAD_INDEX(in_child_skeleton_idx, child_skeletons.size());
	Skeleton3D *c = ObjectRegistry::get_instance<Skeleton3D>(child_skeletons[in_child_skeleton_idx].skeleton_id);
	if (!c) {
		return;
	}
	if (use_global_pose) {
		child_skeletons.write[in_child_skeleton_idx].humanoid_bone_rests = cache_bone_global_rests(c);
	} else {
		child_skeletons.write[in_child_skeleton_idx].humanoid_bone_rests = cache_bone_rests(c);
	}
}

void RetargetModifier3D::_update_child_skeletons() {
	_reset_child_skeletons();

	for (int i = 0; i < get_child_count(); i++) {
		RetargetInfo ri;
		Skeleton3D *c = Object::cast_to<Skeleton3D>(get_child(i));
		if (c) {
			int id = child_skeletons.size();
			ri.skeleton_id = c->get_instance_id();
			child_skeletons.push_back(ri);
			c->connect(CACHED_NAME("rest_updated"), member_callable(this, &RetargetModifier3D::_update_child_skeleton_rests).bind(id));
		}
	}

	cache_rests();
	update_configuration_warnings();
}

void RetargetModifier3D::_reset_child_skeleton_poses() {
	for (const RetargetInfo &E : child_skeletons) {
		Skeleton3D *c = ObjectRegistry::get_instance<Skeleton3D>(E.skeleton_id);
		if (!c) {
			continue;
		}
		if (c->is_connected(CACHED_NAME("rest_updated"), member_callable(this, &RetargetModifier3D::_update_child_skeleton_rests))) {
			c->disconnect(CACHED_NAME("rest_updated"), member_callable(this, &RetargetModifier3D::_update_child_skeleton_rests));
		}
		for (const RetargetBoneInfo &F : E.humanoid_bone_rests) {
			if (F.bone_id < 0) {
				continue;
			}
			c->reset_bone_pose(F.bone_id, copy_bone_skin_scale);
		}
	}
}

void RetargetModifier3D::_reset_child_skeletons() {
	_reset_child_skeleton_poses();
	child_skeletons.clear();
}

#ifdef TOOLS_ENABLED
void RetargetModifier3D::_force_update_child_skeletons() {
	for (const RetargetInfo &E : child_skeletons) {
		Skeleton3D *c = ObjectRegistry::get_instance<Skeleton3D>(E.skeleton_id);
		if (!c) {
			continue;
		}
		c->force_update_all_dirty_bones();
		c->emit_signal(SCENE_NAME(skeleton_updated));
	}
}
#endif // TOOLS_ENABLED

/// General functions

void RetargetModifier3D::add_child_notify(Entity *in_child) {
	if (Object::cast_to<Skeleton3D>(in_child)) {
		_update_child_skeletons();
	}
}

void RetargetModifier3D::move_child_notify(Entity *in_child) {
	if (Object::cast_to<Skeleton3D>(in_child)) {
		_update_child_skeletons();
	}
}

void RetargetModifier3D::remove_child_notify(Entity *in_child) {
	if (Object::cast_to<Skeleton3D>(in_child)) {
		// Reset after process.
		member_callable(this, &RetargetModifier3D::_update_child_skeletons).call_deferred();
	}
}

void RetargetModifier3D::_validate_property(PropertyInfo &in_property) const {
	if (use_global_pose) {
		if (in_property.name == "enable") {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}

void RetargetModifier3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_profile", "profile"), &RetargetModifier3D::set_profile);
	ClassRegistry::bind_method(D_METHOD("get_profile"), &RetargetModifier3D::get_profile);
	ClassRegistry::bind_method(D_METHOD("set_copy_bone_skin_scale", "enabled"), &RetargetModifier3D::set_copy_bone_skin_scale);
	ClassRegistry::bind_method(D_METHOD("is_copying_bone_skin_scale"), &RetargetModifier3D::is_copying_bone_skin_scale);
	ClassRegistry::bind_method(D_METHOD("set_use_global_pose", "use_global_pose"), &RetargetModifier3D::set_use_global_pose);
	ClassRegistry::bind_method(D_METHOD("is_using_global_pose"), &RetargetModifier3D::is_using_global_pose);
	ClassRegistry::bind_method(D_METHOD("set_enable_flags", "enable_flags"), &RetargetModifier3D::set_enable_flags);
	ClassRegistry::bind_method(D_METHOD("get_enable_flags"), &RetargetModifier3D::get_enable_flags);

	ClassRegistry::bind_method(D_METHOD("set_position_enabled", "enabled"), &RetargetModifier3D::set_position_enabled);
	ClassRegistry::bind_method(D_METHOD("is_position_enabled"), &RetargetModifier3D::is_position_enabled);
	ClassRegistry::bind_method(D_METHOD("set_rotation_enabled", "enabled"), &RetargetModifier3D::set_rotation_enabled);
	ClassRegistry::bind_method(D_METHOD("is_rotation_enabled"), &RetargetModifier3D::is_rotation_enabled);
	ClassRegistry::bind_method(D_METHOD("set_scale_enabled", "enabled"), &RetargetModifier3D::set_scale_enabled);
	ClassRegistry::bind_method(D_METHOD("is_scale_enabled"), &RetargetModifier3D::is_scale_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "profile", PROPERTY_HINT_RESOURCE_TYPE, SkeletonProfile::get_static_class_name()), "set_profile", "get_profile");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "copy_bone_skin_scale"), "set_copy_bone_skin_scale", "is_copying_bone_skin_scale");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_global_pose"), "set_use_global_pose", "is_using_global_pose");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "enable", PROPERTY_HINT_FLAGS, "Position,Rotation,Scale"), "set_enable_flags", "get_enable_flags");

	BIND_FLAG_VALUE(TRANSFORM_FLAG_POSITION);
	BIND_FLAG_VALUE(TRANSFORM_FLAG_ROTATION);
	BIND_FLAG_VALUE(TRANSFORM_FLAG_SCALE);
	BIND_FLAG_VALUE(TRANSFORM_FLAG_ALL);
}

void RetargetModifier3D::_set_active(bool in_active) {
	if (!in_active) {
		_reset_child_skeleton_poses();
	}
}

void RetargetModifier3D::_retarget_global_pose() {
	Skeleton3D *source_skeleton = get_skeleton();
	if (profile.is_null() || !source_skeleton) {
		return;
	}

	LocalVector<Transform3D> source_poses;
	if (influence < 1.0) {
		for (int source_bone_id : source_bone_ids) {
			source_poses.push_back(source_bone_id < 0 ? Transform3D() : source_skeleton->get_bone_global_rest(source_bone_id).interpolate_with(source_skeleton->get_bone_global_pose(source_bone_id), influence));
		}
	} else {
		for (int source_bone_id : source_bone_ids) {
			source_poses.push_back(source_bone_id < 0 ? Transform3D() : source_skeleton->get_bone_global_pose(source_bone_id));
		}
	}

	for (const RetargetInfo &E : child_skeletons) {
		Skeleton3D *target_skeleton = ObjectRegistry::get_instance<Skeleton3D>(E.skeleton_id);
		if (!target_skeleton) {
			continue;
		}
		for (int i = 0; i < source_bone_ids.size(); i++) {
			int target_bone_id = E.humanoid_bone_rests[i].bone_id;
			if (target_bone_id < 0) {
				continue;
			}
			Transform3D retarget_pose = source_poses[i];
			retarget_pose.basis = retarget_pose.basis * E.humanoid_bone_rests[i].post_basis;
			target_skeleton->set_bone_global_pose(target_bone_id, retarget_pose);
		}
	}
}

void RetargetModifier3D::_retarget_pose() {
	Skeleton3D *source_skeleton = get_skeleton();
	if (profile.is_null() || !source_skeleton) {
		return;
	}

	LocalVector<Transform3D> source_poses;
	if (influence < 1.0) {
		for (int source_bone_id : source_bone_ids) {
			source_poses.push_back(source_bone_id < 0 ? Transform3D() : source_skeleton->get_bone_rest(source_bone_id).interpolate_with(source_skeleton->get_bone_pose(source_bone_id), influence));
		}
	} else {
		for (int source_bone_id : source_bone_ids) {
			source_poses.push_back(source_bone_id < 0 ? Transform3D() : source_skeleton->get_bone_pose(source_bone_id));
		}
	}

	for (const RetargetInfo &E : child_skeletons) {
		Skeleton3D *target_skeleton = ObjectRegistry::get_instance<Skeleton3D>(E.skeleton_id);
		if (!target_skeleton) {
			continue;
		}
		float motion_scale_ratio = target_skeleton->get_motion_scale() / source_skeleton->get_motion_scale();
		for (int i = 0; i < source_bone_ids.size(); i++) {
			int target_bone_id = E.humanoid_bone_rests[i].bone_id;
			if (target_bone_id < 0 || source_bone_ids[i] < 0) {
				continue;
			}

			Transform3D extracted_transform = source_poses[i];
			extracted_transform.basis = E.humanoid_bone_rests[i].pre_basis * extracted_transform.basis * E.humanoid_bone_rests[i].post_basis;
			extracted_transform.origin = E.humanoid_bone_rests[i].pre_basis.xform((extracted_transform.origin - source_skeleton->get_bone_rest(source_bone_ids[i]).origin) * motion_scale_ratio) + target_skeleton->get_bone_rest(target_bone_id).origin;

			if (enable_flags.has_flag(TRANSFORM_FLAG_POSITION)) {
				target_skeleton->set_bone_pose_position(target_bone_id, extracted_transform.origin);
			}
			if (enable_flags.has_flag(TRANSFORM_FLAG_ROTATION)) {
				target_skeleton->set_bone_pose_rotation(target_bone_id, extracted_transform.basis.get_rotation_quaternion());
			}
			if (enable_flags.has_flag(TRANSFORM_FLAG_SCALE)) {
				target_skeleton->set_bone_pose_scale(target_bone_id, extracted_transform.basis.get_scale());
			}
		}
	}
}

void RetargetModifier3D::_retarget_skin_scale() {
	Skeleton3D *source_skeleton = get_skeleton();
	if (profile.is_null() || !source_skeleton) {
		return;
	}

	LocalVector<Vector3> source_skin_scales;
	for (int source_bone_id : source_bone_ids) {
		Vector3 skin_scale = source_bone_id < 0 ? DEFAULT_SKIN_SCALE : source_skeleton->get_bone_skin_scale(source_bone_id);
		source_skin_scales.push_back(influence < 1.0 ? DEFAULT_SKIN_SCALE.lerp(skin_scale, influence) : skin_scale);
	}

	for (const RetargetInfo &E : child_skeletons) {
		Skeleton3D *target_skeleton = ObjectRegistry::get_instance<Skeleton3D>(E.skeleton_id);
		if (!target_skeleton) {
			continue;
		}
		for (int i = 0; i < source_bone_ids.size(); i++) {
			int target_bone_id = E.humanoid_bone_rests[i].bone_id;
			if (target_bone_id < 0 || source_bone_ids[i] < 0) {
				continue;
			}

			Vector3 skin_scale = source_skin_scales[i];
			if (!skin_scale.is_equal_approx(DEFAULT_SKIN_SCALE)) {
				Basis to_target = E.humanoid_bone_rests[i].post_basis.orthonormalized();
				if (!to_target.is_equal_approx(Basis())) {
					skin_scale = (to_target.transposed() * Basis().scaled(skin_scale) * to_target).get_scale();
				}
			}
			if (!target_skeleton->get_bone_skin_scale(target_bone_id).is_equal_approx(skin_scale)) {
				target_skeleton->set_bone_skin_scale(target_bone_id, skin_scale);
			}
		}
	}
}

void RetargetModifier3D::_process_modification(double in_delta_arg) {
	if (use_global_pose) {
		_retarget_global_pose();
	} else {
		_retarget_pose();
	}
	if (copy_bone_skin_scale) {
		_retarget_skin_scale();
	}
}

void RetargetModifier3D::set_profile(Ref<SkeletonProfile> in_profile) {
	if (profile == in_profile) {
		return;
	}
	_profile_changed(profile, in_profile);
}

Ref<SkeletonProfile> RetargetModifier3D::get_profile() const {
	return profile;
}

void RetargetModifier3D::set_copy_bone_skin_scale(bool in_enabled) {
	if (copy_bone_skin_scale != in_enabled) {
		_reset_child_skeleton_poses();
	}
	copy_bone_skin_scale = in_enabled;
}

bool RetargetModifier3D::is_copying_bone_skin_scale() const {
	return copy_bone_skin_scale;
}

void RetargetModifier3D::set_use_global_pose(bool in_use_global_pose) {
	if (use_global_pose == in_use_global_pose) {
		return;
	}

	use_global_pose = in_use_global_pose;
	cache_rests_with_reset();

	notify_property_list_changed();
}

bool RetargetModifier3D::is_using_global_pose() const {
	return use_global_pose;
}

void RetargetModifier3D::set_enable_flags(BitField<TransformFlag> in_enable_flag) {
	if (enable_flags != in_enable_flag) {
		_reset_child_skeleton_poses();
	}
	enable_flags = in_enable_flag;
}

BitField<RetargetModifier3D::TransformFlag> RetargetModifier3D::get_enable_flags() const {
	return enable_flags;
}

void RetargetModifier3D::set_position_enabled(bool in_enabled) {
	if (enable_flags.has_flag(TRANSFORM_FLAG_POSITION) != in_enabled) {
		_reset_child_skeleton_poses();
	}
	if (in_enabled) {
		enable_flags.set_flag(TRANSFORM_FLAG_POSITION);
	} else {
		enable_flags.clear_flag(TRANSFORM_FLAG_POSITION);
	}
}

bool RetargetModifier3D::is_position_enabled() const {
	return enable_flags.has_flag(TRANSFORM_FLAG_POSITION);
}

void RetargetModifier3D::set_rotation_enabled(bool in_enabled) {
	if (enable_flags.has_flag(TRANSFORM_FLAG_ROTATION) != in_enabled) {
		_reset_child_skeleton_poses();
	}
	if (in_enabled) {
		enable_flags.set_flag(TRANSFORM_FLAG_ROTATION);
	} else {
		enable_flags.clear_flag(TRANSFORM_FLAG_ROTATION);
	}
}

bool RetargetModifier3D::is_rotation_enabled() const {
	return enable_flags.has_flag(TRANSFORM_FLAG_ROTATION);
}

void RetargetModifier3D::set_scale_enabled(bool in_enabled) {
	if (enable_flags.has_flag(TRANSFORM_FLAG_SCALE) != in_enabled) {
		_reset_child_skeleton_poses();
	}
	if (in_enabled) {
		enable_flags.set_flag(TRANSFORM_FLAG_SCALE);
	} else {
		enable_flags.clear_flag(TRANSFORM_FLAG_SCALE);
	}
}

bool RetargetModifier3D::is_scale_enabled() const {
	return enable_flags.has_flag(TRANSFORM_FLAG_SCALE);
}

void RetargetModifier3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_update_child_skeletons();
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			_reset_child_skeletons();
		} break;
	}
}

RetargetModifier3D::RetargetModifier3D() {
}

RetargetModifier3D::~RetargetModifier3D() {
}
