/**************************************************************************/
/*  canvas_item_shader_parameters.cpp                                     */

// Per item shader parameters, shown in the inspector as
// "instance_shader_parameters/<name>".

#include "scene/stage/canvas_item.h"
#include "systems/rendering/rendering_system.h"

static constexpr const char *CANVAS_ITEM_PARAMETER_PREFIX = "instance_shader_parameters/";

// Maps a property name to its parameter name, or returns null for other properties.
const StringName *CanvasItem::_instance_shader_parameter_get_remap(const StringName &in_name) const {
	const StringName *known = instance_params.by_property.getptr(in_name);
	if (known) {
		return known;
	}
	const String property = in_name;
	if (!property.begins_with(CANVAS_ITEM_PARAMETER_PREFIX)) {
		return nullptr;
	}
	instance_params.by_property[in_name] = property.trim_prefix(CANVAS_ITEM_PARAMETER_PREFIX);
	return instance_params.by_property.getptr(in_name);
}

bool CanvasItem::_set(const StringName &in_name, const Variant &in_value) {
	const StringName *parameter = _instance_shader_parameter_get_remap(in_name);
	if (!parameter) {
		return false;
	}
	set_instance_shader_parameter(*parameter, in_value);
	return true;
}

bool CanvasItem::_get(const StringName &in_name, Variant &out_ret) const {
	const StringName *parameter = _instance_shader_parameter_get_remap(in_name);
	if (!parameter) {
		return false;
	}
	out_ret = get_instance_shader_parameter(*parameter);
	return true;
}

// Every parameter of the material is listed. Only those set on this item are saved.
void CanvasItem::_get_property_list(List<PropertyInfo> *in_list_arg) const {
#ifdef TOOLS_ENABLED
	instance_params.listed.clear();
#endif
	RenderingSystem *renderer = RenderingSystem::get_singleton();
	List<PropertyInfo> parameters;
	renderer->canvas_item_get_instance_shader_parameter_list(get_canvas_item(), &parameters);

	for (PropertyInfo &info : parameters) {
		const bool has_default = renderer->canvas_item_get_instance_shader_parameter_default_value(get_canvas_item(), info.name).get_type() != Variant::NIL;
		const bool overridden = instance_params.overrides.has(info.name);

		uint32_t usage = PROPERTY_USAGE_EDITOR;
		if (overridden) {
			usage |= PROPERTY_USAGE_STORAGE;
		}
		if (has_default) {
			usage |= overridden ? PROPERTY_USAGE_CHECKABLE | PROPERTY_USAGE_CHECKED : PROPERTY_USAGE_CHECKABLE;
		}
		info.usage = usage;

		const String property = CANVAS_ITEM_PARAMETER_PREFIX + info.name;
#ifdef TOOLS_ENABLED
		instance_params.listed.insert(property, info.name);
#endif
		info.name = property;
		in_list_arg->push_back(info);
	}
}

#ifdef TOOLS_ENABLED
bool CanvasItem::_property_can_revert(const StringName &in_name) const {
	return instance_params.listed.has(in_name);
}

bool CanvasItem::_property_get_revert(const StringName &in_name, Variant &out_property) const {
	const StringName *parameter = instance_params.listed.getptr(in_name);
	if (!parameter) {
		return false;
	}
	out_property = RenderingSystem::get_singleton()->canvas_item_get_instance_shader_parameter_default_value(get_canvas_item(), *parameter);
	return true;
}
#endif

void CanvasItem::set_instance_shader_parameter(const StringName &in_name, const Variant &in_value) {
	RenderingSystem *renderer = RenderingSystem::get_singleton();
	if (in_value.get_type() == Variant::NIL) {
		// Clearing a parameter hands it back to the shader default.
		const Variant fallback = renderer->canvas_item_get_instance_shader_parameter_default_value(get_canvas_item(), in_name);
		renderer->canvas_item_set_instance_shader_parameter(get_canvas_item(), in_name, fallback);
		instance_params.overrides.erase(in_name);
		return;
	}

	instance_params.overrides[in_name] = in_value;
	if (in_value.get_type() == Variant::OBJECT) {
		const RID texture = in_value;
		renderer->canvas_item_set_instance_shader_parameter(get_canvas_item(), in_name, texture);
		return;
	}
	renderer->canvas_item_set_instance_shader_parameter(get_canvas_item(), in_name, in_value);
}

Variant CanvasItem::get_instance_shader_parameter(const StringName &in_name) const {
	return RenderingSystem::get_singleton()->canvas_item_get_instance_shader_parameter(get_canvas_item(), in_name);
}
