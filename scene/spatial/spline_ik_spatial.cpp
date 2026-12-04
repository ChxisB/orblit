/**************************************************************************/
/*  spline_ik_spatial.cpp                                                      */

#include "spline_ik_spatial.h"

#include "core/object/class_registry.h"
#include "scene/spatial/path_spatial.h"

bool SplineIK3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "path_3d") {
			set_path_3d(which, in_value);
		} else if (what == "tilt_enabled") {
			set_tilt_enabled(which, in_value);
		} else if (what == "tilt_fade_in") {
			set_tilt_fade_in(which, in_value);
		} else if (what == "tilt_fade_out") {
			set_tilt_fade_out(which, in_value);
		} else {
			return false;
		}
	}
	return true;
}

bool SplineIK3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "path_3d") {
			out_ret = get_path_3d(which);
		} else if (what == "tilt_enabled") {
			out_ret = is_tilt_enabled(which);
		} else if (what == "tilt_fade_in") {
			out_ret = get_tilt_fade_in(which);
		} else if (what == "tilt_fade_out") {
			out_ret = get_tilt_fade_out(which);
		} else {
			return false;
		}
	}
	return true;
}

void SplineIK3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	LocalVector<PropertyInfo> props;
	for (uint32_t i = 0; i < settings.size(); i++) {
		String path = "settings/" + itos(i) + "/";
		props.push_back(PropertyInfo(Variant::ENTITY_PATH, path + "path_3d", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Path3D"));
		props.push_back(PropertyInfo(Variant::BOOL, path + "tilt_enabled"));
		props.push_back(PropertyInfo(Variant::INT, path + "tilt_fade_in", PROPERTY_HINT_RANGE, "-1,100,1,or_greater"));
		props.push_back(PropertyInfo(Variant::INT, path + "tilt_fade_out", PROPERTY_HINT_RANGE, "-1,100,1,or_greater"));
	}

	for (PropertyInfo &p : props) {
		_validate_dynamic_prop(p);
		in_list_arg->push_back(p);
	}

	ChainIK3D::get_property_list(in_list_arg);
}

void SplineIK3D::_validate_dynamic_prop(PropertyInfo &in_property) const {
	PackedStringArray split = in_property.name.split("/");
	if (split.size() > 2 && split[0] == "settings") {
		int which = split[1].to_int();
		if (split[2].begins_with("tilt_") && get_path_3d(which).is_empty()) {
			in_property.usage = PROPERTY_USAGE_NONE;
		} else if (split[2].begins_with("tilt_fade_") && !is_tilt_enabled(which)) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}

PackedStringArray SplineIK3D::get_configuration_warnings() const {
	PackedStringArray warnings = SkeletonModifier3D::get_configuration_warnings();
	for (uint32_t i = 0; i < sp_settings.size(); i++) {
		if (sp_settings[i]->path_3d.is_empty()) {
			warnings.push_back(RTR("Detecting settings with no Path3D set! SplineIK3D must have a Path3D to work."));
			break;
		}
	}
	return warnings;
}

// Setting.

void SplineIK3D::set_path_3d(int in_index, const EntityPath &in_path_3d) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	sp_settings[in_index]->path_3d = in_path_3d;
	if (should_check_node_path() && !in_path_3d.is_empty() && !Object::cast_to<Path3D>(get_entity_or_null(in_path_3d))) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Path3D '" + String(in_path_3d) + "' not found.");
	}
	notify_property_list_changed();
	update_configuration_warnings();
}

EntityPath SplineIK3D::get_path_3d(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), EntityPath());
	return sp_settings[in_index]->path_3d;
}

void SplineIK3D::set_tilt_enabled(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	sp_settings[in_index]->tilt_enabled = in_enabled;
	notify_property_list_changed();
}

bool SplineIK3D::is_tilt_enabled(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	return sp_settings[in_index]->tilt_enabled;
}

void SplineIK3D::set_tilt_fade_in(int in_index, int in_size_arg) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	sp_settings[in_index]->tilt_fade_in = in_size_arg;
}

int SplineIK3D::get_tilt_fade_in(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return sp_settings[in_index]->tilt_fade_in;
}

void SplineIK3D::set_tilt_fade_out(int in_index, int in_size_arg) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	sp_settings[in_index]->tilt_fade_out = in_size_arg;
}

