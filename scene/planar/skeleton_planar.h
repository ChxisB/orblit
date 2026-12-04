/**************************************************************************/
/*  skeleton_planar.h                                                         */

#pragma once

#include "scene/planar/entity_planar.h"
#include "scene/resources/planar/skeleton/skeleton_modification_planar.h"

class Skeleton2D;

class Bone2D : public Entity2D {
	ORBLIT_CLASS(Bone2D, Entity2D);

	friend class Skeleton2D;
#ifdef TOOLS_ENABLED
	friend class AnimatedValuesBackup;
#endif

	Bone2D *parent_bone = nullptr;
	Skeleton2D *skeleton = nullptr;
	Transform2D rest;

	bool autocalculate_length_and_angle = true;
	real_t length = 16;
	real_t bone_angle = 0;

	int skeleton_index = -1;

	void calculate_length_and_rotation();

#ifdef TOOLS_ENABLED
	RID editor_gizmo_rid;
	bool _editor_get_bone_shape(Vector<Vector2> *in_shape, Vector<Vector2> *in_outline_shape, Bone2D *in_other_bone);
	bool _editor_show_bone_gizmo = true;
#endif // TOOLS ENABLED

protected:
	void _notification(int in_what);
	static void register_members();
	bool _set(const StringName &in_path, const Variant &in_value);
	bool _get(const StringName &in_path, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	Transform2D cache_transform;
	bool copy_transform_to_cache = true;

	void set_rest(const Transform2D &in_rest);
	Transform2D get_rest() const;
	void apply_rest();
	Transform2D get_skeleton_rest() const;

	PackedStringArray get_configuration_warnings() const override;

	void set_autocalculate_length_and_angle(bool in_autocalculate);
	bool get_autocalculate_length_and_angle() const;
	void set_length(real_t in_length_arg);
	real_t get_length() const;
	void set_bone_angle(real_t in_angle);
	real_t get_bone_angle() const;

	int get_index_in_skeleton() const;

#ifdef TOOLS_ENABLED
	void _editor_set_show_bone_gizmo(bool in_show_gizmo);
	bool _editor_get_show_bone_gizmo() const;
#endif // TOOLS_ENABLED

	Bone2D();
	~Bone2D();
};

class SkeletonModificationStack2D;

class Skeleton2D : public Entity2D {
	ORBLIT_CLASS(Skeleton2D, Entity2D);

	friend class Bone2D;
#ifdef TOOLS_ENABLED
	friend class AnimatedValuesBackup;
#endif

	struct Bone {
		bool operator<(const Bone &in_bone) const {
			return in_bone.bone->is_greater_than(bone);
		}
		Bone2D *bone = nullptr;
		int parent_index = 0;
		Transform2D accum_transform;
		Transform2D rest_inverse;

		//Transform2D local_pose_cache;
		Transform2D local_pose_override;
		real_t local_pose_override_amount = 0;
		bool local_pose_override_persistent = false;
	};

	LocalVector<Bone> bones;

	bool bone_setup_dirty = true;
	void _make_bone_setup_dirty();
	void _update_bone_setup();

	bool transform_dirty = true;
	void _make_transform_dirty();
	void _update_transform();

	RID skeleton;

	Ref<SkeletonModificationStack2D> modification_stack;

	///////////////////////////////////////////////////////
	// INTERPOLATION
	struct InterpolationData {
		Transform2D xform_curr;
		Transform2D xform_prev;
		uint32_t last_update_physics_tick = UINT32_MAX; // Ensure tick 0 is detected as a change.
	} _interpolation_data;

	void _update_process_mode();
	void _ensure_update_interpolation_data();

protected:
	virtual void _physics_interpolated_changed() override;
	///////////////////////////////////////////////////////

	void _notification(int in_what);
	static void register_members();
	bool _set(const StringName &in_path, const Variant &in_value);
	bool _get(const StringName &in_path, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	int get_bone_count() const;
	Bone2D *get_bone(int in_idx_arg);

	RID get_skeleton() const;

	void set_bone_local_pose_override(int in_bone_idx, Transform2D in_override, real_t in_amount, bool in_persistent = true);
	Transform2D get_bone_local_pose_override(int in_bone_idx);

	Ref<SkeletonModificationStack2D> get_modification_stack() const;
	void set_modification_stack(Ref<SkeletonModificationStack2D> in_stack);
	void execute_modifications(real_t in_delta_arg, int in_execution_mode);

	Skeleton2D();
	~Skeleton2D();
};
