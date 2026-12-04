/**************************************************************************/
/*  material_storage.cpp                                                  */

#include "material_storage.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/local_vector.h"
#include "core/io/resource_loader.h"
#include "core/math/projection.h"
#include "systems/rendering/renderer_rendering_device/forward_clustered/scene_shader_forward_clustered.h"
#include "systems/rendering/renderer_rendering_device/forward_mobile/scene_shader_forward_mobile.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/storage/std140_writers.h"
#include "systems/rendering/storage/variant_converters.h"

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
#include "modules/rendering/texture_streaming/texture_streaming.h"
#endif

using namespace RendererRD;

///////////////////////////////////////////////////////////////////////////
// MaterialStorage::ShaderData

void MaterialStorage::ShaderData::set_path_hint(const String &in_hint) {
	path = in_hint;
}

void MaterialStorage::ShaderData::set_default_texture_parameter(const StringName &in_name_arg, RID in_texture, int in_index) {
	if (!in_texture.is_valid()) {
		if (default_texture_params.has(in_name_arg) && default_texture_params[in_name_arg].has(in_index)) {
			default_texture_params[in_name_arg].erase(in_index);

			if (default_texture_params[in_name_arg].is_empty()) {
				default_texture_params.erase(in_name_arg);
			}
		}
	} else {
		if (!default_texture_params.has(in_name_arg)) {
			default_texture_params[in_name_arg] = HashMap<int, RID>();
		}
		default_texture_params[in_name_arg][in_index] = in_texture;
	}
}

Variant MaterialStorage::ShaderData::get_default_parameter(const StringName &in_parameter) const {
	if (uniforms.has(in_parameter)) {
		ShaderLanguage::ShaderNode::Uniform uniform = uniforms[in_parameter];
		Vector<ShaderLanguage::Scalar> default_value = uniform.default_value;
		if (default_value.is_empty()) {
			return ShaderLanguage::get_default_datatype_value(uniform.type, uniform.array_size, uniform.hint);
		}
		return ShaderLanguage::constant_value_to_variant(default_value, uniform.type, uniform.array_size, uniform.hint);
	}
	return Variant();
}

void MaterialStorage::ShaderData::get_shader_uniform_list(List<PropertyInfo> *in_param_list) const {
	SortArray<Pair<StringName, int>, ShaderLanguage::UniformOrderComparator> sorter;
	LocalVector<Pair<StringName, int>> filtered_uniforms;

	for (const KeyValue<StringName, ShaderLanguage::ShaderNode::Uniform> &E : uniforms) {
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
		const ShaderLanguage::ShaderNode::Uniform &uniform = uniforms[uniform_name];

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

void MaterialStorage::ShaderData::get_instance_param_list(List<RendererMaterialStorage::InstanceShaderParam> *in_param_list) const {
	for (const KeyValue<StringName, ShaderLanguage::ShaderNode::Uniform> &E : uniforms) {
		if (E.value.scope != ShaderLanguage::ShaderNode::Uniform::SCOPE_INSTANCE) {
			continue;
		}

		RendererMaterialStorage::InstanceShaderParam p;
		p.info = ShaderLanguage::uniform_to_property_info(E.value);
		p.info.name = E.key; //supply name
		p.index = E.value.instance_index;
		p.default_value = ShaderLanguage::constant_value_to_variant(E.value.default_value, E.value.type, E.value.array_size, E.value.hint);
		in_param_list->push_back(p);
	}
}

bool MaterialStorage::ShaderData::is_parameter_texture(const StringName &in_param) const {
	if (!uniforms.has(in_param)) {
		return false;
	}

	return uniforms[in_param].is_texture();
}

RenderingDevice::PipelineColorBlendState::Attachment MaterialStorage::ShaderData::blend_mode_to_blend_attachment(BlendMode in_mode) {
	RenderingDevice::PipelineColorBlendState::Attachment attachment;

	switch (in_mode) {
		case BLEND_MODE_MIX: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_SRC_ALPHA;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		} break;
		case BLEND_MODE_ADD: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_SRC_ALPHA;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_SRC_ALPHA;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
		} break;
		case BLEND_MODE_SUB: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_REVERSE_SUBTRACT;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_REVERSE_SUBTRACT;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_SRC_ALPHA;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_SRC_ALPHA;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
		} break;
		case BLEND_MODE_MUL: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_DST_COLOR;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ZERO;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_DST_ALPHA;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ZERO;
		} break;
		case BLEND_MODE_ALPHA_TO_COVERAGE: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_SRC_ALPHA;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ZERO;
		} break;
		case BLEND_MODE_PREMULTIPLIED_ALPHA: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		} break;
		case BLEND_MODE_DISABLED:
		default: {
			// Use default attachment values.
		} break;
	}

	return attachment;
}

bool MaterialStorage::ShaderData::blend_mode_uses_blend_alpha(BlendMode in_mode) {
	switch (in_mode) {
		case BLEND_MODE_MIX:
			return false;
		case BLEND_MODE_ADD:
			return true;
		case BLEND_MODE_SUB:
			return true;
		case BLEND_MODE_MUL:
			return true;
		case BLEND_MODE_ALPHA_TO_COVERAGE:
			return false;
		case BLEND_MODE_PREMULTIPLIED_ALPHA:
			return true;
		case BLEND_MODE_DISABLED:
		default:
			return false;
	}
}

///////////////////////////////////////////////////////////////////////////
// MaterialStorage::MaterialData

void MaterialStorage::MaterialData::update_uniform_buffer(const HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> &in_uniforms, const uint32_t *in_uniform_offsets, const HashMap<StringName, Variant> &in_parameters, uint8_t *in_buffer_arg, uint32_t in_buffer_size, bool in_use_linear_color) {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	bool uses_global_buffer = false;

	for (const KeyValue<StringName, ShaderLanguage::ShaderNode::Uniform> &E : in_uniforms) {
		if (E.value.is_texture()) {
			continue; // texture, does not go here
		}

		if (E.value.scope == ShaderLanguage::ShaderNode::Uniform::SCOPE_INSTANCE) {
			continue; //instance uniforms don't appear in the buffer
		}

		if (E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_SCREEN_TEXTURE ||
				E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE ||
				E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_DEPTH_TEXTURE) {
			continue;
		}

		if (E.value.scope == ShaderLanguage::ShaderNode::Uniform::SCOPE_GLOBAL) {
			//this is a global variable, get the index to it
			GlobalShaderUniforms::Variable *gv = material_storage->global_shader_uniforms.variables.getptr(E.key);
			uint32_t index = 0;
			if (gv) {
				index = gv->buffer_index;
			} else {
				PRINT_WARNING("Shader uses global parameter '" + E.key + "', but it was removed at some point. Material will not display correctly.");
			}

			uint32_t offset = in_uniform_offsets[E.value.order];
			uint32_t *intptr = (uint32_t *)&in_buffer_arg[offset];
			*intptr = index;
			uses_global_buffer = true;
			continue;
		}

		//regular uniform
		uint32_t offset = in_uniform_offsets[E.value.order];
#ifdef DEBUG_ENABLED
		uint32_t size = 0U;
		// The following code enforces a 16-byte alignment of uniform arrays.
		if (E.value.array_size > 0) {
			size = ShaderLanguage::get_datatype_size(E.value.type) * E.value.array_size;
			int m = (16 * E.value.array_size);
			if ((size % m) != 0U) {
				size += m - (size % m);
			}
		} else {
			size = ShaderLanguage::get_datatype_size(E.value.type);
		}
		CONTINUE_IF(offset + size > in_buffer_size);
#endif
		uint8_t *data = &in_buffer_arg[offset];
		HashMap<StringName, Variant>::ConstIterator V = in_parameters.find(E.key);

		if (V) {
			//user provided
			if (E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_COLOR_CONVERSION_DISABLED) {
				fill_std140_variant_ubo_value(E.value.type, E.value.array_size, V->value, data, false);
			} else {
				fill_std140_variant_ubo_value(E.value.type, E.value.array_size, V->value, data, in_use_linear_color);
			}

		} else if (E.value.default_value.size()) {
			//default value
			fill_std140_ubo_value(E.value.type, E.value.default_value, data, E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_SOURCE_COLOR && in_use_linear_color);
			//value=E.value.default_value;
		} else {
			//zero because it was not provided
			if ((E.value.type == ShaderLanguage::TYPE_VEC3 || E.value.type == ShaderLanguage::TYPE_VEC4) && E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_SOURCE_COLOR) {
				//colors must be set as black, with alpha as 1.0
				fill_std140_variant_ubo_value(E.value.type, E.value.array_size, Color(0, 0, 0, 1), data, in_use_linear_color);
			} else if ((E.value.type == ShaderLanguage::TYPE_VEC3 || E.value.type == ShaderLanguage::TYPE_VEC4) && E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_COLOR_CONVERSION_DISABLED) {
				fill_std140_variant_ubo_value(E.value.type, E.value.array_size, Color(0, 0, 0, 1), data, false);
			} else if (E.value.type == ShaderLanguage::TYPE_MAT2) {
				// mat uniforms are identity matrix by default.
				fill_std140_variant_ubo_value(E.value.type, E.value.array_size, Transform2D(), data, false);
			} else if (E.value.type == ShaderLanguage::TYPE_MAT3) {
				fill_std140_variant_ubo_value(E.value.type, E.value.array_size, Basis(), data, false);
			} else if (E.value.type == ShaderLanguage::TYPE_MAT4) {
				fill_std140_variant_ubo_value(E.value.type, E.value.array_size, Projection(), data, false);
			} else {
				//else just zero it out
				fill_std140_ubo_empty(E.value.type, E.value.array_size, data);
			}
		}
	}

	if (uses_global_buffer != (global_buffer_E != nullptr)) {
		if (uses_global_buffer) {
			global_buffer_E = material_storage->global_shader_uniforms.materials_using_buffer.push_back(self);
		} else {
			material_storage->global_shader_uniforms.materials_using_buffer.erase(global_buffer_E);
			global_buffer_E = nullptr;
		}
	}
}

