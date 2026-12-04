/**************************************************************************/
/*  instance_placeholder.h                                                */

#pragma once

#include "scene/stage/entity.h"

class Prefab;

class InstancePlaceholder : public Entity {
	ORBLIT_CLASS(InstancePlaceholder, Entity);

	String path;
	struct PropSet {
		StringName name;
		Variant value;
	};

	List<PropSet> stored_values;

private:
	void set_value_on_instance(InstancePlaceholder *in_placeholder, Entity *in_instance, const PropSet &in_set_arg);
	Entity *try_get_node(InstancePlaceholder *in_placeholder, Entity *in_instance, const EntityPath &in_path);

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	static void register_members();

public:
	void set_instance_path(const String &in_name_arg);
	String get_instance_path() const;

	Dictionary get_stored_values(bool in_with_order = false);

	Entity *create_instance(bool in_replace_arg = false, const Ref<Prefab> &in_custom_scene = Ref<Prefab>());

	InstancePlaceholder();
};
