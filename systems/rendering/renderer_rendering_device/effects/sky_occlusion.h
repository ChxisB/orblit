/**************************************************************************/
/*  sky_occlusion.h                                                       */
/**************************************************************************/

#pragma once

#include "systems/rendering/renderer_rendering_device/pipeline_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/sky_occlusion.glsl.gen.h"

namespace RendererRD {

// Writes into a half size depth buffer where the world covers the sky, so that
// the sky's half size pass shades only what can be seen. Clouds march for every
// pixel they are asked for, hidden or not.
class SkyOcclusion final {
	enum Mode {
		MODE_PLAIN,
		MODE_MULTISAMPLED,
		MODE_MAX
	};

	struct PushConstant {
		float scale[2];
		int32_t size[2];
	};

	SkyOcclusionShaderRD shader;
	RID shader_version;
	PipelineCacheRD pipelines[MODE_MAX];

public:
	// Draws into `in_list`, whose framebuffer has a depth buffer of `in_half_size`.
	// `in_scene_depth` is the world's depth at full size.
	void draw(RenderingDevice::DrawListID in_list, RID in_framebuffer, RID in_scene_depth, const Size2i &in_half_size);

	SkyOcclusion();
	~SkyOcclusion();
	// It frees its shader once, so it is neither copied nor moved.
	SkyOcclusion(const SkyOcclusion &) = delete;
	SkyOcclusion &operator=(const SkyOcclusion &) = delete;
};

} // namespace RendererRD
