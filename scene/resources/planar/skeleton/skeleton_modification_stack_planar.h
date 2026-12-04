/**************************************************************************/
/*  skeleton_modification_stack_planar.h                                      */

#pragma once

#include "core/io/resource.h"

///////////////////////////////////////
// SkeletonModificationStack2D
///////////////////////////////////////

class Skeleton2D;
class SkeletonModification2D;
class Bone2D;

class SkeletonModificationStack2D : public Resource {
	ORBLIT_CLASS(SkeletonModificationStack2D, Resource);
	friend class Skeleton2D;
	friend class SkeletonModification2D;

protected:
	static void register_members();
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	bool _get(const StringName &in_path, Variant &out_ret) const;

public:
	Skeleton2D *skeleton = nullptr;
	bool is_setup = false;
	bool enabled = false;
	float strength = 1.0;

	enum EXECUTION_MODE {
		execution_mode_process,
		execution_mode_physics_process
	};

	Vector<Ref<SkeletonModification2D>> modifications;

	void setup();
	void execute(float in_delta_arg, int in_execution_mode);

	bool editor_gizmo_dirty = false;
	void draw_editor_gizmos();
	void set_editor_gizmos_dirty(bool in_dirty);

	void enable_all_modifications(bool in_enable);
	Ref<SkeletonModification2D> get_modification(int in_mod_idx) const;
	void add_modification(Ref<SkeletonModification2D> in_mod);
	void delete_modification(int in_mod_idx);
	void set_modification(int in_mod_idx, Ref<SkeletonModification2D> in_mod);

	void set_modification_count(int in_count);
	int get_modification_count() const;

	void set_skeleton(Skeleton2D *in_skeleton);
	Skeleton2D *get_skeleton() const;

	bool get_is_setup() const;

	void set_enabled(bool in_enabled);
	bool get_enabled() const;

	void set_strength(float in_strength);
	float get_strength() const;

	SkeletonModificationStack2D();
};
