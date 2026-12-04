/**************************************************************************/
/*  rendering_shader_container.cpp                                        */

#include "rendering_shader_container.h"

#include "core/io/compression.h"
#include "systems/rendering/renderer_rendering_device/shader_rendering_device.h"

#include <plugins/spirv-reflect/spirv_reflect.h>

static inline uint32_t aligned_to(uint32_t in_size_arg, uint32_t in_alignment) {
	if (in_size_arg % in_alignment) {
		return in_size_arg + (in_alignment - (in_size_arg % in_alignment));
	} else {
		return in_size_arg;
	}
}

template <class T>
const T &RenderingShaderContainer::ReflectSymbol<T>::get_spv_reflect(RenderingDeviceCommons::ShaderStage in_stage) const {
	const T *info = _spv_reflect[get_index_for_stage(in_stage)];
	ASSERT_IN_DEV_BUILD(info != nullptr); // Caller is expected to specify valid shader stages
	return *info;
}

template <class T>
void RenderingShaderContainer::ReflectSymbol<T>::set_spv_reflect(RenderingDeviceCommons::ShaderStage in_stage, const T *in_spv) {
	stages.set_flag(1 << in_stage);
	_spv_reflect[get_index_for_stage(in_stage)] = in_spv;
}

RenderingShaderContainer::ReflectShaderStage::ReflectShaderStage() {
	_module = heap_new(SpvReflectShaderModule);
	memset(_module, 0, sizeof(SpvReflectShaderModule));
}

RenderingShaderContainer::ReflectShaderStage::~ReflectShaderStage() {
	spvReflectDestroyShaderModule(_module);
	heap_delete(_module);
	_module = nullptr;
}

const SpvReflectShaderModule &RenderingShaderContainer::ReflectShaderStage::module() const {
	return *_module;
}

const Span<uint32_t> RenderingShaderContainer::ReflectShaderStage::spirv() const {
	return _spirv_data.span().reinterpret<uint32_t>();
}

uint32_t RenderingShaderContainer::_from_bytes_header_extra_data(const uint8_t *in_bytes_arg) {
	return 0;
}

uint32_t RenderingShaderContainer::_from_bytes_reflection_extra_data(const uint8_t *in_bytes_arg) {
	return 0;
}

uint32_t RenderingShaderContainer::_from_bytes_reflection_binding_uniform_extra_data_start(const uint8_t *in_bytes_arg) {
	return 0;
}

uint32_t RenderingShaderContainer::_from_bytes_reflection_binding_uniform_extra_data(const uint8_t *in_bytes_arg, uint32_t in_index) {
	return 0;
}

uint32_t RenderingShaderContainer::_from_bytes_reflection_specialization_extra_data_start(const uint8_t *in_bytes_arg) {
	return 0;
}

uint32_t RenderingShaderContainer::_from_bytes_reflection_specialization_extra_data(const uint8_t *in_bytes_arg, uint32_t in_index) {
	return 0;
}

uint32_t RenderingShaderContainer::_from_bytes_shader_extra_data_start(const uint8_t *in_bytes_arg) {
	return 0;
}

uint32_t RenderingShaderContainer::_from_bytes_shader_extra_data(const uint8_t *in_bytes_arg, uint32_t in_index) {
	return 0;
}

uint32_t RenderingShaderContainer::_from_bytes_footer_extra_data(const uint8_t *in_bytes_arg) {
	return 0;
}

uint32_t RenderingShaderContainer::_to_bytes_header_extra_data(uint8_t *) const {
	return 0;
}

uint32_t RenderingShaderContainer::_to_bytes_reflection_extra_data(uint8_t *) const {
	return 0;
}

uint32_t RenderingShaderContainer::_to_bytes_reflection_binding_uniform_extra_data(uint8_t *, uint32_t) const {
	return 0;
}

uint32_t RenderingShaderContainer::_to_bytes_reflection_specialization_extra_data(uint8_t *, uint32_t) const {
	return 0;
}

uint32_t RenderingShaderContainer::_to_bytes_shader_extra_data(uint8_t *, uint32_t) const {
	return 0;
}

uint32_t RenderingShaderContainer::_to_bytes_footer_extra_data(uint8_t *) const {
	return 0;
}

void RenderingShaderContainer::_set_from_shader_reflection_post(const ReflectShader &in_shader) {
	// Do nothing.
}

static RenderingDeviceCommons::TextureType _spv_image_dim_to_texture_type(SpvDim in_dim, bool in_arrayed) {
	switch (in_dim) {
		case SpvDim1D:
			return in_arrayed ? RenderingDeviceCommons::TEXTURE_TYPE_1D_ARRAY : RenderingDeviceCommons::TEXTURE_TYPE_1D;
		case SpvDim2D:
			return in_arrayed ? RenderingDeviceCommons::TEXTURE_TYPE_2D_ARRAY : RenderingDeviceCommons::TEXTURE_TYPE_2D;
		case SpvDim3D:
			return RenderingDeviceCommons::TEXTURE_TYPE_3D;
		case SpvDimCube:
			return in_arrayed ? RenderingDeviceCommons::TEXTURE_TYPE_CUBE_ARRAY : RenderingDeviceCommons::TEXTURE_TYPE_CUBE;
		default:
			return RenderingDeviceCommons::TEXTURE_TYPE_MAX;
	}
}

