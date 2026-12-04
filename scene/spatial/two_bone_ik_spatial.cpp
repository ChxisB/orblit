/**************************************************************************/
/*  two_bone_ik_spatial.cpp                                                    */

#include "two_bone_ik_spatial.h"

#include "core/object/class_registry.h"

bool TwoBoneIK3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "target_node") {
			set_target_node(which, in_value);
		} else if (what == "pole_node") {
			set_pole_node(which, in_value);
		} else if (what == "root_bone_name") {
			set_root_bone_name(which, in_value);
		} else if (what == "root_bone") {
			set_root_bone(which, in_value);
		} else if (what == "middle_bone_name") {
			set_middle_bone_name(which, in_value);
		} else if (what == "middle_bone") {
			set_middle_bone(which, in_value);
		} else if (what == "pole_direction") {
			set_pole_direction(which, static_cast<SecondaryDirection>((int)in_value));
		} else if (what == "pole_direction_vector") {
			set_pole_direction_vector(which, in_value);
		} else if (what == "end_bone_name") {
			set_end_bone_name(which, in_value);
		} else if (what == "end_bone") {
			String opt = path.get_slicec('/', 3);
			if (opt.is_empty()) {
				set_end_bone(which, in_value);
			} else if (opt == "direction") {
				set_end_bone_direction(which, static_cast<BoneDirection>((int)in_value));
			} else if (opt == "length") {
				set_end_bone_length(which, in_value);
			} else {
				return false;
			}
		} else if (what == "use_virtual_end") {
			set_use_virtual_end(which, in_value);
		} else if (what == "extend_end_bone") {
			set_extend_end_bone(which, in_value);
		} else {
			return false;
		}
	}
	return true;
}

bool TwoBoneIK3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "target_node") {
			out_ret = get_target_node(which);
		} else if (what == "pole_node") {
			out_ret = get_pole_node(which);
		} else if (what == "root_bone_name") {
			out_ret = get_root_bone_name(which);
		} else if (what == "root_bone") {
			out_ret = get_root_bone(which);
		} else if (what == "middle_bone_name") {
			out_ret = get_middle_bone_name(which);
		} else if (what == "middle_bone") {
			out_ret = get_middle_bone(which);
		} else if (what == "pole_direction") {
			out_ret = (int)get_pole_direction(which);
		} else if (what == "pole_direction_vector") {
			out_ret = get_pole_direction_vector(which);
		} else if (what == "end_bone_name") {
			out_ret = get_end_bone_name(which);
		} else if (what == "end_bone") {
			String opt = path.get_slicec('/', 3);
			if (opt.is_empty()) {
				out_ret = get_end_bone(which);
			} else if (opt == "direction") {
				out_ret = (int)get_end_bone_direction(which);
			} else if (opt == "length") {
				out_ret = get_end_bone_length(which);
			} else {
				return false;
			}
		} else if (what == "use_virtual_end") {
			out_ret = is_using_virtual_end(which);
		} else if (what == "extend_end_bone") {
			out_ret = is_end_bone_extended(which);
		} else {
			return false;
		}
	}
	return true;
}

void TwoBoneIK3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	String enum_hint;
	Skeleton3D *skeleton = get_skeleton();
	if (skeleton) {
		enum_hint = skeleton->get_concatenated_bone_names();
	}

	LocalVector<PropertyInfo> props;

	for (uint32_t i = 0; i < settings.size(); i++) {
		String path = "settings/" + itos(i) + "/";
		props.push_back(PropertyInfo(Variant::ENTITY_PATH, path + "target_node"));
		props.push_back(PropertyInfo(Variant::ENTITY_PATH, path + "pole_node"));
		props.push_back(PropertyInfo(Variant::STRING, path + "root_bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "root_bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::STRING, path + "middle_bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "middle_bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::INT, path + "pole_direction", PROPERTY_HINT_ENUM, SkeletonModifier3D::get_hint_secondary_direction()));
		props.push_back(PropertyInfo(Variant::VECTOR3, path + "pole_direction_vector"));
		props.push_back(PropertyInfo(Variant::STRING, path + "end_bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "end_bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::BOOL, path + "use_virtual_end"));
		props.push_back(PropertyInfo(Variant::BOOL, path + "extend_end_bone"));
		props.push_back(PropertyInfo(Variant::INT, path + "end_bone/direction", PROPERTY_HINT_ENUM, SkeletonModifier3D::get_hint_bone_direction()));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "end_bone/length", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:m"));
	}

	for (PropertyInfo &p : props) {
		_validate_dynamic_prop(p);
		in_list_arg->push_back(p);
	}
}