MaterialStorage::MaterialData::~MaterialData() {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();

	if (global_buffer_E) {
		//unregister global buffers
		material_storage->global_shader_uniforms.materials_using_buffer.erase(global_buffer_E);
	}

	if (global_texture_E) {
		//unregister global textures

		for (const KeyValue<StringName, uint64_t> &E : used_global_textures) {
			GlobalShaderUniforms::Variable *v = material_storage->global_shader_uniforms.variables.getptr(E.key);
			if (v) {
				v->texture_materials.erase(self);
			}
		}
		//unregister material from those using global textures
		material_storage->global_shader_uniforms.materials_using_texture.erase(global_texture_E);
	}

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	if (material_feedback_rid.is_valid()) {
		Vector<RID> empty_textures;
		TextureStreaming::get_singleton()->material_set_textures(material_feedback_rid, empty_textures);
		material_feedback_rid = RID();
	}
#endif

	for (int i = 0; i < 2; i++) {
		if (uniform_buffer[i].is_valid()) {
			RenderingDevice::get_singleton()->free_rid(uniform_buffer[i]);
		}
	}
}

void MaterialStorage::MaterialData::update_textures(const HashMap<StringName, Variant> &in_parameters, const HashMap<StringName, HashMap<int, RID>> &in_default_textures, const Vector<ShaderCompiler::GeneratedCode::Texture> &in_texture_uniforms, RID *in_textures, bool in_use_linear_color, bool in_3d_material) {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();

#ifdef TOOLS_ENABLED
	TextureStorage::Texture *roughness_detect_texture = nullptr;
	RenderingSystemEnums::TextureDetectRoughnessChannel roughness_channel = RenderingSystemEnums::TEXTURE_DETECT_ROUGHNESS_R;
	TextureStorage::Texture *normal_detect_texture = nullptr;
#endif

	bool uses_global_textures = false;
	global_textures_pass++;
	Vector<RID> material_feedback_textures;

	for (int i = 0, k = 0; i < in_texture_uniforms.size(); i++) {
		const StringName &uniform_name = in_texture_uniforms[i].name;
		int uniform_array_size = in_texture_uniforms[i].array_size;

		Vector<RID> textures;

		if (in_texture_uniforms[i].hint == ShaderLanguage::ShaderNode::Uniform::HINT_SCREEN_TEXTURE ||
				in_texture_uniforms[i].hint == ShaderLanguage::ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE ||
				in_texture_uniforms[i].hint == ShaderLanguage::ShaderNode::Uniform::HINT_DEPTH_TEXTURE) {
			continue;
		}

		if (in_texture_uniforms[i].global) {
			uses_global_textures = true;

			GlobalShaderUniforms::Variable *v = material_storage->global_shader_uniforms.variables.getptr(uniform_name);
			if (v) {
				if (v->buffer_index >= 0) {
					PRINT_WARNING("Shader uses global parameter texture '" + String(uniform_name) + "', but it changed type and is no longer a texture!.");

				} else {
					HashMap<StringName, uint64_t>::Iterator E = used_global_textures.find(uniform_name);
					if (!E) {
						E = used_global_textures.insert(uniform_name, global_textures_pass);
						v->texture_materials.insert(self);
					} else {
						E->value = global_textures_pass;
					}

					RID override_rid = v->override;
					if (override_rid.is_valid()) {
						textures.push_back(override_rid);
					} else {
						RID value_rid = v->value;
						if (value_rid.is_valid()) {
							textures.push_back(value_rid);
						}
					}
				}

			} else {
				PRINT_WARNING("Shader uses global parameter texture '" + String(uniform_name) + "', but it was removed at some point. Material will not display correctly.");
			}
		} else {
			HashMap<StringName, Variant>::ConstIterator V = in_parameters.find(uniform_name);
			if (V) {
				if (V->value.is_array()) {
					Array array = (Array)V->value;
					if (uniform_array_size > 0) {
						int size = MIN(uniform_array_size, array.size());
						for (int j = 0; j < size; j++) {
							textures.push_back(array[j]);
						}
					} else {
						if (array.size() > 0) {
							textures.push_back(array[0]);
						}
					}
				} else {
					textures.push_back(V->value);
				}
			}

			if (uniform_array_size > 0) {
				if (textures.size() < uniform_array_size) {
					HashMap<StringName, HashMap<int, RID>>::ConstIterator W = in_default_textures.find(uniform_name);
					for (int j = textures.size(); j < uniform_array_size; j++) {
						if (W && W->value.has(j)) {
							textures.push_back(W->value[j]);
						} else {
							textures.push_back(RID());
						}
					}
				}
			} else if (textures.is_empty()) {
				HashMap<StringName, HashMap<int, RID>>::ConstIterator W = in_default_textures.find(uniform_name);
				if (W && W->value.has(0)) {
					textures.push_back(W->value[0]);
				}
			}
		}

		if (textures.is_empty()) {
			//check default usage
			RID rd_texture = get_default_texture_id(in_texture_uniforms[i].type, in_texture_uniforms[i].hint);
#ifdef TOOLS_ENABLED
			if (roughness_detect_texture && normal_detect_texture && !normal_detect_texture->path.is_empty()) {
				roughness_detect_texture->detect_roughness_callback(roughness_detect_texture->detect_roughness_callback_ud, normal_detect_texture->path, roughness_channel);
			}
#endif
			if (uniform_array_size > 0) {
				for (int j = 0; j < uniform_array_size; j++) {
					in_textures[k++] = rd_texture;
				}
			} else {
				in_textures[k++] = rd_texture;
			}
		} else {
			bool srgb = in_use_linear_color && in_texture_uniforms[i].use_color;
			RID rd_default;

			for (int j = 0; j < textures.size(); j++) {
				TextureStorage::Texture *tex = TextureStorage::get_singleton()->get_texture(textures[j]);
				RID rd_texture;

				if (tex) {
					rd_texture = (srgb && tex->rd_texture_srgb.is_valid()) ? tex->rd_texture_srgb : tex->rd_texture;
					if (tex->streaming_state.is_valid()) {
						material_feedback_textures.push_back(tex->streaming_state);
					}
#ifdef TOOLS_ENABLED
					if (tex->detect_3d_callback && in_3d_material) {
						tex->detect_3d_callback(tex->detect_3d_callback_ud);
					}
					if (tex->detect_normal_callback && (in_texture_uniforms[i].hint == ShaderLanguage::ShaderNode::Uniform::HINT_NORMAL || in_texture_uniforms[i].hint == ShaderLanguage::ShaderNode::Uniform::HINT_ROUGHNESS_NORMAL)) {
						if (in_texture_uniforms[i].hint == ShaderLanguage::ShaderNode::Uniform::HINT_ROUGHNESS_NORMAL) {
							normal_detect_texture = tex;
						}
						tex->detect_normal_callback(tex->detect_normal_callback_ud);
					}
					if (tex->detect_roughness_callback && (in_texture_uniforms[i].hint >= ShaderLanguage::ShaderNode::Uniform::HINT_ROUGHNESS_R || in_texture_uniforms[i].hint <= ShaderLanguage::ShaderNode::Uniform::HINT_ROUGHNESS_GRAY)) {
						//find the normal texture
						roughness_detect_texture = tex;
						roughness_channel = RenderingSystemEnums::TextureDetectRoughnessChannel(in_texture_uniforms[i].hint - ShaderLanguage::ShaderNode::Uniform::HINT_ROUGHNESS_R);
					}
#endif // TOOLS_ENABLED
					if (tex->render_target) {
						tex->render_target->was_used = true;
						render_target_cache.push_back(tex->render_target);
					}
				}
				if (rd_texture.is_null()) {
					if (rd_default.is_null()) {
						rd_default = get_default_texture_id(in_texture_uniforms[i].type, in_texture_uniforms[i].hint);
					}
					rd_texture = rd_default;
				}
#ifdef TOOLS_ENABLED
				if (roughness_detect_texture && normal_detect_texture && !normal_detect_texture->path.is_empty()) {
					roughness_detect_texture->detect_roughness_callback(roughness_detect_texture->detect_roughness_callback_ud, normal_detect_texture->path, roughness_channel);
				}
#endif
				in_textures[k++] = rd_texture;
			}
		}
	}

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	if (material_feedback_rid.is_valid() || !material_feedback_textures.is_empty()) {
		material_feedback_rid = TextureStreaming::get_singleton()->material_set_textures(material_feedback_rid, material_feedback_textures);
	}
#endif

	{
		//for textures no longer used, unregister them
		List<StringName> to_delete;
		for (KeyValue<StringName, uint64_t> &E : used_global_textures) {
			if (E.value != global_textures_pass) {
				to_delete.push_back(E.key);

				GlobalShaderUniforms::Variable *v = material_storage->global_shader_uniforms.variables.getptr(E.key);
				if (v) {
					v->texture_materials.erase(self);
				}
			}
		}

		while (to_delete.front()) {
			used_global_textures.erase(to_delete.front()->get());
			to_delete.pop_front();
		}
		//handle registering/unregistering global textures
		if (uses_global_textures != (global_texture_E != nullptr)) {
			if (uses_global_textures) {
				global_texture_E = material_storage->global_shader_uniforms.materials_using_texture.push_back(self);
			} else {
				material_storage->global_shader_uniforms.materials_using_texture.erase(global_texture_E);
				global_texture_E = nullptr;
			}
		}
	}
}

