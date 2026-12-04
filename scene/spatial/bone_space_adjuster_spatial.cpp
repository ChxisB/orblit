/**************************************************************************/
/*  bone_space_adjuster_spatial.cpp                                            */

#include "bone_space_adjuster_spatial.h"

#include "core/object/class_registry.h"

bool BoneSpaceAdjuster3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "bone_name") {
			set_bone_name(which, in_value);
		} else if (what == "bone") {
			set_bone(which, in_value);
		} else if (what == "use_bone_skin_scale") {
			set_use_bone_skin_scale(which, in_value);
		} else if (what == "bone_scale") {
			set_bone_scale(which, in_value);
		} else {
			return false;
		}
	}
	return true;
}

bool BoneSpaceAdjuster3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "bone_name") {
			out_ret = get_bone_name(which);
		} else if (what == "bone") {
			out_ret = get_bone(which);
		} else if (what == "use_bone_skin_scale") {
			out_ret = is_using_bone_skin_scale(which);
		} else if (what == "bone_scale") {
			out_ret = get_bone_scale(which);
		} else {
			return false;
		}
	}
	return true;
}

void BoneSpaceAdjuster3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (use_bone_skin_scale_for_all_bones) {
		return;
	}

	String enum_hint;
	Skeleton3D *skeleton = get_skeleton();
	if (skeleton) {
		enum_hint = skeleton->get_concatenated_bone_names();
	}

	LocalVector<PropertyInfo> props;

	for (uint32_t i = 0; i < settings.size(); i++) {
		String path = "settings/" + itos(i) + "/";
		props.push_back(PropertyInfo(Variant::STRING_NAME, path + "bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::BOOL, path + "use_bone_skin_scale"));
		props.push_back(PropertyInfo(Variant::VECTOR3, path + "bone_scale"));
	}

	for (PropertyInfo &p : props) {
		_validate_dynamic_prop(p);
		in_list_arg->push_back(p);
	}
}

void BoneSpaceAdjuster3D::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "setting_size" && use_bone_skin_scale_for_all_bones) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void BoneSpaceAdjuster3D::_validate_dynamic_prop(PropertyInfo &in_property) const {
	PackedStringArray split = in_property.name.split("/");
	if (split.size() > 2 && split[0] == "settings") {
		int which = split[1].to_int();
		if (split[2] == "bone_scale" && is_using_bone_skin_scale(which)) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}

void BoneSpaceAdjuster3D::set_use_bone_skin_scale_for_all_bones(bool in_enabled) {
	use_bone_skin_scale_for_all_bones = in_enabled;
	notify_property_list_changed();
}

bool BoneSpaceAdjuster3D::are_all_bones_using_bone_skin_scale() const {
	return use_bone_skin_scale_for_all_bones;
}

int BoneSpaceAdjuster3D::get_setting_size() {
	return settings.size();
}

void BoneSpaceAdjuster3D::set_setting_size(int in_size_arg) {
	RETURN_IF(in_size_arg < 0);
	settings.resize(in_size_arg);
	notify_property_list_changed();
}

void BoneSpaceAdjuster3D::clear_settings() {
	settings.clear();
}

void BoneSpaceAdjuster3D::set_bone_name(int in_index, const StringName &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index].bone_name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_bone(in_index, sk->find_bone(settings[in_index].bone_name));
	}
}

StringName BoneSpaceAdjuster3D::get_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), StringName());
	return settings[in_index].bone_name;
}

void BoneSpaceAdjuster3D::set_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index].bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (settings[in_index].bone <= -1 || settings[in_index].bone >= sk->get_bone_count()) {
			PRINT_WARNING("Apply bone index out of range!");
			settings[in_index].bone = -1;
		} else {
			settings[in_index].bone_name = sk->get_bone_name(settings[in_index].bone);
		}
	}
}

int BoneSpaceAdjuster3D::get_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return settings[in_index].bone;
}