void TwoBoneIK3D::_validate_dynamic_prop(PropertyInfo &in_property) const {
	PackedStringArray split = in_property.name.split("/");
	if (split.size() > 2 && split[0] == "settings") {
		int which = split[1].to_int();

		bool force_hide = false;
		if ((split[2] == "end_bone" || split[2] == "end_bone_name") && split.size() == 3 && is_using_virtual_end(which)) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
		if (split[2] == "use_virtual_end" && get_middle_bone(which) == -1) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
		if (split[2] == "extend_end_bone") {
			if (is_using_virtual_end(which)) {
				in_property.usage = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY;
			} else if (get_end_bone(which) == -1) {
				in_property.usage = PROPERTY_USAGE_NONE;
				force_hide = true;
			}
		}
		if (force_hide || (split[2] == "end_bone" && !is_end_bone_extended(which) && split.size() > 3)) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

		if (split[2] == "pole_direction_vector" && get_pole_direction(which) != SECONDARY_DIRECTION_CUSTOM) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}

PackedStringArray TwoBoneIK3D::get_configuration_warnings() const {
	PackedStringArray warnings = SkeletonModifier3D::get_configuration_warnings();
	for (uint32_t i = 0; i < tb_settings.size(); i++) {
		if (tb_settings[i]->target_node.is_empty()) {
			warnings.push_back(RTR("Detecting settings with no target set! TwoBoneIK3D must have a target to work."));
			break;
		}
	}
	for (uint32_t i = 0; i < tb_settings.size(); i++) {
		if (tb_settings[i]->target_node.is_empty()) {
			warnings.push_back(RTR("Detecting settings with no pole target set! TwoBoneIK3D must have a pole target to work."));
			break;
		}
	}
	return warnings;
}

// Setting.

void TwoBoneIK3D::set_root_bone_name(int in_index, const String &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	tb_settings[in_index]->root_bone.name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_root_bone(in_index, sk->find_bone(tb_settings[in_index]->root_bone.name));
	}
}

String TwoBoneIK3D::get_root_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	return tb_settings[in_index]->root_bone.name;
}

void TwoBoneIK3D::set_root_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool changed = tb_settings[in_index]->root_bone.bone != in_bone;
	tb_settings[in_index]->root_bone.bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (tb_settings[in_index]->root_bone.bone <= -1 || tb_settings[in_index]->root_bone.bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Root bone index '" + itos(in_bone) + "' is out of range!");
			tb_settings[in_index]->root_bone.bone = -1;
		} else {
			tb_settings[in_index]->root_bone.name = sk->get_bone_name(tb_settings[in_index]->root_bone.bone);
		}
	}
	if (changed) {
		_update_joints(in_index);
	}
}

int TwoBoneIK3D::get_root_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return tb_settings[in_index]->root_bone.bone;
}

void TwoBoneIK3D::set_middle_bone_name(int in_index, const String &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	tb_settings[in_index]->middle_bone.name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_middle_bone(in_index, sk->find_bone(tb_settings[in_index]->middle_bone.name));
	}
}

String TwoBoneIK3D::get_middle_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	return tb_settings[in_index]->middle_bone.name;
}

void TwoBoneIK3D::set_middle_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool changed = tb_settings[in_index]->middle_bone.bone != in_bone;
	tb_settings[in_index]->middle_bone.bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (tb_settings[in_index]->middle_bone.bone <= -1 || tb_settings[in_index]->middle_bone.bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Middle bone index '" + itos(in_bone) + "' is out of range!");
			tb_settings[in_index]->middle_bone.bone = -1;
			tb_settings[in_index]->use_virtual_end = false; // To sync inspector.
		} else {
			tb_settings[in_index]->middle_bone.name = sk->get_bone_name(tb_settings[in_index]->middle_bone.bone);
		}
	}
	if (changed) {
		_update_joints(in_index);
	}
	notify_property_list_changed();
}

int TwoBoneIK3D::get_middle_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return tb_settings[in_index]->middle_bone.bone;
}

void TwoBoneIK3D::set_end_bone_name(int in_index, const String &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	tb_settings[in_index]->end_bone.name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_end_bone(in_index, sk->find_bone(tb_settings[in_index]->end_bone.name));
	}
}

String TwoBoneIK3D::get_end_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	return tb_settings[in_index]->end_bone.name;
}

