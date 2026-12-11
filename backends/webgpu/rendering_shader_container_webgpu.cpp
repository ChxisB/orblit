/**************************************************************************/
/*  rendering_shader_container_webgpu.cpp                               */
/**************************************************************************/

#include "rendering_shader_container_webgpu.h"

const uint32_t RenderingShaderContainerWebGPU::FORMAT_VERSION = 1;

void RenderingShaderContainerWebGPU::set_translator(Translator in_translator) {
	translator = in_translator;
}

uint32_t RenderingShaderContainerWebGPU::_format() const {
	// The four letters WGSL, read as a little endian word.
	return 0x4c534757;
}

uint32_t RenderingShaderContainerWebGPU::_format_version() const {
	return FORMAT_VERSION;
}

bool RenderingShaderContainerWebGPU::_set_code_from_spirv(const ReflectShader &in_shader) {
	RETURN_VALUE_IF_NULL_MSG(translator, false, "WebGPU shaders are baked to WGSL at export. This build has no translator.");
	const LocalVector<ReflectShaderStage> &stages = in_shader.shader_stages;
	shaders.resize(stages.size());
	for (uint32_t i = 0; i < stages.size(); i++) {
		String error;
		const String wgsl = translator(stages[i].spirv_data(), error);
		RETURN_VALUE_IF_MSG(wgsl.is_empty(), false, vformat("Cannot translate stage #%d to WGSL: %s", i, error));

		const CharString utf8 = wgsl.utf8();
		RenderingShaderContainer::Shader &shader = shaders.ptrw()[i];
		shader.shader_stage = stages[i].shader_stage;
		shader.code_decompressed_size = utf8.length();
		shader.code_compressed_bytes.resize(utf8.length());
		uint32_t compressed_size = 0;
		RETURN_VALUE_IF_MSG(!compress_code(reinterpret_cast<const uint8_t *>(utf8.get_data()), utf8.length(), shader.code_compressed_bytes.ptrw(), &compressed_size, &shader.code_compression_flags), false, vformat("Failed to compress the WGSL of stage #%d.", i));
		shader.code_compressed_bytes.resize(compressed_size);
	}
	return true;
}

String RenderingShaderContainerWebGPU::get_stage_source(RenderingDeviceCommons::ShaderStage in_stage) const {
	for (const Shader &shader : shaders) {
		if (shader.shader_stage != in_stage) {
			continue;
		}
		RETURN_VALUE_IF(shader.code_decompressed_size == 0 || shader.code_compressed_bytes.is_empty(), String());
		Vector<uint8_t> code;
		code.resize(shader.code_decompressed_size);
		RETURN_VALUE_IF(!decompress_code(shader.code_compressed_bytes.ptr(), shader.code_compressed_bytes.size(), shader.code_compression_flags, code.ptrw(), shader.code_decompressed_size), String());
		return String::utf8(reinterpret_cast<const char *>(code.ptr()), code.size());
	}
	return String();
}

Ref<RenderingShaderContainer> RenderingShaderContainerFormatWebGPU::create_container() const {
	return heap_new(RenderingShaderContainerWebGPU);
}

RenderingDeviceCommons::ShaderLanguageVersion RenderingShaderContainerFormatWebGPU::get_shader_language_version() const {
	return SHADER_LANGUAGE_VULKAN_VERSION_1_1;
}

RenderingDeviceCommons::ShaderSpirvVersion RenderingShaderContainerFormatWebGPU::get_shader_spirv_version(ShaderStage in_stage) const {
	return SHADER_SPIRV_VERSION_1_3;
}
