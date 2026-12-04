/**************************************************************************/
/*  ik_modifier_spatial.h                                                      */

#pragma once

#include "scene/spatial/skeleton_modifier_spatial.h"

class IKModifier3D : public SkeletonModifier3D {
	ORBLIT_CLASS(IKModifier3D, SkeletonModifier3D);

protected:
#ifdef TOOLS_ENABLED
	bool saving = false;
#endif // TOOLS_ENABLED

	bool mutable_bone_axes = true;
	Transform3D cached_space;
	bool joints_dirty = false;

public:
	struct BoneJoint {
		StringName name;
		int bone = -1;
	};

	struct IKModifier3DSolverInfo {
		Quaternion current_lpose;
		Quaternion current_lrest;
		Quaternion current_gpose;
		Quaternion current_grest;
		Vector3 current_vector; // Global so needs xfrom_inv by gpose or grest in the process.
		Vector3 forward_vector; // Local.
		float length = 0.0;
	};

	struct IKModifier3DSetting {
		bool simulation_dirty = true;
		bool joints_dirty = false;
	};

protected:
	LocalVector<IKModifier3DSetting *> settings;

	void _notification(int in_what);
	static void register_members();

	virtual void _set_active(bool in_active) override;
	virtual void _skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) override;

	virtual void _validate_bone_names() override;

	void _rest_updated();
	virtual void _make_all_joints_dirty();
	virtual void _init_joints(Skeleton3D *in_skeleton, int in_index);
	virtual void _update_joints(int in_index);
	virtual void _make_simulation_dirty(int in_index);
	virtual void _update_bone_axis(Skeleton3D *in_skeleton, int in_index);

#ifdef TOOLS_ENABLED
	bool gizmo_dirty = false;
	void _make_gizmo_dirty();
	virtual void _update_mutable_info();
	void _redraw_gizmo();
#endif // TOOLS_ENABLED

	virtual void _process_modification(double in_delta_arg) override;
	virtual void _process_ik(Skeleton3D *in_skeleton, double in_delta_arg);

	template <typename T>
	void _set_setting_count(int in_count) {
		RETURN_IF(in_count < 0);
		int delta = in_count - settings.size();
		if (delta < 0) {
			for (int i = delta; i < 0; i++) {
				heap_delete(static_cast<T *>(settings[settings.size() + i]));
				settings[settings.size() + i] = nullptr;
			}
		}
		settings.resize(in_count);
		delta++;
		if (delta > 1) {
			for (int i = 1; i < delta; i++) {
				settings[in_count - i] = heap_new(T);
			}
		}
		notify_property_list_changed();
	}
	template <typename T>
	LocalVector<T *> _cast_settings() const {
		LocalVector<T *> result;
		for (uint32_t i = 0; i < settings.size(); i++) {
			result.push_back(static_cast<T *>(settings[i]));
		}
		return result;
	}

public:
	int get_setting_count() const;

	virtual void set_setting_count(int in_count) {
		_set_setting_count<IKModifier3DSetting>(in_count);
	}
	virtual void clear_settings() {
		_set_setting_count<IKModifier3DSetting>(0);
	}

	void set_mutable_bone_axes(bool in_enabled);
	bool are_bone_axes_mutable() const;

	// Helper.
	static Quaternion get_local_pose_rotation(Skeleton3D *in_skeleton, int in_bone, const Quaternion &in_global_pose_rotation);
	static Vector3 get_bone_axis(Skeleton3D *in_skeleton, int in_end_bone, BoneDirection in_direction, bool in_mutable_bone_axes);

	// To process manually.
	void reset();

	~IKModifier3D();
};