void TwoBoneIK3D::set_end_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool changed = tb_settings[in_index]->end_bone.bone != in_bone;
	tb_settings[in_index]->end_bone.bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (tb_settings[in_index]->end_bone.bone <= -1 || tb_settings[in_index]->end_bone.bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": End bone index '" + itos(in_bone) + "' is out of range!");
			tb_settings[in_index]->end_bone.bone = -1;
		} else {
			tb_settings[in_index]->end_bone.name = sk->get_bone_name(tb_settings[in_index]->end_bone.bone);
		}
	}
	if (changed) {
		_update_joints(in_index);
	}
	notify_property_list_changed();
}

int TwoBoneIK3D::get_end_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return tb_settings[in_index]->get_end_bone();
}

void TwoBoneIK3D::set_use_virtual_end(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool changed = tb_settings[in_index]->use_virtual_end != in_enabled;
	tb_settings[in_index]->use_virtual_end = in_enabled;
	if (in_enabled) {
		// To sync inspector.
		tb_settings[in_index]->extend_end_bone = true;
	}
	tb_settings[in_index]->simulation_dirty = true;
	if (changed) {
		_update_joints(in_index);
	}
	notify_property_list_changed();
}

bool TwoBoneIK3D::is_using_virtual_end(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	return tb_settings[in_index]->use_virtual_end;
}

void TwoBoneIK3D::set_extend_end_bone(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	tb_settings[in_index]->extend_end_bone = in_enabled;
	tb_settings[in_index]->simulation_dirty = true;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_pole_direction(sk, in_index);
	}
	notify_property_list_changed();
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
}

bool TwoBoneIK3D::is_end_bone_extended(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	return tb_settings[in_index]->extend_end_bone;
}

void TwoBoneIK3D::set_end_bone_direction(int in_index, BoneDirection in_bone_direction) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	tb_settings[in_index]->end_bone_direction = in_bone_direction;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_pole_direction(sk, in_index);
	}
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
	if (mutable_bone_axes) {
		return; // Chain dir will be recaluclated in _update_bone_axis().
	}
	tb_settings[in_index]->simulation_dirty = true;
}

SkeletonModifier3D::BoneDirection TwoBoneIK3D::get_end_bone_direction(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), BONE_DIRECTION_FROM_PARENT);
	return tb_settings[in_index]->end_bone_direction;
}

void TwoBoneIK3D::set_end_bone_length(int in_index, float in_length_arg) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	float old = tb_settings[in_index]->end_bone_length;
	tb_settings[in_index]->end_bone_length = in_length_arg;
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
	if (mutable_bone_axes && Math::is_zero_approx(old) == Math::is_zero_approx(in_length_arg)) {
		return; // If chain size is not changed, length will be recaluclated in _update_bone_axis().
	}
	tb_settings[in_index]->simulation_dirty = true;
}

float TwoBoneIK3D::get_end_bone_length(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	return tb_settings[in_index]->end_bone_length;
}

void TwoBoneIK3D::set_target_node(int in_index, const EntityPath &in_node_path) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	tb_settings[in_index]->target_node = in_node_path;
	if (should_check_node_path() && !in_node_path.is_empty() && !Object::cast_to<Entity3D>(get_entity_or_null(in_node_path))) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Target node '" + String(in_node_path) + "' not found.");
	}
	update_configuration_warnings();
}

EntityPath TwoBoneIK3D::get_target_node(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), EntityPath());
	return tb_settings[in_index]->target_node;
}

void TwoBoneIK3D::set_pole_node(int in_index, const EntityPath &in_node_path) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	tb_settings[in_index]->pole_node = in_node_path;
	if (should_check_node_path() && !in_node_path.is_empty() && !Object::cast_to<Entity3D>(get_entity_or_null(in_node_path))) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Pole node '" + String(in_node_path) + "' not found.");
	}
	update_configuration_warnings();
}

EntityPath TwoBoneIK3D::get_pole_node(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), EntityPath());
	return tb_settings[in_index]->pole_node;
}

void TwoBoneIK3D::set_pole_direction(int in_index, SecondaryDirection in_direction) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	tb_settings[in_index]->pole_direction = in_direction;
	tb_settings[in_index]->simulation_dirty = true;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_pole_direction(sk, in_index);
	}
	notify_property_list_changed();
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
}

SkeletonModifier3D::SecondaryDirection TwoBoneIK3D::get_pole_direction(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), SECONDARY_DIRECTION_NONE);
	return tb_settings[in_index]->pole_direction;
}

