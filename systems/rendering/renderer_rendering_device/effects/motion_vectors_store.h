/**************************************************************************/
/*  motion_vectors_store.h                                                */

#pragma once

#include "systems/rendering/renderer_rendering_device/shaders/effects/motion_vectors_store.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"

namespace RendererRD {
class MotionVectorsStore {
	struct PushConstant {
		float reprojection_matrix[16];
		float resolution[2];
		uint32_t pad[2];
	};

	MotionVectorsStoreShaderRD motion_shader;
	RID shader_version;
	RID pipeline;

public:
	MotionVectorsStore();
	~MotionVectorsStore();

	void process(Ref<RenderSceneBuffersRD> in_render_buffers,
			const Projection &in_current_projection, const Transform3D &in_current_transform,
			const Projection &in_previous_projection, const Transform3D &in_previous_transform);
};
} //namespace RendererRD
