/**************************************************************************/
/*  retarget_modifier_spatial.h                                                */

#pragma once

#include "scene/resources/skeleton_profile.h"
#include "scene/spatial/skeleton_modifier_spatial.h"

class RetargetModifier3D : public SkeletonModifier3D {
	ORBLIT_CLASS(RetargetModifier3D, SkeletonModifier3D);

	const Vector3 DEFAULT_SKIN_SCALE = Vector3(1, 1, 1);

public:
	enum TransformFlag {
		TRANSFORM_FLAG_POSITION = 1,
		TRANSFORM_FLAG_ROTATION = 2,
		TRANSFORM_FLAG_SCALE = 4,
		TRANSFORM_FLAG_ALL = TRANSFORM_FLAG_POSITION | TRANSFORM_FLAG_ROTATION | TRANSFORM_FLAG_SCALE,
	};

private:
	Ref<SkeletonProfile> profile;

	bool copy_bone_skin_scale = true;
	bool use_global_pose = false;
	BitField<TransformFlag> enable_flags = TRANSFORM_FLAG_ALL;

	struct RetargetBoneInfo {
		int bone_id = -1;
		Basis pre_basis;
		Basis post_basis;
	};

	struct RetargetInfo {
		ObjectID skeleton_id;
		Vector<RetargetBoneInfo> humanoid_bone_rests;
	};

	Vector<RetargetInfo> child_skeletons;
	Vector<int> source_bone_ids;

	void _update_child_skeleton_rests(int in_child_skeleton_idx);
	void _update_child_skeletons();
	void _reset_child_skeleton_poses();
	void _reset_child_skeletons();

#ifdef TOOLS_ENABLED
	void _force_update_child_skeletons();
#endif // TOOLS_ENABLED

	void cache_rests_with_reset();
	void cache_rests();
	Vector<RetargetBoneInfo> cache_bone_global_rests(Skeleton3D *in_skeleton);
	Vector<RetargetBoneInfo> cache_bone_rests(Skeleton3D *in_skeleton);
	Vector<RetargetBoneInfo> get_humanoid_bone_rests(Skeleton3D *in_skeleton);

	void _retarget_global_pose();
	void _retarget_pose();
	void _retarget_skin_scale();

protected:
	virtual void _skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) override;
	void _profile_changed(Ref<SkeletonProfile> in_old, Ref<SkeletonProfile> in_new);

	void _validate_property(PropertyInfo &in_property) const;

	static void register_members();
	virtual void _notification(int in_what);

	virtual void add_child_notify(Entity *in_child) override;
	virtual void move_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

	virtual void _set_active(bool in_active) override;
	virtual void _process_modification(double in_delta_arg) override;

public:
	virtual PackedStringArray get_configuration_warnings() const override;

	void set_copy_bone_skin_scale(bool in_enabled);
	bool is_copying_bone_skin_scale() const;
	void set_use_global_pose(bool in_use_global_pose);
	bool is_using_global_pose() const;
	void set_enable_flags(BitField<TransformFlag> in_enable_flags);
	BitField<TransformFlag> get_enable_flags() const;

	void set_position_enabled(bool in_enabled);
	bool is_position_enabled() const;
	void set_rotation_enabled(bool in_enabled);
	bool is_rotation_enabled() const;
	void set_scale_enabled(bool in_enabled);
	bool is_scale_enabled() const;

	void set_profile(Ref<SkeletonProfile> in_profile);
	Ref<SkeletonProfile> get_profile() const;

#ifdef TOOLS_ENABLED
	virtual bool is_processed_on_saving() const override { return true; }
#endif

	RetargetModifier3D();
	virtual ~RetargetModifier3D();
};

DECLARE_VARIANT_BITFIELD(RetargetModifier3D::TransformFlag);
