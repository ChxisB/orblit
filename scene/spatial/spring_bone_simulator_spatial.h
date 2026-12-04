/**************************************************************************/
/*  spring_bone_simulator_spatial.h                                            */

#pragma once

#include "scene/resources/curve.h"
#include "scene/spatial/skeleton_modifier_spatial.h"

class SpringBoneSimulator3D : public SkeletonModifier3D {
	ORBLIT_CLASS(SpringBoneSimulator3D, SkeletonModifier3D);

#ifdef TOOLS_ENABLED
	bool saving = false;
#endif // TOOLS_ENABLED

	bool joints_dirty = false;

	LocalVector<ObjectID> collisions; // To process collisions for sync position with skeleton.
	bool collisions_dirty = false;
	void _find_collisions();
	void _process_collisions();
	void _make_collisions_dirty();

public:
	enum CenterFrom {
		CENTER_FROM_WORLD_ORIGIN,
		CENTER_FROM_NODE,
		CENTER_FROM_BONE,
	};

	struct SpringBone3DVerletInfo {
		Vector3 prev_tail;
		Vector3 current_tail;
		Quaternion current_rot;
		Vector3 forward_vector;
		float length = 0.0;
	};

	struct SpringBone3DJointSetting {
		String bone_name;
		int bone = -1;

		RotationAxis rotation_axis = ROTATION_AXIS_ALL;
		Vector3 rotation_axis_vector = Vector3(1, 0, 0);
		Vector3 get_rotation_axis_vector() const {
			Vector3 ret;
			switch (rotation_axis) {
				case ROTATION_AXIS_X:
					ret = Vector3(1, 0, 0);
					break;
				case ROTATION_AXIS_Y:
					ret = Vector3(0, 1, 0);
					break;
				case ROTATION_AXIS_Z:
					ret = Vector3(0, 0, 1);
					break;
				case ROTATION_AXIS_ALL:
					ret = Vector3(0, 0, 0);
					break;
				case ROTATION_AXIS_CUSTOM:
					ret = rotation_axis_vector;
					break;
			}
			return ret;
		}

		float radius = 0.1;
		float stiffness = 1.0;
		float drag = 0.0;
		float gravity = 0.0;
		Vector3 gravity_direction = Vector3(0, -1, 0);

		// To process.
		SpringBone3DVerletInfo *verlet = nullptr;
	};

	struct SpringBone3DSetting {
		bool joints_dirty = false;

		String root_bone_name;
		int root_bone = -1;

		String end_bone_name;
		int end_bone = -1;

		// To make virtual end joint.
		bool extend_end_bone = false;
		BoneDirection end_bone_direction = BONE_DIRECTION_FROM_PARENT;
		float end_bone_length = 0.0;

		CenterFrom center_from = CENTER_FROM_WORLD_ORIGIN;
		EntityPath center_node;
		String center_bone_name;
		int center_bone = -1;

		// Cache into joints.
		bool individual_config = false;
		float radius = 0.02;
		Ref<Curve> radius_damping_curve;
		float stiffness = 1.0;
		Ref<Curve> stiffness_damping_curve;
		float drag = 0.4;
		Ref<Curve> drag_damping_curve;
		float gravity = 0.0;
		Ref<Curve> gravity_damping_curve;
		Vector3 gravity_direction = Vector3(0, -1, 0);
		RotationAxis rotation_axis = ROTATION_AXIS_ALL;
		Vector3 rotation_axis_vector = Vector3(1, 0, 0);
		LocalVector<SpringBone3DJointSetting *> joints;

		// Cache into collisions.
		bool enable_all_child_collisions = true;
		LocalVector<EntityPath> collisions;
		LocalVector<EntityPath> exclude_collisions;
		LocalVector<ObjectID> cached_collisions;

		// To process.
		bool simulation_dirty = false;
		Transform3D cached_center;
		Transform3D cached_inverted_center;
	};

protected:
	LocalVector<SpringBone3DSetting *> settings;
	Vector3 external_force;
	bool mutable_bone_axes = true;

	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_dynamic_prop(PropertyInfo &in_property) const;

	void _notification(int in_what);

	virtual void _validate_bone_names() override;
	virtual void _skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) override;

	static void register_members();

	virtual void _set_active(bool in_active) override;
	virtual void _process_modification(double in_delta_arg) override;
	void _init_joints(Skeleton3D *in_skeleton, SpringBone3DSetting *in_setting);
	void _process_joints(double in_delta_arg, Skeleton3D *in_skeleton, LocalVector<SpringBone3DJointSetting *> &in_joints, const LocalVector<ObjectID> &in_collisions, const Transform3D &in_center_transform, const Transform3D &in_inverted_center_transform, const Quaternion &in_inverted_center_rotation);

	void _make_joints_dirty(int in_index, bool in_reset = false);
	void _make_all_joints_dirty();

	void _update_joint_array(int in_index);
	void _update_joints(bool in_reset);
	void _set_joint_bone(int in_index, int in_joint, int in_bone);

	void _update_bone_axis(Skeleton3D *in_skeleton, SpringBone3DSetting *in_setting);

#ifdef TOOLS_ENABLED
	bool gizmo_dirty = false;
	void _make_gizmo_dirty();
	void _redraw_gizmo();
#endif // TOOLS_ENABLED

	virtual void add_child_notify(Entity *in_child) override;
	virtual void move_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

	void _validate_rotation_axes(Skeleton3D *in_skeleton) const;
	void _validate_rotation_axis(Skeleton3D *in_skeleton, int in_index, int in_joint) const;