RID MaterialStorage::MaterialData::get_default_texture_id(ShaderLanguage::DataType in_type_arg, ShaderLanguage::ShaderNode::Uniform::Hint in_hint) {
	TextureStorage *texture_storage = TextureStorage::get_singleton();
	RID rd_texture;

	switch (in_type_arg) {
		case ShaderLanguage::TYPE_ISAMPLER2D:
		case ShaderLanguage::TYPE_USAMPLER2D:
		case ShaderLanguage::TYPE_SAMPLEREXT:
		case ShaderLanguage::TYPE_SAMPLER2D: {
			switch (in_hint) {
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_BLACK: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_BLACK);
				} break;
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_TRANSPARENT: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_TRANSPARENT);
				} break;
				case ShaderLanguage::ShaderNode::Uniform::HINT_ANISOTROPY: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_ANISO);
				} break;
				case ShaderLanguage::ShaderNode::Uniform::HINT_NORMAL: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_NORMAL);
				} break;
				case ShaderLanguage::ShaderNode::Uniform::HINT_ROUGHNESS_NORMAL: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_NORMAL);
				} break;
				default: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_WHITE);
				} break;
			}
		} break;

		case ShaderLanguage::TYPE_SAMPLERCUBE: {
			switch (in_hint) {
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_BLACK: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_CUBEMAP_BLACK);
				} break;
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_TRANSPARENT: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_CUBEMAP_TRANSPARENT);
				} break;
				default: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_CUBEMAP_WHITE);
				} break;
			}
		} break;
		case ShaderLanguage::TYPE_SAMPLERCUBEARRAY: {
			switch (in_hint) {
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_WHITE: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_WHITE);
				} break;
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_TRANSPARENT: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_TRANSPARENT);
				} break;
				default: { // previously this only had the black texture available. Keeping black as the default to minimize breaking anything.
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_BLACK);
				} break;
			}
		} break;

		case ShaderLanguage::TYPE_ISAMPLER3D:
		case ShaderLanguage::TYPE_USAMPLER3D:
		case ShaderLanguage::TYPE_SAMPLER3D: {
			switch (in_hint) {
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_BLACK: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_3D_BLACK);
				} break;
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_TRANSPARENT: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_3D_TRANSPARENT);
				} break;
				default: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_3D_WHITE);
				} break;
			}
		} break;

		case ShaderLanguage::TYPE_ISAMPLER2DARRAY:
		case ShaderLanguage::TYPE_USAMPLER2DARRAY:
		case ShaderLanguage::TYPE_SAMPLER2DARRAY: {
			switch (in_hint) {
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_BLACK: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_BLACK);
				} break;
				case ShaderLanguage::ShaderNode::Uniform::HINT_DEFAULT_TRANSPARENT: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_TRANSPARENT);
				} break;
				default: {
					rd_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE);
				} break;
			}
		} break;

		default: {
		}
	}

	return rd_texture;
}

void MaterialStorage::MaterialData::free_parameters_uniform_set(RID in_uniform_set) {
	if (in_uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(in_uniform_set)) {
		RenderingDevice::get_singleton()->uniform_set_set_invalidation_callback(in_uniform_set, nullptr, nullptr);
		RenderingDevice::get_singleton()->free_rid(in_uniform_set);
	}
}

bool MaterialStorage::MaterialData::update_parameters_uniform_set(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty, const HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> &in_uniforms, const uint32_t *in_uniform_offsets, const Vector<ShaderCompiler::GeneratedCode::Texture> &in_texture_uniforms, const HashMap<StringName, HashMap<int, RID>> &in_default_texture_params, uint32_t in_ubo_size, RID &uniform_set, RID in_shader, uint32_t in_shader_uniform_set, bool in_use_linear_color, bool in_3d_material) {
	if ((uint32_t)ubo_data[in_use_linear_color].size() != in_ubo_size) {
		in_uniform_dirty = true;
		if (uniform_buffer[in_use_linear_color].is_valid()) {
			RenderingDevice::get_singleton()->free_rid(uniform_buffer[in_use_linear_color]);
			uniform_buffer[in_use_linear_color] = RID();
		}

		ubo_data[in_use_linear_color].resize(in_ubo_size);
		if (ubo_data[in_use_linear_color].size()) {
			uniform_buffer[in_use_linear_color] = RenderingDevice::get_singleton()->uniform_buffer_create(ubo_data[in_use_linear_color].size());
			memset(ubo_data[in_use_linear_color].ptrw(), 0, ubo_data[in_use_linear_color].size()); //clear
		}

		//clear previous uniform set
		if (uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(uniform_set)) {
			RenderingDevice::get_singleton()->uniform_set_set_invalidation_callback(uniform_set, nullptr, nullptr);
			RenderingDevice::get_singleton()->free_rid(uniform_set);
			uniform_set = RID();
		}
	}

	//check whether buffer changed
	if (in_uniform_dirty && ubo_data[in_use_linear_color].size()) {
		update_uniform_buffer(in_uniforms, in_uniform_offsets, in_parameters, ubo_data[in_use_linear_color].ptrw(), ubo_data[in_use_linear_color].size(), in_use_linear_color);
		RenderingDevice::get_singleton()->buffer_update(uniform_buffer[in_use_linear_color], 0, ubo_data[in_use_linear_color].size(), ubo_data[in_use_linear_color].ptrw());
	}

	uint32_t tex_uniform_count = 0U;
	for (int i = 0; i < in_texture_uniforms.size(); i++) {
		tex_uniform_count += uint32_t(in_texture_uniforms[i].array_size > 0 ? in_texture_uniforms[i].array_size : 1);
	}

	if ((uint32_t)texture_cache.size() != tex_uniform_count || in_textures_dirty) {
		texture_cache.resize(tex_uniform_count);
		render_target_cache.clear();
		in_textures_dirty = true;

		//clear previous uniform set
		if (uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(uniform_set)) {
			RenderingDevice::get_singleton()->uniform_set_set_invalidation_callback(uniform_set, nullptr, nullptr);
			RenderingDevice::get_singleton()->free_rid(uniform_set);
			uniform_set = RID();
		}
	}

	if (in_textures_dirty && tex_uniform_count) {
		update_textures(in_parameters, in_default_texture_params, in_texture_uniforms, texture_cache.ptrw(), in_use_linear_color, in_3d_material);
	}

	if (in_ubo_size == 0 && (in_texture_uniforms.is_empty())) {
		// This material does not require an uniform set, so don't create it.
		return false;
	}

	if (!in_textures_dirty && uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(uniform_set)) {
		//no reason to update uniform set, only UBO (or nothing) was needed to update
		return false;
	}

	Vector<RenderingDevice::Uniform> uniforms;

	{
		if (in_ubo_size) {
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER;
			u.binding = 0;
			u.append_id(uniform_buffer[in_use_linear_color]);
			uniforms.push_back(u);
		}

		const RID *textures = texture_cache.ptrw();
		for (int i = 0, k = 0; i < in_texture_uniforms.size(); i++) {
			const int array_size = in_texture_uniforms[i].array_size;

			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			u.binding = 1 + k;
			if (array_size > 0) {
				for (int j = 0; j < array_size; j++) {
					u.append_id(textures[k++]);
				}
			} else {
				u.append_id(textures[k++]);
			}
			uniforms.push_back(u);
		}
	}

	uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, in_shader, in_shader_uniform_set);

	RenderingDevice::get_singleton()->uniform_set_set_invalidation_callback(uniform_set, MaterialStorage::_material_uniform_set_erased, &self);

	return true;
}

void MaterialStorage::MaterialData::set_as_used() {
	for (int i = 0; i < render_target_cache.size(); i++) {
		render_target_cache[i]->was_used = true;
	}
}

/* TextureBlit SHADER */

void MaterialStorage::TexBlitShaderData::set_code(const String &in_code_arg) {
	TextureStorage *texture_storage = TextureStorage::get_singleton();
	// Initialize and compile the shader.

	code = in_code_arg;
	valid = false;
	ubo_size = 0;
	uniforms.clear();

	if (code.is_empty()) {
		return; // Just invalid, but no error.
	}

	ShaderCompiler::GeneratedCode gen_code;

	// Actual enum set further down after compilation.
	int blend_modei = BLEND_MODE_DISABLED;

	ShaderCompiler::IdentifierActions actions;
	actions.entry_point_stages["blit"] = ShaderCompiler::STAGE_FRAGMENT;

	actions.render_mode_values["blend_add"] = Pair<int *, int>(&blend_modei, BLEND_MODE_ADD);
	actions.render_mode_values["blend_mix"] = Pair<int *, int>(&blend_modei, BLEND_MODE_MIX);
	actions.render_mode_values["blend_sub"] = Pair<int *, int>(&blend_modei, BLEND_MODE_SUB);
	actions.render_mode_values["blend_mul"] = Pair<int *, int>(&blend_modei, BLEND_MODE_MUL);
	actions.render_mode_values["blend_disabled"] = Pair<int *, int>(&blend_modei, BLEND_MODE_DISABLED);
	actions.render_mode_values["blend_premul_alpha"] = Pair<int *, int>(&blend_modei, BLEND_MODE_PREMULTIPLIED_ALPHA);

	actions.uniforms = &uniforms;
	Error err = texture_storage->tex_blit_shader.compiler.compile(RenderingSystemEnums::SHADER_TEXTURE_BLIT, code, &actions, path, gen_code);
	RETURN_IF_MSG(err != OK, "Shader compilation failed.");

	if (version.is_null()) {
		version = texture_storage->tex_blit_shader.shader.version_create();
	}

	blend_mode = BlendMode(blend_modei);

#if 0
	print_line("**compiling shader:");
	print_line("**defines:\n");
	for (int i = 0; i < gen_code.defines.size(); i++) {
		print_line(gen_code.defines[i]);
	}

	HashMap<String, String>::Iterator el = gen_code.code.begin();
	while (el) {
		print_line("\n**code " + el->key + ":\n" + el->value);
		++el;
	}

	print_line("\n**uniforms:\n" + gen_code.uniforms);
	print_line("\n**vertex_globals:\n" + gen_code.stage_globals[ShaderCompiler::STAGE_VERTEX]);
	print_line("\n**fragment_globals:\n" + gen_code.stage_globals[ShaderCompiler::STAGE_FRAGMENT]);
#endif

	texture_storage->tex_blit_shader.shader.version_set_code(version, gen_code.code, gen_code.uniforms, gen_code.stage_globals[ShaderCompiler::STAGE_VERTEX], gen_code.stage_globals[ShaderCompiler::STAGE_FRAGMENT], gen_code.defines);
	RETURN_IF(!texture_storage->tex_blit_shader.shader.version_is_valid(version));

	ubo_size = gen_code.uniform_total_size;
	ubo_offsets = gen_code.uniform_offsets;
	texture_uniforms = gen_code.texture_uniforms;

	RenderingDevice::PipelineColorBlendState blend_state_color_blend;
	RenderingDevice::PipelineColorBlendState::Attachment attachment;

	// blend_mode_to_blend_attachment(blend_mode) does not work
	// Because we want BlendAdd and BlendSub to behave differently for Texture_Blit
	switch (blend_mode) {
		case BLEND_MODE_MIX: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_SRC_ALPHA;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		} break;
		case BLEND_MODE_ADD: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
		} break;
		case BLEND_MODE_SUB: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_REVERSE_SUBTRACT;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_REVERSE_SUBTRACT;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
		} break;
		case BLEND_MODE_MUL: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_DST_COLOR;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ZERO;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_DST_ALPHA;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ZERO;
		} break;
		case BLEND_MODE_PREMULTIPLIED_ALPHA: {
			attachment.enable_blend = true;
			attachment.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.color_blend_op = RenderingDevice::BLEND_OP_ADD;
			attachment.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
			attachment.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
			attachment.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		} break;
		case BLEND_MODE_DISABLED:
		default: {
			// Use default attachment values.
		} break;
	}

	blend_state_color_blend.attachments = { attachment, attachment, attachment, attachment };

	// Update Pipelines
	for (int i = 0; i < 4; i++) {
		RID shader_variant = texture_storage->tex_blit_shader.shader.version_get_shader(version, i);

		pipelines[i].setup(shader_variant, RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), blend_state_color_blend, 0);
	}

	valid = true;
}

