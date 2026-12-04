/**************************************************************************/
/*  shader_baker_export_plugin_platform_vulkan.cpp                        */

#include "shader_baker_export_plugin_platform_vulkan.h"

#include "backends/vulkan/rendering_shader_container_vulkan.h"

RenderingShaderContainerFormat *ShaderBakerExportPluginPlatformVulkan::create_shader_container_format(const Ref<EditorExportPlatform> &in_platform, const Ref<EditorExportPreset> &in_preset) {
	return heap_new(RenderingShaderContainerFormatVulkan);
}

bool ShaderBakerExportPluginPlatformVulkan::matches_driver(const String &in_driver) {
	return in_driver == "vulkan";
}
