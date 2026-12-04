/**************************************************************************/
/*  skeleton_profile.h                                                    */

#pragma once

#include "scene/resources/texture.h"

class SkeletonProfile : public Resource {
	ORBLIT_CLASS(SkeletonProfile, Resource);

public:
	enum TailDirection {
		TAIL_DIRECTION_AVERAGE_CHILDREN,
		TAIL_DIRECTION_SPECIFIC_CHILD,
		TAIL_DIRECTION_END
	};

protected:
	// Locks every setter. The built-in humanoid profile sets it so its standard
	// bone names stay fixed. Only subclasses may lock a profile, so the flag is
	// not part of the public API.
	bool is_read_only = false;

	struct SkeletonProfileGroup {
		StringName group_name;
		Ref<Texture2D> texture;
	};

	struct SkeletonProfileBone {
		StringName bone_name;
		StringName bone_parent;
		TailDirection tail_direction = TAIL_DIRECTION_AVERAGE_CHILDREN;
		StringName bone_tail;
		Transform3D reference_pose;
		Vector2 handle_offset;
		StringName group;
		bool required = false;
	};

	StringName root_bone;
	StringName scale_base_bone;

	Vector<SkeletonProfileGroup> groups;
	Vector<SkeletonProfileBone> bones;

	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _validate_property(PropertyInfo &in_property) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	static void register_members();

public:
	StringName get_root_bone();
	void set_root_bone(const StringName &in_bone_name);

	StringName get_scale_base_bone();
	void set_scale_base_bone(const StringName &in_bone_name);

	int get_group_size();
	void set_group_size(int in_size_arg);

	StringName get_group_name(int in_group_idx) const;
	void set_group_name(int in_group_idx, const StringName &in_group_name);

	Ref<Texture2D> get_texture(int in_group_idx) const;
	void set_texture(int in_group_idx, const Ref<Texture2D> &in_texture);

	int get_bone_size();
	void set_bone_size(int in_size_arg);

	int find_bone(const StringName &in_bone_name) const;

	PackedStringArray get_bone_names() const;
	StringName get_bone_name(int in_bone_idx) const;
	void set_bone_name(int in_bone_idx, const StringName &in_bone_name);

	StringName get_bone_parent(int in_bone_idx) const;
	void set_bone_parent(int in_bone_idx, const StringName &in_bone_parent);

	TailDirection get_tail_direction(int in_bone_idx) const;
	void set_tail_direction(int in_bone_idx, TailDirection in_tail_direction);

	StringName get_bone_tail(int in_bone_idx) const;
	void set_bone_tail(int in_bone_idx, const StringName &in_bone_tail);

	Transform3D get_reference_pose(int in_bone_idx) const;
	void set_reference_pose(int in_bone_idx, const Transform3D &in_reference_pose);

	Vector2 get_handle_offset(int in_bone_idx) const;
	void set_handle_offset(int in_bone_idx, const Vector2 &in_handle_offset);

	StringName get_group(int in_bone_idx) const;
	void set_group(int in_bone_idx, const StringName &in_group_arg);

	bool is_required(int in_bone_idx) const;
	void set_required(int in_bone_idx, bool in_required);

	bool has_bone(const StringName &in_bone_name) const;

private:
	// The lookups print an error and return null for an index outside the array.
	// The editable ones also return null for a locked profile, which is not an error.
	[[nodiscard]] const SkeletonProfileGroup *group_at(int in_group_idx) const;
	[[nodiscard]] const SkeletonProfileBone *bone_at(int in_bone_idx) const;
	[[nodiscard]] SkeletonProfileGroup *editable_group(int in_group_idx);
	[[nodiscard]] SkeletonProfileBone *editable_bone(int in_bone_idx);

	[[nodiscard]] String joined_group_names() const;
	void append_group_properties(int in_group_idx, List<PropertyInfo> *out_list) const;
	void append_bone_properties(int in_bone_idx, const String &in_group_names, List<PropertyInfo> *out_list) const;
};

class SkeletonProfileHumanoid : public SkeletonProfile {
	ORBLIT_CLASS(SkeletonProfileHumanoid, SkeletonProfile);

public:
	SkeletonProfileHumanoid();
};

DECLARE_VARIANT_ENUM(SkeletonProfile::TailDirection);
