/**************************************************************************/
/*  skeleton_modification_planar_physicalbones.h                              */

#pragma once

#include "scene/planar/skeleton_planar.h"
#include "scene/resources/planar/skeleton/skeleton_modification_planar.h"

///////////////////////////////////////
// SkeletonModification2DJIGGLE
///////////////////////////////////////

class SkeletonModification2DPhysicalBones : public SkeletonModification2D {
	ORBLIT_CLASS(SkeletonModification2DPhysicalBones, SkeletonModification2D);

private:
	struct PhysicalBone_Data2D {
		EntityPath physical_bone_node;
		ObjectID physical_bone_node_cache;
	};
	Vector<PhysicalBone_Data2D> physical_bone_chain;

	void _physical_bone_update_cache(int in_joint_idx);

	bool _simulation_state_dirty = false;
	TypedArray<StringName> _simulation_state_dirty_names;
	bool _simulation_state_dirty_process = false;
	void _update_simulation_state();

protected:
	static void register_members();
	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	void _execute(float in_delta_arg) override;
	void _setup_modification(SkeletonModificationStack2D *in_stack) override;

	int get_physical_bone_chain_length();
	void set_physical_bone_chain_length(int in_new_length);

	void set_physical_bone_node(int in_joint_idx, const EntityPath &in_path);
	EntityPath get_physical_bone_node(int in_joint_idx) const;

	void fetch_physical_bones();
	void start_simulation(const TypedArray<StringName> &in_bones);
	void stop_simulation(const TypedArray<StringName> &in_bones);

	SkeletonModification2DPhysicalBones();
	~SkeletonModification2DPhysicalBones();
};
