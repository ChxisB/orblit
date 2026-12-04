/**************************************************************************/
/*  bone_constraint_spatial.cpp                                                */

#include "bone_constraint_spatial.h"

#include "core/object/class_registry.h"

bool BoneConstraint3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "amount") {
			set_amount(which, in_value);
		} else if (what == "reference_type") {
			set_reference_type(which, static_cast<ReferenceType>((int)in_value));
		} else if (what == "apply_bone_name") {
			set_apply_bone_name(which, in_value);
		} else if (what == "reference_bone_name") {
			set_reference_bone_name(which, in_value);
		} else if (what == "apply_bone") {
			set_apply_bone(which, in_value);
		} else if (what == "reference_bone") {
			set_reference_bone(which, in_value);
		} else if (what == "reference_node") {
			set_reference_node(which, in_value);
		} else {
			return false;
		}
	}
	return true;
}

bool BoneConstraint3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "amount") {
			out_ret = get_amount(which);
		} else if (what == "reference_type") {
			out_ret = (int)get_reference_type(which);
		} else if (what == "apply_bone_name") {
			out_ret = get_apply_bone_name(which);
		} else if (what == "reference_bone_name") {
			out_ret = get_reference_bone_name(which);
		} else if (what == "apply_bone") {
			out_ret = get_apply_bone(which);
		} else if (what == "reference_bone") {
			out_ret = get_reference_bone(which);
		} else if (what == "reference_node") {
			out_ret = get_reference_node(which);
		} else {
			return false;
		}
	}
	return true;
}

void BoneConstraint3D::get_property_list(List<PropertyInfo> *in_list_arg) const {
	String enum_hint;
	Skeleton3D *skeleton = get_skeleton();
	if (skeleton) {
		enum_hint = skeleton->get_concatenated_bone_names();
	}

	LocalVector<PropertyInfo> props;

	for (uint32_t i = 0; i < settings.size(); i++) {
		String path = "settings/" + itos(i) + "/";
		props.push_back(PropertyInfo(Variant::FLOAT, path + "amount", PROPERTY_HINT_RANGE, "0,1,0.001"));
		props.push_back(PropertyInfo(Variant::STRING, path + "apply_bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "apply_bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::INT, path + "reference_type", PROPERTY_HINT_ENUM, "Bone,Entity"));
		props.push_back(PropertyInfo(Variant::STRING, path + "reference_bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "reference_bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::ENTITY_PATH, path + "reference_node", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Entity3D"));
	}

	for (PropertyInfo &p : props) {
		_validate_dynamic_prop(p);
		in_list_arg->push_back(p);
	}
}

void BoneConstraint3D::_validate_dynamic_prop(PropertyInfo &in_property) const {
	PackedStringArray split = in_property.name.split("/");
	if (split.size() > 2 && split[0] == "settings") {
		int which = split[1].to_int();
		if (split[2].begins_with("reference_bone") && get_reference_type(which) != REFERENCE_TYPE_BONE) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
		if (split[2].begins_with("reference_node") && get_reference_type(which) != REFERENCE_TYPE_NODE) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}

void BoneConstraint3D::set_setting_count(int in_count) {
	RETURN_IF(in_count < 0);

	int delta = in_count - (int)settings.size();
	if (delta < 0) {
		for (int i = delta; i < 0; i++) {
			heap_delete(settings[(int)settings.size() + i]);
			settings[(int)settings.size() + i] = nullptr;
		}
	}
	settings.resize(in_count);
	delta++;

	if (delta > 1) {
		for (int i = 1; i < delta; i++) {
			_validate_setting(in_count - i);
		}
	}

	notify_property_list_changed();
}

int BoneConstraint3D::get_setting_count() const {
	return (int)settings.size();
}

void BoneConstraint3D::_validate_setting(int in_index) {
	settings[in_index] = heap_new(BoneConstraint3DSetting);
}

void BoneConstraint3D::clear_settings() {
	set_setting_count(0);
}

void BoneConstraint3D::set_amount(int in_index, float in_amount) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->amount = in_amount;
}

float BoneConstraint3D::get_amount(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0.0);
	return settings[in_index]->amount;
}

void BoneConstraint3D::set_apply_bone_name(int in_index, const String &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->apply_bone_name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_apply_bone(in_index, sk->find_bone(settings[in_index]->apply_bone_name));
	}
}

String BoneConstraint3D::get_apply_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	return settings[in_index]->apply_bone_name;
}

void BoneConstraint3D::set_apply_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->apply_bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (settings[in_index]->apply_bone <= -1 || settings[in_index]->apply_bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Apply bone index '" + itos(in_bone) + "' is out of range!");
			settings[in_index]->apply_bone = -1;
		} else {
			settings[in_index]->apply_bone_name = sk->get_bone_name(settings[in_index]->apply_bone);
		}
	}
}

int BoneConstraint3D::get_apply_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return settings[in_index]->apply_bone;
}

void BoneConstraint3D::set_reference_type(int in_index, ReferenceType in_type_arg) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->reference_type = in_type_arg;
	notify_property_list_changed();
}

BoneConstraint3D::ReferenceType BoneConstraint3D::get_reference_type(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), REFERENCE_TYPE_BONE);
	return settings[in_index]->reference_type;
}