void TwoBoneIK3D::set_pole_direction_vector(int in_index, const Vector3 &in_vector) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (tb_settings[in_index]->pole_direction != SECONDARY_DIRECTION_CUSTOM) {
		return;
	}
	tb_settings[in_index]->pole_direction_vector = in_vector;
	tb_settings[in_index]->simulation_dirty = true;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_pole_direction(sk, in_index);
	}
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
}

Vector3 TwoBoneIK3D::get_pole_direction_vector(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	return tb_settings[in_index]->get_pole_direction_vector();
}

bool TwoBoneIK3D::is_valid(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	return tb_settings[in_index]->root_bone.bone != -1 && tb_settings[in_index]->middle_bone.bone != -1 && tb_settings[in_index]->is_end_valid();
}

void TwoBoneIK3D::register_members() {
	// Setting.
	ClassRegistry::bind_method(D_METHOD("set_target_node", "index", "target_node"), &TwoBoneIK3D::set_target_node);
	ClassRegistry::bind_method(D_METHOD("get_target_node", "index"), &TwoBoneIK3D::get_target_node);
	ClassRegistry::bind_method(D_METHOD("set_pole_node", "index", "pole_node"), &TwoBoneIK3D::set_pole_node);
	ClassRegistry::bind_method(D_METHOD("get_pole_node", "index"), &TwoBoneIK3D::get_pole_node);

	ClassRegistry::bind_method(D_METHOD("set_root_bone_name", "index", "bone_name"), &TwoBoneIK3D::set_root_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_root_bone_name", "index"), &TwoBoneIK3D::get_root_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_root_bone", "index", "bone"), &TwoBoneIK3D::set_root_bone);
	ClassRegistry::bind_method(D_METHOD("get_root_bone", "index"), &TwoBoneIK3D::get_root_bone);

	ClassRegistry::bind_method(D_METHOD("set_middle_bone_name", "index", "bone_name"), &TwoBoneIK3D::set_middle_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_middle_bone_name", "index"), &TwoBoneIK3D::get_middle_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_middle_bone", "index", "bone"), &TwoBoneIK3D::set_middle_bone);
	ClassRegistry::bind_method(D_METHOD("get_middle_bone", "index"), &TwoBoneIK3D::get_middle_bone);

	ClassRegistry::bind_method(D_METHOD("set_pole_direction", "index", "direction"), &TwoBoneIK3D::set_pole_direction);
	ClassRegistry::bind_method(D_METHOD("get_pole_direction", "index"), &TwoBoneIK3D::get_pole_direction);
	ClassRegistry::bind_method(D_METHOD("set_pole_direction_vector", "index", "vector"), &TwoBoneIK3D::set_pole_direction_vector);
	ClassRegistry::bind_method(D_METHOD("get_pole_direction_vector", "index"), &TwoBoneIK3D::get_pole_direction_vector);

	ClassRegistry::bind_method(D_METHOD("set_end_bone_name", "index", "bone_name"), &TwoBoneIK3D::set_end_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_end_bone_name", "index"), &TwoBoneIK3D::get_end_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_end_bone", "index", "bone"), &TwoBoneIK3D::set_end_bone);
	ClassRegistry::bind_method(D_METHOD("get_end_bone", "index"), &TwoBoneIK3D::get_end_bone);

	ClassRegistry::bind_method(D_METHOD("set_use_virtual_end", "index", "enabled"), &TwoBoneIK3D::set_use_virtual_end);
	ClassRegistry::bind_method(D_METHOD("is_using_virtual_end", "index"), &TwoBoneIK3D::is_using_virtual_end);
	ClassRegistry::bind_method(D_METHOD("set_extend_end_bone", "index", "enabled"), &TwoBoneIK3D::set_extend_end_bone);
	ClassRegistry::bind_method(D_METHOD("is_end_bone_extended", "index"), &TwoBoneIK3D::is_end_bone_extended);
	ClassRegistry::bind_method(D_METHOD("set_end_bone_direction", "index", "bone_direction"), &TwoBoneIK3D::set_end_bone_direction);
	ClassRegistry::bind_method(D_METHOD("get_end_bone_direction", "index"), &TwoBoneIK3D::get_end_bone_direction);
	ClassRegistry::bind_method(D_METHOD("set_end_bone_length", "index", "length"), &TwoBoneIK3D::set_end_bone_length);
	ClassRegistry::bind_method(D_METHOD("get_end_bone_length", "index"), &TwoBoneIK3D::get_end_bone_length);

	ADD_ARRAY_COUNT("Settings", "setting_count", "set_setting_count", "get_setting_count", "settings/");
}