static RenderingDeviceCommons::DataFormat _spv_image_format_to_data_format(const SpvImageFormat in_format_arg) {
	switch (in_format_arg) {
		case SpvImageFormatUnknown:
			return RenderingDeviceCommons::DATA_FORMAT_MAX;
		case SpvImageFormatRgba32f:
			return RenderingDeviceCommons::DATA_FORMAT_R32G32B32A32_SFLOAT;
		case SpvImageFormatRgba16f:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16B16A16_SFLOAT;
		case SpvImageFormatR32f:
			return RenderingDeviceCommons::DATA_FORMAT_R32_SFLOAT;
		case SpvImageFormatRgba8:
			return RenderingDeviceCommons::DATA_FORMAT_R8G8B8A8_UNORM;
		case SpvImageFormatRgba8Snorm:
			return RenderingDeviceCommons::DATA_FORMAT_R8G8B8A8_SNORM;
		case SpvImageFormatRg32f:
			return RenderingDeviceCommons::DATA_FORMAT_R32G32_SFLOAT;
		case SpvImageFormatRg16f:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16_SFLOAT;
		case SpvImageFormatR11fG11fB10f:
			return RenderingDeviceCommons::DATA_FORMAT_B10G11R11_UFLOAT_PACK32;
		case SpvImageFormatR16f:
			return RenderingDeviceCommons::DATA_FORMAT_R16_SFLOAT;
		case SpvImageFormatRgba16:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16B16A16_UNORM;
		case SpvImageFormatRgb10A2:
			return RenderingDeviceCommons::DATA_FORMAT_A2B10G10R10_UNORM_PACK32;
		case SpvImageFormatRg16:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16_UNORM;
		case SpvImageFormatRg8:
			return RenderingDeviceCommons::DATA_FORMAT_R8G8_UNORM;
		case SpvImageFormatR16:
			return RenderingDeviceCommons::DATA_FORMAT_R16_UNORM;
		case SpvImageFormatR8:
			return RenderingDeviceCommons::DATA_FORMAT_R8_UNORM;
		case SpvImageFormatRgba16Snorm:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16B16A16_SNORM;
		case SpvImageFormatRg16Snorm:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16_SNORM;
		case SpvImageFormatRg8Snorm:
			return RenderingDeviceCommons::DATA_FORMAT_R8G8_SNORM;
		case SpvImageFormatR16Snorm:
			return RenderingDeviceCommons::DATA_FORMAT_R16_SNORM;
		case SpvImageFormatR8Snorm:
			return RenderingDeviceCommons::DATA_FORMAT_R8_SNORM;
		case SpvImageFormatRgba32i:
			return RenderingDeviceCommons::DATA_FORMAT_R32G32B32A32_SINT;
		case SpvImageFormatRgba16i:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16B16A16_SINT;
		case SpvImageFormatRgba8i:
			return RenderingDeviceCommons::DATA_FORMAT_R8G8B8A8_SINT;
		case SpvImageFormatR32i:
			return RenderingDeviceCommons::DATA_FORMAT_R32_SINT;
		case SpvImageFormatRg32i:
			return RenderingDeviceCommons::DATA_FORMAT_R32G32_SINT;
		case SpvImageFormatRg16i:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16_SINT;
		case SpvImageFormatRg8i:
			return RenderingDeviceCommons::DATA_FORMAT_R8G8_SINT;
		case SpvImageFormatR16i:
			return RenderingDeviceCommons::DATA_FORMAT_R16_SINT;
		case SpvImageFormatR8i:
			return RenderingDeviceCommons::DATA_FORMAT_R8_SINT;
		case SpvImageFormatRgba32ui:
			return RenderingDeviceCommons::DATA_FORMAT_R32G32B32A32_UINT;
		case SpvImageFormatRgba16ui:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16B16A16_UINT;
		case SpvImageFormatRgba8ui:
			return RenderingDeviceCommons::DATA_FORMAT_R8G8B8A8_UINT;
		case SpvImageFormatR32ui:
			return RenderingDeviceCommons::DATA_FORMAT_R32_UINT;
		case SpvImageFormatRgb10a2ui:
			return RenderingDeviceCommons::DATA_FORMAT_A2B10G10R10_UINT_PACK32;
		case SpvImageFormatRg32ui:
			return RenderingDeviceCommons::DATA_FORMAT_R32G32_UINT;
		case SpvImageFormatRg16ui:
			return RenderingDeviceCommons::DATA_FORMAT_R16G16_UINT;
		case SpvImageFormatRg8ui:
			return RenderingDeviceCommons::DATA_FORMAT_R8G8_UINT;
		case SpvImageFormatR16ui:
			return RenderingDeviceCommons::DATA_FORMAT_R16_UINT;
		case SpvImageFormatR8ui:
			return RenderingDeviceCommons::DATA_FORMAT_R8_UINT;
		case SpvImageFormatR64ui:
			return RenderingDeviceCommons::DATA_FORMAT_R64_UINT;
		case SpvImageFormatR64i:
			return RenderingDeviceCommons::DATA_FORMAT_R64_SINT;
		case SpvImageFormatMax:
			return RenderingDeviceCommons::DATA_FORMAT_MAX;
	}
	return RenderingDeviceCommons::DATA_FORMAT_MAX;
}

