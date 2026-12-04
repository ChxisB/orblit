/**************************************************************************/
/*  bone_map.h                                                            */

#pragma once

#include "scene/resources/skeleton_profile.h"

class BoneMap : public Resource {
	ORBLIT_CLASS(BoneMap, Resource);

	Ref<SkeletonProfile> profile;
	HashMap<StringName, StringName> bone_map;

	void _update_profile();
	void _validate_bone_map();

protected:
	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _validate_property(PropertyInfo &in_property) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	static void register_members();

public:
	Ref<SkeletonProfile> get_profile() const;
	void set_profile(const Ref<SkeletonProfile> &in_profile);

	int get_skeleton_bone_name_count(const StringName &in_skeleton_bone_name) const;

	StringName get_skeleton_bone_name(const StringName &in_profile_bone_name) const;
	void set_skeleton_bone_name(const StringName &in_profile_bone_name, const StringName &in_skeleton_bone_name);
	void _set_skeleton_bone_name(const StringName &in_profile_bone_name, const StringName &in_skeleton_bone_name); // Avoid to emit signal for editor.

	StringName find_profile_bone_name(const StringName &in_skeleton_bone_name) const;

	BoneMap();
	~BoneMap();
};
