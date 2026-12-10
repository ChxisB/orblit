/**************************************************************************/
/*  shader_baker_export_plugin_platform_webgpu.cpp                        */

#include "shader_baker_export_plugin_platform_webgpu.h"

#include "backends/webgpu/rendering_shader_container_webgpu.h"
#include "systems/rendering/renderer_rendering_device/effects/copy_effects.h"

// The browser has no storage texture format for the sky reflection maps, so the renderer takes the raster path. The editor's desktop renderer takes the compute path and never builds these.
struct ShaderBakerExportPluginPlatformWebGPU::OctmapShaders {
	OctmapDownsamplerRasterShaderRD downsampler;
	OctmapFilterRasterShaderRD filter;
	OctmapRoughnessRasterShaderRD roughness;
	RID downsampler_version;
	RID filter_version;
	RID roughness_version;

	OctmapShaders() {
		downsampler.initialize({ "" });
		filter.initialize(RendererRD::CopyEffects::get_octmap_filter_raster_modes());
		roughness.initialize({ "" });
		downsampler_version = downsampler.version_create();
		filter_version = filter.version_create();
		roughness_version = roughness.version_create();
	}

	// The shader objects own their versions, so a copy would free them twice.
	OctmapShaders(const OctmapShaders &) = delete;
	OctmapShaders &operator=(const OctmapShaders &) = delete;

	~OctmapShaders() {
		downsampler.version_free(downsampler_version);
		filter.version_free(filter_version);
		roughness.version_free(roughness_version);
	}
};

ShaderBakerExportPluginPlatformWebGPU::ShaderBakerExportPluginPlatformWebGPU() = default;

ShaderBakerExportPluginPlatformWebGPU::~ShaderBakerExportPluginPlatformWebGPU() = default;

RenderingShaderContainerFormat *ShaderBakerExportPluginPlatformWebGPU::create_shader_container_format(const Ref<EditorExportPlatform> &p_platform, const Ref<EditorExportPreset> &p_preset) {
	return memnew(RenderingShaderContainerFormatWebGPU);
}

bool ShaderBakerExportPluginPlatformWebGPU::matches_driver(const String &p_driver) {
	return p_driver == "webgpu";
}

void ShaderBakerExportPluginPlatformWebGPU::create_extra_shaders() {
	octmap_shaders = std::make_unique<OctmapShaders>();
}

void ShaderBakerExportPluginPlatformWebGPU::free_extra_shaders() {
	octmap_shaders.reset();
}
