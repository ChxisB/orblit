/**************************************************************************/
/*  resource_preloader.h                                                  */

#pragma once

#include "scene/stage/entity.h"

class ResourcePreloader : public Entity {
	ORBLIT_CLASS(ResourcePreloader, Entity);

	HashMap<StringName, Ref<Resource>> resources;

	void _set_resources(const Array &in_data_arg);
	Array _get_resources() const;
	Vector<String> _get_resource_list() const;

protected:
	static void register_members();

public:
	void add_resource(const StringName &in_name_arg, const Ref<Resource> &in_resource);
	void remove_resource(const StringName &in_name_arg);
	void rename_resource(const StringName &in_from_name, const StringName &in_to_name);
	bool has_resource(const StringName &in_name_arg) const;
	Ref<Resource> get_resource(const StringName &in_name_arg) const;

	void get_resource_list(List<StringName> *in_list_arg);

	ResourcePreloader();
};
