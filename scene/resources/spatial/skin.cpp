/**************************************************************************/
/*  skin.cpp                                                              */

#include "skin.h"

#include "core/object/class_registry.h"

void Skin::set_bind_count(int in_size_arg) {
	RETURN_IF(in_size_arg < 0);
	binds.resize(in_size_arg);
	binds_ptr = binds.ptrw();
	bind_count = in_size_arg;
	emit_changed();
}

void Skin::add_bind(int in_bone, const Transform3D &in_pose) {
	uint32_t index = bind_count;
	set_bind_count(bind_count + 1);
	set_bind_bone(index, in_bone);
	set_bind_pose(index, in_pose);
}

void Skin::add_named_bind(const String &in_name_arg, const Transform3D &in_pose) {
	uint32_t index = bind_count;
	set_bind_count(bind_count + 1);
	set_bind_name(index, in_name_arg);
	set_bind_pose(index, in_pose);
}

void Skin::set_bind_name(int in_index, const StringName &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_index, bind_count);
	bool notify_change = (binds_ptr[in_index].name != StringName()) != (in_name_arg != StringName());
	binds_ptr[in_index].name = in_name_arg;
	emit_changed();
	if (notify_change) {
		notify_property_list_changed();
	}
}

void Skin::set_bind_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, bind_count);
	binds_ptr[in_index].bone = in_bone;
	emit_changed();
}

void Skin::set_bind_pose(int in_index, const Transform3D &in_pose) {
	RETURN_IF_BAD_INDEX(in_index, bind_count);
	binds_ptr[in_index].pose = in_pose;
	emit_changed();
}

void Skin::clear_binds() {
	binds.clear();
	binds_ptr = nullptr;
	bind_count = 0;
	emit_changed();
}

void Skin::reset_state() {
	clear_binds();
}

bool Skin::_set(const StringName &in_name_arg, const Variant &in_value) {
	String prop_name = in_name_arg;
	if (prop_name == "bind_count") {
		set_bind_count(in_value);
		return true;
	} else if (prop_name.begins_with("bind/")) {
		int index = prop_name.get_slicec('/', 1).to_int();
		String what = prop_name.get_slicec('/', 2);
		if (what == "bone") {
			set_bind_bone(index, in_value);
			return true;
		} else if (what == "name") {
			set_bind_name(index, in_value);
			return true;
		} else if (what == "pose") {
			set_bind_pose(index, in_value);
			return true;
		}
	}
	return false;
}

bool Skin::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String prop_name = in_name_arg;
	if (prop_name == "bind_count") {
		out_ret = get_bind_count();
		return true;
	} else if (prop_name.begins_with("bind/")) {
		int index = prop_name.get_slicec('/', 1).to_int();
		String what = prop_name.get_slicec('/', 2);
		if (what == "bone") {
			out_ret = get_bind_bone(index);
			return true;
		} else if (what == "name") {
			out_ret = get_bind_name(index);
			return true;
		} else if (what == "pose") {
			out_ret = get_bind_pose(index);
			return true;
		}
	}
	return false;
}

void Skin::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	in_list_arg->push_back(PropertyInfo(Variant::INT, PNAME("bind_count"), PROPERTY_HINT_RANGE, "0,16384,1,or_greater"));
	for (int i = 0; i < get_bind_count(); i++) {
		const String prefix = vformat("%s/%d/", PNAME("bind"), i);
		in_list_arg->push_back(PropertyInfo(Variant::STRING_NAME, prefix + PNAME("name")));
		in_list_arg->push_back(PropertyInfo(Variant::INT, prefix + PNAME("bone"), PROPERTY_HINT_RANGE, "0,16384,1,or_greater", get_bind_name(i) != StringName() ? PROPERTY_USAGE_NO_EDITOR : PROPERTY_USAGE_DEFAULT));
		in_list_arg->push_back(PropertyInfo(Variant::TRANSFORM3D, prefix + PNAME("pose")));
	}
}

void Skin::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_bind_count", "bind_count"), &Skin::set_bind_count);
	ClassRegistry::bind_method(D_METHOD("get_bind_count"), &Skin::get_bind_count);

	ClassRegistry::bind_method(D_METHOD("add_bind", "bone", "pose"), &Skin::add_bind);
	ClassRegistry::bind_method(D_METHOD("add_named_bind", "name", "pose"), &Skin::add_named_bind);

	ClassRegistry::bind_method(D_METHOD("set_bind_pose", "bind_index", "pose"), &Skin::set_bind_pose);
	ClassRegistry::bind_method(D_METHOD("get_bind_pose", "bind_index"), &Skin::get_bind_pose);

	ClassRegistry::bind_method(D_METHOD("set_bind_name", "bind_index", "name"), &Skin::set_bind_name);
	ClassRegistry::bind_method(D_METHOD("get_bind_name", "bind_index"), &Skin::get_bind_name);

	ClassRegistry::bind_method(D_METHOD("set_bind_bone", "bind_index", "bone"), &Skin::set_bind_bone);
	ClassRegistry::bind_method(D_METHOD("get_bind_bone", "bind_index"), &Skin::get_bind_bone);

	ClassRegistry::bind_method(D_METHOD("clear_binds"), &Skin::clear_binds);
}

Skin::Skin() {
}