bool MaterialStorage::TexBlitShaderData::is_animated() const {
	return false;
}

bool MaterialStorage::TexBlitShaderData::casts_shadows() const {
	return false;
}

RenderingSystemTypes::ShaderNativeSourceCode MaterialStorage::TexBlitShaderData::get_native_source_code() const {
	return TextureStorage::get_singleton()->tex_blit_shader.shader.version_get_native_source_code(version);
}

Pair<ShaderRD *, RID> MaterialStorage::TexBlitShaderData::get_native_shader_and_version() const {
	return { &TextureStorage::get_singleton()->tex_blit_shader.shader, version };
}

MaterialStorage::TexBlitShaderData::TexBlitShaderData() {
	valid = false;
}

MaterialStorage::TexBlitShaderData::~TexBlitShaderData() {
	if (version.is_valid()) {
		TextureStorage::get_singleton()->tex_blit_shader.shader.version_free(version);
	}
}

MaterialStorage::ShaderData *MaterialStorage::_create_tex_blit_shader_func() {
	MaterialStorage::TexBlitShaderData *shader_data = heap_new(MaterialStorage::TexBlitShaderData);
	return shader_data;
}

bool MaterialStorage::TexBlitMaterialData::update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty) {
	uniform_set_updated = true;

	return update_parameters_uniform_set(in_parameters, in_uniform_dirty, in_textures_dirty, shader_data->uniforms, shader_data->ubo_offsets.ptr(), shader_data->texture_uniforms, shader_data->default_texture_params, shader_data->ubo_size, uniform_set, TextureStorage::get_singleton()->tex_blit_shader.shader.version_get_shader(shader_data->version, 0), 1, true, false);
}

MaterialStorage::TexBlitMaterialData::~TexBlitMaterialData() {
	free_parameters_uniform_set(uniform_set);
}

MaterialStorage::MaterialData *MaterialStorage::_create_tex_blit_material_func(MaterialStorage::ShaderData *in_shader) {
	MaterialStorage::TexBlitMaterialData *material_data = heap_new(TexBlitMaterialData);
	material_data->shader_data = static_cast<TexBlitShaderData *>(in_shader);
	//update will happen later anyway so do nothing.
	return material_data;
}

///////////////////////////////////////////////////////////////////////////
// MaterialStorage::Samplers

template void MaterialStorage::Samplers::append_uniforms(LocalVector<RenderingDevice::Uniform> &in_uniforms, int in_first_index) const;

template void MaterialStorage::Samplers::append_uniforms(Vector<RenderingDevice::Uniform> &in_uniforms, int in_first_index) const;

template <typename Collection>
void MaterialStorage::Samplers::append_uniforms(Collection &in_uniforms, int in_first_index) const {
	// Binding ids are aligned with samplers_inc.glsl.
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 0, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 1, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 2, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 3, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 4, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 5, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 6, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 7, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 8, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 9, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 10, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED]));
	in_uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_SAMPLER, in_first_index + 11, rids[RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC][RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED]));
}

bool MaterialStorage::Samplers::is_valid() const {
	return rids[1][1].is_valid();
}

bool MaterialStorage::Samplers::is_null() const {
	return rids[1][1].is_null();
}

///////////////////////////////////////////////////////////////////////////
// MaterialStorage

MaterialStorage *MaterialStorage::singleton = nullptr;

MaterialStorage *MaterialStorage::get_singleton() {
	return singleton;
}

MaterialStorage::MaterialStorage() {
	singleton = this;

	//default samplers
	default_samplers = samplers_rd_allocate();

	// buffers
	{ //create index array for copy shaders
		Vector<uint8_t> pv;
		pv.resize(6 * 2);
		{
			uint8_t *w = pv.ptrw();
			uint16_t *p16 = (uint16_t *)w;
			p16[0] = 0;
			p16[1] = 1;
			p16[2] = 2;
			p16[3] = 0;
			p16[4] = 2;
			p16[5] = 3;
		}
		quad_index_buffer = RenderingDevice::get_singleton()->index_buffer_create(6, RenderingDevice::INDEX_BUFFER_FORMAT_UINT16, pv);
		quad_index_array = RenderingDevice::get_singleton()->index_array_create(quad_index_buffer, 0, 6);
	}

	// Shaders
	for (int i = 0; i < SHADER_TYPE_MAX; i++) {
		shader_data_request_func[i] = nullptr;
	}

	static_assert(sizeof(GlobalShaderUniforms::Value) == 16);

	global_shader_uniforms.buffer_size = MAX(4096, (int)GET_PROJECT_SETTING("rendering/limits/global_shader_variables/buffer_size"));
	global_shader_uniforms.buffer_values = heap_new_array(GlobalShaderUniforms::Value, global_shader_uniforms.buffer_size);
	memset(global_shader_uniforms.buffer_values, 0, sizeof(GlobalShaderUniforms::Value) * global_shader_uniforms.buffer_size);
	global_shader_uniforms.buffer_usage = heap_new_array(GlobalShaderUniforms::ValueUsage, global_shader_uniforms.buffer_size);
	global_shader_uniforms.buffer_dirty_regions = heap_new_array(bool, 1 + (global_shader_uniforms.buffer_size / GlobalShaderUniforms::BUFFER_DIRTY_REGION_SIZE));
	memset(global_shader_uniforms.buffer_dirty_regions, 0, sizeof(bool) * (1 + (global_shader_uniforms.buffer_size / GlobalShaderUniforms::BUFFER_DIRTY_REGION_SIZE)));
	global_shader_uniforms.buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(GlobalShaderUniforms::Value) * global_shader_uniforms.buffer_size);
}

MaterialStorage::~MaterialStorage() {
	heap_delete_array(global_shader_uniforms.buffer_values);
	heap_delete_array(global_shader_uniforms.buffer_usage);
	heap_delete_array(global_shader_uniforms.buffer_dirty_regions);
	RenderingDevice::get_singleton()->free_rid(global_shader_uniforms.buffer);

	// buffers

	RenderingDevice::get_singleton()->free_rid(quad_index_buffer); //array gets freed as dependency

	//def samplers
	samplers_rd_free(default_samplers);

	singleton = nullptr;
}

bool MaterialStorage::free(RID in_rid) {
	if (owns_shader(in_rid)) {
		shader_free(in_rid);
		return true;
	} else if (owns_material(in_rid)) {
		material_free(in_rid);
		return true;
	}

	return false;
}

/* GLOBAL SHADER UNIFORM API */

int32_t MaterialStorage::_global_shader_uniform_allocate(uint32_t in_elements) {
	int32_t idx = 0;
	while (idx + in_elements <= global_shader_uniforms.buffer_size) {
		if (global_shader_uniforms.buffer_usage[idx].elements == 0) {
			bool valid = true;
			for (uint32_t i = 1; i < in_elements; i++) {
				if (global_shader_uniforms.buffer_usage[idx + i].elements > 0) {
					valid = false;
					idx += i + global_shader_uniforms.buffer_usage[idx + i].elements;
					break;
				}
			}

			if (!valid) {
				continue; //if not valid, idx is in new position
			}

			return idx;
		} else {
			idx += global_shader_uniforms.buffer_usage[idx].elements;
		}
	}

	return -1;
}

