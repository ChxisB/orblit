/**************************************************************************/
/*  material_storage.cpp                                                  */

#include "material_storage.h"

#include "core/config/project_settings.h"

using namespace RendererDummy;

MaterialStorage *MaterialStorage::singleton = nullptr;

MaterialStorage::MaterialStorage() {
	singleton = this;
	ShaderCompiler::DefaultIdentifierActions actions;
	dummy_compiler.initialize(actions);
}

MaterialStorage::~MaterialStorage() {
	singleton = nullptr;
	global_shader_variables.clear();
}

void MaterialStorage::global_shader_parameter_add(const StringName &in_name_arg, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value) {
	RETURN_IF(global_shader_variables.has(in_name_arg));

	global_shader_variables[in_name_arg] = in_type_arg;
}

void MaterialStorage::global_shader_parameter_remove(const StringName &in_name_arg) {
	if (!global_shader_variables.has(in_name_arg)) {
		return;
	}

	global_shader_variables.erase(in_name_arg);
}

Vector<StringName> MaterialStorage::global_shader_parameter_get_list() const {
	Vector<StringName> names;
	for (const KeyValue<StringName, RenderingSystemEnums::GlobalShaderParameterType> &E : global_shader_variables) {
		names.push_back(E.key);
	}
	names.sort_custom<StringName::AlphCompare>();
	return names;
}

RenderingSystemEnums::GlobalShaderParameterType MaterialStorage::global_shader_parameter_get_type(const StringName &in_name_arg) const {
	if (!global_shader_variables.has(in_name_arg)) {
		print_line("don't have name, sorry");
		return RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX;
	}

	return global_shader_variables[in_name_arg];
}

void MaterialStorage::global_shader_parameters_load_settings(bool in_load_textures) {
	List<PropertyInfo> settings;
	ProjectSettings::get_singleton()->get_property_list(&settings);

	for (const PropertyInfo &E : settings) {
		if (E.name.begins_with("shader_globals/")) {
			StringName name = E.name.get_slicec('/', 1);
			Dictionary d = GET_PROJECT_SETTING(E.name);

			CONTINUE_IF(!d.has("type"));
			CONTINUE_IF(!d.has("value"));

			String type = d["type"];

			static const char *global_var_type_names[RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX] = {
				"bool",
				"bvec2",
				"bvec3",
				"bvec4",
				"int",
				"ivec2",
				"ivec3",
				"ivec4",
				"rect2i",
				"uint",
				"uvec2",
				"uvec3",
				"uvec4",
				"float",
				"vec2",
				"vec3",
				"vec4",
				"color",
				"rect2",
				"mat2",
				"mat3",
				"mat4",
				"transform_2d",
				"transform",
				"sampler2D",
				"sampler2DArray",
				"sampler3D",
				"samplerCube",
				"samplerExternalOES"
			};

			RenderingSystemEnums::GlobalShaderParameterType gvtype = RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX;

			for (int i = 0; i < RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX; i++) {
				if (global_var_type_names[i] == type) {
					gvtype = RenderingSystemEnums::GlobalShaderParameterType(i);
					break;
				}
			}

			CONTINUE_IF(gvtype == RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX); //type invalid

			if (!global_shader_variables.has(name)) {
				global_shader_parameter_add(name, gvtype, Variant());
			}
		}
	}
}

RID MaterialStorage::shader_allocate() {
	return shader_owner.allocate_rid();
}

void MaterialStorage::shader_initialize(RID in_rid, bool in_embedded) {
	shader_owner.initialize_rid(in_rid, DummyShader());
}

void MaterialStorage::shader_free(RID in_rid) {
	DummyShader *shader = shader_owner.get_or_null(in_rid);
	RETURN_IF_NULL(shader);

	shader_owner.free(in_rid);
}