int SplineIK3D::get_tilt_fade_out(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return sp_settings[in_index]->tilt_fade_out;
}

// Individual joints.

void SplineIK3D::_set_joint_count(int in_index, int in_count) {
	LocalVector<double> &twists = sp_settings[in_index]->twists;
	twists.resize(in_count);
	LocalVector<double> &accum = sp_settings[in_index]->chain_length_accum;
	accum.resize(in_count);
}

void SplineIK3D::register_members() {
	// Setting.
	ClassRegistry::bind_method(D_METHOD("set_path_3d", "index", "path_3d"), &SplineIK3D::set_path_3d);
	ClassRegistry::bind_method(D_METHOD("get_path_3d", "index"), &SplineIK3D::get_path_3d);
	ClassRegistry::bind_method(D_METHOD("set_tilt_enabled", "index", "enabled"), &SplineIK3D::set_tilt_enabled);
	ClassRegistry::bind_method(D_METHOD("is_tilt_enabled", "index"), &SplineIK3D::is_tilt_enabled);
	ClassRegistry::bind_method(D_METHOD("set_tilt_fade_in", "index", "size"), &SplineIK3D::set_tilt_fade_in);
	ClassRegistry::bind_method(D_METHOD("get_tilt_fade_in", "index"), &SplineIK3D::get_tilt_fade_in);
	ClassRegistry::bind_method(D_METHOD("set_tilt_fade_out", "index", "size"), &SplineIK3D::set_tilt_fade_out);
	ClassRegistry::bind_method(D_METHOD("get_tilt_fade_out", "index"), &SplineIK3D::get_tilt_fade_out);

	ADD_ARRAY_COUNT("Settings", "setting_count", "set_setting_count", "get_setting_count", "settings/");
}

void SplineIK3D::_init_joints(Skeleton3D *in_skeleton, int in_index) {
	SplineIK3DSetting *setting = sp_settings[in_index];
	cached_space = in_skeleton->get_global_transform_interpolated();
	if (!setting->simulation_dirty) {
		if (mutable_bone_axes) {
			_update_bone_axis(in_skeleton, in_index);
		}
		return;
	}
	for (uint32_t i = 0; i < setting->solver_info_list.size(); i++) {
		heap_delete(setting->solver_info_list[i]);
	}
	setting->solver_info_list.clear();
	setting->solver_info_list.resize_initialized(setting->joints.size());
	setting->chain.clear();
	bool extend_end_bone = setting->extend_end_bone && setting->end_bone_length > 0;
	double accum = 0.0;
	for (uint32_t i = 0; i < setting->joints.size(); i++) {
		setting->chain.push_back(in_skeleton->get_bone_global_pose(setting->joints[i].bone).origin);
		bool last = i == setting->joints.size() - 1;
		if (last && extend_end_bone && setting->end_bone_length > 0) {
			Vector3 axis = IKModifier3D::get_bone_axis(in_skeleton, setting->end_bone.bone, setting->end_bone_direction, mutable_bone_axes);
			if (axis.is_zero_approx()) {
				setting->chain_length_accum[i] = accum;
				continue;
			}
			setting->solver_info_list[i] = heap_new(IKModifier3DSolverInfo);
			setting->solver_info_list[i]->forward_vector = axis.normalized();
			setting->solver_info_list[i]->length = setting->end_bone_length;
			setting->chain.push_back(in_skeleton->get_bone_global_pose(setting->joints[i].bone).xform(axis * setting->end_bone_length));
		} else if (!last) {
			Vector3 axis = in_skeleton->get_bone_rest(setting->joints[i + 1].bone).origin;
			if (axis.is_zero_approx()) {
				setting->chain_length_accum[i] = accum;
				continue; // Means always we need to check solver info, but `!solver_info` means that the bone is zero length, so IK should skip it in the all process.
			}
			setting->solver_info_list[i] = heap_new(IKModifier3DSolverInfo);
			setting->solver_info_list[i]->forward_vector = axis.normalized();
			setting->solver_info_list[i]->length = axis.length();
		}
		if (setting->solver_info_list[i]) {
			accum += setting->solver_info_list[i]->length;
		}
		setting->chain_length_accum[i] = accum;
	}

	if (mutable_bone_axes) {
		_update_bone_axis(in_skeleton, in_index);
#ifdef TOOLS_ENABLED
	} else {
		_make_gizmo_dirty();
#endif // TOOLS_ENABLED
	}

	setting->init_current_joint_rotations(in_skeleton);

	setting->simulation_dirty = false;
}

