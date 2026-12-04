/**************************************************************************/
/*  pipeline_cache_rendering_device.h                                                   */

#pragma once

#include "core/os/spin_lock.h"
#include "systems/rendering/rendering_device.h"

class PipelineCacheRD {
	SpinLock spin_lock;

	RID shader;

	RenderingDevice::RenderPrimitive render_primitive;
	RenderingDevice::PipelineRasterizationState rasterization_state;
	RenderingDevice::PipelineMultisampleState multisample_state;
	RenderingDevice::PipelineDepthStencilState depth_stencil_state;
	RenderingDevice::PipelineColorBlendState blend_state;
	int dynamic_state_flags = 0;
	Vector<RenderingDevice::PipelineSpecializationConstant> base_specialization_constants;

	struct Version {
		RenderingDevice::VertexFormatID vertex_id;
		RenderingDevice::FramebufferFormatID framebuffer_id;
		uint32_t render_pass;
		bool wireframe;
		uint32_t bool_specializations;
		RID pipeline;
	};

	Version *versions = nullptr;
	uint32_t version_count;

	RID _generate_version(RenderingDevice::VertexFormatID in_vertex_format_id, RenderingDevice::FramebufferFormatID in_framebuffer_format_id, bool in_wireframe, uint32_t in_render_pass, uint32_t in_bool_specializations = 0);

	void _clear();

public:
	void setup(RID in_shader, RenderingDevice::RenderPrimitive in_primitive, const RenderingDevice::PipelineRasterizationState &in_rasterization_state, RenderingDevice::PipelineMultisampleState in_multisample, const RenderingDevice::PipelineDepthStencilState &in_depth_stencil_state, const RenderingDevice::PipelineColorBlendState &in_blend_state, int in_dynamic_state_flags = 0, const Vector<RenderingDevice::PipelineSpecializationConstant> &in_base_specialization_constants = Vector<RenderingDevice::PipelineSpecializationConstant>());
	void update_specialization_constants(const Vector<RenderingDevice::PipelineSpecializationConstant> &in_base_specialization_constants);
	void update_shader(RID in_shader);

	_FORCE_INLINE_ RID get_render_pipeline(RenderingDevice::VertexFormatID in_vertex_format_id, RenderingDevice::FramebufferFormatID in_framebuffer_format_id, bool in_wireframe = false, uint32_t in_render_pass = 0, uint32_t in_bool_specializations = 0) {
#ifdef DEBUG_ENABLED
		RETURN_VALUE_IF_MSG(shader.is_null(), RID(),
				"Attempted to use an unused shader variant (shader is null),");
#endif

		spin_lock.lock();
		in_wireframe |= rasterization_state.wireframe;

		RID result;
		for (uint32_t i = 0; i < version_count; i++) {
			if (versions[i].vertex_id == in_vertex_format_id && versions[i].framebuffer_id == in_framebuffer_format_id && versions[i].wireframe == in_wireframe && versions[i].render_pass == in_render_pass && versions[i].bool_specializations == in_bool_specializations) {
				result = versions[i].pipeline;
				spin_lock.unlock();
				return result;
			}
		}
		result = _generate_version(in_vertex_format_id, in_framebuffer_format_id, in_wireframe, in_render_pass, in_bool_specializations);
		spin_lock.unlock();
		return result;
	}

	_FORCE_INLINE_ uint64_t get_vertex_input_mask() {
		RETURN_VALUE_IF(shader.is_null(), 0);
		return RenderingDevice::get_singleton()->shader_get_vertex_input_attribute_mask(shader);
	}
	void clear();
	PipelineCacheRD();
	~PipelineCacheRD();
};
