/**************************************************************************/
/*  wgsl_translator_register.cpp                                          */

#include "wgsl_translator_register.h"

#include "spirv_to_wgsl.h"

#include "backends/webgpu/rendering_shader_container_webgpu.h"

// The shader baker calls this from worker threads. The translator keeps no state between calls.
static String translate_for_container(const Vector<uint8_t> &p_spirv, String &r_error) {
	WgslOptions options;
	options.push_constant_group = RenderingShaderContainerWebGPU::RING_GROUP;
	options.push_constant_binding = RenderingShaderContainerWebGPU::RING_BINDING;
	const WgslResult result = spirv_to_wgsl(p_spirv, options);
	r_error = result.error;
	return result.ok() ? result.code : String();
}

void initialize_wgsl_translator_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	RenderingShaderContainerWebGPU::set_translator(translate_for_container);
}

void uninitialize_wgsl_translator_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	RenderingShaderContainerWebGPU::set_translator(nullptr);
}