void BoneSpaceAdjuster3D::set_use_bone_skin_scale(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index].use_bone_skin_scale = in_enabled;
	notify_property_list_changed();
}

bool BoneSpaceAdjuster3D::is_using_bone_skin_scale(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	return settings[in_index].use_bone_skin_scale;
}

void BoneSpaceAdjuster3D::set_bone_scale(int in_index, const Vector3 &in_scale) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	RETURN_IF_MSG(Math::is_zero_approx(in_scale.x * in_scale.y * in_scale.z), "Scale must not be zero.");
	settings[in_index].scale = in_scale;
}

Vector3 BoneSpaceAdjuster3D::get_bone_scale(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3(1, 1, 1));
	return settings[in_index].scale;
}

void BoneSpaceAdjuster3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_use_bone_skin_scale_for_all_bones", "enabled"), &BoneSpaceAdjuster3D::set_use_bone_skin_scale_for_all_bones);
	ClassRegistry::bind_method(D_METHOD("are_all_bones_using_bone_skin_scale"), &BoneSpaceAdjuster3D::are_all_bones_using_bone_skin_scale);

	ClassRegistry::bind_method(D_METHOD("set_bone_name", "index", "bone_name"), &BoneSpaceAdjuster3D::set_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_bone_name", "index"), &BoneSpaceAdjuster3D::get_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_bone", "index", "bone"), &BoneSpaceAdjuster3D::set_bone);
	ClassRegistry::bind_method(D_METHOD("get_bone", "index"), &BoneSpaceAdjuster3D::get_bone);
	ClassRegistry::bind_method(D_METHOD("set_use_bone_skin_scale", "index", "enabled"), &BoneSpaceAdjuster3D::set_use_bone_skin_scale);
	ClassRegistry::bind_method(D_METHOD("is_using_bone_skin_scale", "index"), &BoneSpaceAdjuster3D::is_using_bone_skin_scale);
	ClassRegistry::bind_method(D_METHOD("set_bone_scale", "index", "scale"), &BoneSpaceAdjuster3D::set_bone_scale);
	ClassRegistry::bind_method(D_METHOD("get_bone_scale", "index"), &BoneSpaceAdjuster3D::get_bone_scale);

	ClassRegistry::bind_method(D_METHOD("set_setting_size", "size"), &BoneSpaceAdjuster3D::set_setting_size);
	ClassRegistry::bind_method(D_METHOD("get_setting_size"), &BoneSpaceAdjuster3D::get_setting_size);
	ClassRegistry::bind_method(D_METHOD("clear_setting"), &BoneSpaceAdjuster3D::clear_settings);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_bone_skin_scale_for_all_bones"), "set_use_bone_skin_scale_for_all_bones", "are_all_bones_using_bone_skin_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "setting_size", PROPERTY_HINT_RANGE, "0,1000,1", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Settings,settings/"), "set_setting_size", "get_setting_size");
}

void BoneSpaceAdjuster3D::_process_modification(double in_delta_arg) {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}

	if (use_bone_skin_scale_for_all_bones) {
		for (int bone = 0; bone < skeleton->get_bone_count(); bone++) {
			Vector3 scl = skeleton->get_bone_skin_scale(bone);
			if (scl == INITIAL_SCALE) {
				continue;
			}
			Vector<int> children = skeleton->get_bone_children(bone);
			for (int c : children) {
				skeleton->set_bone_pose_position(c, skeleton->get_bone_pose_position(c) * scl);
			}
		}
	} else {
		for (const BoneSpaceAdjuster3DSetting &setting : settings) {
			int bone = setting.bone;
			if (bone < 0) {
				continue;
			}
			Vector3 scl = setting.use_bone_skin_scale ? skeleton->get_bone_skin_scale(bone) : setting.scale;
			Vector<int> children = skeleton->get_bone_children(bone);
			for (int c : children) {
				skeleton->set_bone_pose_position(c, skeleton->get_bone_pose_position(c) * scl);
			}
		}
	}
}