void TwoBoneIK3D::_validate_bone_names() {
	for (uint32_t i = 0; i < settings.size(); i++) {
		// Prior bone name.
		if (!tb_settings[i]->root_bone.name.is_empty()) {
			set_root_bone_name(i, tb_settings[i]->root_bone.name);
		} else if (tb_settings[i]->root_bone.bone != -1) {
			set_root_bone(i, tb_settings[i]->root_bone.bone);
		}
		// Prior bone name.
		if (!tb_settings[i]->middle_bone.name.is_empty()) {
			set_middle_bone_name(i, tb_settings[i]->middle_bone.name);
		} else if (tb_settings[i]->middle_bone.bone != -1) {
			set_middle_bone(i, tb_settings[i]->middle_bone.bone);
		}
		// Prior bone name.
		if (!tb_settings[i]->end_bone.name.is_empty()) {
			set_end_bone_name(i, tb_settings[i]->end_bone.name);
		} else if (tb_settings[i]->end_bone.bone != -1) {
			set_end_bone(i, tb_settings[i]->end_bone.bone);
		}
	}
}

void TwoBoneIK3D::_validate_pole_directions(Skeleton3D *in_skeleton) const {
	for (uint32_t i = 0; i < settings.size(); i++) {
		_validate_pole_direction(in_skeleton, i);
	}
}

void TwoBoneIK3D::_validate_pole_direction(Skeleton3D *in_skeleton, int in_index) const {
	TwoBoneIK3DSetting *setting = tb_settings[in_index];
	SecondaryDirection dir = setting->pole_direction;
	if (!is_valid(in_index) || dir == SECONDARY_DIRECTION_NONE) {
		return;
	}
	Vector3 kv = get_pole_direction_vector(in_index).normalized();
	Vector3 fwd;

	// End bone.
	int valid_end_bone = setting->get_end_bone();
	Vector3 axis = IKModifier3D::get_bone_axis(in_skeleton, valid_end_bone, setting->end_bone_direction, mutable_bone_axes);
	Vector3 global_rest_origin;
	if (setting->extend_end_bone && setting->end_bone_length > 0 && !axis.is_zero_approx()) {
		global_rest_origin = in_skeleton->get_bone_global_rest(valid_end_bone).xform(axis * setting->end_bone_length);
	} else {
		// Shouldn't be using virtual end.
		global_rest_origin = in_skeleton->get_bone_global_rest(valid_end_bone).origin;
	}

	// Middle bone.
	axis = global_rest_origin - in_skeleton->get_bone_global_rest(setting->middle_bone.bone).origin;
	if (!axis.is_zero_approx()) {
		fwd = in_skeleton->get_bone_global_rest(setting->middle_bone.bone).basis.get_rotation_quaternion().xform_inv(axis).normalized();
	} else {
		return;
	}

	if (Math::is_equal_approx(Math::abs(kv.dot(fwd)), 1)) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Pole direction and forward vector are colinear. This is not advised as it may cause unwanted rotation.");
	}
}

void TwoBoneIK3D::_make_all_joints_dirty() {
	for (uint32_t i = 0; i < settings.size(); i++) {
		_update_joints(i);
	}
}

void TwoBoneIK3D::_init_joints(Skeleton3D *in_skeleton, int in_index) {
	TwoBoneIK3DSetting *setting = tb_settings[in_index];
	cached_space = in_skeleton->get_global_transform_interpolated();
	if (!setting->simulation_dirty) {
		if (mutable_bone_axes) {
			_update_bone_axis(in_skeleton, in_index);
		}
		return;
	}
	_clear_joints(in_index);
	if (setting->root_bone.bone == -1 || setting->middle_bone.bone == -1 || !setting->is_end_valid()) {
		return;
	}
	_update_bone_axis(in_skeleton, in_index);
	setting->simulation_dirty = false;
}

void TwoBoneIK3D::_clear_joints(int in_index) {
	TwoBoneIK3DSetting *setting = tb_settings[in_index];
	if (!setting) {
		return;
	}
	setting->root_pos = Vector3();
	setting->mid_pos = Vector3();
	setting->end_pos = Vector3();
	if (setting->root_joint_solver_info) {
		heap_delete(setting->root_joint_solver_info);
		setting->root_joint_solver_info = nullptr;
	}
	if (setting->mid_joint_solver_info) {
		heap_delete(setting->mid_joint_solver_info);
		setting->mid_joint_solver_info = nullptr;
	}
}