public:
	// Setting.
	void set_root_bone_name(int in_index, const String &in_bone_name);
	String get_root_bone_name(int in_index) const;
	void set_root_bone(int in_index, int in_bone);
	int get_root_bone(int in_index) const;

	void set_end_bone_name(int in_index, const String &in_bone_name);
	String get_end_bone_name(int in_index) const;
	void set_end_bone(int in_index, int in_bone);
	int get_end_bone(int in_index) const;

	void set_extend_end_bone(int in_index, bool in_enabled);
	bool is_end_bone_extended(int in_index) const;
	void set_end_bone_direction(int in_index, BoneDirection in_bone_direction);
	BoneDirection get_end_bone_direction(int in_index) const;
	void set_end_bone_length(int in_index, float in_length_arg);
	float get_end_bone_length(int in_index) const;
	Vector3 get_end_bone_axis(int in_end_bone, BoneDirection in_direction) const; // Helper.

	void set_center_from(int in_index, CenterFrom in_center_from);
	CenterFrom get_center_from(int in_index) const;
	void set_center_node(int in_index, const EntityPath &in_node_path);
	EntityPath get_center_node(int in_index) const;
	void set_center_bone_name(int in_index, const String &in_bone_name);
	String get_center_bone_name(int in_index) const;
	void set_center_bone(int in_index, int in_bone);
	int get_center_bone(int in_index) const;

	void set_rotation_axis(int in_index, RotationAxis in_axis);
	RotationAxis get_rotation_axis(int in_index) const;
	void set_rotation_axis_vector(int in_index, const Vector3 &in_vector);
	Vector3 get_rotation_axis_vector(int in_index) const;
	void set_radius(int in_index, float in_radius);
	float get_radius(int in_index) const;
	void set_radius_damping_curve(int in_index, const Ref<Curve> &in_damping_curve);
	Ref<Curve> get_radius_damping_curve(int in_index) const;
	void set_stiffness(int in_index, float in_stiffness);
	float get_stiffness(int in_index) const;
	void set_stiffness_damping_curve(int in_index, const Ref<Curve> &in_damping_curve);
	Ref<Curve> get_stiffness_damping_curve(int in_index) const;
	void set_drag(int in_index, float in_drag);
	float get_drag(int in_index) const;
	void set_drag_damping_curve(int in_index, const Ref<Curve> &in_damping_curve);
	Ref<Curve> get_drag_damping_curve(int in_index) const;
	void set_gravity(int in_index, float in_gravity);
	float get_gravity(int in_index) const;
	void set_gravity_damping_curve(int in_index, const Ref<Curve> &in_damping_curve);
	Ref<Curve> get_gravity_damping_curve(int in_index) const;
	void set_gravity_direction(int in_index, const Vector3 &in_gravity_direction);
	Vector3 get_gravity_direction(int in_index) const;

	void set_setting_count(int in_count);
	int get_setting_count() const;
	void clear_settings();

	// Individual joints.
	void set_individual_config(int in_index, bool in_enabled);
	bool is_config_individual(int in_index) const;

	String get_joint_bone_name(int in_index, int in_joint) const;
	int get_joint_bone(int in_index, int in_joint) const;

	void set_joint_rotation_axis(int in_index, int in_joint, RotationAxis in_axis);
	RotationAxis get_joint_rotation_axis(int in_index, int in_joint) const;
	void set_joint_rotation_axis_vector(int in_index, int in_joint, const Vector3 &in_vector);
	Vector3 get_joint_rotation_axis_vector(int in_index, int in_joint) const;
	void set_joint_radius(int in_index, int in_joint, float in_radius);
	float get_joint_radius(int in_index, int in_joint) const;
	void set_joint_stiffness(int in_index, int in_joint, float in_stiffness);
	float get_joint_stiffness(int in_index, int in_joint) const;
	void set_joint_drag(int in_index, int in_joint, float in_drag);
	float get_joint_drag(int in_index, int in_joint) const;
	void set_joint_gravity(int in_index, int in_joint, float in_gravity);
	float get_joint_gravity(int in_index, int in_joint) const;
	void set_joint_gravity_direction(int in_index, int in_joint, const Vector3 &in_gravity_direction);
	Vector3 get_joint_gravity_direction(int in_index, int in_joint) const;

	void set_joint_count(int in_index, int in_count);
	int get_joint_count(int in_index) const;

	// Individual collisions.
	void set_enable_all_child_collisions(int in_index, bool in_enabled);
	bool are_all_child_collisions_enabled(int in_index) const;

	void set_exclude_collision_path(int in_index, int in_collision, const EntityPath &in_node_path);
	EntityPath get_exclude_collision_path(int in_index, int in_collision) const;

	void set_exclude_collision_count(int in_index, int in_count);
	int get_exclude_collision_count(int in_index) const;
	void clear_exclude_collisions(int in_index);

	void set_collision_path(int in_index, int in_collision, const EntityPath &in_node_path);
	EntityPath get_collision_path(int in_index, int in_collision) const;

	void set_collision_count(int in_index, int in_count);
	int get_collision_count(int in_index) const;
	void clear_collisions(int in_index);

	LocalVector<ObjectID> get_valid_collision_instance_ids(int in_index);

	void set_external_force(const Vector3 &in_force);
	Vector3 get_external_force() const;

	void set_mutable_bone_axes(bool in_enabled);
	bool are_bone_axes_mutable() const;

	// To process manually.
	void reset();

#ifdef TOOLS_ENABLED
	Vector3 get_bone_vector(int in_index, int in_joint) const;
	virtual bool is_processed_on_saving() const override { return true; }
#endif // TOOLS_ENABLED

	~SpringBoneSimulator3D();
};

DECLARE_VARIANT_ENUM(SpringBoneSimulator3D::CenterFrom);
