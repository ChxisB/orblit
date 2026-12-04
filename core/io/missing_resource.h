/**************************************************************************/
/*  missing_resource.h                                                    */

#pragma once

#include "core/io/resource.h"

#define META_PROPERTY_MISSING_RESOURCES "metadata/_missing_resources"
#define META_MISSING_RESOURCES "_missing_resources"

class MissingResource : public Resource {
	ORBLIT_CLASS(MissingResource, Resource)
	HashMap<StringName, Variant> properties;

	String original_class;
	bool recording_properties = false;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	static void register_members();

public:
	void set_original_class(const String &in_class);
	String get_original_class() const;

	void set_recording_properties(bool in_enable);
	bool is_recording_properties() const;

	virtual String get_save_class() const override;
};