void TwoBoneIK3D::_update_bone_axis(Skeleton3D *in_skeleton, int in_index) {
	TwoBoneIK3DSetting *setting = tb_settings[in_index];
	if (!setting) {
		return;
	}
	if (!setting->mid_joint_solver_info) {
		setting->mid_joint_solver_info = heap_new(IKModifier3DSolverInfo);
	}
	if (!setting->root_joint_solver_info) {
		setting->root_joint_solver_info = heap_new(IKModifier3DSolverInfo);
	}
#ifdef TOOLS_ENABLED
	Vector3 old_mv = setting->mid_joint_solver_info->forward_vector;
	float old_ml = setting->mid_joint_solver_info->length;
	Vector3 old_rv = setting->root_joint_solver_info->forward_vector;
	float old_rl = setting->root_joint_solver_info->length;
#endif // TOOLS_ENABLED

	// End bone.
	int valid_end_bone = setting->get_end_bone();
	Vector3 axis = IKModifier3D::get_bone_axis(in_skeleton, valid_end_bone, setting->end_bone_direction, mutable_bone_axes);
	Vector3 global_rest_origin;
	if (setting->extend_end_bone && setting->end_bone_length > 0 && !axis.is_zero_approx()) {
		setting->end_pos = in_skeleton->get_bone_global_pose(valid_end_bone).xform(axis * setting->end_bone_length);
		global_rest_origin = _get_bone_global_rest(in_skeleton, valid_end_bone, setting->root_bone.bone).xform(axis * setting->end_bone_length);
	} else {
		// Shouldn't be using virtual end.
		setting->end_pos = in_skeleton->get_bone_global_pose(valid_end_bone).origin;
		global_rest_origin = _get_bone_global_rest(in_skeleton, valid_end_bone, setting->root_bone.bone).origin;
	}

	// Middle bone.
	Vector3 orig = _get_bone_global_rest(in_skeleton, setting->middle_bone.bone, setting->root_bone.bone).origin;
	axis = global_rest_origin - orig;
	global_rest_origin = orig;
	if (!axis.is_zero_approx()) {
		setting->mid_pos = in_skeleton->get_bone_global_pose(setting->middle_bone.bone).origin;
		setting->mid_joint_solver_info->forward_vector = in_skeleton->get_bone_global_rest(setting->middle_bone.bone).basis.get_rotation_quaternion().xform_inv(axis).normalized();
		setting->mid_joint_solver_info->length = axis.length();
	} else {
		_clear_joints(in_index);
		return;
	}

	// Root bone.
	orig = _get_bone_global_rest(in_skeleton, setting->root_bone.bone, setting->root_bone.bone).origin;
	axis = global_rest_origin - orig;
	if (!axis.is_zero_approx()) {
		setting->root_pos = in_skeleton->get_bone_global_pose(setting->root_bone.bone).origin;
		setting->root_joint_solver_info->forward_vector = in_skeleton->get_bone_global_rest(setting->root_bone.bone).basis.get_rotation_quaternion().xform_inv(axis).normalized();
		setting->root_joint_solver_info->length = axis.length();
	} else {
		_clear_joints(in_index);
		return;
	}

	setting->init_current_joint_rotations(in_skeleton);

	double total_length = setting->root_joint_solver_info->length + setting->mid_joint_solver_info->length;
	setting->cached_length_sq = total_length * total_length;
#ifdef TOOLS_ENABLED
	if (!Math::is_equal_approx(old_ml, setting->mid_joint_solver_info->length) || !Math::is_equal_approx(old_rl, setting->root_joint_solver_info->length) || !old_mv.is_equal_approx(setting->mid_joint_solver_info->forward_vector) || !old_rv.is_equal_approx(setting->root_joint_solver_info->forward_vector)) {
		_make_gizmo_dirty();
	}
#endif // TOOLS_ENABLED
}

