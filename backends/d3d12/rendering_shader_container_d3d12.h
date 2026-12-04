/**************************************************************************/
/*  rendering_shader_container_d3d12.h                                    */

#pragma once

#include "systems/rendering/rendering_shader_container.h"

#define NIR_ENABLED 1

#ifdef SHADER_BAKER_RUNTIME_ENABLED
#undef NIR_ENABLED
#endif

#include "backends/d3d12/d3d12_nir_bridge.h"

#define D3D12_BITCODE_OFFSETS_NUM_STAGES 3

#if NIR_ENABLED
struct nir_shader;
struct nir_shader_compiler_options;
#endif

enum RootSignatureLocationType {
	RS_LOC_TYPE_RESOURCE,
	RS_LOC_TYPE_SAMPLER,
};

enum ResourceClass {
	RES_CLASS_INVALID,
	RES_CLASS_CBV,
	RES_CLASS_SRV,
	RES_CLASS_UAV,
};

struct RenderingDXIL {
	static uint32_t patch_specialization_constant(
			RenderingDeviceCommons::PipelineSpecializationConstantType in_type_arg,
			const void *in_value,
			const uint64_t (&in_stages_bit_offsets)[D3D12_BITCODE_OFFSETS_NUM_STAGES],
			HashMap<RenderingDeviceCommons::ShaderStage, Vector<uint8_t>> &out_stages_bytecodes,
			bool in_is_first_patch);

	static void sign_bytecode(RenderingDeviceCommons::ShaderStage in_stage, Vector<uint8_t> &out_dxil_blob);
};

class RenderingShaderContainerD3D12 : public RenderingShaderContainer {
	ORBLIT_SOFTCLASS(RenderingShaderContainerD3D12, RenderingShaderContainer);

public:
	static constexpr uint32_t REQUIRED_SHADER_MODEL = 0x62; // D3D_SHADER_MODEL_6_2
	static constexpr uint32_t ROOT_CONSTANT_REGISTER = ORBLIT_NIR_DESCRIPTOR_SET_MULTIPLIER * (RenderingDeviceCommons::MAX_UNIFORM_SETS + 1);
	static constexpr uint32_t RUNTIME_DATA_REGISTER = ORBLIT_NIR_DESCRIPTOR_SET_MULTIPLIER * (RenderingDeviceCommons::MAX_UNIFORM_SETS + 2);
	static constexpr uint32_t FORMAT_VERSION = 1;
	static constexpr uint32_t SHADER_STAGES_BIT_OFFSET_INDICES[RenderingDeviceCommons::SHADER_STAGE_MAX] = {
		0, // SHADER_STAGE_VERTEX
		1, // SHADER_STAGE_FRAGMENT
		UINT32_MAX, // SHADER_STAGE_TESSELATION_CONTROL
		UINT32_MAX, // SHADER_STAGE_TESSELATION_EVALUATION
		2, // SHADER_STAGE_COMPUTE
	};

	struct ReflectionBindingSetDataD3D12 {
		uint32_t resource_root_param_idx = UINT32_MAX;
		uint32_t resource_descriptor_count = 0;
		uint32_t sampler_root_param_idx = UINT32_MAX;
		uint32_t sampler_descriptor_count = 0;
	};

	struct ReflectionBindingDataD3D12 {
		uint32_t resource_class = 0;
		uint32_t has_sampler = 0;
		uint32_t dxil_stages = 0;
		uint32_t resource_descriptor_offset = UINT32_MAX;
		uint32_t sampler_descriptor_offset = UINT32_MAX;
		uint32_t root_param_idx = UINT32_MAX; // Root descriptor only.
	};

	struct ReflectionSpecializationDataD3D12 {
		uint64_t stages_bit_offsets[D3D12_BITCODE_OFFSETS_NUM_STAGES] = {};
	};

protected:
	struct ReflectionDataD3D12 {
		uint32_t spirv_specialization_constants_ids_mask = 0;
		uint32_t dxil_push_constant_stages = 0;
		uint32_t nir_runtime_data_root_param_idx = 0;
	};

	struct ContainerFooterD3D12 {
		uint32_t root_signature_length = 0;
		uint32_t root_signature_crc = 0;
	};