void MaterialStorage::_global_shader_uniform_store_in_buffer(int32_t in_index, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value) {
	switch (in_type_arg) {
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BOOL: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			bool b = in_value;
			bv.x = b ? 1.0 : 0.0;
			bv.y = 0.0;
			bv.z = 0.0;
			bv.w = 0.0;

		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC2: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			uint32_t bvec = in_value;
			bv.x = (bvec & 1) ? 1.0 : 0.0;
			bv.y = (bvec & 2) ? 1.0 : 0.0;
			bv.z = 0.0;
			bv.w = 0.0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC3: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			uint32_t bvec = in_value;
			bv.x = (bvec & 1) ? 1.0 : 0.0;
			bv.y = (bvec & 2) ? 1.0 : 0.0;
			bv.z = (bvec & 4) ? 1.0 : 0.0;
			bv.w = 0.0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_BVEC4: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			uint32_t bvec = in_value;
			bv.x = (bvec & 1) ? 1.0 : 0.0;
			bv.y = (bvec & 2) ? 1.0 : 0.0;
			bv.z = (bvec & 4) ? 1.0 : 0.0;
			bv.w = (bvec & 8) ? 1.0 : 0.0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_INT: {
			GlobalShaderUniforms::ValueInt &bv = *(GlobalShaderUniforms::ValueInt *)&global_shader_uniforms.buffer_values[in_index];
			int32_t v = in_value;
			bv.x = v;
			bv.y = 0;
			bv.z = 0;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC2: {
			GlobalShaderUniforms::ValueInt &bv = *(GlobalShaderUniforms::ValueInt *)&global_shader_uniforms.buffer_values[in_index];
			Vector2i v = convert_to_vector<Vector2i>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = 0;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC3: {
			GlobalShaderUniforms::ValueInt &bv = *(GlobalShaderUniforms::ValueInt *)&global_shader_uniforms.buffer_values[in_index];
			Vector3i v = convert_to_vector<Vector3i>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = v.z;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_IVEC4: {
			GlobalShaderUniforms::ValueInt &bv = *(GlobalShaderUniforms::ValueInt *)&global_shader_uniforms.buffer_values[in_index];
			Vector4i v = convert_to_vector<Vector4i>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = v.z;
			bv.w = v.w;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2I: {
			GlobalShaderUniforms::ValueInt &bv = *(GlobalShaderUniforms::ValueInt *)&global_shader_uniforms.buffer_values[in_index];
			Rect2i v = in_value;
			bv.x = v.position.x;
			bv.y = v.position.y;
			bv.z = v.size.x;
			bv.w = v.size.y;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UINT: {
			GlobalShaderUniforms::ValueUInt &bv = *(GlobalShaderUniforms::ValueUInt *)&global_shader_uniforms.buffer_values[in_index];
			uint32_t v = in_value;
			bv.x = v;
			bv.y = 0;
			bv.z = 0;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC2: {
			GlobalShaderUniforms::ValueUInt &bv = *(GlobalShaderUniforms::ValueUInt *)&global_shader_uniforms.buffer_values[in_index];
			Vector2i v = convert_to_vector<Vector2i>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = 0;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC3: {
			GlobalShaderUniforms::ValueUInt &bv = *(GlobalShaderUniforms::ValueUInt *)&global_shader_uniforms.buffer_values[in_index];
			Vector3i v = convert_to_vector<Vector3i>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = v.z;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_UVEC4: {
			GlobalShaderUniforms::ValueUInt &bv = *(GlobalShaderUniforms::ValueUInt *)&global_shader_uniforms.buffer_values[in_index];
			Vector4i v = convert_to_vector<Vector4i>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = v.z;
			bv.w = v.w;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_FLOAT: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			float v = in_value;
			bv.x = v;
			bv.y = 0;
			bv.z = 0;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC2: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			Vector2 v = convert_to_vector<Vector2>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = 0;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC3: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			Vector3 v = convert_to_vector<Vector3>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = v.z;
			bv.w = 0;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			Vector4 v = convert_to_vector<Vector4>(in_value);
			bv.x = v.x;
			bv.y = v.y;
			bv.z = v.z;
			bv.w = v.w;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_COLOR: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			Color v = in_value;
			bv.x = v.r;
			bv.y = v.g;
			bv.z = v.b;
			bv.w = v.a;

			GlobalShaderUniforms::Value &bv_linear = global_shader_uniforms.buffer_values[in_index + 1];
			v = v.srgb_to_linear();
			bv_linear.x = v.r;
			bv_linear.y = v.g;
			bv_linear.z = v.b;
			bv_linear.w = v.a;

		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_RECT2: {
			GlobalShaderUniforms::Value &bv = global_shader_uniforms.buffer_values[in_index];
			Rect2 v = in_value;
			bv.x = v.position.x;
			bv.y = v.position.y;
			bv.z = v.size.x;
			bv.w = v.size.y;
		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT2: {
			GlobalShaderUniforms::Value *bv = &global_shader_uniforms.buffer_values[in_index];
			Vector<float> m2 = in_value;
			if (m2.size() < 4) {
				m2.resize(4);
			}
			bv[0].x = m2[0];
			bv[0].y = m2[1];
			bv[0].z = 0;
			bv[0].w = 0;

			bv[1].x = m2[2];
			bv[1].y = m2[3];
			bv[1].z = 0;
			bv[1].w = 0;

		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT3: {
			GlobalShaderUniforms::Value *bv = &global_shader_uniforms.buffer_values[in_index];
			Basis v = in_value;
			convert_item_std140<Basis>(v, &bv->x);

		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT4: {
			GlobalShaderUniforms::Value *bv = &global_shader_uniforms.buffer_values[in_index];
			Projection m = in_value;
			convert_item_std140<Projection>(m, &bv->x);

		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM_2D: {
			GlobalShaderUniforms::Value *bv = &global_shader_uniforms.buffer_values[in_index];
			Transform2D v = in_value;
			convert_item_std140<Transform2D>(v, &bv->x);

		} break;
		case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM: {
			GlobalShaderUniforms::Value *bv = &global_shader_uniforms.buffer_values[in_index];
			Transform3D v = in_value;
			convert_item_std140<Transform3D>(v, &bv->x);

		} break;
		default: {
			RETURN_AFTER_ERROR();
		}
	}
}

void MaterialStorage::_global_shader_uniform_mark_buffer_dirty(int32_t in_index, int32_t in_elements) {
	int32_t prev_chunk = -1;

	for (int32_t i = 0; i < in_elements; i++) {
		int32_t chunk = (in_index + i) / GlobalShaderUniforms::BUFFER_DIRTY_REGION_SIZE;
		if (chunk != prev_chunk) {
			if (!global_shader_uniforms.buffer_dirty_regions[chunk]) {
				global_shader_uniforms.buffer_dirty_regions[chunk] = true;
				global_shader_uniforms.buffer_dirty_region_count++;
			}
		}

		prev_chunk = chunk;
	}
}

void MaterialStorage::global_shader_parameter_add(const StringName &in_name_arg, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value) {
	RETURN_IF(global_shader_uniforms.variables.has(in_name_arg));
	GlobalShaderUniforms::Variable gv;
	gv.type = in_type_arg;
	gv.value = in_value;
	gv.buffer_index = -1;

	if (in_type_arg >= RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D) {
		//is texture
		global_shader_uniforms.must_update_texture_materials = true; //normally there are none
	} else {
		gv.buffer_elements = 1;
		if (in_type_arg == RenderingSystemEnums::GLOBAL_VAR_TYPE_COLOR || in_type_arg == RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT2) {
			//color needs to elements to store srgb and linear
			gv.buffer_elements = 2;
		}
		if (in_type_arg == RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT3 || in_type_arg == RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM_2D) {
			//color needs to elements to store srgb and linear
			gv.buffer_elements = 3;
		}
		if (in_type_arg == RenderingSystemEnums::GLOBAL_VAR_TYPE_MAT4 || in_type_arg == RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM) {
			//color needs to elements to store srgb and linear
			gv.buffer_elements = 4;
		}

		//is vector, allocate in buffer and update index
		gv.buffer_index = _global_shader_uniform_allocate(gv.buffer_elements);
		RETURN_IF_MSG(gv.buffer_index < 0, vformat("Failed allocating global variable '%s' out of buffer memory. Consider increasing it in the Project Settings.", String(in_name_arg)));
		global_shader_uniforms.buffer_usage[gv.buffer_index].elements = gv.buffer_elements;
		_global_shader_uniform_store_in_buffer(gv.buffer_index, gv.type, gv.value);
		_global_shader_uniform_mark_buffer_dirty(gv.buffer_index, gv.buffer_elements);

		global_shader_uniforms.must_update_buffer_materials = true; //normally there are none
	}

	global_shader_uniforms.variables[in_name_arg] = gv;
}

void MaterialStorage::global_shader_parameter_remove(const StringName &in_name_arg) {
	if (!global_shader_uniforms.variables.has(in_name_arg)) {
		return;
	}
	const GlobalShaderUniforms::Variable &gv = global_shader_uniforms.variables[in_name_arg];

	if (gv.buffer_index >= 0) {
		global_shader_uniforms.buffer_usage[gv.buffer_index].elements = 0;
		global_shader_uniforms.must_update_buffer_materials = true;
	} else {
		global_shader_uniforms.must_update_texture_materials = true;
	}

	global_shader_uniforms.variables.erase(in_name_arg);
}

Vector<StringName> MaterialStorage::global_shader_parameter_get_list() const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		RETURN_VALUE_AFTER_ERROR_MSG(Vector<StringName>(), "This function should never be used outside the editor, it can severely damage performance.");
	}

	Vector<StringName> names;
	for (const KeyValue<StringName, GlobalShaderUniforms::Variable> &E : global_shader_uniforms.variables) {
		names.push_back(E.key);
	}
	names.sort_custom<StringName::AlphCompare>();
	return names;
}

void MaterialStorage::global_shader_parameter_set(const StringName &in_name_arg, const Variant &in_value) {
	RETURN_IF(!global_shader_uniforms.variables.has(in_name_arg));
	GlobalShaderUniforms::Variable &gv = global_shader_uniforms.variables[in_name_arg];
	gv.value = in_value;
	if (gv.override.get_type() == Variant::NIL) {
		if (gv.buffer_index >= 0) {
			//buffer
			_global_shader_uniform_store_in_buffer(gv.buffer_index, gv.type, gv.value);
			_global_shader_uniform_mark_buffer_dirty(gv.buffer_index, gv.buffer_elements);
		} else {
			//texture
			MaterialStorage *material_storage = MaterialStorage::get_singleton();
			for (const RID &E : gv.texture_materials) {
				Material *material = material_storage->get_material(E);
				CONTINUE_IF(!material);
				material_storage->_material_queue_update(material, false, true);
			}
		}
	}
}

void MaterialStorage::global_shader_parameter_set_override(const StringName &in_name_arg, const Variant &in_value) {
	if (!global_shader_uniforms.variables.has(in_name_arg)) {
		return; //variable may not exist
	}

	RETURN_IF(in_value.get_type() == Variant::OBJECT);

	GlobalShaderUniforms::Variable &gv = global_shader_uniforms.variables[in_name_arg];

	gv.override = in_value;

	if (gv.buffer_index >= 0) {
		//buffer
		if (gv.override.get_type() == Variant::NIL) {
			_global_shader_uniform_store_in_buffer(gv.buffer_index, gv.type, gv.value);
		} else {
			_global_shader_uniform_store_in_buffer(gv.buffer_index, gv.type, gv.override);
		}

		_global_shader_uniform_mark_buffer_dirty(gv.buffer_index, gv.buffer_elements);
	} else {
		//texture
		MaterialStorage *material_storage = MaterialStorage::get_singleton();
		for (const RID &E : gv.texture_materials) {
			Material *material = material_storage->get_material(E);
			CONTINUE_IF(!material);
			material_storage->_material_queue_update(material, false, true);
		}
	}
}

Variant MaterialStorage::global_shader_parameter_get(const StringName &in_name_arg) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "This function should never be used outside the editor, it can severely damage performance.");
	}

	if (!global_shader_uniforms.variables.has(in_name_arg)) {
		return Variant();
	}

	return global_shader_uniforms.variables[in_name_arg].value;
}

RenderingSystemEnums::GlobalShaderParameterType MaterialStorage::global_shader_parameter_get_type_internal(const StringName &in_name_arg) const {
	if (!global_shader_uniforms.variables.has(in_name_arg)) {
		return RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX;
	}

	return global_shader_uniforms.variables[in_name_arg].type;
}

RenderingSystemEnums::GlobalShaderParameterType MaterialStorage::global_shader_parameter_get_type(const StringName &in_name_arg) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		RETURN_VALUE_AFTER_ERROR_MSG(RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX, "This function should never be used outside the editor, it can severely damage performance.");
	}

	return global_shader_parameter_get_type_internal(in_name_arg);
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
				"samplerExternalOES",
			};

			RenderingSystemEnums::GlobalShaderParameterType gvtype = RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX;

			for (int i = 0; i < RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX; i++) {
				if (global_var_type_names[i] == type) {
					gvtype = RenderingSystemEnums::GlobalShaderParameterType(i);
					break;
				}
			}

			CONTINUE_IF(gvtype == RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX); //type invalid

			Variant value = d["value"];

			if (gvtype >= RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D) {
				String path = value;
				// Don't load the textures, but still add the parameter so shaders compile correctly while loading.
				if (!in_load_textures || path.is_empty()) {
					value = RID();
				} else {
					Ref<Resource> resource = ResourceLoader::load(path);
					value = resource;
				}
			}

			if (global_shader_uniforms.variables.has(name)) {
				//has it, update it
				global_shader_parameter_set(name, value);
			} else {
				global_shader_parameter_add(name, gvtype, value);
			}
		}
	}
}

void MaterialStorage::global_shader_parameters_clear() {
	global_shader_uniforms.variables.clear(); //not right but for now enough
}

RID MaterialStorage::global_shader_uniforms_get_storage_buffer() const {
	return global_shader_uniforms.buffer;
}

int32_t MaterialStorage::global_shader_parameters_instance_allocate(RID in_instance) {
	RETURN_VALUE_IF(global_shader_uniforms.instance_buffer_pos.has(in_instance), -1);
	int32_t pos = _global_shader_uniform_allocate(ShaderLanguage::MAX_INSTANCE_UNIFORM_INDICES);
	global_shader_uniforms.instance_buffer_pos[in_instance] = pos; //save anyway
	RETURN_VALUE_IF_MSG(pos < 0, -1, "Too many instances using shader instance variables. Increase buffer size in Project Settings.");
	global_shader_uniforms.buffer_usage[pos].elements = ShaderLanguage::MAX_INSTANCE_UNIFORM_INDICES;
	return pos;
}

void MaterialStorage::global_shader_parameters_instance_free(RID in_instance) {
	RETURN_IF(!global_shader_uniforms.instance_buffer_pos.has(in_instance));
	int32_t pos = global_shader_uniforms.instance_buffer_pos[in_instance];
	if (pos >= 0) {
		global_shader_uniforms.buffer_usage[pos].elements = 0;
	}
	global_shader_uniforms.instance_buffer_pos.erase(in_instance);
}

void MaterialStorage::global_shader_parameters_instance_update(RID in_instance, int in_index, const Variant &in_value, int in_flags_count) {
	if (!global_shader_uniforms.instance_buffer_pos.has(in_instance)) {
		return; //just not allocated, ignore
	}
	int32_t pos = global_shader_uniforms.instance_buffer_pos[in_instance];

	if (pos < 0) {
		return; //again, not allocated, ignore
	}
	RETURN_IF_BAD_INDEX(in_index, ShaderLanguage::MAX_INSTANCE_UNIFORM_INDICES);

	Variant::Type value_type = in_value.get_type();
	RETURN_IF_MSG(in_value.get_type() > Variant::COLOR, "Unsupported variant type for instance parameter: " + Variant::get_type_name(value_type)); //anything greater not supported

	const ShaderLanguage::DataType datatype_from_value[Variant::COLOR + 1] = {
		ShaderLanguage::TYPE_MAX, //nil
		ShaderLanguage::TYPE_BOOL, //bool
		ShaderLanguage::TYPE_INT, //int
		ShaderLanguage::TYPE_FLOAT, //float
		ShaderLanguage::TYPE_MAX, //string
		ShaderLanguage::TYPE_VEC2, //vec2
		ShaderLanguage::TYPE_IVEC2, //vec2i
		ShaderLanguage::TYPE_VEC4, //rect2
		ShaderLanguage::TYPE_IVEC4, //rect2i
		ShaderLanguage::TYPE_VEC3, // vec3
		ShaderLanguage::TYPE_IVEC3, //vec3i
		ShaderLanguage::TYPE_MAX, //xform2d not supported here
		ShaderLanguage::TYPE_VEC4, //vec4
		ShaderLanguage::TYPE_IVEC4, //vec4i
		ShaderLanguage::TYPE_VEC4, //plane
		ShaderLanguage::TYPE_VEC4, //quat
		ShaderLanguage::TYPE_MAX, //aabb not supported here
		ShaderLanguage::TYPE_MAX, //basis not supported here
		ShaderLanguage::TYPE_MAX, //xform not supported here
		ShaderLanguage::TYPE_MAX, //projection not supported here
		ShaderLanguage::TYPE_VEC4 //color
	};

	ShaderLanguage::DataType datatype = ShaderLanguage::TYPE_MAX;
	if (value_type == Variant::INT && in_flags_count > 0) {
		switch (in_flags_count) {
			case 1:
				datatype = ShaderLanguage::TYPE_BVEC2;
				break;
			case 2:
				datatype = ShaderLanguage::TYPE_BVEC3;
				break;
			case 3:
				datatype = ShaderLanguage::TYPE_BVEC4;
				break;
		}
	} else {
		datatype = datatype_from_value[value_type];
	}
	RETURN_IF_MSG(datatype == ShaderLanguage::TYPE_MAX, "Unsupported variant type for instance parameter: " + Variant::get_type_name(value_type)); //anything greater not supported

	pos += in_index;

	fill_std140_variant_ubo_value(datatype, 0, in_value, (uint8_t *)&global_shader_uniforms.buffer_values[pos], true); //instances always use linear color in this renderer
	_global_shader_uniform_mark_buffer_dirty(pos, 1);
}

void MaterialStorage::_update_global_shader_uniforms() {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	if (global_shader_uniforms.buffer_dirty_region_count > 0) {
		uint32_t total_regions = 1 + (global_shader_uniforms.buffer_size / GlobalShaderUniforms::BUFFER_DIRTY_REGION_SIZE);
		if (total_regions / global_shader_uniforms.buffer_dirty_region_count <= 4) {
			// 25% of regions dirty, just update all buffer
			RenderingDevice::get_singleton()->buffer_update(global_shader_uniforms.buffer, 0, sizeof(GlobalShaderUniforms::Value) * global_shader_uniforms.buffer_size, global_shader_uniforms.buffer_values);
			memset(global_shader_uniforms.buffer_dirty_regions, 0, sizeof(bool) * total_regions);
		} else {
			uint32_t region_byte_size = sizeof(GlobalShaderUniforms::Value) * GlobalShaderUniforms::BUFFER_DIRTY_REGION_SIZE;

			for (uint32_t i = 0; i < total_regions; i++) {
				if (global_shader_uniforms.buffer_dirty_regions[i]) {
					RenderingDevice::get_singleton()->buffer_update(global_shader_uniforms.buffer, i * region_byte_size, region_byte_size, &global_shader_uniforms.buffer_values[i * GlobalShaderUniforms::BUFFER_DIRTY_REGION_SIZE]);

					global_shader_uniforms.buffer_dirty_regions[i] = false;
				}
			}
		}

		global_shader_uniforms.buffer_dirty_region_count = 0;
	}

	if (global_shader_uniforms.must_update_buffer_materials) {
		// only happens in the case of a buffer variable added or removed,
		// so not often.
		for (const RID &E : global_shader_uniforms.materials_using_buffer) {
			Material *material = material_storage->get_material(E);
			CONTINUE_IF(!material); //wtf

			material_storage->_material_queue_update(material, true, false);
		}

		global_shader_uniforms.must_update_buffer_materials = false;
	}

	if (global_shader_uniforms.must_update_texture_materials) {
		// only happens in the case of a buffer variable added or removed,
		// so not often.
		for (const RID &E : global_shader_uniforms.materials_using_texture) {
			Material *material = material_storage->get_material(E);
			CONTINUE_IF(!material); //wtf

			material_storage->_material_queue_update(material, false, true);
		}

		global_shader_uniforms.must_update_texture_materials = false;
	}
}

/* SHADER API */

RID MaterialStorage::shader_allocate() {
	return shader_owner.allocate_rid();
}

void MaterialStorage::shader_initialize(RID in_rid, bool in_embedded) {
	Shader shader;
	shader.mutex = heap_new(Mutex);
	shader.data = nullptr;
	shader.type = SHADER_TYPE_MAX;
	shader.embedded = in_embedded;

	shader_owner.initialize_rid(in_rid, shader);

	if (in_embedded) {
		// Add to the global embedded set.
		MutexLock lock(embedded_set_mutex);
		embedded_set.insert(in_rid);
	}
}

void MaterialStorage::shader_free(RID in_rid) {
	Shader *shader = shader_owner.get_or_null(in_rid);
	RETURN_IF_NULL(shader);

	{
		MutexLock lock(*shader->mutex);

		//make material unreference this
		while (shader->owners.size()) {
			material_set_shader((*shader->owners.begin())->self, RID());
		}

		//clear data if exists
		heap_delete(shader->data);
	}

	if (shader->embedded) {
		// Remove from the global embedded set.
		MutexLock lock(embedded_set_mutex);
		embedded_set.erase(in_rid);
	}

	heap_delete(shader->mutex);

	shader_owner.free(in_rid);
}

void MaterialStorage::shader_set_code(RID in_shader, const String &in_code_arg) {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_IF_NULL(shader);

	MutexLock lock(*shader->mutex);

	shader->code = in_code_arg;
	String mode_string = ShaderLanguage::get_shader_type(in_code_arg);

	ShaderType new_type;
	if (mode_string == "canvas_item") {
		new_type = SHADER_TYPE_2D;
	} else if (mode_string == "particles") {
		new_type = SHADER_TYPE_PARTICLES;
	} else if (mode_string == "spatial") {
		new_type = SHADER_TYPE_3D;
	} else if (mode_string == "sky") {
		new_type = SHADER_TYPE_SKY;
	} else if (mode_string == "fog") {
		new_type = SHADER_TYPE_FOG;
	} else if (mode_string == "texture_blit") {
		new_type = SHADER_TYPE_TEXTURE_BLIT;
	} else {
		new_type = SHADER_TYPE_MAX;
	}

	if (new_type != shader->type) {
		if (shader->data) {
			heap_delete(shader->data);
			shader->data = nullptr;
		}

		for (Material *E : shader->owners) {
			Material *material = E;
			material->shader_type = new_type;
			if (material->data) {
				heap_delete(material->data);
				material->data = nullptr;
			}
		}

		shader->type = new_type;

		if (new_type < SHADER_TYPE_MAX && shader_data_request_func[new_type]) {
			shader->data = shader_data_request_func[new_type]();
		} else {
			shader->type = SHADER_TYPE_MAX; //invalid
		}

		for (Material *E : shader->owners) {
			Material *material = E;
			if (shader->data) {
				material->data = material_get_data_request_function(new_type)(shader->data);
				material->data->self = material->self;
				material->data->set_next_pass(material->next_pass);
				material->data->set_render_priority(material->priority);
			}
			material->shader_type = new_type;
		}

		if (shader->data) {
			for (const KeyValue<StringName, HashMap<int, RID>> &E : shader->default_texture_parameter) {
				for (const KeyValue<int, RID> &E2 : E.value) {
					shader->data->set_default_texture_parameter(E.key, E2.value, E2.key);
				}
			}
		}
	}

	if (shader->data) {
		shader->data->set_path_hint(shader->path_hint);
		shader->data->set_code(in_code_arg);
	}

	for (Material *E : shader->owners) {
		Material *material = E;
		material->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
		_material_queue_update(material, true, true);
	}
}

void MaterialStorage::shader_set_path_hint(RID in_shader, const String &in_path) {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_IF_NULL(shader);

	shader->path_hint = in_path;
	if (shader->data) {
		shader->data->set_path_hint(in_path);
	}
}

String MaterialStorage::shader_get_code(RID in_shader) const {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, String());
	return shader->code;
}

void MaterialStorage::get_shader_parameter_list(RID in_shader, List<PropertyInfo> *in_param_list) const {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_IF_NULL(shader);
	if (shader->data) {
		return shader->data->get_shader_uniform_list(in_param_list);
	}
}

void MaterialStorage::shader_set_default_texture_parameter(RID in_shader, const StringName &in_name_arg, RID in_texture, int in_index) {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_IF_NULL(shader);

	if (in_texture.is_valid() && TextureStorage::get_singleton()->owns_texture(in_texture)) {
		if (!shader->default_texture_parameter.has(in_name_arg)) {
			shader->default_texture_parameter[in_name_arg] = HashMap<int, RID>();
		}
		shader->default_texture_parameter[in_name_arg][in_index] = in_texture;
	} else {
		if (shader->default_texture_parameter.has(in_name_arg) && shader->default_texture_parameter[in_name_arg].has(in_index)) {
			shader->default_texture_parameter[in_name_arg].erase(in_index);

			if (shader->default_texture_parameter[in_name_arg].is_empty()) {
				shader->default_texture_parameter.erase(in_name_arg);
			}
		}
	}
	if (shader->data) {
		shader->data->set_default_texture_parameter(in_name_arg, in_texture, in_index);
	}

	{
		MutexLock lock(*shader->mutex);

		for (Material *E : shader->owners) {
			Material *material = E;
			_material_queue_update(material, false, true);
		}
	}
}

RID MaterialStorage::shader_get_default_texture_parameter(RID in_shader, const StringName &in_name_arg, int in_index) const {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, RID());
	if (shader->default_texture_parameter.has(in_name_arg) && shader->default_texture_parameter[in_name_arg].has(in_index)) {
		return shader->default_texture_parameter[in_name_arg][in_index];
	}

	return RID();
}

Variant MaterialStorage::shader_get_parameter_default(RID in_shader, const StringName &in_param) const {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, Variant());
	if (shader->data) {
		return shader->data->get_default_parameter(in_param);
	}
	return Variant();
}