void TwoBoneIK3D::_update_joints(int in_index) {
	tb_settings[in_index]->simulation_dirty = true;

#ifdef TOOLS_ENABLED
	_make_gizmo_dirty(); // To clear invalid setting.
#endif // TOOLS_ENABLED

	Skeleton3D *sk = get_skeleton();
	if (!sk || tb_settings[in_index]->root_bone.bone == -1 || tb_settings[in_index]->middle_bone.bone == -1 || !tb_settings[in_index]->is_end_valid()) {
		return;
	}

	// Validation for middle bone.
	int parent_bone = tb_settings[in_index]->root_bone.bone;
	int current_bone = tb_settings[in_index]->middle_bone.bone;
	bool valid = false;
	while (current_bone >= 0) {
		if (current_bone == parent_bone) {
			valid = true;
			break;
		}
		current_bone = sk->get_bone_parent(current_bone);
	}
	RETURN_IF_EDITOR_MSG(!valid, "The middle bone must be a child of the root bone.");

	// Validation for end bone.
	if (!tb_settings[in_index]->use_virtual_end) {
		parent_bone = tb_settings[in_index]->middle_bone.bone;
		current_bone = tb_settings[in_index]->end_bone.bone;
		valid = false;
		while (current_bone >= 0) {
			if (current_bone == parent_bone) {
				valid = true;
				break;
			}
			current_bone = sk->get_bone_parent(current_bone);
		}
		RETURN_IF_EDITOR_MSG(!valid, "The end bone must be a child of the middle bone.");
	}

	if (sk) {
		_validate_pole_directions(sk);
	}

	if (mutable_bone_axes) {
		_update_bone_axis(sk, in_index);
#ifdef TOOLS_ENABLED
	} else {
		_make_gizmo_dirty();
#endif // TOOLS_ENABLED
	}
}

Transform3D TwoBoneIK3D::_get_bone_global_rest(Skeleton3D *in_skeleton, int in_bone, int in_root) const {
	if (!mutable_bone_axes) {
		return in_skeleton->get_bone_global_rest(in_bone);
	}
	Transform3D tr = in_skeleton->get_bone_global_rest(in_root);
	tr.origin = tr.origin - in_skeleton->get_bone_rest(in_root).origin + in_skeleton->get_bone_pose(in_root).origin;
	LocalVector<int> path;
	for (int bone = in_bone; bone != in_root && bone != -1; bone = in_skeleton->get_bone_parent(bone)) {
		path.push_back(bone);
	}
	path.reverse();
	for (int bone : path) {
		tr = tr * Transform3D(in_skeleton->get_bone_rest(bone).basis, in_skeleton->get_bone_pose(bone).origin);
	}
	return tr;
}

void TwoBoneIK3D::_make_simulation_dirty(int in_index) {
	TwoBoneIK3DSetting *setting = tb_settings[in_index];
	if (!setting) {
		return;
	}
	setting->simulation_dirty = true;
}

void TwoBoneIK3D::_process_ik(Skeleton3D *in_skeleton, double in_delta_arg) {
	for (uint32_t i = 0; i < settings.size(); i++) {
		_init_joints(in_skeleton, i);
		Entity3D *target = Object::cast_to<Entity3D>(get_entity_or_null(tb_settings[i]->target_node));
		Entity3D *pole = Object::cast_to<Entity3D>(get_entity_or_null(tb_settings[i]->pole_node));
		if (!target || !pole || !tb_settings[i]->is_valid()) {
			continue; // Abort.
		}
		Vector3 destination = cached_space.affine_inverse().xform(target->get_global_transform_interpolated().origin);
		Vector3 pole_destination = cached_space.affine_inverse().xform(pole->get_global_transform_interpolated().origin);
		tb_settings[i]->cache_current_joint_rotations(in_skeleton, pole_destination); // Iterate over first to detect parent (outside of the chain) bone pose changes.
		_process_joints(in_delta_arg, in_skeleton, tb_settings[i], destination, pole_destination);
	}
}