void BoneConstraint3D::set_reference_bone_name(int in_index, const String &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->reference_bone_name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_reference_bone(in_index, sk->find_bone(settings[in_index]->reference_bone_name));
	}
}

String BoneConstraint3D::get_reference_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	return settings[in_index]->reference_bone_name;
}

void BoneConstraint3D::set_reference_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->reference_bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (settings[in_index]->reference_bone <= -1 || settings[in_index]->reference_bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Reference bone index '" + itos(in_bone) + "' is out of range!");
			settings[in_index]->reference_bone = -1;
		} else {
			settings[in_index]->reference_bone_name = sk->get_bone_name(settings[in_index]->reference_bone);
		}
	}
}

int BoneConstraint3D::get_reference_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return settings[in_index]->reference_bone;
}

void BoneConstraint3D::set_reference_node(int in_index, const EntityPath &in_node_arg) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->reference_node = in_node_arg;
	if (should_check_node_path() && !in_node_arg.is_empty() && !Object::cast_to<Entity3D>(get_entity_or_null(in_node_arg))) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Reference node '" + String(in_node_arg) + "' not found.");
	}
}

EntityPath BoneConstraint3D::get_reference_node(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), EntityPath());
	return settings[in_index]->reference_node;
}

void BoneConstraint3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_amount", "index", "amount"), &BoneConstraint3D::set_amount);
	ClassRegistry::bind_method(D_METHOD("get_amount", "index"), &BoneConstraint3D::get_amount);
	ClassRegistry::bind_method(D_METHOD("set_apply_bone_name", "index", "bone_name"), &BoneConstraint3D::set_apply_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_apply_bone_name", "index"), &BoneConstraint3D::get_apply_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_apply_bone", "index", "bone"), &BoneConstraint3D::set_apply_bone);
	ClassRegistry::bind_method(D_METHOD("get_apply_bone", "index"), &BoneConstraint3D::get_apply_bone);
	ClassRegistry::bind_method(D_METHOD("set_reference_type", "index", "type"), &BoneConstraint3D::set_reference_type);
	ClassRegistry::bind_method(D_METHOD("get_reference_type", "index"), &BoneConstraint3D::get_reference_type);
	ClassRegistry::bind_method(D_METHOD("set_reference_bone_name", "index", "bone_name"), &BoneConstraint3D::set_reference_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_reference_bone_name", "index"), &BoneConstraint3D::get_reference_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_reference_bone", "index", "bone"), &BoneConstraint3D::set_reference_bone);
	ClassRegistry::bind_method(D_METHOD("get_reference_bone", "index"), &BoneConstraint3D::get_reference_bone);
	ClassRegistry::bind_method(D_METHOD("set_reference_node", "index", "node"), &BoneConstraint3D::set_reference_node);
	ClassRegistry::bind_method(D_METHOD("get_reference_node", "index"), &BoneConstraint3D::get_reference_node);

	ClassRegistry::bind_method(D_METHOD("set_setting_count", "count"), &BoneConstraint3D::set_setting_count);
	ClassRegistry::bind_method(D_METHOD("get_setting_count"), &BoneConstraint3D::get_setting_count);
	ClassRegistry::bind_method(D_METHOD("clear_setting"), &BoneConstraint3D::clear_settings);

	BIND_ENUM_VALUE(REFERENCE_TYPE_BONE);
	BIND_ENUM_VALUE(REFERENCE_TYPE_NODE);
}

void BoneConstraint3D::_validate_bone_names() {
	for (int i = 0; i < (int)settings.size(); i++) {
		// Prior bone name.
		if (!settings[i]->apply_bone_name.is_empty()) {
			set_apply_bone_name(i, settings[i]->apply_bone_name);
		} else if (settings[i]->apply_bone != -1) {
			set_apply_bone(i, settings[i]->apply_bone);
		}
		// Prior bone name.
		if (!settings[i]->reference_bone_name.is_empty()) {
			set_reference_bone_name(i, settings[i]->reference_bone_name);
		} else if (settings[i]->reference_bone != -1) {
			set_reference_bone(i, settings[i]->reference_bone);
		}
	}
}

void BoneConstraint3D::_process_modification(double in_delta_arg) {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}

	for (int i = 0; i < (int)settings.size(); i++) {
		float amount = settings[i]->amount;
		if (amount <= 0) {
			continue;
		}

		int apply_bone = settings[i]->apply_bone;
		if (apply_bone < 0) {
			continue;
		}

		if (settings[i]->reference_type == REFERENCE_TYPE_BONE) {
			int reference_bone = settings[i]->reference_bone;
			if (reference_bone < 0) {
				continue;
			}
			_process_constraint_by_bone(i, skeleton, apply_bone, reference_bone, amount);
		} else {
			EntityPath pt = settings[i]->reference_node;
			if (pt.is_empty()) {
				continue;
			}
			_process_constraint_by_node(i, skeleton, apply_bone, pt, amount);
		}
	}
}

void BoneConstraint3D::_process_constraint_by_bone(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, int in_reference_bone, float in_amount) {
	//
}

void BoneConstraint3D::_process_constraint_by_node(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const EntityPath &in_reference_node, float in_amount) {
	//
}

BoneConstraint3D::~BoneConstraint3D() {
	clear_settings();
}