void MaterialStorage::shader_set_data_request_function(ShaderType in_shader_type, ShaderDataRequestFunction in_function) {
	RETURN_IF_BAD_INDEX(in_shader_type, SHADER_TYPE_MAX);
	shader_data_request_func[in_shader_type] = in_function;
}

MaterialStorage::ShaderData *MaterialStorage::shader_get_data(RID in_shader) const {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, nullptr);
	return shader->data;
}

RenderingSystemTypes::ShaderNativeSourceCode MaterialStorage::shader_get_native_source_code(RID in_shader) const {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, RenderingSystemTypes::ShaderNativeSourceCode());
	if (shader->data) {
		return shader->data->get_native_source_code();
	}
	return RenderingSystemTypes::ShaderNativeSourceCode();
}

void MaterialStorage::shader_embedded_set_lock() {
	embedded_set_mutex.lock();
}

const HashSet<RID> &MaterialStorage::shader_embedded_set_get() const {
	return embedded_set;
}

void MaterialStorage::shader_embedded_set_unlock() {
	embedded_set_mutex.unlock();
}

/* MATERIAL API */

void MaterialStorage::_material_uniform_set_erased(void *in_material) {
	RID rid = *(RID *)in_material;
	Material *material = MaterialStorage::get_singleton()->get_material(rid);
	if (material) {
		if (material->data) {
			// Uniform set may be gone because a dependency was erased. This happens
			// if a texture is deleted, so re-create it.
			MaterialStorage::get_singleton()->_material_queue_update(material, false, true);
		}
		material->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
	}
}

