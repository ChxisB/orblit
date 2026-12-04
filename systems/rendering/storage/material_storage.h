/**************************************************************************/
/*  material_storage.h                                                    */

#pragma once

#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/storage/utilities.h"

class RendererMaterialStorage {
public:
	virtual ~RendererMaterialStorage() {}

	/* GLOBAL SHADER UNIFORM API */
	virtual void global_shader_parameter_add(const StringName &in_name_arg, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value) = 0;
	virtual void global_shader_parameter_remove(const StringName &in_name_arg) = 0;
	virtual Vector<StringName> global_shader_parameter_get_list() const = 0;

	virtual void global_shader_parameter_set(const StringName &in_name_arg, const Variant &in_value) = 0;
	virtual void global_shader_parameter_set_override(const StringName &in_name_arg, const Variant &in_value) = 0;
	virtual Variant global_shader_parameter_get(const StringName &in_name_arg) const = 0;
	virtual RenderingSystemEnums::GlobalShaderParameterType global_shader_parameter_get_type(const StringName &in_name_arg) const = 0;

	virtual void global_shader_parameters_load_settings(bool in_load_textures = true) = 0;
	virtual void global_shader_parameters_clear() = 0;

	virtual int32_t global_shader_parameters_instance_allocate(RID in_instance) = 0;
	virtual void global_shader_parameters_instance_free(RID in_instance) = 0;
	virtual void global_shader_parameters_instance_update(RID in_instance, int in_index, const Variant &in_value, int in_flags_count = 0) = 0;

	/* SHADER API */
	virtual RID shader_allocate() = 0;
	virtual void shader_initialize(RID in_rid, bool in_embedded = true) = 0;
	virtual void shader_free(RID in_rid) = 0;

	virtual void shader_set_code(RID in_shader, const String &in_code_arg) = 0;
	virtual void shader_set_path_hint(RID in_shader, const String &in_path) = 0;
	virtual String shader_get_code(RID in_shader) const = 0;
	virtual void get_shader_parameter_list(RID in_shader, List<PropertyInfo> *in_param_list) const = 0;

	virtual void shader_set_default_texture_parameter(RID in_shader, const StringName &in_name_arg, RID in_texture, int in_index) = 0;
	virtual RID shader_get_default_texture_parameter(RID in_shader, const StringName &in_name_arg, int in_index) const = 0;
	virtual Variant shader_get_parameter_default(RID in_material, const StringName &in_param) const = 0;

	virtual RenderingSystemTypes::ShaderNativeSourceCode shader_get_native_source_code(RID in_shader) const = 0;
	virtual void shader_embedded_set_lock() = 0;
	virtual const HashSet<RID> &shader_embedded_set_get() const = 0;
	virtual void shader_embedded_set_unlock() = 0;

	/* MATERIAL API */

	virtual RID material_allocate() = 0;
	virtual void material_initialize(RID in_rid) = 0;
	virtual void material_free(RID in_rid) = 0;

	virtual void material_set_render_priority(RID in_material, int priority) = 0;
	virtual void material_set_shader(RID in_shader_material, RID in_shader) = 0;

	virtual void material_set_param(RID in_material, const StringName &in_param, const Variant &in_value) = 0;
	virtual Variant material_get_param(RID in_material, const StringName &in_param) const = 0;

	virtual void material_set_next_pass(RID in_material, RID in_next_material) = 0;

	virtual bool material_is_animated(RID in_material) = 0;
	virtual bool material_casts_shadows(RID in_material) = 0;
	virtual RenderingSystemEnums::CullMode material_get_cull_mode(RID in_material) const = 0;

	struct InstanceShaderParam {
		PropertyInfo info;
		int index;
		Variant default_value;
	};

	virtual void material_get_instance_shader_parameters(RID in_material, List<InstanceShaderParam> *out_parameters) = 0;

	virtual void material_update_dependency(RID in_material, DependencyTracker *in_instance) = 0;
};
