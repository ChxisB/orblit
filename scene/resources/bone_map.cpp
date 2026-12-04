/**************************************************************************/
/*  bone_map.cpp                                                          */

#include "bone_map.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

bool BoneMap::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;
	if (path.begins_with("bone_map/")) {
		String which = path.get_slicec('/', 1);
		set_skeleton_bone_name(which, in_value);
		return true;
	}
	return false;
}

bool BoneMap::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;
	if (path.begins_with("bone_map/")) {
		String which = path.get_slicec('/', 1);
		out_ret = get_skeleton_bone_name(which);
		return true;
	}
	return false;
}

void BoneMap::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	HashMap<StringName, StringName>::ConstIterator E = bone_map.begin();
	while (E) {
		in_list_arg->push_back(PropertyInfo(Variant::STRING_NAME, "bone_map/" + E->key, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		++E;
	}
}

Ref<SkeletonProfile> BoneMap::get_profile() const {
	return profile;
}

void BoneMap::set_profile(const Ref<SkeletonProfile> &in_profile) {
	bool is_changed = profile != in_profile;
	if (is_changed) {
		if (profile.is_valid() && profile->is_connected("profile_updated", member_callable(this, &BoneMap::_update_profile))) {
			profile->disconnect("profile_updated", member_callable(this, &BoneMap::_update_profile));
		}
		profile = in_profile;
		if (profile.is_valid()) {
			profile->connect("profile_updated", member_callable(this, &BoneMap::_update_profile));
		}
		_update_profile();
	}
	notify_property_list_changed();
}

StringName BoneMap::get_skeleton_bone_name(const StringName &in_profile_bone_name) const {
	RETURN_VALUE_IF(!bone_map.has(in_profile_bone_name), StringName());
	return bone_map.get(in_profile_bone_name);
}

void BoneMap::_set_skeleton_bone_name(const StringName &in_profile_bone_name, const StringName &in_skeleton_bone_name) {
	RETURN_IF(!bone_map.has(in_profile_bone_name));
	bone_map.insert(in_profile_bone_name, in_skeleton_bone_name);
}

void BoneMap::set_skeleton_bone_name(const StringName &in_profile_bone_name, const StringName &in_skeleton_bone_name) {
	_set_skeleton_bone_name(in_profile_bone_name, in_skeleton_bone_name);
	emit_signal("bone_map_updated");
}

StringName BoneMap::find_profile_bone_name(const StringName &in_skeleton_bone_name) const {
	StringName profile_bone_name;
	HashMap<StringName, StringName>::ConstIterator E = bone_map.begin();
	while (E) {
		if (E->value == in_skeleton_bone_name) {
			profile_bone_name = E->key;
			break;
		}
		++E;
	}
	return profile_bone_name;
}

int BoneMap::get_skeleton_bone_name_count(const StringName &in_skeleton_bone_name) const {
	int count = 0;
	HashMap<StringName, StringName>::ConstIterator E = bone_map.begin();
	while (E) {
		if (E->value == in_skeleton_bone_name) {
			++count;
		}
		++E;
	}
	return count;
}

void BoneMap::_update_profile() {
	_validate_bone_map();
	emit_signal("profile_updated");
}

void BoneMap::_validate_bone_map() {
	Ref<SkeletonProfile> current_profile = get_profile();
	if (current_profile.is_valid()) {
		// Insert missing profile bones into bone map.
		int len = current_profile->get_bone_size();
		StringName profile_bone_name;
		for (int i = 0; i < len; i++) {
			profile_bone_name = current_profile->get_bone_name(i);
			if (!bone_map.has(profile_bone_name)) {
				bone_map.insert(profile_bone_name, StringName());
			}
		}
		// Remove bones that do not exist in the profile from the map.
		Vector<StringName> delete_bones;
		StringName k;
		HashMap<StringName, StringName>::ConstIterator E = bone_map.begin();
		while (E) {
			k = E->key;
			if (!current_profile->has_bone(k)) {
				delete_bones.push_back(k);
			}
			++E;
		}
		len = delete_bones.size();
		for (int i = 0; i < len; i++) {
			bone_map.erase(delete_bones[i]);
		}
	} else {
		bone_map.clear();
	}
}

void BoneMap::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_profile"), &BoneMap::get_profile);
	ClassRegistry::bind_method(D_METHOD("set_profile", "profile"), &BoneMap::set_profile);

	ClassRegistry::bind_method(D_METHOD("get_skeleton_bone_name", "profile_bone_name"), &BoneMap::get_skeleton_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_skeleton_bone_name", "profile_bone_name", "skeleton_bone_name"), &BoneMap::set_skeleton_bone_name);

	ClassRegistry::bind_method(D_METHOD("find_profile_bone_name", "skeleton_bone_name"), &BoneMap::find_profile_bone_name);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "profile", PROPERTY_HINT_RESOURCE_TYPE, SkeletonProfile::get_static_class_name()), "set_profile", "get_profile");
	ADD_ARRAY("bonemap", "bonemap");

	ADD_SIGNAL(MethodInfo("bone_map_updated"));
	ADD_SIGNAL(MethodInfo("profile_updated"));
}

void BoneMap::_validate_property(PropertyInfo &property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (property.name == "bonemap" || property.name == "profile") {
		property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

BoneMap::BoneMap() {
	_validate_bone_map();
}

BoneMap::~BoneMap() {
}

//////////////////////////////////////