void MaterialStorage::_material_queue_update(Material *material, bool in_uniform, bool in_texture) {
	MutexLock lock(material_update_list_mutex);
	material->uniform_dirty = material->uniform_dirty || in_uniform;
	material->texture_dirty = material->texture_dirty || in_texture;

	if (material->update_element.in_list()) {
		return;
	}

	material_update_list.add(&material->update_element);
}

void MaterialStorage::_update_queued_materials() {
	SelfList<Material>::List copy;
	{
		MutexLock lock(material_update_list_mutex);
		while (SelfList<Material> *E = material_update_list.first()) {
			ASSERT_IN_DEV_BUILD(E == &E->self()->update_element);
			material_update_list.remove(E);
			copy.add(E);
		}
	}

	while (SelfList<Material> *E = copy.first()) {
		Material *material = E->self();
		copy.remove(E);
		bool uniforms_changed = false;

		if (material->data) {
			uniforms_changed = material->data->update_parameters(material->params, material->uniform_dirty, material->texture_dirty);
		}
		material->texture_dirty = false;
		material->uniform_dirty = false;

		if (uniforms_changed) {
			//some implementations such as 3D renderer cache the material uniform set, so update is required
			material->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
		}
	}
}

RID MaterialStorage::material_allocate() {
	return material_owner.allocate_rid();
}

void MaterialStorage::material_initialize(RID in_rid) {
	material_owner.initialize_rid(in_rid);
	Material *material = material_owner.get_or_null(in_rid);
	material->self = in_rid;
}

void MaterialStorage::material_free(RID in_rid) {
	Material *material = material_owner.get_or_null(in_rid);
	RETURN_IF_NULL(material);

	// Need to clear texture arrays to prevent spin locking of their RID's.
	// This happens when the app is being closed.
	for (KeyValue<StringName, Variant> &E : material->params) {
		if (E.value.get_type() == Variant::ARRAY) {
			// Clear the array for this material only (the array may be shared).
			E.value = Variant();
		}
	}

	material_set_shader(in_rid, RID()); //clean up shader
	material->dependency.deleted_notify(in_rid);

	material_owner.free(in_rid);
}