	void *lib_d3d12 = nullptr;
	ReflectionDataD3D12 reflection_data_d3d12;
	Vector<ReflectionBindingSetDataD3D12> reflection_binding_set_data_d3d12;
	Vector<ReflectionBindingDataD3D12> reflection_binding_set_uniforms_data_d3d12;
	Vector<ReflectionSpecializationDataD3D12> reflection_specialization_data_d3d12;
	Vector<uint8_t> root_signature_bytes;
	uint32_t root_signature_crc = 0;

#if NIR_ENABLED
	bool _convert_spirv_to_nir(Span<ReflectShaderStage> in_spirv, const nir_shader_compiler_options *in_compiler_options, HashMap<int, nir_shader *> &out_stages_nir_shaders, Vector<RenderingDeviceCommons::ShaderStage> &out_stages, BitField<RenderingDeviceCommons::ShaderStage> &out_stages_processed);
	bool _convert_nir_to_dxil(const HashMap<int, nir_shader *> &in_stages_nir_shaders, BitField<RenderingDeviceCommons::ShaderStage> in_stages_processed, HashMap<RenderingDeviceCommons::ShaderStage, Vector<uint8_t>> &out_dxil_blobs);
	bool _convert_spirv_to_dxil(Span<ReflectShaderStage> in_spirv, HashMap<RenderingDeviceCommons::ShaderStage, Vector<uint8_t>> &out_dxil_blobs, Vector<RenderingDeviceCommons::ShaderStage> &out_stages, BitField<RenderingDeviceCommons::ShaderStage> &out_stages_processed);
	bool _generate_root_signature(BitField<RenderingDeviceCommons::ShaderStage> in_stages_processed);

	// OrblitNirCallbacks.
	static void _nir_report_resource(uint32_t in_register, uint32_t in_space, uint32_t in_dxil_type, void *in_data_arg);
	static void _nir_report_sc_bit_offset(uint32_t in_sc_id, uint64_t in_bit_offset, void *in_data_arg);
	static void _nir_report_bitcode_bit_offset(uint64_t in_bit_offset, void *in_data_arg);
#endif

	// RenderingShaderContainer overrides.
	virtual uint32_t _format() const override;
	virtual uint32_t _format_version() const override;
	virtual uint32_t _from_bytes_reflection_extra_data(const uint8_t *in_bytes_arg) override;
	virtual uint32_t _from_bytes_reflection_binding_uniform_extra_data_start(const uint8_t *in_bytes_arg) override;
	virtual uint32_t _from_bytes_reflection_binding_uniform_extra_data(const uint8_t *in_bytes_arg, uint32_t in_index) override;
	virtual uint32_t _from_bytes_reflection_specialization_extra_data_start(const uint8_t *in_bytes_arg) override;
	virtual uint32_t _from_bytes_reflection_specialization_extra_data(const uint8_t *in_bytes_arg, uint32_t in_index) override;
	virtual uint32_t _from_bytes_footer_extra_data(const uint8_t *in_bytes_arg) override;
	virtual uint32_t _to_bytes_reflection_extra_data(uint8_t *in_bytes_arg) const override;
	virtual uint32_t _to_bytes_reflection_binding_uniform_extra_data(uint8_t *in_bytes_arg, uint32_t in_index) const override;
	virtual uint32_t _to_bytes_reflection_specialization_extra_data(uint8_t *in_bytes_arg, uint32_t in_index) const override;
	virtual uint32_t _to_bytes_footer_extra_data(uint8_t *in_bytes_arg) const override;
	virtual void _set_from_shader_reflection_post(const ReflectShader &in_shader) override;
	virtual bool _set_code_from_spirv(const ReflectShader &in_shader) override;

public:
	struct ShaderReflectionD3D12 {
		uint32_t spirv_specialization_constants_ids_mask = 0;
		uint32_t dxil_push_constant_stages = 0;
		uint32_t nir_runtime_data_root_param_idx = 0;
		Vector<ReflectionBindingSetDataD3D12> reflection_binding_sets_d3d12;
		Vector<Vector<ReflectionBindingDataD3D12>> reflection_binding_set_uniforms_d3d12;
		Vector<ReflectionSpecializationDataD3D12> reflection_specialization_data_d3d12;
		Vector<uint8_t> root_signature_bytes;
		uint32_t root_signature_crc = 0;
	};

	RenderingShaderContainerD3D12();
	RenderingShaderContainerD3D12(void *in_lib_d3d12);
	ShaderReflectionD3D12 get_shader_reflection_d3d12() const;
};

class RenderingShaderContainerFormatD3D12 : public RenderingShaderContainerFormat {
protected:
	void *lib_d3d12 = nullptr;

public:
	void set_lib_d3d12(void *in_lib_d3d12);
	virtual Ref<RenderingShaderContainer> create_container() const override;
	virtual ShaderLanguageVersion get_shader_language_version() const override;
	virtual ShaderSpirvVersion get_shader_spirv_version(ShaderStage in_stage) const override;
	RenderingShaderContainerFormatD3D12();
	virtual ~RenderingShaderContainerFormatD3D12();
};
