/**************************************************************************/
/*  test_copy_transform_modifier_spatial.cpp                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_copy_transform_modifier_spatial)

#ifndef SPATIAL_DISABLED

#include "core/math/random_number_generator.h"
#include "scene/spatial/bone_attachment_spatial.h"
#include "scene/spatial/bone_constraint_spatial.h"
#include "scene/spatial/copy_transform_modifier_spatial.h"
#include "scene/spatial/skeleton_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestCopyTransformModifier3D {

// One flag per axis, in the order x, y, z.
using AxisFlags = bool[3];

struct AxisSetup {
	AxisFlags enabled;
	AxisFlags inverted;
};

static const AxisSetup X_ONLY = { { true, false, false }, { false, false, false } };
static const AxisSetup X_AND_Y = { { true, true, false }, { false, false, false } };

// The target bone and the modified bone reduced to one frame, so that the
// modifier's result can be compared with plain equality. The target side is
// the offset from its rest when the modifier is relative, and its pose
// otherwise. The modified side is the offset from the value the modifier
// started with: the bone's own pose when additive, its rest when only
// relative, and nothing otherwise.
struct CopyReading {
	Vector3 target_position;
	Quaternion target_rotation;
	Vector3 target_scale;
	Vector3 modified_position;
	Quaternion modified_rotation;
	Vector3 modified_scale;
};

// A skeleton with two chains under a common root. The modifier copies the
// end of the target chain onto the end of the modified chain.
class CopyRig {
	RandomNumberGenerator rng;
	Skeleton3D *skeleton = nullptr;
	CopyTransformModifier3D *modifier = nullptr;
	BoneAttachment3D *probe = nullptr;
	int modified_parent = -1;
	int modified_bone = -1;
	int target_bone = -1;

	Transform3D random_transform() {
		const Vector3 position(rng.randf_range(-10.0, 10.0), rng.randf_range(-10.0, 10.0), rng.randf_range(-10.0, 10.0));
		const Quaternion rotation = Quaternion(rng.randf_range(-1.0, 1.0), rng.randf_range(-1.0, 1.0), rng.randf_range(-1.0, 1.0), rng.randf_range(-1.0, 1.0)).normalized();
		const Vector3 scale(rng.randf_range(0.5, 2.0), rng.randf_range(0.5, 2.0), rng.randf_range(0.5, 2.0));
		return Transform3D(Basis(rotation).scaled(scale), position);
	}

	int add_random_bone(const char *in_name, int in_parent) {
		const int bone = skeleton->add_bone(in_name);
		if (in_parent >= 0) {
			skeleton->set_bone_parent(bone, in_parent);
		}
		skeleton->set_bone_rest(bone, random_transform());
		skeleton->set_bone_pose(bone, random_transform());
		return bone;
	}

public:
	CopyRig() {
		rng.set_seed(12345);
		skeleton = heap_new(Skeleton3D);
		modifier = heap_new(CopyTransformModifier3D);
		probe = heap_new(BoneAttachment3D);
		Stage::get_singleton()->get_root()->add_child(skeleton);

		const int root = add_random_bone("root", -1);
		modified_parent = add_random_bone("modified_parent", root);
		modified_bone = add_random_bone("modified", modified_parent);
		const int target_parent = add_random_bone("target_parent", root);
		target_bone = add_random_bone("target", target_parent);

		skeleton->add_child(modifier);
		skeleton->add_child(probe);
		probe->set_rotation_edit_mode(Entity3D::ROTATION_EDIT_MODE_QUATERNION);
		probe->set_bone_idx(modified_bone);

		modifier->set_setting_count(1);
		modifier->set_reference_bone(0, target_bone);
		modifier->set_apply_bone(0, modified_bone);
		modifier->set_copy_position(0, true);
		modifier->set_copy_rotation(0, true);
		modifier->set_copy_scale(0, true);
	}

	// The rig owns raw nodes, so a copy would free them twice.
	CopyRig(const CopyRig &) = delete;
	CopyRig &operator=(const CopyRig &) = delete;

	~CopyRig() {
		heap_delete(probe);
		heap_delete(modifier);
		heap_delete(skeleton);
	}

	void configure(const AxisSetup &in_axes, bool in_additive, bool in_relative) {
		modifier->set_axis_x_enabled(0, in_axes.enabled[0]);
		modifier->set_axis_y_enabled(0, in_axes.enabled[1]);
		modifier->set_axis_z_enabled(0, in_axes.enabled[2]);
		modifier->set_axis_x_inverted(0, in_axes.inverted[0]);
		modifier->set_axis_y_inverted(0, in_axes.inverted[1]);
		modifier->set_axis_z_inverted(0, in_axes.inverted[2]);
		modifier->set_additive(0, in_additive);
		modifier->set_relative(0, in_relative);
	}

	// The skeleton applies its modifiers from a deferred update. Notifying it
	// directly puts the result on the probe at once, without waiting a frame.
	void update() { skeleton->notification(Skeleton3D::NOTIFICATION_UPDATE_SKELETON); }

	CopyReading read(bool in_additive, bool in_relative) const {
		const Transform3D modified = skeleton->get_bone_global_pose(modified_parent).affine_inverse() * probe->get_transform();
		const Transform3D target_rest = skeleton->get_bone_rest(target_bone);

		CopyReading reading;
		reading.target_position = skeleton->get_bone_pose_position(target_bone);
		reading.target_rotation = skeleton->get_bone_pose_rotation(target_bone);
		reading.target_scale = skeleton->get_bone_pose_scale(target_bone);
		if (in_relative) {
			reading.target_position -= target_rest.origin;
			reading.target_rotation = target_rest.basis.get_rotation_quaternion().inverse() * reading.target_rotation;
			reading.target_scale /= target_rest.basis.get_scale();
		}

		Vector3 start_position;
		Quaternion start_rotation;
		Vector3 start_scale(1, 1, 1);
		if (in_additive) {
			start_position = skeleton->get_bone_pose_position(modified_bone);
			start_rotation = skeleton->get_bone_pose_rotation(modified_bone);
			start_scale = skeleton->get_bone_pose_scale(modified_bone);
		} else if (in_relative) {
			const Transform3D modified_rest = skeleton->get_bone_rest(modified_bone);
			start_position = modified_rest.origin;
			start_rotation = modified_rest.basis.get_rotation_quaternion();
			start_scale = modified_rest.basis.get_scale();
		}
		reading.modified_position = modified.origin - start_position;
		reading.modified_rotation = start_rotation.inverse() * modified.basis.get_rotation_quaternion();
		reading.modified_scale = modified.basis.get_scale() / start_scale;
		return reading;
	}
};

// Runs the modifier in each of its four additive and relative modes on a
// fresh rig, because every mode starts from the untouched pose.
template <class Check>
static void check_every_mode(const AxisSetup &in_axes, Check in_check) {
	for (const bool additive : { false, true }) {
		for (const bool relative : { false, true }) {
			CAPTURE(additive);
			CAPTURE(relative);
			CopyRig rig;
			rig.configure(in_axes, additive, relative);
			rig.update();
			in_check(rig.read(additive, relative));
		}
	}
}

static double roll_about(const Quaternion &in_rotation, int in_axis) {
	return BoneConstraint3D::get_roll_angle(in_rotation, BoneConstraint3D::get_vector_from_axis(Vector3::Axis(in_axis)));
}

static void check_axis_copied(const CopyReading &in_reading, int in_axis) {
	CAPTURE(in_axis);
	CHECK_MESSAGE(Math::is_equal_approx(in_reading.target_position[in_axis], in_reading.modified_position[in_axis]), "Position is copied.");
	CHECK_MESSAGE(Math::is_equal_approx(in_reading.target_scale[in_axis], in_reading.modified_scale[in_axis]), "Scale is copied.");
}

static Vector3 negate_axes(Vector3 in_value, const AxisFlags &in_axes) {
	for (int axis = 0; axis < 3; axis++) {
		if (in_axes[axis]) {
			in_value[axis] = -in_value[axis];
		}
	}
	return in_value;
}

static Vector3 reciprocal_axes(Vector3 in_value, const AxisFlags &in_axes) {
	for (int axis = 0; axis < 3; axis++) {
		if (in_axes[axis]) {
			in_value[axis] = 1.0 / in_value[axis];
		}
	}
	return in_value;
}

// Negating the vector part of a unit quaternion on one axis mirrors the
// rotation across that axis.
static Quaternion mirror_rotation(Quaternion in_rotation, const AxisFlags &in_axes) {
	for (int axis = 0; axis < 3; axis++) {
		if (in_axes[axis]) {
			in_rotation[axis] = -in_rotation[axis];
		}
	}
	return in_rotation.normalized();
}

TEST_CASE("[Stage][CopyTransformModifier3D] one enabled axis copies that axis") {
	check_every_mode(X_ONLY, [](const CopyReading &in_reading) {
		check_axis_copied(in_reading, 0);
		CHECK_MESSAGE(Math::is_equal_approx(roll_about(in_reading.target_rotation, 0), roll_about(in_reading.modified_rotation, 0)), "Roll about x is copied.");
	});
}

TEST_CASE("[Stage][CopyTransformModifier3D] two enabled axes leave the third roll at zero") {
	check_every_mode(X_AND_Y, [](const CopyReading &in_reading) {
		check_axis_copied(in_reading, 0);
		check_axis_copied(in_reading, 1);
		// A roll about z of zero means the quaternion has no z part. Reading that part
		// directly is exact, while get_roll_angle goes through acos and can be off by
		// about 7e-4 radians in single precision when the roll is tiny.
		CHECK_MESSAGE(Math::is_zero_approx(in_reading.modified_rotation.z), "Roll about z stays zero.");
	});
}

TEST_CASE("[Stage][CopyTransformModifier3D] three enabled axes copy the whole transform") {
	const AxisSetup all_axes = { { true, true, true }, { false, false, false } };
	check_every_mode(all_axes, [&](const CopyReading &in_reading) {
		CHECK_MESSAGE(in_reading.target_position.is_equal_approx(in_reading.modified_position), "Position is copied.");
		CHECK_MESSAGE(Basis(in_reading.target_rotation).is_equal_approx(Basis(in_reading.modified_rotation)), "Rotation is copied.");
		CHECK_MESSAGE(in_reading.target_scale.is_equal_approx(in_reading.modified_scale), "Scale is copied.");
	});
}

TEST_CASE("[Stage][CopyTransformModifier3D] inverted axes mirror the copied transform") {
	const AxisSetup inversions[] = {
		{ { true, true, true }, { true, false, false } },
		{ { true, true, true }, { true, true, false } },
		{ { true, true, true }, { true, true, true } },
	};
	for (const AxisSetup &axes : inversions) {
		CAPTURE(axes.inverted[0]);
		CAPTURE(axes.inverted[1]);
		CAPTURE(axes.inverted[2]);
		check_every_mode(axes, [&](const CopyReading &in_reading) {
			CHECK_MESSAGE(negate_axes(in_reading.target_position, axes.inverted).is_equal_approx(in_reading.modified_position), "Position is mirrored.");
			CHECK_MESSAGE(Basis(mirror_rotation(in_reading.target_rotation, axes.inverted)).is_equal_approx(Basis(in_reading.modified_rotation)), "Rotation is mirrored.");
			CHECK_MESSAGE(reciprocal_axes(in_reading.target_scale, axes.inverted).is_equal_approx(in_reading.modified_scale), "Scale is inverted.");
		});
	}
}

} // namespace TestCopyTransformModifier3D

#endif // SPATIAL_DISABLED
