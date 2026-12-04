/**************************************************************************/
/*  debug_effects.h                                                       */

#pragma once

#include "systems/rendering/renderer_rendering_device/pipeline_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/motion_vectors.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/shadow_frustum.glsl.gen.h"

namespace RendererRD {

class DebugEffects {
private:
	struct {
		RenderingDevice::VertexFormatID vertex_format;
		RID vertex_buffer;
		RID vertex_array;

		RID index_buffer;
		RID index_array;

		RID lines_buffer;
		RID lines_array;
	} frustum;

	struct ShadowFrustumPushConstant {
		float mvp[16];
		float color[4];
	};

	enum ShadowFrustumPipelines {
		SFP_TRANSPARENT,
		SFP_WIREFRAME,
		SFP_MAX
	};

	struct {
		ShadowFrustumShaderRD shader;
		RID shader_version;
		PipelineCacheRD pipelines[SFP_MAX];
	} shadow_frustum;

	struct MotionVectorsPushConstant {
		float reprojection_matrix[16];
		float resolution[2];
		uint32_t force_derive_from_depth;
		uint32_t pad;
	};

	struct {
		MotionVectorsShaderRD shader;
		RID shader_version;
		PipelineCacheRD pipeline;
		MotionVectorsPushConstant push_constant;
	} motion_vectors;

	void _create_frustum_arrays();

protected:
public:
	DebugEffects();
	~DebugEffects();

	void draw_shadow_frustum(RID in_light, const Projection &in_cam_projection, const Transform3D &in_cam_transform, RID in_dest_fb, const Rect2 in_rect_arg);
	void draw_motion_vectors(RID in_velocity, RID in_depth, RID in_dest_fb, const Projection &in_current_projection, const Transform3D &in_current_transform, const Projection &in_previous_projection, const Transform3D &in_previous_transform, Size2i in_resolution);
};

} // namespace RendererRD