void SplineIK3D::_make_simulation_dirty(int in_index) {
	SplineIK3DSetting *setting = sp_settings[in_index];
	if (!setting) {
		return;
	}
	setting->simulation_dirty = true;
}

void SplineIK3D::_update_bone_axis(Skeleton3D *in_skeleton, int in_index) {
#ifdef TOOLS_ENABLED
	bool changed = false;
#endif // TOOLS_ENABLED
	SplineIK3DSetting *setting = sp_settings[in_index];
	const LocalVector<BoneJoint> &joints = setting->joints;
	const LocalVector<IKModifier3DSolverInfo *> &solver_info_list = setting->solver_info_list;
	int len = (int)solver_info_list.size() - 1;
	for (int j = 0; j < len; j++) {
		if (!solver_info_list[j]) {
			continue;
		}
		Vector3 axis = in_skeleton->get_bone_pose(joints[j + 1].bone).origin;
		if (axis.is_zero_approx()) {
			continue;
		}
		// Less computing.
#ifdef TOOLS_ENABLED
		if (!changed) {
			Vector3 old_v = solver_info_list[j]->forward_vector;
			solver_info_list[j]->forward_vector = axis.normalized();
			changed = changed || !old_v.is_equal_approx(solver_info_list[j]->forward_vector);
			float old_l = solver_info_list[j]->length;
			solver_info_list[j]->length = axis.length();
			changed = changed || !Math::is_equal_approx(old_l, solver_info_list[j]->length);
		} else {
			solver_info_list[j]->forward_vector = axis.normalized();
			solver_info_list[j]->length = axis.length();
		}
#else
		solver_info_list[j]->forward_vector = axis.normalized();
		solver_info_list[j]->length = axis.length();
#endif // TOOLS_ENABLED
	}
	if (setting->extend_end_bone && len >= 0) {
		if (solver_info_list[len]) {
			Vector3 axis = IKModifier3D::get_bone_axis(in_skeleton, setting->end_bone.bone, setting->end_bone_direction, mutable_bone_axes);
			if (!axis.is_zero_approx()) {
				solver_info_list[len]->forward_vector = axis.normalized();
				solver_info_list[len]->length = setting->end_bone_length;
			}
		}
	}
#ifdef TOOLS_ENABLED
	if (changed) {
		_make_gizmo_dirty();
	}
#endif // TOOLS_ENABLED
}

void SplineIK3D::_process_ik(Skeleton3D *in_skeleton, double in_delta_arg) {
	for (uint32_t i = 0; i < settings.size(); i++) {
		_init_joints(in_skeleton, i);
		if (sp_settings[i]->joints.is_empty()) {
			continue; // Abort.
		}
		Path3D *path_3d = Object::cast_to<Path3D>(get_entity_or_null(sp_settings[i]->path_3d));
		if (!path_3d) {
			continue; // Abort.
		}
		Ref<Curve3D> curve = path_3d->get_curve();
		if (curve.is_null() || curve->get_point_count() == 0) {
			continue; // Abort.
		}
		sp_settings[i]->cache_current_joint_rotations(in_skeleton); // Iterate over first to detect parent (outside of the chain) bone pose changes.
		_process_joints(in_delta_arg, in_skeleton, sp_settings[i], curve, cached_space.affine_inverse() * path_3d->get_global_transform_interpolated());
	}
}

