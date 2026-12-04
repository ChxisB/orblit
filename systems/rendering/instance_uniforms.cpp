/**************************************************************************/
/*  instance_uniforms.cpp                                                 */

#include "instance_uniforms.h"

#include "systems/rendering/rendering_system_globals.h"

void InstanceUniforms::free(RID in_self) {
	RETURN_IF(in_self.is_null());

	if (is_allocated()) {
		RSG::material_storage->global_shader_parameters_instance_free(in_self);
		_location = -1;
	}

	_invalidate_items();
}

void InstanceUniforms::materials_start() {
	_invalidate_items();
}

void InstanceUniforms::materials_append(RID in_material) {
	RETURN_IF(in_material.is_null());

	List<RendererMaterialStorage::InstanceShaderParam> params;
	RSG::material_storage->material_get_instance_shader_parameters(in_material, &params);

	for (const RendererMaterialStorage::InstanceShaderParam &srcp : params) {
		StringName name = srcp.info.name;
		if (Item *ptr = _parameters.getptr(name); ptr) {
			if (!ptr->is_valid()) {
				_init_param(*ptr, srcp);
			} else if (ptr->index != srcp.index) {
				PRINT_WARNING("More than one material in instance export the same instance shader uniform '" + srcp.info.name +
						"', but they do it with different indices. Only the first one (in order) will display correctly.");
			} else if (ptr->info.type != srcp.info.type) {
				PRINT_WARNING("More than one material in instance export the same instance shader uniform '" + srcp.info.name +
						"', but they do it with different data types. Only the first one (in order) will display correctly.");
			}
		} else {
			Item i;
			_init_param(i, srcp);
			_parameters[name] = i;
		}
	}
}

bool InstanceUniforms::materials_finish(RID in_self) {
	RETURN_VALUE_IF(in_self.is_null(), false);

	if (_parameters.is_empty()) {
		if (is_allocated()) {
			free(in_self);
			return true;
		}
		return false;
	}

	const bool should_alloc = !is_allocated();

	if (should_alloc) {
		_location = RSG::material_storage->global_shader_parameters_instance_allocate(in_self);
	}

	for (KeyValue<StringName, Item> &kv : _parameters) {
		Item &i = kv.value;
		if (i.is_valid()) {
			RSG::material_storage->global_shader_parameters_instance_update(in_self, i.index, i.value, i.flags);
		}
	}

	return should_alloc;
}

Variant InstanceUniforms::get(const StringName &in_name_arg) const {
	if (const Item *ptr = _parameters.getptr(in_name_arg); ptr) {
		return ptr->value;
	}
	return Variant();
}

void InstanceUniforms::set(RID in_self, const StringName &in_name_arg, const Variant &in_value) {
	RETURN_IF(in_self.is_null());
	RETURN_IF(in_value.get_type() == Variant::OBJECT);

	if (Item *ptr = _parameters.getptr(in_name_arg); ptr) {
		ptr->value = in_value;
		if (ptr->is_valid()) {
			RSG::material_storage->global_shader_parameters_instance_update(in_self, ptr->index, ptr->value, ptr->flags);
		}
	} else {
		Item i; // Initialize in materials_finish.
		i.value = in_value;
		_parameters[in_name_arg] = i;
	}
}

Variant InstanceUniforms::get_default(const StringName &in_name_arg) const {
	if (const Item *ptr = _parameters.getptr(in_name_arg); ptr) {
		return ptr->default_value;
	}
	return Variant();
}

void InstanceUniforms::get_property_list(List<PropertyInfo> &out_parameters) const {
	Vector<StringName> names;

	// Invalid items won't be saved, but will remain in memory in case of shader compilation failure.
	for (const KeyValue<StringName, Item> &kv : _parameters) {
		if (kv.value.is_valid()) {
			names.push_back(kv.key);
		}
	}

	names.sort_custom<StringName::AlphCompare>();

	for (const StringName &n : names) {
		PropertyInfo pinfo = _parameters[n].info;
		out_parameters.push_back(pinfo);
	}
}

void InstanceUniforms::_init_param(Item &out_item, const RendererMaterialStorage::InstanceShaderParam &in_param) const {
	out_item.index = in_param.index;
	out_item.flags = 0;
	out_item.info = in_param.info;
	out_item.default_value = in_param.default_value;

	if (out_item.default_value.get_type() == Variant::NIL) {
		Callable::CallError cerr;
		Variant::construct(out_item.info.type, out_item.default_value, nullptr, 0, cerr);
	}

	if (out_item.value.get_type() == Variant::NIL) {
		out_item.value = out_item.default_value;
	}

	if (out_item.info.hint == PROPERTY_HINT_FLAGS) {
		// HACK: Detect boolean flags count and prevent overhead.
		switch (out_item.info.hint_string.length()) {
			case 3: // "x,y"
				out_item.flags = 1;
				break;
			case 5: // "x,y,z"
				out_item.flags = 2;
				break;
			case 7: // "x,y,z,w"
				out_item.flags = 3;
				break;
		}
	}
}

void InstanceUniforms::_invalidate_items() {
	for (KeyValue<StringName, Item> &kv : _parameters) {
		kv.value.index = -1;
	}
}
