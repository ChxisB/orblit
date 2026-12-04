/**************************************************************************/
/*  connect_dialog_binds.h                                                */

#pragma once

#include "core/object/object.h"

class Entity;

// Stands in for the extra call arguments so the inspector can edit them as properties.
class ConnectDialogBinds : public Object {
	ORBLIT_CLASS(ConnectDialogBinds, Object);

	void _rebase_paths(const Entity *in_old_base, const Entity *in_new_base);

public:
	Vector<Variant> params;

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	// Node path arguments are shown relative to the target node, so they move with it.
	void update_base_node_relative(Entity *in_node_arg);
	// Appends the default value of a type.
	void add_default(Variant::Type in_type);
	void notify_changed();
};