void TwoBoneIK3D::_process_joints(double in_delta_arg, Skeleton3D *in_skeleton, TwoBoneIK3DSetting *in_setting, const Vector3 &in_destination, const Vector3 &in_pole_destination) {
	Vector3 destination = in_destination;

	// Make vector from root to destination.
	in_setting->root_pos = in_skeleton->get_bone_global_pose(in_setting->root_bone.bone).origin; // New root position.
	Vector3 root_to_destination = destination - in_setting->root_pos;
	if (root_to_destination.is_zero_approx()) {
		return; // Abort.
	}

	double rd_len_sq = root_to_destination.length_squared();
	// Compare the distance to the target with the length of the bones.
	if (rd_len_sq >= in_setting->cached_length_sq) {
		// Result is straight.
		Vector3 rd_nrm = root_to_destination.normalized();
		in_setting->mid_pos = in_setting->root_pos + rd_nrm * in_setting->root_joint_solver_info->length;
		in_setting->end_pos = in_setting->mid_pos + rd_nrm * in_setting->mid_joint_solver_info->length;
	} else {
		// Check if the target can be reached by subtracting the lengths of the bones.
		// If not, push out target to normal of the root bone sphere.
		double sub = in_setting->root_joint_solver_info->length - in_setting->mid_joint_solver_info->length;
		if (rd_len_sq < sub * sub) {
			Vector3 push_nrm = (destination - in_setting->root_pos).normalized();
			destination = in_setting->root_pos + push_nrm * Math::abs(sub);
			root_to_destination = destination - in_setting->root_pos;
		}

		// End is snapped to the target.
		in_setting->end_pos = destination;

		// Result is bent, determine the mid position to respect the pole target.
		// Mid-position should be a point of intersection of two circles.
		double l_chain = root_to_destination.length();
		Vector3 u = root_to_destination.normalized();
		Vector3 pole_vec = get_projected_normal(in_setting->root_pos, in_setting->end_pos, in_pole_destination);

		// Circle1: center is the root, radius is the length of the root bone.
		double out_root = in_setting->root_joint_solver_info->length;
		// Circle2: center is the target, radius is the length of the middle bone.
		double out_mid = in_setting->mid_joint_solver_info->length;

		double a = (l_chain * l_chain + out_root * out_root - out_mid * out_mid) / (2.0 * l_chain);
		double h2 = out_root * out_root - a * a;
		if (h2 < 0) {
			h2 = 0;
		}
		double h = Math::sqrt(h2);

		Vector3 det_plus = (in_setting->root_pos + u * a) + pole_vec * h;
		Vector3 det_minus = (in_setting->root_pos + u * a) - pole_vec * h;

		// Pick the intersection that is closest to the pole target.
		in_setting->mid_pos = in_pole_destination.distance_squared_to(det_plus) < in_pole_destination.distance_squared_to(det_minus) ? det_plus : det_minus;
	}

	// Update virtual bone rest/poses.
	in_setting->cache_current_vectors(in_skeleton);
	in_setting->cache_current_joint_rotations(in_skeleton, in_pole_destination);

	// Apply the virtual bone rest/poses to the actual bones.
	in_skeleton->set_bone_pose_rotation(in_setting->root_bone.bone, in_setting->root_joint_solver_info->current_lpose);
	// Mid joint pose is relative to the root joint pose for the case root-mid or mid-end have more than 1 joints.
	in_skeleton->set_bone_pose_rotation(in_setting->middle_bone.bone, get_local_pose_rotation(in_skeleton, in_setting->middle_bone.bone, in_setting->mid_joint_solver_info->current_gpose));
}

#ifdef TOOLS_ENABLED
Vector3 TwoBoneIK3D::get_root_bone_vector(int in_index) const {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return Vector3();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	TwoBoneIK3DSetting *setting = tb_settings[in_index];
	if (!setting) {
		return Vector3();
	}
	if (!setting->root_joint_solver_info) {
		return _get_bone_global_rest(skeleton, setting->middle_bone.bone, setting->root_bone.bone).origin - _get_bone_global_rest(skeleton, setting->root_bone.bone, setting->root_bone.bone).origin;
	}
	return setting->root_joint_solver_info->forward_vector * setting->root_joint_solver_info->length;
}

Vector3 TwoBoneIK3D::get_middle_bone_vector(int in_index) const {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return Vector3();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	TwoBoneIK3DSetting *setting = tb_settings[in_index];
	if (!setting) {
		return Vector3();
	}
	if (!setting->mid_joint_solver_info) {
		int valid_end_bone = setting->get_end_bone();
		Vector3 axis = IKModifier3D::get_bone_axis(skeleton, valid_end_bone, setting->end_bone_direction, mutable_bone_axes);
		Vector3 global_rest_origin;
		if (setting->extend_end_bone && setting->end_bone_length > 0 && !axis.is_zero_approx()) {
			global_rest_origin = _get_bone_global_rest(skeleton, valid_end_bone, setting->root_bone.bone).xform(axis * setting->end_bone_length);
		} else {
			// Shouldn't be using virtual end.
			global_rest_origin = _get_bone_global_rest(skeleton, valid_end_bone, setting->root_bone.bone).origin;
		}
		return global_rest_origin - _get_bone_global_rest(skeleton, setting->middle_bone.bone, setting->root_bone.bone).origin;
	}
	return setting->mid_joint_solver_info->forward_vector * setting->mid_joint_solver_info->length;
}
#endif // TOOLS_ENABLED

TwoBoneIK3D::~TwoBoneIK3D() {
	clear_settings();
}
