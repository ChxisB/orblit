/**************************************************************************/
/*  taa.h                                                                 */

#pragma once

#include "systems/rendering/renderer_rendering_device/shaders/effects/taa_resolve.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"

namespace RendererRD {

class TAA {
public:
	TAA();
	~TAA();

	void process(Ref<RenderSceneBuffersRD> in_render_buffers, RenderingDevice::DataFormat in_format_arg, float in_z_near, float in_z_far);

private:
	struct TAAResolvePushConstant {
		float resolution_width;
		float resolution_height;
		float disocclusion_threshold;
		float variance_dynamic;
	};

	TaaResolveShaderRD taa_shader;
	RID shader_version;
	RID pipeline;

	void resolve(RID in_frame_arg, RID in_temp, RID in_depth, RID in_velocity, RID in_prev_velocity, RID in_history_arg, Size2 in_resolution, float in_z_near, float in_z_far);
};

} // namespace RendererRD