Error RenderingShaderContainer::reflect_spirv(const String &in_shader_name, Span<RenderingDeviceCommons::ShaderStageSPIRVData> in_spirv, ReflectShader &out_shader) {
	ReflectShader &reflection = out_shader;

	shader_name = in_shader_name.utf8();

	const uint32_t spirv_size = in_spirv.size() + 0;

	LocalVector<ReflectShaderStage> &out_refl = out_shader.shader_stages;
	out_refl.resize(spirv_size);

	bool pipeline_type_detected = false;
	for (uint32_t i = 0; i < spirv_size; i++) {
		RenderingDeviceCommons::ShaderStage stage = in_spirv[i].shader_stage;
		RenderingDeviceCommons::ShaderStage stage_flag = (RenderingDeviceCommons::ShaderStage)(1 << stage);
		out_refl[i].shader_stage = stage;
		out_refl[i]._spirv_data = in_spirv[i].spirv;

		RenderingDeviceCommons::PipelineType pipeline_type = {};
		switch (stage) {
			case RenderingDeviceCommons::SHADER_STAGE_VERTEX:
			case RenderingDeviceCommons::SHADER_STAGE_FRAGMENT:
			case RenderingDeviceCommons::SHADER_STAGE_TESSELATION_CONTROL:
			case RenderingDeviceCommons::SHADER_STAGE_TESSELATION_EVALUATION:
				pipeline_type = RenderingDeviceCommons::PIPELINE_TYPE_RASTERIZATION;
				break;
			case RenderingDeviceCommons::SHADER_STAGE_COMPUTE:
				pipeline_type = RenderingDeviceCommons::PIPELINE_TYPE_COMPUTE;
				break;
			case RenderingDeviceCommons::SHADER_STAGE_RAYGEN:
			case RenderingDeviceCommons::SHADER_STAGE_ANY_HIT:
			case RenderingDeviceCommons::SHADER_STAGE_CLOSEST_HIT:
			case RenderingDeviceCommons::SHADER_STAGE_MISS:
			case RenderingDeviceCommons::SHADER_STAGE_INTERSECTION:
				pipeline_type = RenderingDeviceCommons::PIPELINE_TYPE_RAYTRACING;
				break;
			default:
				ASSERT_IN_DEV_BUILD(false && "Unknown shader stage.");
		}

		if (pipeline_type_detected) {
			RETURN_VALUE_IF_MSG(out_shader.pipeline_type != pipeline_type, FAILED, "Shader stages of different pipeline types cannot be mixed in the same shader container.");
		} else {
			out_shader.pipeline_type = pipeline_type;
			pipeline_type_detected = true;
		}

		const Vector<uint64_t> &dynamic_buffers = in_spirv[i].dynamic_buffers;

		if (stage == RenderingDeviceCommons::SHADER_STAGE_COMPUTE) {
			RETURN_VALUE_IF_MSG(spirv_size != 1, FAILED,
					"Compute shaders can only receive one stage, dedicated to compute.");
		}
		RETURN_VALUE_IF_MSG(reflection.stages_bits.has_flag(stage_flag), FAILED,
				"Stage " + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[stage]) + " submitted more than once.");
		reflection.stages_bits.set_flag(stage_flag);

		// We make all raytracing stages visible to make our lives easier when creating raytracing pipelines.
		// This makes no practical difference in current graphics drivers, since Vulkan is the outlier.
		BitField<RenderingDeviceCommons::ShaderStage> uniform_stage_flags;
		if (pipeline_type == RenderingDeviceCommons::PIPELINE_TYPE_RAYTRACING) {
			uniform_stage_flags = RenderingDeviceCommons::SHADER_STAGE_RAYGEN_BIT |
					RenderingDeviceCommons::SHADER_STAGE_ANY_HIT_BIT |
					RenderingDeviceCommons::SHADER_STAGE_CLOSEST_HIT_BIT |
					RenderingDeviceCommons::SHADER_STAGE_MISS_BIT |
					RenderingDeviceCommons::SHADER_STAGE_INTERSECTION_BIT;
		} else {
			uniform_stage_flags = stage_flag;
		}

		{
			SpvReflectShaderModule &module = *out_refl.ptr()[i]._module;
			const uint8_t *spirv = in_spirv[i].spirv.ptr();
			SpvReflectResult result = spvReflectCreateShaderModule2(SPV_REFLECT_MODULE_FLAG_NO_COPY, in_spirv[i].spirv.size(), spirv, &module);
			RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
					"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed parsing shader.");

			for (uint32_t j = 0; j < module.capability_count; j++) {
				switch (module.capabilities[j].value) {
					case SpvCapabilityMultiView: {
						reflection.has_multiview = true;
					} break;
					case SpvCapabilityPhysicalStorageBufferAddresses: {
						reflection.has_physical_storage_buffer_addresses = true;
					} break;
					default: {
					}
				}
			}

			if (reflection.is_compute()) {
				reflection.compute_local_size[0] = module.entry_points->local_size.x;
				reflection.compute_local_size[1] = module.entry_points->local_size.y;
				reflection.compute_local_size[2] = module.entry_points->local_size.z;
			}
			uint32_t binding_count = 0;
			result = spvReflectEnumerateDescriptorBindings(&module, &binding_count, nullptr);
			RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
					"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed enumerating descriptor bindings.");

			if (binding_count > 0) {
				// Parse bindings.

				Vector<SpvReflectDescriptorBinding *> bindings;
				bindings.resize(binding_count);
				result = spvReflectEnumerateDescriptorBindings(&module, &binding_count, bindings.ptrw());

				RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
						"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed getting descriptor bindings.");

				for (uint32_t j = 0; j < binding_count; j++) {
					const SpvReflectDescriptorBinding &binding = *bindings[j];

					ReflectUniform uniform;
					uniform.set_spv_reflect(stage, &binding);

					bool need_array_dimensions = false;
					bool need_block_size = false;
					bool may_be_writable = false;
					bool is_image = false;

					switch (binding.descriptor_type) {
						case SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLER: {
							uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_SAMPLER;
							need_array_dimensions = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER: {
							uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
							need_array_dimensions = true;
							is_image = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLED_IMAGE: {
							uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_TEXTURE;
							need_array_dimensions = true;
							is_image = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_IMAGE: {
							uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_IMAGE;
							need_array_dimensions = true;
							may_be_writable = true;
							is_image = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER: {
							uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_TEXTURE_BUFFER;
							need_array_dimensions = true;
							is_image = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER: {
							uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_IMAGE_BUFFER;
							need_array_dimensions = true;
							may_be_writable = true;
							is_image = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER: {
							const uint64_t key = ShaderRD::DynamicBuffer::encode(binding.set, binding.binding);
							if (dynamic_buffers.has(key)) {
								uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC;
								reflection.has_dynamic_buffers = true;
							} else {
								uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_UNIFORM_BUFFER;
							}
							need_block_size = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_BUFFER: {
							const uint64_t key = ShaderRD::DynamicBuffer::encode(binding.set, binding.binding);
							if (dynamic_buffers.has(key)) {
								uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC;
								reflection.has_dynamic_buffers = true;
							} else {
								uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_STORAGE_BUFFER;
							}
							need_block_size = true;
							may_be_writable = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC: {
							PRINT_ERROR("Dynamic uniform buffer not supported.");
							continue;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC: {
							PRINT_ERROR("Dynamic storage buffer not supported.");
							continue;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_INPUT_ATTACHMENT: {
							uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_INPUT_ATTACHMENT;
							need_array_dimensions = true;
							is_image = true;
						} break;
						case SPV_REFLECT_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR: {
							uniform.type = RenderingDeviceCommons::UNIFORM_TYPE_ACCELERATION_STRUCTURE;
						} break;
					}

					if (need_array_dimensions) {
						uniform.length = 1;
						for (uint32_t k = 0; k < binding.array.dims_count; k++) {
							uniform.length *= binding.array.dims[k];
						}
					} else if (need_block_size) {
						uniform.length = binding.block.size;
					} else {
						uniform.length = 0;
					}

					if (may_be_writable) {
						if (binding.descriptor_type == SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_IMAGE) {
							uniform.writable = !(binding.decoration_flags & SPV_REFLECT_DECORATION_NON_WRITABLE);
						} else {
							uniform.writable = !(binding.decoration_flags & SPV_REFLECT_DECORATION_NON_WRITABLE) && !(binding.block.decoration_flags & SPV_REFLECT_DECORATION_NON_WRITABLE);
						}
					} else {
						uniform.writable = false;
					}

					// Gather the texture type and format for runtime validation when creating uniform sets.
					// We cannot enforce the type for input attachments since they do not indicate whether the texture is 2D or 2D array for multiview.
					if (is_image && binding.descriptor_type != SPV_REFLECT_DESCRIPTOR_TYPE_INPUT_ATTACHMENT) {
						uniform.texture_type = _spv_image_dim_to_texture_type(binding.image.dim, binding.image.arrayed);
						uniform.texture_format = _spv_image_format_to_data_format(binding.image.image_format);

						RETURN_VALUE_IF_MSG(uniform.texture_type == RenderingDeviceCommons::TEXTURE_TYPE_MAX, FAILED,
								"On shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[stage]) + "', uniform '" + binding.name + "' does not have a valid texture type.");
					}

					uniform.binding = binding.binding;
					uint32_t set = binding.set;

					RETURN_VALUE_IF_MSG(set >= RenderingDeviceCommons::MAX_UNIFORM_SETS, FAILED,
							"On shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[stage]) + "', uniform '" + binding.name + "' uses a set (" + itos(set) + ") index larger than what is supported (" + itos(RenderingDeviceCommons::MAX_UNIFORM_SETS) + ").");

					if (set < (uint32_t)reflection.uniform_sets.size()) {
						// Check if this already exists.
						bool exists = false;
						for (uint32_t k = 0; k < reflection.uniform_sets[set].size(); k++) {
							if (reflection.uniform_sets[set][k].binding == uniform.binding) {
								// Already exists, verify that it's the same type.
								RETURN_VALUE_IF_MSG(reflection.uniform_sets[set][k].type != uniform.type, FAILED,
										"On shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[stage]) + "', uniform '" + binding.name + "' trying to reuse location for set=" + itos(set) + ", binding=" + itos(uniform.binding) + " with different uniform type.");

								// Also, verify that it's the same size.
								RETURN_VALUE_IF_MSG(reflection.uniform_sets[set][k].length != uniform.length, FAILED,
										"On shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[stage]) + "', uniform '" + binding.name + "' trying to reuse location for set=" + itos(set) + ", binding=" + itos(uniform.binding) + " with different uniform size.");

								// Also, verify that it has the same writability.
								RETURN_VALUE_IF_MSG(reflection.uniform_sets[set][k].writable != uniform.writable, FAILED,
										"On shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[stage]) + "', uniform '" + binding.name + "' trying to reuse location for set=" + itos(set) + ", binding=" + itos(uniform.binding) + " with different writability.");

								// Just append stage mask and return.
								reflection.uniform_sets[set][k].stages.set_flag(uniform_stage_flags);
								exists = true;
								break;
							}
						}

						if (exists) {
							continue; // Merged.
						}
					}

					uniform.stages.set_flag(uniform_stage_flags);

					if (set >= (uint32_t)reflection.uniform_sets.size()) {
						reflection.uniform_sets.resize(set + 1);
					}

					reflection.uniform_sets[set].push_back(uniform);
				}
			}

			{
				// Specialization constants.

				uint32_t sc_count = 0;
				result = spvReflectEnumerateSpecializationConstants(&module, &sc_count, nullptr);
				RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
						"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed enumerating specialization constants.");

				if (sc_count) {
					Vector<SpvReflectSpecializationConstant *> spec_constants;
					spec_constants.resize(sc_count);

					result = spvReflectEnumerateSpecializationConstants(&module, &sc_count, spec_constants.ptrw());
					RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
							"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed obtaining specialization constants.");

					for (uint32_t j = 0; j < sc_count; j++) {
						int32_t existing = -1;
						ReflectSpecializationConstant sconst;
						SpvReflectSpecializationConstant *spc = spec_constants[j];
						sconst.set_spv_reflect(stage, spc);

						if (spc->default_value_size != 4) {
							RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("Reflection of SPIR-V shader stage '%s' failed because the specialization constant #%d's default value is not 4 bytes long (%d) and is currently not supported.", RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage], spc->constant_id, spc->default_value_size));
						}

						sconst.constant_id = spc->constant_id;
						sconst.int_value = 0; // Clear previous value JIC.

						switch (spc->type_description->op) {
							case SpvOpTypeBool:
								sconst.type = RenderingDeviceCommons::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_BOOL;
								sconst.bool_value = *(uint32_t *)(spc->default_value);
								break;
							case SpvOpTypeInt:
								sconst.type = RenderingDeviceCommons::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_INT;
								sconst.int_value = *(uint32_t *)(spc->default_value);
								break;
							case SpvOpTypeFloat:
								sconst.type = RenderingDeviceCommons::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_FLOAT;
								sconst.float_value = *(float *)(spc->default_value);
								break;
							default:
								RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("Reflection of SPIR-V shader stage '%s' failed because the specialization constant #%d does not use a known operation (%d).", RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage], spc->constant_id, spc->type_description->op));
								break;
						}

						sconst.stages.set_flag(stage_flag);

						for (uint32_t k = 0; k < reflection.specialization_constants.size(); k++) {
							if (reflection.specialization_constants[k].constant_id == sconst.constant_id) {
								RETURN_VALUE_IF_MSG(reflection.specialization_constants[k].type != sconst.type, FAILED, "More than one specialization constant used for id (" + itos(sconst.constant_id) + "), but their types differ.");
								RETURN_VALUE_IF_MSG(reflection.specialization_constants[k].int_value != sconst.int_value, FAILED, "More than one specialization constant used for id (" + itos(sconst.constant_id) + "), but their default values differ.");
								existing = k;
								break;
							}
						}

						if (existing >= 0) {
							reflection.specialization_constants[existing].stages.set_flag(stage_flag);
						} else {
							reflection.specialization_constants.push_back(sconst);
						}
					}

					reflection.specialization_constants.sort();
				}
			}

			if (stage == RenderingDeviceCommons::SHADER_STAGE_VERTEX || stage == RenderingDeviceCommons::SHADER_STAGE_FRAGMENT) {
				uint32_t iv_count = 0;
				result = spvReflectEnumerateInputVariables(&module, &iv_count, nullptr);
				RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
						"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed enumerating input variables.");

				if (iv_count) {
					Vector<SpvReflectInterfaceVariable *> input_vars;
					input_vars.resize(iv_count);

					result = spvReflectEnumerateInputVariables(&module, &iv_count, input_vars.ptrw());
					RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
							"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed obtaining input variables.");

					for (const SpvReflectInterfaceVariable *v : input_vars) {
						if (!v) {
							continue;
						}
						if (stage == RenderingDeviceCommons::SHADER_STAGE_VERTEX) {
							if (v->decoration_flags == 0) { // Regular input.
								reflection.vertex_input_mask |= (((uint64_t)1) << v->location);
							}
						}
						if (v->built_in == SpvBuiltInViewIndex) {
							reflection.has_multiview = true;
						}
					}
				}
			}

			if (stage == RenderingDeviceCommons::SHADER_STAGE_FRAGMENT) {
				uint32_t ov_count = 0;
				result = spvReflectEnumerateOutputVariables(&module, &ov_count, nullptr);
				RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
						"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed enumerating output variables.");

				if (ov_count) {
					Vector<SpvReflectInterfaceVariable *> output_vars;
					output_vars.resize(ov_count);

					result = spvReflectEnumerateOutputVariables(&module, &ov_count, output_vars.ptrw());
					RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
							"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed obtaining output variables.");

					for (const SpvReflectInterfaceVariable *refvar : output_vars) {
						if (!refvar) {
							continue;
						}
						if (refvar->built_in != SpvBuiltInFragDepth) {
							reflection.fragment_output_mask |= 1 << refvar->location;
						}
					}
				}
			}

			uint32_t pc_count = 0;
			result = spvReflectEnumeratePushConstantBlocks(&module, &pc_count, nullptr);
			RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
					"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed enumerating push constants.");

			if (pc_count) {
				RETURN_VALUE_IF_MSG(pc_count > 1, FAILED,
						"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "': Only one push constant is supported, which should be the same across shader stages.");

				Vector<SpvReflectBlockVariable *> pconstants;
				pconstants.resize(pc_count);
				result = spvReflectEnumeratePushConstantBlocks(&module, &pc_count, pconstants.ptrw());
				RETURN_VALUE_IF_MSG(result != SPV_REFLECT_RESULT_SUCCESS, FAILED,
						"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "' failed obtaining push constants.");
#if 0
				if (pconstants[0] == nullptr) {
					Ref<FileAccess> f = FileAccess::open("res://popo.spv", FileAccess::WRITE);
					f->store_buffer((const uint8_t *)&SpirV[0], SpirV.size() * sizeof(uint32_t));
				}
#endif

				RETURN_VALUE_IF_MSG(reflection.push_constant_size && reflection.push_constant_size != pconstants[0]->size, FAILED,
						"Reflection of SPIR-V shader stage '" + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[in_spirv[i].shader_stage]) + "': Push constant block must be the same across shader stages.");

				reflection.push_constant_size = pconstants[0]->size;
				reflection.push_constant_stages.set_flag(uniform_stage_flags);

				//print_line("Stage: " + String(RenderingDeviceCommons::SHADER_STAGE_NAMES[stage]) + " push constant of size=" + itos(push_constant.push_constant_size));
			}
		}
	}

	// Sort all uniform_sets by binding.
	for (uint32_t i = 0; i < reflection.uniform_sets.size(); i++) {
		reflection.uniform_sets[i].sort();
	}

	set_from_shader_reflection(reflection);

	return OK;
}

void RenderingShaderContainer::set_from_shader_reflection(const ReflectShader &in_reflection) {
	reflection_binding_set_uniforms_count.clear();
	reflection_binding_set_uniforms_data.clear();
	reflection_specialization_data.clear();
	reflection_shader_stages.clear();

	reflection_data.vertex_input_mask = in_reflection.vertex_input_mask;
	reflection_data.fragment_output_mask = in_reflection.fragment_output_mask;
	reflection_data.specialization_constants_count = in_reflection.specialization_constants.size();
	reflection_data.pipeline_type = in_reflection.pipeline_type;
	reflection_data.has_multiview = in_reflection.has_multiview;
	reflection_data.has_physical_storage_buffer_addresses = in_reflection.has_physical_storage_buffer_addresses;
	reflection_data.has_dynamic_buffers = in_reflection.has_dynamic_buffers;
	reflection_data.compute_local_size[0] = in_reflection.compute_local_size[0];
	reflection_data.compute_local_size[1] = in_reflection.compute_local_size[1];
	reflection_data.compute_local_size[2] = in_reflection.compute_local_size[2];
	reflection_data.set_count = in_reflection.uniform_sets.size();
	reflection_data.push_constant_size = in_reflection.push_constant_size;
	reflection_data.push_constant_stages_mask = uint32_t(in_reflection.push_constant_stages);
	reflection_data.shader_name_len = shader_name.length();

	ReflectionBindingData binding_data;
	for (const ReflectDescriptorSet &uniform_set : in_reflection.uniform_sets) {
		for (const ReflectUniform &uniform : uniform_set) {
			binding_data.type = uint32_t(uniform.type);
			binding_data.binding = uniform.binding;
			binding_data.stages = uint32_t(uniform.stages);
			binding_data.length = uniform.length;
			binding_data.writable = uint32_t(uniform.writable);
			binding_data.texture_type = uniform.texture_type;
			binding_data.texture_format = uniform.texture_format;
			reflection_binding_set_uniforms_data.push_back(binding_data);
		}

		reflection_binding_set_uniforms_count.push_back(uniform_set.size());
	}

	ReflectionSpecializationData specialization_data;
	for (const ReflectSpecializationConstant &spec : in_reflection.specialization_constants) {
		specialization_data.type = uint32_t(spec.type);
		specialization_data.constant_id = spec.constant_id;
		specialization_data.int_value = spec.int_value;
		specialization_data.stage_flags = uint32_t(spec.stages);
		reflection_specialization_data.push_back(specialization_data);
	}

	for (uint32_t i = 0; i < RenderingDeviceCommons::SHADER_STAGE_MAX; i++) {
		if (in_reflection.stages_bits.has_flag(RenderingDeviceCommons::ShaderStage(1U << i))) {
			reflection_shader_stages.push_back(RenderingDeviceCommons::ShaderStage(i));
		}
	}

	reflection_data.stage_count = reflection_shader_stages.size();

	_set_from_shader_reflection_post(in_reflection);
}

bool RenderingShaderContainer::set_code_from_spirv(const String &in_shader_name, Span<RenderingDeviceCommons::ShaderStageSPIRVData> in_spirv) {
	ReflectShader shader;
	RETURN_VALUE_IF(reflect_spirv(in_shader_name, in_spirv, shader) != OK, false);
	return _set_code_from_spirv(shader);
}

RenderingDeviceCommons::ShaderReflection RenderingShaderContainer::get_shader_reflection() const {
	RenderingDeviceCommons::ShaderReflection shader_refl;
	shader_refl.push_constant_size = reflection_data.push_constant_size;
	shader_refl.push_constant_stages = reflection_data.push_constant_stages_mask;
	shader_refl.vertex_input_mask = reflection_data.vertex_input_mask;
	shader_refl.fragment_output_mask = reflection_data.fragment_output_mask;
	shader_refl.pipeline_type = reflection_data.pipeline_type;
	shader_refl.has_multiview = reflection_data.has_multiview;
	shader_refl.has_physical_storage_buffer_addresses = reflection_data.has_physical_storage_buffer_addresses;
	shader_refl.has_dynamic_buffers = reflection_data.has_dynamic_buffers;
	shader_refl.compute_local_size[0] = reflection_data.compute_local_size[0];
	shader_refl.compute_local_size[1] = reflection_data.compute_local_size[1];
	shader_refl.compute_local_size[2] = reflection_data.compute_local_size[2];
	shader_refl.uniform_sets.resize(reflection_data.set_count);
	shader_refl.specialization_constants.resize(reflection_data.specialization_constants_count);
	shader_refl.stages_vector.resize(reflection_data.stage_count);

	ASSERT_IN_DEV_BUILD(reflection_binding_set_uniforms_count.size() == reflection_data.set_count && "The amount of elements in the reflection and the shader container can't be different.");
	uint32_t uniform_index = 0;
	for (uint32_t i = 0; i < reflection_data.set_count; i++) {
		Vector<RenderingDeviceCommons::ShaderUniform> &uniform_set = shader_refl.uniform_sets.ptrw()[i];
		uint32_t uniforms_count = reflection_binding_set_uniforms_count[i];
		uniform_set.resize(uniforms_count);
		for (uint32_t j = 0; j < uniforms_count; j++) {
			const ReflectionBindingData &binding = reflection_binding_set_uniforms_data[uniform_index++];
			RenderingDeviceCommons::ShaderUniform &uniform = uniform_set.ptrw()[j];
			uniform.type = RenderingDeviceCommons::UniformType(binding.type);
			uniform.writable = binding.writable;
			uniform.length = binding.length;
			uniform.binding = binding.binding;
			uniform.stages = binding.stages;
			uniform.texture_type = binding.texture_type;
			uniform.texture_format = binding.texture_format;
		}
	}

	shader_refl.specialization_constants.resize(reflection_data.specialization_constants_count);
	for (uint32_t i = 0; i < reflection_data.specialization_constants_count; i++) {
		const ReflectionSpecializationData &spec = reflection_specialization_data[i];
		RenderingDeviceCommons::ShaderSpecializationConstant &sc = shader_refl.specialization_constants.ptrw()[i];
		sc.type = RenderingDeviceCommons::PipelineSpecializationConstantType(spec.type);
		sc.constant_id = spec.constant_id;
		sc.int_value = spec.int_value;
		sc.stages = spec.stage_flags;
	}

	shader_refl.stages_vector.resize(reflection_data.stage_count);
	for (uint32_t i = 0; i < reflection_data.stage_count; i++) {
		shader_refl.stages_vector.set(i, reflection_shader_stages[i]);
		shader_refl.stages_bits.set_flag(RenderingDeviceCommons::ShaderStage(1U << reflection_shader_stages[i]));
	}

	return shader_refl;
}

bool RenderingShaderContainer::from_bytes(const PackedByteArray &in_bytes_arg) {
	const uint64_t alignment = sizeof(uint32_t);
	const uint8_t *bytes_ptr = in_bytes_arg.ptr();
	uint64_t bytes_offset = 0;

	// Read container header.
	RETURN_VALUE_IF_MSG(int64_t(bytes_offset + sizeof(ContainerHeader)) > in_bytes_arg.size(), false, "Not enough bytes for a container header in shader container.");
	container_header = *(const ContainerHeader *)(&bytes_ptr[bytes_offset]);
	bytes_offset += sizeof(ContainerHeader);
	bytes_offset += _from_bytes_header_extra_data(&bytes_ptr[bytes_offset]);

	RETURN_VALUE_IF_MSG(container_header.magic_number != CONTAINER_MAGIC_NUMBER, false, "Incorrect magic number in shader container.");
	RETURN_VALUE_IF_MSG(container_header.version > CONTAINER_VERSION, false, "Unsupported version in shader container.");
	RETURN_VALUE_IF_MSG(container_header.format != _format(), false, "Incorrect format in shader container.");
	RETURN_VALUE_IF_MSG(container_header.format_version > _format_version(), false, "Unsupported format version in shader container.");

	// Adjust shaders to the size indicated by the container header.
	shaders.resize(container_header.shader_count);

	// Read reflection data.
	RETURN_VALUE_IF_MSG(int64_t(bytes_offset + sizeof(ReflectionData)) > in_bytes_arg.size(), false, "Not enough bytes for reflection data in shader container.");
	reflection_data = *(const ReflectionData *)(&bytes_ptr[bytes_offset]);
	bytes_offset += sizeof(ReflectionData);
	bytes_offset += _from_bytes_reflection_extra_data(&bytes_ptr[bytes_offset]);

	// Read shader name.
	RETURN_VALUE_IF_MSG(int64_t(bytes_offset + reflection_data.shader_name_len) > in_bytes_arg.size(), false, "Not enough bytes for shader name in shader container.");
	if (reflection_data.shader_name_len > 0) {
		String shader_name_str;
		shader_name_str.append_utf8((const char *)(&bytes_ptr[bytes_offset]), reflection_data.shader_name_len);
		shader_name = shader_name_str.utf8();
		bytes_offset = aligned_to(bytes_offset + reflection_data.shader_name_len, alignment);
	} else {
		shader_name = CharString();
	}

	reflection_binding_set_uniforms_count.resize(reflection_data.set_count);
	reflection_binding_set_uniforms_data.clear();

	uint32_t uniform_index = 0;
	for (uint32_t i = 0; i < reflection_data.set_count; i++) {
		RETURN_VALUE_IF_MSG(int64_t(bytes_offset + sizeof(uint32_t)) > in_bytes_arg.size(), false, "Not enough bytes for uniform set count in shader container.");
		uint32_t uniforms_count = *(uint32_t *)(&bytes_ptr[bytes_offset]);
		reflection_binding_set_uniforms_count.ptrw()[i] = uniforms_count;
		bytes_offset += sizeof(uint32_t);

		reflection_binding_set_uniforms_data.resize(reflection_binding_set_uniforms_data.size() + uniforms_count);
		bytes_offset += _from_bytes_reflection_binding_uniform_extra_data_start(&bytes_ptr[bytes_offset]);

		for (uint32_t j = 0; j < uniforms_count; j++) {
			RETURN_VALUE_IF_MSG(int64_t(bytes_offset + sizeof(ReflectionBindingData)) > in_bytes_arg.size(), false, "Not enough bytes for uniform in shader container.");
			memcpy(&reflection_binding_set_uniforms_data.ptrw()[uniform_index], &bytes_ptr[bytes_offset], sizeof(ReflectionBindingData));
			bytes_offset += sizeof(ReflectionBindingData);
			bytes_offset += _from_bytes_reflection_binding_uniform_extra_data(&bytes_ptr[bytes_offset], uniform_index);
			uniform_index++;
		}
	}

	reflection_specialization_data.resize(reflection_data.specialization_constants_count);
	bytes_offset += _from_bytes_reflection_specialization_extra_data_start(&bytes_ptr[bytes_offset]);

	for (uint32_t i = 0; i < reflection_data.specialization_constants_count; i++) {
		RETURN_VALUE_IF_MSG(int64_t(bytes_offset + sizeof(ReflectionSpecializationData)) > in_bytes_arg.size(), false, "Not enough bytes for specialization in shader container.");
		memcpy(&reflection_specialization_data.ptrw()[i], &bytes_ptr[bytes_offset], sizeof(ReflectionSpecializationData));
		bytes_offset += sizeof(ReflectionSpecializationData);
		bytes_offset += _from_bytes_reflection_specialization_extra_data(&bytes_ptr[bytes_offset], i);
	}

	const uint32_t stage_count = reflection_data.stage_count;
	if (stage_count > 0) {
		RETURN_VALUE_IF_MSG(int64_t(bytes_offset + stage_count * sizeof(RenderingDeviceCommons::ShaderStage)) > in_bytes_arg.size(), false, "Not enough bytes for stages in shader container.");
		reflection_shader_stages.resize(stage_count);
		bytes_offset += _from_bytes_shader_extra_data_start(&bytes_ptr[bytes_offset]);
		memcpy(reflection_shader_stages.ptrw(), &bytes_ptr[bytes_offset], stage_count * sizeof(RenderingDeviceCommons::ShaderStage));
		bytes_offset += stage_count * sizeof(RenderingDeviceCommons::ShaderStage);
	}

	// Read shaders.
	for (int64_t i = 0; i < shaders.size(); i++) {
		RETURN_VALUE_IF_MSG(int64_t(bytes_offset + sizeof(ShaderHeader)) > in_bytes_arg.size(), false, "Not enough bytes for shader header in shader container.");
		const ShaderHeader &header = *(const ShaderHeader *)(&bytes_ptr[bytes_offset]);
		bytes_offset += sizeof(ShaderHeader);

		RETURN_VALUE_IF_MSG(int64_t(bytes_offset + header.code_compressed_size) > in_bytes_arg.size(), false, "Not enough bytes for a shader in shader container.");
		Shader &shader = shaders.ptrw()[i];
		shader.shader_stage = RenderingDeviceCommons::ShaderStage(header.shader_stage);
		shader.code_compression_flags = header.code_compression_flags;
		shader.code_decompressed_size = header.code_decompressed_size;
		shader.code_compressed_bytes.resize(header.code_compressed_size);
		memcpy(shader.code_compressed_bytes.ptrw(), &bytes_ptr[bytes_offset], header.code_compressed_size);
		bytes_offset = aligned_to(bytes_offset + header.code_compressed_size, alignment);
		bytes_offset += _from_bytes_shader_extra_data(&bytes_ptr[bytes_offset], i);
	}

	bytes_offset += _from_bytes_footer_extra_data(&bytes_ptr[bytes_offset]);

	RETURN_VALUE_IF_MSG(bytes_offset != (uint64_t)in_bytes_arg.size(), false, "Amount of bytes in the container does not match the amount of bytes read.");
	return true;
}

PackedByteArray RenderingShaderContainer::to_bytes() const {
	// Compute the exact size the container will require for writing everything out.
	const uint64_t alignment = sizeof(uint32_t);
	uint64_t total_size = 0;
	total_size += sizeof(ContainerHeader) + _to_bytes_header_extra_data(nullptr);
	total_size += sizeof(ReflectionData) + _to_bytes_reflection_extra_data(nullptr);
	total_size += aligned_to(reflection_data.shader_name_len, alignment);
	total_size += reflection_binding_set_uniforms_count.size() * sizeof(uint32_t);
	total_size += reflection_binding_set_uniforms_data.size() * sizeof(ReflectionBindingData);
	total_size += reflection_specialization_data.size() * sizeof(ReflectionSpecializationData);
	total_size += reflection_shader_stages.size() * sizeof(RenderingDeviceCommons::ShaderStage);

	for (uint32_t i = 0; i < reflection_binding_set_uniforms_data.size(); i++) {
		total_size += _to_bytes_reflection_binding_uniform_extra_data(nullptr, i);
	}

	for (uint32_t i = 0; i < reflection_specialization_data.size(); i++) {
		total_size += _to_bytes_reflection_specialization_extra_data(nullptr, i);
	}

	for (uint32_t i = 0; i < shaders.size(); i++) {
		total_size += sizeof(ShaderHeader);
		total_size += shaders[i].code_compressed_bytes.size();
		total_size = aligned_to(total_size, alignment);
		total_size += _to_bytes_shader_extra_data(nullptr, i);
	}

	total_size += _to_bytes_footer_extra_data(nullptr);

	// Create the array that will hold all of the data.
	PackedByteArray bytes;
	bytes.resize_initialized(total_size);

	// Write out the data to the array.
	uint64_t bytes_offset = 0;
	uint8_t *bytes_ptr = bytes.ptrw();
	ContainerHeader &out_header = *(ContainerHeader *)(&bytes_ptr[bytes_offset]);
	out_header.magic_number = CONTAINER_MAGIC_NUMBER;
	out_header.version = CONTAINER_VERSION;
	out_header.format = _format();
	out_header.format_version = _format_version();
	out_header.shader_count = shaders.size();
	bytes_offset += sizeof(ContainerHeader);
	bytes_offset += _to_bytes_header_extra_data(&bytes_ptr[bytes_offset]);

	memcpy(&bytes_ptr[bytes_offset], &reflection_data, sizeof(ReflectionData));
	bytes_offset += sizeof(ReflectionData);
	bytes_offset += _to_bytes_reflection_extra_data(&bytes_ptr[bytes_offset]);

	if (shader_name.size() > 0) {
		memcpy(&bytes_ptr[bytes_offset], shader_name.ptr(), reflection_data.shader_name_len);
		bytes_offset = aligned_to(bytes_offset + reflection_data.shader_name_len, alignment);
	}

	uint32_t uniform_index = 0;
	for (uint32_t uniform_count : reflection_binding_set_uniforms_count) {
		memcpy(&bytes_ptr[bytes_offset], &uniform_count, sizeof(uniform_count));
		bytes_offset += sizeof(uint32_t);

		for (uint32_t i = 0; i < uniform_count; i++) {
			memcpy(&bytes_ptr[bytes_offset], &reflection_binding_set_uniforms_data[uniform_index], sizeof(ReflectionBindingData));
			bytes_offset += sizeof(ReflectionBindingData);
			bytes_offset += _to_bytes_reflection_binding_uniform_extra_data(&bytes_ptr[bytes_offset], uniform_index);
			uniform_index++;
		}
	}

	for (uint32_t i = 0; i < reflection_specialization_data.size(); i++) {
		memcpy(&bytes_ptr[bytes_offset], &reflection_specialization_data.ptr()[i], sizeof(ReflectionSpecializationData));
		bytes_offset += sizeof(ReflectionSpecializationData);
		bytes_offset += _to_bytes_reflection_specialization_extra_data(&bytes_ptr[bytes_offset], i);
	}

	if (!reflection_shader_stages.is_empty()) {
		uint32_t stage_count = reflection_shader_stages.size();
		memcpy(&bytes_ptr[bytes_offset], reflection_shader_stages.ptr(), stage_count * sizeof(RenderingDeviceCommons::ShaderStage));
		bytes_offset += stage_count * sizeof(RenderingDeviceCommons::ShaderStage);
	}

	for (uint32_t i = 0; i < shaders.size(); i++) {
		const Shader &shader = shaders[i];
		ShaderHeader &header = *(ShaderHeader *)(&bytes.ptr()[bytes_offset]);
		header.shader_stage = shader.shader_stage;
		header.code_compressed_size = uint32_t(shader.code_compressed_bytes.size());
		header.code_compression_flags = shader.code_compression_flags;
		header.code_decompressed_size = shader.code_decompressed_size;
		bytes_offset += sizeof(ShaderHeader);
		memcpy(&bytes.ptrw()[bytes_offset], shader.code_compressed_bytes.ptr(), shader.code_compressed_bytes.size());
		bytes_offset = aligned_to(bytes_offset + shader.code_compressed_bytes.size(), alignment);
		bytes_offset += _to_bytes_shader_extra_data(&bytes_ptr[bytes_offset], i);
	}

	bytes_offset += _to_bytes_footer_extra_data(&bytes_ptr[bytes_offset]);

	RETURN_VALUE_IF_MSG(bytes_offset != total_size, PackedByteArray(), "Amount of bytes written does not match the amount of bytes reserved for the container.");
	return bytes;
}

bool RenderingShaderContainer::compress_code(const uint8_t *in_decompressed_bytes, uint32_t in_decompressed_size, uint8_t *in_compressed_bytes, uint32_t *out_compressed_size, uint32_t *out_compressed_flags) const {
	ASSERT_IN_DEV_BUILD(in_decompressed_bytes != nullptr);
	ASSERT_IN_DEV_BUILD(in_decompressed_size > 0);
	ASSERT_IN_DEV_BUILD(in_compressed_bytes != nullptr);
	ASSERT_IN_DEV_BUILD(out_compressed_size != nullptr);
	ASSERT_IN_DEV_BUILD(out_compressed_flags != nullptr);

	*out_compressed_flags = 0;

	PackedByteArray zstd_bytes;
	const int64_t zstd_max_bytes = Compression::get_max_compressed_buffer_size(in_decompressed_size, Compression::MODE_ZSTD);
	zstd_bytes.resize(zstd_max_bytes);

	const int64_t zstd_size = Compression::compress(zstd_bytes.ptrw(), in_decompressed_bytes, in_decompressed_size, Compression::MODE_ZSTD);
	if (zstd_size > 0 && (uint32_t)(zstd_size) < in_decompressed_size) {
		// Only choose Zstd if it results in actual compression.
		memcpy(in_compressed_bytes, zstd_bytes.ptr(), zstd_size);
		*out_compressed_size = zstd_size;
		*out_compressed_flags |= COMPRESSION_FLAG_ZSTD;
	} else {
		// Just copy the input to the output directly.
		memcpy(in_compressed_bytes, in_decompressed_bytes, in_decompressed_size);
		*out_compressed_size = in_decompressed_size;
	}

	return true;
}

bool RenderingShaderContainer::decompress_code(const uint8_t *in_compressed_bytes, uint32_t in_compressed_size, uint32_t in_compressed_flags, uint8_t *in_decompressed_bytes, uint32_t in_decompressed_size) const {
	ASSERT_IN_DEV_BUILD(in_compressed_bytes != nullptr);
	ASSERT_IN_DEV_BUILD(in_compressed_size > 0);
	ASSERT_IN_DEV_BUILD(in_decompressed_bytes != nullptr);
	ASSERT_IN_DEV_BUILD(in_decompressed_size > 0);

	bool uses_zstd = in_compressed_flags & COMPRESSION_FLAG_ZSTD;
	if (uses_zstd) {
		if (!Compression::decompress(in_decompressed_bytes, in_decompressed_size, in_compressed_bytes, in_compressed_size, Compression::MODE_ZSTD)) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "Malformed zstd input for decompressing shader code.");
		}
	} else {
		memcpy(in_decompressed_bytes, in_compressed_bytes, MIN(in_compressed_size, in_decompressed_size));
	}

	return true;
}

RenderingShaderContainer::RenderingShaderContainer() {}

RenderingShaderContainer::~RenderingShaderContainer() {}
