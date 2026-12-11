/**************************************************************************/
/*  rendering_shader_container_webgpu.h                                 */
/**************************************************************************/

#pragma once

#include "systems/rendering/rendering_shader_container.h"

// The container holds one WGSL module per stage. The editor writes it at export and the template reads it.
// A resource at SPIR-V (set, binding) sits in group `set` at binding `binding * 2`, and a sampler at `binding * 2 + 1`.
// A shader with push constants gets them in group 0 at RING_BINDING.
class RenderingShaderContainerWebGPU : public RenderingShaderContainer {
	ORBLIT_SOFTCLASS(RenderingShaderContainerWebGPU, RenderingShaderContainer);

public:
	static const uint32_t FORMAT_VERSION;
	static constexpr uint32_t RING_GROUP = 0;
	static constexpr uint32_t RING_BINDING = 999;
	// The GLSL entry point keeps its name through the translator.
	static constexpr const char *ENTRY_POINT = "main";

	// Turns one SPIR-V module into WGSL. On failure it returns an empty string and sets out_error_arg.
	// The translator only exists in the editor, so it hands itself in and the template never links it.
	using Translator = String (*)(const Vector<uint8_t> &in_spirv, String &out_error_arg);
	static void set_translator(Translator in_translator);

	// The WGSL source of a stage, or an empty string when the stage is missing or its code does not unpack.
	[[nodiscard]] String get_stage_source(RenderingDeviceCommons::ShaderStage in_stage) const;

protected:
	virtual uint32_t _format() const override;
	virtual uint32_t _format_version() const override;
	virtual bool _set_code_from_spirv(const ReflectShader &in_shader) override;

private:
	static inline Translator translator = nullptr;
};

class RenderingShaderContainerFormatWebGPU final : public RenderingShaderContainerFormat {
public:
	virtual Ref<RenderingShaderContainer> create_container() const override;
	virtual ShaderLanguageVersion get_shader_language_version() const override;
	virtual ShaderSpirvVersion get_shader_spirv_version(ShaderStage in_stage) const override;
};