void SplineIK3D::_process_joints(double in_delta_arg, Skeleton3D *in_skeleton, SplineIK3DSetting *in_setting, Ref<Curve3D> in_curve, const Transform3D &in_curve_space) {
	if (in_setting->solver_info_list.is_empty()) {
		return;
	}
	uint32_t joint_count = in_setting->joints.size();
	uint32_t joint_last = joint_count - 1;

	double path_length = in_curve->get_baked_length();
	PackedVector3Array points = in_curve->get_baked_points();
	Vector<real_t> tilts = in_curve->get_baked_tilts();
	Vector<real_t> dists = in_curve->get_baked_dist_cache();
	uint32_t point_count = points.size();
	uint32_t point_last = point_count - 1;

	// Make straight segment from root joint to start point.
	Vector3 start_point = in_curve_space.xform(points[0]);
	Vector3 start_vector = start_point - in_skeleton->get_bone_global_pose(in_setting->joints[0].bone).origin;
	double start_dist = start_vector.length();

	// Find first joint on the path.
	uint32_t chain_path_start = 0;
	while (chain_path_start < joint_count) {
		if (in_setting->chain_length_accum[chain_path_start] >= start_dist) {
			break;
		}
		chain_path_start++;
	}
	chain_path_start = (uint32_t)CLAMP((int)chain_path_start, 0, (int)joint_last);

	// For tilt fade-in, get bones length not on the path as denominator.
	double fade_in_denom = 0.0;
	int denom_start = in_setting->tilt_fade_in > 0 ? CLAMP(in_setting->tilt_fade_in - 1, (int)chain_path_start, (int)joint_count) : -1;
	int denom_start_to = denom_start - in_setting->tilt_fade_in;
	if (denom_start >= 0) {
		for (int i = denom_start; i > denom_start_to; i--) {
			if (i < 0) {
				break;
			}
			IKModifier3DSolverInfo *solver_info = in_setting->solver_info_list[i];
			if (!solver_info || Math::is_zero_approx(solver_info->length)) {
				continue;
			}
			fade_in_denom += solver_info->length;
		}
	}

	// Prepare for fade-out.
	uint32_t ended = 0;
	Vector3 end_point = in_curve_space.xform(points[point_last]);
	Vector3 end_vector;
	double end_to_end_length = 0.0;
	double fade_out_denom = 0.0;

	uint32_t last_nearest = 0;
	uint32_t last_nearest_next = 0;
	double last_interpolate = 0.0;

	for (uint32_t i = 0; i < in_setting->solver_info_list.size(); i++) {
		IKModifier3DSolverInfo *solver_info = in_setting->solver_info_list[i];
		if (!solver_info || Math::is_zero_approx(solver_info->length)) {
			continue;
		}
		uint32_t HEAD = i;
		uint32_t TAIL = i + 1;

		bool is_fitting_first = HEAD == chain_path_start;

		// Special case for out of path joints.
		if (ended > 0) {
			in_setting->update_chain_coordinate(in_skeleton, TAIL, limit_length(in_setting->chain[HEAD], in_setting->chain[HEAD] + end_vector, solver_info->length));
			if (in_setting->tilt_enabled) {
				if (in_setting->tilt_fade_out < 0) {
					in_setting->twists[HEAD] = 0.0;
				} else if (in_setting->tilt_fade_out == 0) {
					in_setting->twists[HEAD] = tilts[point_last];
				} else {
					// Increases monotonically in a bended line, accumulate the distances.
					if (ended == 1) {
						end_to_end_length = in_setting->chain[TAIL].distance_to(end_point);
					} else {
						end_to_end_length += solver_info->length;
					}
					double fade_out_dumping = CLAMP(end_to_end_length / fade_out_denom, 0.0, 1.0);
					in_setting->twists[HEAD] = Math::lerp(ended == 1 ? Math::lerp((double)tilts[last_nearest], (double)tilts[last_nearest_next], last_interpolate) : (double)tilts[point_last], 0.0, fade_out_dumping);
					ended = 2;
				}
			}
			continue;
		} else if (point_count == 1 || HEAD <= chain_path_start) {
			// Set twist only for first fitting joint.
			bool update_coordinate = !is_fitting_first || point_count == 1;
			if (update_coordinate) {
				in_setting->update_chain_coordinate(in_skeleton, TAIL, limit_length(in_setting->chain[HEAD], in_setting->chain[HEAD] + start_vector, solver_info->length));
			}
			if (in_setting->tilt_enabled) {
				if (in_setting->tilt_fade_in < 0) {
					in_setting->twists[HEAD] = 0.0;
				} else if (in_setting->tilt_fade_in == 0) {
					in_setting->twists[HEAD] = tilts[0];
				} else {
					// Decreases monotonically in a straight line, fetch the distance.
					double fade_in_dumping = CLAMP((double)(in_setting->chain[HEAD].distance_to(start_point) / fade_in_denom), 0.0, 1.0);
					in_setting->twists[HEAD] = Math::lerp((double)tilts[0], 0.0, fade_in_dumping);
				}
			}
			if (update_coordinate) {
				continue;
			}
		}

		// General case.
		double lsq = solver_info->length * solver_info->length;
		Vector3 head_in_chain_space = in_curve_space.xform_inv(in_setting->chain[HEAD]);
		double interpolate = 0.0;
		uint32_t nearest = in_setting->find_nearest_point(head_in_chain_space, lsq, points, in_curve->is_closed(), last_nearest, &interpolate);
		if (nearest >= point_count) {
			if (HEAD == 0) {
				nearest = point_count - 2;
				interpolate = 1.0;
			} else {
				Vector3 chain_end = (in_setting->chain[HEAD] - in_setting->chain[HEAD - 1]).normalized();
				Vector3 path_end = (in_curve_space.xform(points[point_last]) - in_setting->chain[HEAD]).normalized();
				double rest_path_length = path_length - Math::lerp((double)dists[last_nearest], (double)dists[last_nearest_next], last_interpolate);
				interpolate = CLAMP(rest_path_length / solver_info->length, 0.0, 1.0); // End vector should be defined only one end bone to make neat interpolating.
				end_vector = chain_end.lerp(path_end, interpolate);

				int denom_end = in_setting->tilt_fade_out > 0 ? CLAMP((int)joint_last - in_setting->tilt_fade_out, 0, (int)last_nearest) : -1;
				int denom_end_to = denom_end + in_setting->tilt_fade_out;
				if (denom_end >= 0) {
					for (int e = denom_end; e < denom_end_to; e++) {
						if (e >= (int)joint_count) {
							break;
						}
						IKModifier3DSolverInfo *end_solver_info = in_setting->solver_info_list[e];
						if (!end_solver_info || Math::is_zero_approx(end_solver_info->length)) {
							continue;
						}
						fade_out_denom += end_solver_info->length;
					}
				}

				ended = 1;
				i--; // Will be processed above special case.
				continue;
			}
		}
		uint32_t nearest_next = in_curve->is_closed() ? Math::posmod(nearest + 1, point_count) : CLAMP(nearest, (uint32_t)0, point_last);
		in_setting->update_chain_coordinate(in_skeleton, TAIL, limit_length(in_setting->chain[HEAD], in_curve_space.xform(points[nearest].lerp(points[nearest_next], interpolate)), solver_info->length));
		if (!is_fitting_first) {
			in_setting->twists[HEAD] = Math::lerp((double)tilts[last_nearest], (double)tilts[last_nearest_next], last_interpolate);
		}
		last_nearest = nearest;
		last_nearest_next = nearest_next;
		last_interpolate = interpolate;
	}

	// Update virtual bone rest/poses.
	in_setting->cache_current_joint_rotations(in_skeleton, in_setting->tilt_enabled); // Pass in_setting->tilt_enabled to skip unneeded rotate process.

	// Apply the virtual bone rest/poses to the actual bones.
	for (uint32_t i = 0; i < in_setting->solver_info_list.size(); i++) {
		IKModifier3DSolverInfo *solver_info = in_setting->solver_info_list[i];
		if (!solver_info || Math::is_zero_approx(solver_info->length)) {
			continue;
		}
		in_skeleton->set_bone_pose_rotation(in_setting->joints[i].bone, solver_info->current_lpose);
	}
}

#ifdef TOOLS_ENABLED
Vector3 SplineIK3D::get_bone_vector(int in_index, int in_joint) const {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return Vector3();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	SplineIK3DSetting *setting = sp_settings[in_index];
	if (!setting) {
		return Vector3();
	}
	const LocalVector<BoneJoint> &joints = setting->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), Vector3());
	const LocalVector<IKModifier3DSolverInfo *> &solver_info_list = setting->solver_info_list;
	if (in_joint >= (int)solver_info_list.size() || !solver_info_list[in_joint]) {
		if (in_joint == (int)joints.size() - 1) {
			return IKModifier3D::get_bone_axis(skeleton, setting->end_bone.bone, setting->end_bone_direction, mutable_bone_axes) * setting->end_bone_length;
		}
		return mutable_bone_axes ? skeleton->get_bone_pose(joints[in_joint + 1].bone).origin : skeleton->get_bone_rest(joints[in_joint + 1].bone).origin;
	}
	return solver_info_list[in_joint]->forward_vector * solver_info_list[in_joint]->length;
}
#endif // TOOLS_ENABLED

SplineIK3D::~SplineIK3D() {
	clear_settings();
}
