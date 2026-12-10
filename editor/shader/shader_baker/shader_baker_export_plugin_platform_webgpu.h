/**************************************************************************/
/*  shader_baker_export_plugin_platform_webgpu.h                          */

#pragma once

#include "editor/export/shader_baker/shader_baker_export_plugin.h"

#include <memory>

class ShaderBakerExportPluginPlatformWebGPU : public ShaderBakerExportPluginPlatform {
	ORBLIT_CLASS(ShaderBakerExportPluginPlatformWebGPU, ShaderBakerExportPluginPlatform);

	struct OctmapShaders;
	std::unique_ptr<OctmapShaders> octmap_shaders;

public:
	virtual RenderingShaderContainerFormat *create_shader_container_format(const Ref<EditorExportPlatform> &in_platform, const Ref<EditorExportPreset> &in_preset) override;
	virtual bool matches_driver(const String &in_driver) override;
	virtual void create_extra_shaders() override;
	virtual void free_extra_shaders() override;

	ShaderBakerExportPluginPlatformWebGPU();
	virtual ~ShaderBakerExportPluginPlatformWebGPU() override;
};
