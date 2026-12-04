/**************************************************************************/
/*  instance_uniforms.h                                                   */

#pragma once

#include "core/variant/variant.h"
#include "systems/rendering/storage/material_storage.h"

class InstanceUniforms {
public:
	void free(RID in_self);

	void materials_start();
	void materials_append(RID in_material);

	// Assign location() to instance offset if materials_finish returns true.
	bool materials_finish(RID in_self);

	Variant get(const StringName &in_name_arg) const;
	void set(RID in_self, const StringName &in_name_arg, const Variant &in_value);

	Variant get_default(const StringName &in_name_arg) const;
	void get_property_list(List<PropertyInfo> &out_parameters) const;

	inline int32_t location() const { return _location; }
	inline bool is_allocated() const { return _location != -1; }

private:
	struct Item {
		int32_t index = -1;
		int32_t flags = 0;
		Variant value;
		Variant default_value;
		PropertyInfo info;

		inline bool is_valid() const { return index != -1; }
	};
	int32_t _location = -1;
	HashMap<StringName, Item> _parameters;

	void _init_param(Item &out_item, const RendererMaterialStorage::InstanceShaderParam &in_param) const;
	void _invalidate_items();
};
