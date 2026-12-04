/**************************************************************************/
/*  material_storage.h                                                    */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/shader_compiler.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/storage/material_storage.h"

class DependencyTracker;

namespace RendererDummy {

class MaterialStorage : public RendererMaterialStorage {
private:
	static MaterialStorage *singleton;

	HashMap<StringName, RenderingSystemEnums::GlobalShaderParameterType> global_shader_variables;

	struct DummyShader {
		HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> uniforms;
	};

	mutable RID_Owner<DummyShader, true> shader_owner;

	ShaderCompiler dummy_compiler;
	HashSet<RID> dummy_embedded_set;

	struct DummyMaterial {
		RID shader;
		RID next_pass;
	};

	mutable RID_Owner<DummyMaterial, true> material_owner;

public:
	static MaterialStorage *get_singleton() { return singleton; }

	MaterialStorage();
	~MaterialStorage();

	/* GLOBAL SHADER UNIFORM API */

	virtual void global_shader_parameter_add(const StringName &in_name_arg, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value) override;
	virtual void global_shader_parameter_remove(const StringName &in_name_arg) override;
	virtual Vector<StringName> global_shader_parameter_get_list() const override;

	virtual void global_shader_parameter_set(const StringName &in_name_arg, const Variant &in_value) override {}
	virtual void global_shader_parameter_set_override(const StringName &in_name_arg, const Variant &in_value) override {}
	virtual Variant global_shader_parameter_get(const StringName &in_name_arg) const override { return Variant(); }
	virtual RenderingSystemEnums::GlobalShaderParameterType global_shader_parameter_get_type(const StringName &in_name_arg) const override;

	virtual void global_shader_parameters_load_settings(bool in_load_textures = true) override;
	virtual void global_shader_parameters_clear() override {}

	virtual int32_t global_shader_parameters_instance_allocate(RID in_instance) override { return 0; }
	virtual void global_shader_parameters_instance_free(RID in_instance) override {}
	virtual void global_shader_parameters_instance_update(RID in_instance, int in_index, const Variant &in_value, int in_flags_count = 0) override {}

	/* SHADER API */

	bool owns_shader(RID in_rid) { return shader_owner.owns(in_rid); }

	virtual RID shader_allocate() override;
	virtual void shader_initialize(RID in_rid, bool in_embedded) override;
	virtual void shader_free(RID in_rid) override;

	virtual void shader_set_code(RID in_shader, const String &in_code_arg) override;
	virtual void shader_set_path_hint(RID in_shader, const String &in_code_arg) override {}

	virtual String shader_get_code(RID in_shader) const override { return ""; }
	virtual void get_shader_parameter_list(RID in_shader, List<PropertyInfo> *in_param_list) const override;

	virtual void shader_set_default_texture_parameter(RID in_shader, const StringName &in_name_arg, RID in_texture, int in_index) override {}
	virtual RID shader_get_default_texture_parameter(RID in_shader, const StringName &in_name_arg, int in_index) const override { return RID(); }
	virtual Variant shader_get_parameter_default(RID in_material, const StringName &in_param) const override { return Variant(); }

	virtual RenderingSystemTypes::ShaderNativeSourceCode shader_get_native_source_code(RID in_shader) const override { return RenderingSystemTypes::ShaderNativeSourceCode(); }
	virtual void shader_embedded_set_lock() override {}
	virtual const HashSet<RID> &shader_embedded_set_get() const override { return dummy_embedded_set; }
	virtual void shader_embedded_set_unlock() override {}

	/* MATERIAL API */

	bool owns_material(RID in_rid) { return material_owner.owns(in_rid); }

	virtual RID material_allocate() override;
	virtual void material_initialize(RID in_rid) override;
	virtual void material_free(RID in_rid) override;

	virtual void material_set_render_priority(RID in_material, int priority) override {}
	virtual void material_set_shader(RID in_shader_material, RID in_shader) override;

	virtual void material_set_param(RID in_material, const StringName &in_param, const Variant &in_value) override {}
	virtual Variant material_get_param(RID in_material, const StringName &in_param) const override { return Variant(); }

	virtual void material_set_next_pass(RID in_material, RID in_next_material) override;

	virtual bool material_is_animated(RID in_material) override { return false; }
	virtual bool material_casts_shadows(RID in_material) override { return false; }
	virtual RenderingSystemEnums::CullMode material_get_cull_mode(RID in_material) const override { return RenderingSystemEnums::CULL_MODE_DISABLED; }

	virtual void material_get_instance_shader_parameters(RID in_material, List<InstanceShaderParam> *out_parameters) override;
	virtual void material_update_dependency(RID in_material, DependencyTracker *in_instance) override {}
};

} // namespace RendererDummy
