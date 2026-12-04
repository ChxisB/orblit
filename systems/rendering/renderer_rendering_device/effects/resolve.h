/**************************************************************************/
/*  resolve.h                                                             */

#pragma once

#include "systems/rendering/renderer_rendering_device/pipeline_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/resolve.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/resolve_raster.glsl.gen.h"

namespace RendererRD {

class Resolve {
private:
	bool prefer_raster_effects;

	struct ResolvePushConstant {
		int32_t screen_size[2];
		int32_t samples;
		uint32_t pad;
	};

	enum ResolveMode {
		RESOLVE_MODE_GI,
		RESOLVE_MODE_GI_VOXEL_GI,
		RESOLVE_MODE_DEPTH,
		RESOLVE_MODE_MAX
	};

	struct ResolveShader {
		ResolvePushConstant push_constant;
		ResolveShaderRD shader;
		RID shader_version;
		RID pipelines[RESOLVE_MODE_MAX]; //3 quality levels
	} resolve;

	struct ResolveRasterShader {
		ResolvePushConstant push_constant;
		ResolveRasterShaderRD shader;
		RID shader_version;
		PipelineCacheRD pipeline;
	} resolve_raster;

public:
	Resolve(bool in_prefer_raster_effects);
	~Resolve();

	void resolve_gi(RID in_source_depth, RID in_source_normal_roughness, RID in_source_voxel_gi, RID in_dest_depth, RID in_dest_normal_roughness, RID in_dest_voxel_gi, Vector2i in_screen_size, int in_samples_arg);
	void resolve_depth(RID in_source_depth, RID in_dest_depth, Vector2i in_screen_size, int in_samples_arg);
	void resolve_depth_raster(RID in_source_rd_texture, RID in_dest_framebuffer, int in_samples_arg);
};

} // namespace RendererRD