void MaterialStorage::material_set_shader(RID in_material, RID in_shader) {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);

	if (material->data) {
		heap_delete(material->data);
		material->data = nullptr;
	}

	if (material->shader) {
		{
			MutexLock lock(*material->shader->mutex);
			material->shader->owners.erase(material);
		}

		material->shader = nullptr;
		material->shader_type = SHADER_TYPE_MAX;
	}

	if (in_shader.is_null()) {
		material->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
		material->shader_id = 0;
		return;
	}

	Shader *shader = get_shader(in_shader);
	RETURN_IF_NULL(shader);

	MutexLock lock(*shader->mutex);

	material->shader = shader;
	material->shader_type = shader->type;
	material->shader_id = in_shader.get_local_index();
	shader->owners.insert(material);

	if (shader->type == SHADER_TYPE_MAX) {
		return;
	}

	RETURN_IF_NULL(shader->data);

	material->data = material_data_request_func[shader->type](shader->data);
	material->data->self = in_material;
	material->data->set_next_pass(material->next_pass);
	material->data->set_render_priority(material->priority);
	//updating happens later
	material->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
	_material_queue_update(material, true, true);
}

MaterialStorage::ShaderData *MaterialStorage::material_get_shader_data(RID in_material) {
	const MaterialStorage::Material *material = MaterialStorage::get_singleton()->get_material(in_material);
	if (material && material->shader && material->shader->data) {
		return material->shader->data;
	}

	return nullptr;
}

void MaterialStorage::material_set_param(RID in_material, const StringName &in_param, const Variant &in_value) {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);

	if (in_value.get_type() == Variant::NIL) {
		material->params.erase(in_param);
	} else {
		RETURN_IF(in_value.get_type() == Variant::OBJECT); //object not allowed
		material->params[in_param] = in_value;
	}

	if (material->shader && material->shader->data) { //shader is valid
		bool is_texture = material->shader->data->is_parameter_texture(in_param);
		_material_queue_update(material, !is_texture, is_texture);
	} else {
		_material_queue_update(material, true, true);
	}
}

Variant MaterialStorage::material_get_param(RID in_material, const StringName &in_param) const {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_VALUE_IF_NULL(material, Variant());
	if (material->params.has(in_param)) {
		return material->params[in_param];
	} else {
		return Variant();
	}
}

void MaterialStorage::material_set_next_pass(RID in_material, RID in_next_material) {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);

	if (material->next_pass == in_next_material) {
		return;
	}

	material->next_pass = in_next_material;
	if (material->data) {
		material->data->set_next_pass(in_next_material);
	}

	material->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
}

void MaterialStorage::material_set_render_priority(RID in_material, int priority) {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);
	material->priority = priority;
	if (material->data) {
		material->data->set_render_priority(priority);
	}
	material->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
}

bool MaterialStorage::material_is_animated(RID in_material) {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_VALUE_IF_NULL(material, false);
	if (material->shader && material->shader->data) {
		if (material->shader->data->is_animated()) {
			return true;
		} else if (material->next_pass.is_valid()) {
			return material_is_animated(material->next_pass);
		}
	}
	return false; //by default nothing is animated
}

bool MaterialStorage::material_casts_shadows(RID in_material) {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_VALUE_IF_NULL(material, true);
	if (material->shader && material->shader->data) {
		if (material->shader->data->casts_shadows()) {
			return true;
		} else if (material->next_pass.is_valid()) {
			return material_casts_shadows(material->next_pass);
		}
	}
	return true; //by default everything casts shadows
}

RenderingSystemEnums::CullMode RendererRD::MaterialStorage::material_get_cull_mode(RID in_material) const {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_VALUE_IF_NULL(material, RenderingSystemEnums::CULL_MODE_DISABLED);
	RETURN_VALUE_IF_NULL(material->shader, RenderingSystemEnums::CULL_MODE_DISABLED);

	if (material->shader->type == ShaderType::SHADER_TYPE_3D && material->shader->data) {
#ifdef FORWARD_RD_ENABLED
		RendererSceneRenderImplementation::SceneShaderForwardClustered::ShaderData *sd_clustered = dynamic_cast<RendererSceneRenderImplementation::SceneShaderForwardClustered::ShaderData *>(material->shader->data);
		if (sd_clustered) {
			return (RenderingSystemEnums::CullMode)sd_clustered->cull_mode;
		}
#endif // FORWARD_RD_ENABLED

#ifdef MOBILE_RD_ENABLED
		RendererSceneRenderImplementation::SceneShaderForwardMobile::ShaderData *sd_mobile = dynamic_cast<RendererSceneRenderImplementation::SceneShaderForwardMobile::ShaderData *>(material->shader->data);
		if (sd_mobile) {
			return (RenderingSystemEnums::CullMode)sd_mobile->cull_mode;
		}
#endif // MOBILE_RD_ENABLED
	}

	return RenderingSystemEnums::CULL_MODE_DISABLED;
}

void MaterialStorage::material_get_instance_shader_parameters(RID in_material, List<InstanceShaderParam> *out_parameters) {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);
	if (material->shader && material->shader->data) {
		material->shader->data->get_instance_param_list(out_parameters);

		if (material->next_pass.is_valid()) {
			material_get_instance_shader_parameters(material->next_pass, out_parameters);
		}
	}
}

void MaterialStorage::material_update_dependency(RID in_material, DependencyTracker *in_instance) {
	Material *material = material_owner.get_or_null(in_material);
	RETURN_IF_NULL(material);
	in_instance->update_dependency(&material->dependency);
	if (material->next_pass.is_valid()) {
		material_update_dependency(material->next_pass, in_instance);
	}
}

MaterialStorage::Samplers MaterialStorage::samplers_rd_allocate(float in_mipmap_bias, RenderingSystemEnums::ViewportAnisotropicFiltering anisotropic_filtering_level) const {
	Samplers samplers;
	samplers.mipmap_bias = in_mipmap_bias;
	samplers.anisotropic_filtering_level = (int)anisotropic_filtering_level;
	samplers.use_nearest_mipmap_filter = GET_PROJECT_SETTING_CACHED(bool, "rendering/textures/default_filters/use_nearest_mipmap_filter");

	RenderingDevice::SamplerFilter mip_filter = samplers.use_nearest_mipmap_filter ? RenderingDevice::SAMPLER_FILTER_NEAREST : RenderingDevice::SAMPLER_FILTER_LINEAR;
	float anisotropy_max = float(1 << samplers.anisotropic_filtering_level);

	for (int i = 1; i < RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_MAX; i++) {
		for (int j = 1; j < RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MAX; j++) {
			RenderingDevice::SamplerState sampler_state;
			switch (i) {
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST: {
					sampler_state.mag_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
					sampler_state.min_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
					sampler_state.max_lod = 0;
				} break;
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR: {
					sampler_state.mag_filter = RenderingDevice::SAMPLER_FILTER_LINEAR;
					sampler_state.min_filter = RenderingDevice::SAMPLER_FILTER_LINEAR;
					sampler_state.max_lod = 0;
				} break;
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS: {
					sampler_state.mag_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
					sampler_state.min_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
					sampler_state.mip_filter = mip_filter;
					sampler_state.lod_bias = samplers.mipmap_bias;
				} break;
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS: {
					sampler_state.mag_filter = RenderingDevice::SAMPLER_FILTER_LINEAR;
					sampler_state.min_filter = RenderingDevice::SAMPLER_FILTER_LINEAR;
					sampler_state.mip_filter = mip_filter;
					sampler_state.lod_bias = samplers.mipmap_bias;

				} break;
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC: {
					sampler_state.mag_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
					sampler_state.min_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
					sampler_state.mip_filter = mip_filter;
					sampler_state.lod_bias = samplers.mipmap_bias;
					sampler_state.use_anisotropy = true;
					sampler_state.anisotropy_max = anisotropy_max;
				} break;
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC: {
					sampler_state.mag_filter = RenderingDevice::SAMPLER_FILTER_LINEAR;
					sampler_state.min_filter = RenderingDevice::SAMPLER_FILTER_LINEAR;
					sampler_state.mip_filter = mip_filter;
					sampler_state.lod_bias = samplers.mipmap_bias;
					sampler_state.use_anisotropy = true;
					sampler_state.anisotropy_max = anisotropy_max;

				} break;
				default: {
				}
			}
			switch (j) {
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED: {
					sampler_state.repeat_u = RenderingDevice::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
					sampler_state.repeat_v = RenderingDevice::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
					sampler_state.repeat_w = RenderingDevice::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;

				} break;
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED: {
					sampler_state.repeat_u = RenderingDevice::SAMPLER_REPEAT_MODE_REPEAT;
					sampler_state.repeat_v = RenderingDevice::SAMPLER_REPEAT_MODE_REPEAT;
					sampler_state.repeat_w = RenderingDevice::SAMPLER_REPEAT_MODE_REPEAT;
				} break;
				case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MIRROR: {
					sampler_state.repeat_u = RenderingDevice::SAMPLER_REPEAT_MODE_MIRRORED_REPEAT;
					sampler_state.repeat_v = RenderingDevice::SAMPLER_REPEAT_MODE_MIRRORED_REPEAT;
					sampler_state.repeat_w = RenderingDevice::SAMPLER_REPEAT_MODE_MIRRORED_REPEAT;
				} break;
				default: {
				}
			}

			samplers.rids[i][j] = RenderingDevice::get_singleton()->sampler_create(sampler_state);
		}
	}

	return samplers;
}

void MaterialStorage::samplers_rd_free(Samplers &in_samplers) const {
	for (int i = 1; i < RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_MAX; i++) {
		for (int j = 1; j < RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MAX; j++) {
			if (in_samplers.rids[i][j].is_valid()) {
				RenderingDevice::get_singleton()->free_rid(in_samplers.rids[i][j]);
				in_samplers.rids[i][j] = RID();
			}
		}
	}
}

void MaterialStorage::material_set_data_request_function(ShaderType in_shader_type, MaterialStorage::MaterialDataRequestFunction in_function) {
	RETURN_IF_BAD_INDEX(in_shader_type, SHADER_TYPE_MAX);
	material_data_request_func[in_shader_type] = in_function;
}

MaterialStorage::MaterialDataRequestFunction MaterialStorage::material_get_data_request_function(ShaderType in_shader_type) {
	RETURN_VALUE_IF_BAD_INDEX(in_shader_type, SHADER_TYPE_MAX, nullptr);
	return material_data_request_func[in_shader_type];
}
