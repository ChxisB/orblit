/**************************************************************************/
/*  connect_dialog_binds.cpp                                              */

#include "connect_dialog_binds.h"

#include "scene/stage/entity.h"

static const char *const BIND_PREFIX = "bind/argument_";

// Property names count from one.
static int _bind_index(const String &in_name) {
	return in_name.get_slicec('_', 1).to_int() - 1;
}

static String _bind_name(int in_index) {
	return BIND_PREFIX + itos(in_index + 1);
}

bool ConnectDialogBinds::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String name = in_name_arg;
	if (!name.begins_with(BIND_PREFIX)) {
		return false;
	}
	const int which = _bind_index(name);
	RETURN_VALUE_IF_BAD_INDEX(which, params.size(), false);
	params.write[which] = in_value;
	return true;
}

bool ConnectDialogBinds::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String name = in_name_arg;
	if (!name.begins_with(BIND_PREFIX)) {
		return false;
	}
	const int which = _bind_index(name);
	RETURN_VALUE_IF_BAD_INDEX(which, params.size(), false);
	out_ret = params[which];
	return true;
}

void ConnectDialogBinds::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (int i = 0; i < params.size(); i++) {
		in_list_arg->push_back(PropertyInfo(params[i].get_type(), _bind_name(i)));
	}
}

void ConnectDialogBinds::_rebase_paths(const Entity *in_old_base, const Entity *in_new_base) {
	for (int i = 0; i < params.size(); i++) {
		if (params[i].get_type() != Variant::ENTITY_PATH) {
			continue;
		}
		const StringName property = _bind_name(i);
		const Entity *referenced = in_old_base->get_entity(get(property));
		set(property, in_new_base ? in_new_base->get_path_to(referenced) : EntityPath());
	}
}

void ConnectDialogBinds::update_base_node_relative(Entity *in_node_arg) {
	const Entity *old_base = has_meta("__base_node_relative") ? Object::cast_to<Entity>(get_meta("__base_node_relative")) : nullptr;
	if (old_base == in_node_arg) {
		return;
	}
	set_meta("__base_node_relative", in_node_arg);
	if (old_base) {
		_rebase_paths(old_base, in_node_arg);
	}
}

void ConnectDialogBinds::add_default(Variant::Type in_type) {
	Variant value;
	Callable::CallError error;
	Variant::construct(in_type, value, nullptr, 0, error);
	params.push_back(value);
	notify_changed();
}

void ConnectDialogBinds::notify_changed() {
	notify_property_list_changed();
}
