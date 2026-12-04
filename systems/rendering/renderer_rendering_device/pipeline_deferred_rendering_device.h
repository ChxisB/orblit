/**************************************************************************/
/*  pipeline_deferred_rendering_device.h                                                */

#pragma once

#include "systems/rendering/rendering_device.h"

// Helper class for automatically deferring compilation of a pipeline to a background task.
// When attempting to retrieve the pipeline with the getter, the caller will automatically
// wait for it to be ready.

class PipelineDeferredRD {
protected:
	struct CreationParameters {
		RID shader;
		RenderingDevice::FramebufferFormatID framebuffer_format;
		RenderingDevice::VertexFormatID vertex_format;
		RenderingDevice::RenderPrimitive render_primitive;
		RenderingDevice::PipelineRasterizationState rasterization_state;
		RenderingDevice::PipelineMultisampleState multisample_state;
		RenderingDevice::PipelineDepthStencilState depth_stencil_state;
		RenderingDevice::PipelineColorBlendState blend_state;
		BitField<RenderingDevice::PipelineDynamicStateFlags> dynamic_state_flags;
		uint32_t for_render_pass;
		Vector<RenderingDevice::PipelineSpecializationConstant> specialization_constants;
		bool is_compute;
	};

	RID pipeline;
	WorkerThreadPool::TaskID task = WorkerThreadPool::INVALID_TASK_ID;

	void _create(const CreationParameters &c) {
		if (c.is_compute) {
			pipeline = RenderingDevice::get_singleton()->compute_pipeline_create(c.shader, c.specialization_constants);
		} else {
			pipeline = RenderingDevice::get_singleton()->render_pipeline_create(c.shader, c.framebuffer_format, c.vertex_format, c.render_primitive, c.rasterization_state, c.multisample_state, c.depth_stencil_state, c.blend_state, c.dynamic_state_flags, c.for_render_pass, c.specialization_constants);
		}
	}

	void _start(const CreationParameters &c) {
		free();
		task = WorkerThreadPool::get_singleton()->add_template_task(this, &PipelineDeferredRD::_create, c, true, "PipelineCompilation");
	}

	void _wait() {
		if (task != WorkerThreadPool::INVALID_TASK_ID) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(task);
			task = WorkerThreadPool::INVALID_TASK_ID;
		}
	}

public:
	PipelineDeferredRD() {
		// Default constructor.
	}

	~PipelineDeferredRD() {
#ifdef DEV_ENABLED
		RETURN_IF_MSG(pipeline.is_valid(), "'free()' must be called manually before deconstruction and before the corresponding shader is freed.");
#endif
	}

	void create_render_pipeline(RID in_shader, RenderingDevice::FramebufferFormatID in_framebuffer_format, RenderingDevice::VertexFormatID in_vertex_format, RenderingDevice::RenderPrimitive in_render_primitive, const RenderingDevice::PipelineRasterizationState &in_rasterization_state, const RenderingDevice::PipelineMultisampleState &in_multisample_state, const RenderingDevice::PipelineDepthStencilState &in_depth_stencil_state, const RenderingDevice::PipelineColorBlendState &in_blend_state, BitField<RenderingDevice::PipelineDynamicStateFlags> in_dynamic_state_flags = 0, uint32_t in_for_render_pass = 0, const Vector<RenderingDevice::PipelineSpecializationConstant> &in_specialization_constants = Vector<RenderingDevice::PipelineSpecializationConstant>()) {
		CreationParameters c;
		c.shader = in_shader;
		c.framebuffer_format = in_framebuffer_format;
		c.vertex_format = in_vertex_format;
		c.render_primitive = in_render_primitive;
		c.rasterization_state = in_rasterization_state;
		c.multisample_state = in_multisample_state;
		c.depth_stencil_state = in_depth_stencil_state;
		c.blend_state = in_blend_state;
		c.dynamic_state_flags = in_dynamic_state_flags;
		c.for_render_pass = in_for_render_pass;
		c.specialization_constants = in_specialization_constants;
		c.is_compute = false;
		_start(c);
	}

	void create_compute_pipeline(RID in_shader, const Vector<RenderingDevice::PipelineSpecializationConstant> &in_specialization_constants = Vector<RenderingDevice::PipelineSpecializationConstant>()) {
		CreationParameters c = {};
		c.shader = in_shader;
		c.specialization_constants = in_specialization_constants;
		c.is_compute = true;
		_start(c);
	}

	RID get_rid() {
		_wait();
		return pipeline;
	}

	void free() {
		_wait();

		if (pipeline.is_valid()) {
#ifdef DEV_ENABLED
			RETURN_IF_MSG(!(RenderingDevice::get_singleton()->render_pipeline_is_valid(pipeline) || RenderingDevice::get_singleton()->compute_pipeline_is_valid(pipeline)), "`free()` must be called  manually before the dependent shader is freed.");
#endif
			RenderingDevice::get_singleton()->free_rid(pipeline);
			pipeline = RID();
		}
	}
};
