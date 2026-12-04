/**************************************************************************/
/*  pipeline_cache_rendering_device.cpp                                                 */

#include "pipeline_cache_rendering_device.h"

#include "core/os/memory.h"

RID PipelineCacheRD::_generate_version(RenderingDevice::VertexFormatID in_vertex_format_id, RenderingDevice::FramebufferFormatID in_framebuffer_format_id, bool in_wireframe, uint32_t in_render_pass, uint32_t in_bool_specializations) {
	RenderingDevice::PipelineMultisampleState multisample_state_version = multisample_state;
	multisample_state_version.sample_count = RenderingDevice::get_singleton()->framebuffer_format_get_texture_samples(in_framebuffer_format_id, in_render_pass);

	bool wireframe = in_wireframe;

	RenderingDevice::PipelineRasterizationState raster_state_version = rasterization_state;
	raster_state_version.wireframe = wireframe;

	Vector<RenderingDevice::PipelineSpecializationConstant> specialization_constants = base_specialization_constants;

	uint32_t bool_index = 0;
	uint32_t bool_specializations = in_bool_specializations;
	while (bool_specializations) {
		RenderingDevice::PipelineSpecializationConstant sc;
		sc.bool_value = bool(bool_specializations & (1 << bool_index));
		sc.constant_id = bool_index;
		sc.type = RenderingDevice::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_BOOL;
		specialization_constants.push_back(sc);
		bool_specializations &= ~(1 << bool_index);
		bool_index++;
	}

	RID pipeline = RenderingDevice::get_singleton()->render_pipeline_create(shader, in_framebuffer_format_id, in_vertex_format_id, render_primitive, raster_state_version, multisample_state_version, depth_stencil_state, blend_state, dynamic_state_flags, in_render_pass, specialization_constants);
	RETURN_VALUE_IF(pipeline.is_null(), RID());
	versions = static_cast<Version *>(heap_realloc(versions, sizeof(Version) * (version_count + 1)));
	versions[version_count].framebuffer_id = in_framebuffer_format_id;
	versions[version_count].vertex_id = in_vertex_format_id;
	versions[version_count].wireframe = wireframe;
	versions[version_count].pipeline = pipeline;
	versions[version_count].render_pass = in_render_pass;
	versions[version_count].bool_specializations = in_bool_specializations;
	version_count++;
	return pipeline;
}

void PipelineCacheRD::_clear() {
	// TODO: Clear should probably recompile all the variants already compiled instead to avoid stalls? Needs discussion.
	if (versions) {
		for (uint32_t i = 0; i < version_count; i++) {
			//shader may be gone, so this may not be valid
			if (RenderingDevice::get_singleton()->render_pipeline_is_valid(versions[i].pipeline)) {
				RenderingDevice::get_singleton()->free_rid(versions[i].pipeline);
			}
		}
		version_count = 0;
		heap_free(versions);
		versions = nullptr;
	}
}

void PipelineCacheRD::setup(RID in_shader, RenderingDevice::RenderPrimitive in_primitive, const RenderingDevice::PipelineRasterizationState &in_rasterization_state, RenderingDevice::PipelineMultisampleState in_multisample, const RenderingDevice::PipelineDepthStencilState &in_depth_stencil_state, const RenderingDevice::PipelineColorBlendState &in_blend_state, int in_dynamic_state_flags, const Vector<RenderingDevice::PipelineSpecializationConstant> &in_base_specialization_constants) {
	RETURN_IF(in_shader.is_null());
	_clear();
	shader = in_shader;
	render_primitive = in_primitive;
	rasterization_state = in_rasterization_state;
	multisample_state = in_multisample;
	depth_stencil_state = in_depth_stencil_state;
	blend_state = in_blend_state;
	dynamic_state_flags = in_dynamic_state_flags;
	base_specialization_constants = in_base_specialization_constants;
}
void PipelineCacheRD::update_specialization_constants(const Vector<RenderingDevice::PipelineSpecializationConstant> &in_base_specialization_constants) {
	base_specialization_constants = in_base_specialization_constants;
	_clear();
}

void PipelineCacheRD::update_shader(RID in_shader) {
	RETURN_IF(in_shader.is_null());
	_clear();
	setup(in_shader, render_primitive, rasterization_state, multisample_state, depth_stencil_state, blend_state, dynamic_state_flags);
}

void PipelineCacheRD::clear() {
	_clear();
	shader = RID(); //clear shader
}

PipelineCacheRD::PipelineCacheRD() {
	version_count = 0;
	versions = nullptr;
}

PipelineCacheRD::~PipelineCacheRD() {
	_clear();
}