void MaterialStorage::shader_set_code(RID in_shader, const String &in_code_arg) {
	DummyShader *shader = shader_owner.get_or_null(in_shader);
	RETURN_IF_NULL(shader);
	if (in_code_arg.is_empty()) {
		return;
	}

	String mode_string = ShaderLanguage::get_shader_type(in_code_arg);

	RenderingSystemEnums::ShaderMode new_mode;
	if (mode_string == "canvas_item") {
		new_mode = RenderingSystemEnums::SHADER_CANVAS_ITEM;
	} else if (mode_string == "particles") {
		new_mode = RenderingSystemEnums::SHADER_PARTICLES;
	} else if (mode_string == "spatial") {
		new_mode = RenderingSystemEnums::SHADER_SPATIAL;
	} else if (mode_string == "sky") {
		new_mode = RenderingSystemEnums::SHADER_SKY;
	} else if (mode_string == "fog") {
		new_mode = RenderingSystemEnums::SHADER_FOG;
	} else if (mode_string == "texture_blit") {
		new_mode = RenderingSystemEnums::SHADER_TEXTURE_BLIT;
	} else {
		new_mode = RenderingSystemEnums::SHADER_MAX;
		RETURN_AFTER_ERROR_MSG("Shader type " + mode_string + " not supported in Dummy renderer.");
	}
	ShaderCompiler::IdentifierActions actions;
	actions.uniforms = &shader->uniforms;
	ShaderCompiler::GeneratedCode gen_code;

	Error err = MaterialStorage::get_singleton()->dummy_compiler.compile(new_mode, in_code_arg, &actions, "", gen_code);
	RETURN_IF_MSG(err != OK, "Shader compilation failed.");
}

void MaterialStorage::get_shader_parameter_list(RID in_shader, List<PropertyInfo> *in_param_list) const {
	DummyShader *shader = shader_owner.get_or_null(in_shader);
	RETURN_IF_NULL(shader);

	SortArray<Pair<StringName, int>, ShaderLanguage::UniformOrderComparator> sorter;
	LocalVector<Pair<StringName, int>> filtered_uniforms;

	for (const KeyValue<StringName, ShaderLanguage::ShaderNode::Uniform> &E : shader->uniforms) {
		if (E.value.scope != ShaderLanguage::ShaderNode::Uniform::SCOPE_LOCAL) {
			continue;
		}
		filtered_uniforms.push_back(Pair<StringName, int>(E.key, E.value.prop_order));
	}
	int uniform_count = filtered_uniforms.size();
	sorter.sort(filtered_uniforms.ptr(), uniform_count);

	String last_group;
	for (int i = 0; i < uniform_count; i++) {
		const StringName &uniform_name = filtered_uniforms[i].first;
		const ShaderLanguage::ShaderNode::Uniform &uniform = shader->uniforms[uniform_name];

		String group = uniform.group;

		if (group != last_group) {
			PropertyInfo pi;
			pi.usage = PROPERTY_USAGE_GROUP;
			pi.name = group;
			in_param_list->push_back(pi);

			last_group = group;
		}

		PropertyInfo pi = ShaderLanguage::uniform_to_property_info(uniform);
		pi.name = uniform_name;
		in_param_list->push_back(pi);
	}
}

RID MaterialStorage::material_allocate() {
	return material_owner.allocate_rid();
}

void MaterialStorage::material_initialize(RID in_rid) {
	material_owner.initialize_rid(in_rid, DummyMaterial());
}

void MaterialStorage::material_free(RID in_rid) {
	DummyMaterial *material = material_owner.get_or_null(in_rid);
	RETURN_IF_NULL(material);

	material_owner.free(in_rid);
}

void MaterialStorage::material_set_shader(RID in_material, RID in_shader) {
	DummyMaterial *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);

	material->shader = in_shader;
}

void MaterialStorage::material_set_next_pass(RID in_material, RID in_next_material) {
	DummyMaterial *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);

	material->next_pass = in_next_material;
}

void MaterialStorage::material_get_instance_shader_parameters(RID in_material, List<InstanceShaderParam> *out_parameters) {
	DummyMaterial *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);
	DummyShader *shader = shader_owner.get_or_null(material->shader);

	if (shader) {
		for (const KeyValue<StringName, ShaderLanguage::ShaderNode::Uniform> &E : shader->uniforms) {
			if (E.value.scope != ShaderLanguage::ShaderNode::Uniform::SCOPE_INSTANCE) {
				continue;
			}

			RendererMaterialStorage::InstanceShaderParam p;
			p.info = ShaderLanguage::uniform_to_property_info(E.value);
			p.info.name = E.key; //supply name
			p.index = E.value.instance_index;
			p.default_value = ShaderLanguage::constant_value_to_variant(E.value.default_value, E.value.type, E.value.array_size, E.value.hint);
			out_parameters->push_back(p);
		}
	}
	if (material->next_pass.is_valid()) {
		material_get_instance_shader_parameters(material->next_pass, out_parameters);
	}
}
