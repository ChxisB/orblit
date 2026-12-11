/**************************************************************************/
/*  rendering_device_driver_webgpu_pipeline.cpp                           */
/**************************************************************************/

#include "engine/backends/webgpu/rendering_device_driver_webgpu.h"

#include "backends/webgpu/webgpu_formats.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

using RDC = RenderingDeviceCommons;

namespace {

// The WebGPU stencil operation of each RDC one, in the order of RDC::StencilOperation.
constexpr WebGPU::StencilOp STENCIL_OPS[] = {
	WebGPU::StencilOp::KEEP,
	WebGPU::StencilOp::ZERO,
	WebGPU::StencilOp::REPLACE,
	WebGPU::StencilOp::INCREMENT_CLAMP,
	WebGPU::StencilOp::DECREMENT_CLAMP,
	WebGPU::StencilOp::INVERT,
	WebGPU::StencilOp::INCREMENT_WRAP,
	WebGPU::StencilOp::DECREMENT_WRAP,
};

// The WebGPU blend factor of each RDC one, in the order of RDC::BlendFactor. WebGPU has no second color output,
// so the factors that read one are left out. A constant alpha reads the constant, which is the closest it has.
constexpr WebGPU::BlendFactor BLEND_FACTORS[] = {
	WebGPU::BlendFactor::ZERO,
	WebGPU::BlendFactor::ONE,
	WebGPU::BlendFactor::SRC,
	WebGPU::BlendFactor::ONE_MINUS_SRC,
	WebGPU::BlendFactor::DST,
	WebGPU::BlendFactor::ONE_MINUS_DST,
	WebGPU::BlendFactor::SRC_ALPHA,
	WebGPU::BlendFactor::ONE_MINUS_SRC_ALPHA,
	WebGPU::BlendFactor::DST_ALPHA,
	WebGPU::BlendFactor::ONE_MINUS_DST_ALPHA,
	WebGPU::BlendFactor::CONSTANT,
	WebGPU::BlendFactor::ONE_MINUS_CONSTANT,
	WebGPU::BlendFactor::CONSTANT,
	WebGPU::BlendFactor::ONE_MINUS_CONSTANT,
	WebGPU::BlendFactor::SRC_ALPHA_SATURATED,
};

// False for the primitives WebGPU has no form of: adjacency and patches.
bool topology_from(RDC::RenderPrimitive p_primitive, WebGPU::Topology &r_topology) {
	switch (p_primitive) {
		case RDC::RENDER_PRIMITIVE_POINTS:
			r_topology = WebGPU::Topology::POINT_LIST;
			return true;
		case RDC::RENDER_PRIMITIVE_LINES:
			r_topology = WebGPU::Topology::LINE_LIST;
			return true;
		case RDC::RENDER_PRIMITIVE_LINESTRIPS:
			r_topology = WebGPU::Topology::LINE_STRIP;
			return true;
		case RDC::RENDER_PRIMITIVE_TRIANGLES:
			r_topology = WebGPU::Topology::TRIANGLE_LIST;
			return true;
		case RDC::RENDER_PRIMITIVE_TRIANGLE_STRIPS:
		case RDC::RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_RESTART_INDEX:
			r_topology = WebGPU::Topology::TRIANGLE_STRIP;
			return true;
		default:
			return false;
	}
}

bool blend_factor_from(RDC::BlendFactor p_factor, WebGPU::BlendFactor &r_factor) {
	if (static_cast<size_t>(p_factor) >= std::size(BLEND_FACTORS)) {
		return false;
	}
	r_factor = BLEND_FACTORS[p_factor];
	return true;
}

WebGPU::StencilFace stencil_face_from(const RDC::PipelineDepthStencilState::StencilOperationState &p_state) {
	WebGPU::StencilFace face;
	face.compare = static_cast<WebGPU::Compare>(p_state.compare);
	face.fail = STENCIL_OPS[p_state.fail];
	face.depth_fail = STENCIL_OPS[p_state.depth_fail];
	face.pass = STENCIL_OPS[p_state.pass];
	return face;
}

// The blend of one color output, or false for a factor WebGPU cannot read.
bool blend_from(const RDC::PipelineColorBlendState::Attachment &p_attachment, WebGPU::ColorTarget &r_target) {
	r_target.write_mask = (p_attachment.write_r ? 1 : 0) | (p_attachment.write_g ? 2 : 0) | (p_attachment.write_b ? 4 : 0) | (p_attachment.write_a ? 8 : 0);
	r_target.blend = p_attachment.enable_blend;
	if (!p_attachment.enable_blend) {
		return true;
	}
	r_target.color.op = static_cast<WebGPU::BlendOp>(p_attachment.color_blend_op);
	r_target.alpha.op = static_cast<WebGPU::BlendOp>(p_attachment.alpha_blend_op);
	return blend_factor_from(p_attachment.src_color_blend_factor, r_target.color.src) && blend_factor_from(p_attachment.dst_color_blend_factor, r_target.color.dst) && blend_factor_from(p_attachment.src_alpha_blend_factor, r_target.alpha.src) && blend_factor_from(p_attachment.dst_alpha_blend_factor, r_target.alpha.dst);
}

// False for a primitive WebGPU has no form of.
bool fixed_function_state(RDC::RenderPrimitive p_primitive, const RDC::PipelineRasterizationState &p_rasterization, const RDC::PipelineMultisampleState &p_multisample, WebGPU::RenderPipelineDesc &r_desc) {
	if (!topology_from(p_primitive, r_desc.topology)) {
		return false;
	}
	r_desc.front_face = p_rasterization.front_face == RDC::POLYGON_FRONT_FACE_CLOCKWISE ? WebGPU::FrontFace::CW : WebGPU::FrontFace::CCW;
	r_desc.cull_mode = static_cast<WebGPU::CullMode>(p_rasterization.cull_mode);
	r_desc.samples = 1u << p_multisample.sample_count;
	// WebGPU rejects alpha to coverage on a single sample target.
	r_desc.alpha_to_coverage = p_multisample.enable_alpha_to_coverage && r_desc.samples > 1;
	return true;
}

// A stage may only set a constant its own module declares, so a constant goes to the stages that have it.
std::vector<WebGPU::PipelineConstant> stage_constants(const std::vector<uint32_t> &p_ids, VectorView<RDC::PipelineSpecializationConstant> p_values) {
	std::vector<WebGPU::PipelineConstant> constants;
	for (uint32_t i = 0; i < p_values.size(); i++) {
		const RDC::PipelineSpecializationConstant &value = p_values[i];
		if (std::find(p_ids.begin(), p_ids.end(), value.constant_id) == p_ids.end()) {
			continue;
		}
		WebGPU::PipelineConstant constant;
		constant.id = value.constant_id;
		switch (value.type) {
			case RDC::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_BOOL:
				constant.bits = value.bool_value ? 1 : 0;
				break;
			case RDC::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_INT:
				constant.bits = value.int_value;
				break;
			case RDC::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_FLOAT:
				constant.is_float = true;
				std::memcpy(&constant.bits, &value.float_value, sizeof(float));
				break;
		}
		constants.push_back(constant);
	}
	return constants;
}

} //namespace

RDD::RenderPassID RenderingDeviceDriverWebGPU::render_pass_create(VectorView<Attachment> p_attachments, VectorView<Subpass> p_subpasses, VectorView<SubpassDependency> p_subpass_dependencies, uint32_t p_view_count, AttachmentReference p_fragment_density_map_attachment) {
	ERR_FAIL_COND_V_MSG(p_view_count > 1, RenderPassID(), "WebGPU has no multiview.");
	ERR_FAIL_COND_V_MSG(p_fragment_density_map_attachment.attachment != AttachmentReference::UNUSED, RenderPassID(), "WebGPU has no fragment density map.");
	RenderPassInfo *info = render_passes.alloc();
	for (uint32_t i = 0; i < p_attachments.size(); i++) {
		WebGPU::Format format = WebGPU::Format::RGBA8_UNORM;
		if (!WebGPU::texture_format_from_data(p_attachments[i].format, format)) {
			render_passes.free(info);
			ERR_FAIL_V_MSG(RenderPassID(), vformat("Attachment %d has no WebGPU texture format.", i));
		}
		info->attachments.push_back(p_attachments[i]);
		info->formats.push_back(format);
	}
	for (uint32_t i = 0; i < p_subpasses.size(); i++) {
		RenderSubpassInfo subpass;
		for (const AttachmentReference &color : p_subpasses[i].color_references) {
			subpass.colors.push_back(color.attachment);
		}
		for (const AttachmentReference &resolve : p_subpasses[i].resolve_references) {
			subpass.resolves.push_back(resolve.attachment);
		}
		for (const AttachmentReference &input : p_subpasses[i].input_references) {
			subpass.inputs.push_back(input.attachment);
		}
		subpass.depth = p_subpasses[i].depth_stencil_reference.attachment;
		subpass.depth_read_only = p_subpasses[i].depth_stencil_reference.layout == TEXTURE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
		info->subpasses.push_back(std::move(subpass));
	}
	return RenderPassID(info);
}

void RenderingDeviceDriverWebGPU::render_pass_free(RenderPassID p_render_pass) {
	render_passes.free(reinterpret_cast<RenderPassInfo *>(p_render_pass.id));
}

RDD::FramebufferID RenderingDeviceDriverWebGPU::framebuffer_create(RenderPassID p_render_pass, VectorView<TextureID> p_attachments, uint32_t p_width, uint32_t p_height) {
	const RenderPassInfo *pass = reinterpret_cast<const RenderPassInfo *>(p_render_pass.id);
	ERR_FAIL_COND_V_MSG(p_attachments.size() != pass->attachments.size(), FramebufferID(), "The framebuffer has a texture for each attachment of its render pass.");
	FramebufferInfo *info = framebuffers.alloc();
	info->render_pass = pass;
	for (uint32_t i = 0; i < p_attachments.size(); i++) {
		info->attachments.push_back(reinterpret_cast<const TextureInfo *>(p_attachments[i].id));
	}
	info->width = p_width;
	info->height = p_height;
	return FramebufferID(info);
}

void RenderingDeviceDriverWebGPU::framebuffer_free(FramebufferID p_framebuffer) {
	framebuffers.free(reinterpret_cast<FramebufferInfo *>(p_framebuffer.id));
}

std::optional<std::vector<WebGPU::ColorTarget>> RenderingDeviceDriverWebGPU::_color_targets(const RenderPassInfo &p_pass, const RenderSubpassInfo &p_subpass, VectorView<int32_t> p_slots, const PipelineColorBlendState &p_blend) const {
	ERR_FAIL_COND_V(p_slots.size() > p_subpass.colors.size() || p_slots.size() > p_blend.attachments.size(), std::nullopt);
	std::vector<WebGPU::ColorTarget> targets(p_slots.size());
	for (uint32_t i = 0; i < p_slots.size(); i++) {
		// A hole lets the fragment shader skip an output.
		if (p_slots[i] == ATTACHMENT_UNUSED) {
			targets[i].present = false;
			continue;
		}
		targets[i].format = p_pass.formats[p_subpass.colors[i]];
		ERR_FAIL_COND_V_MSG(!blend_from(p_blend.attachments[i], targets[i]), std::nullopt, vformat("Color output %d blends with a factor WebGPU does not have.", i));
	}
	return targets;
}

bool RenderingDeviceDriverWebGPU::_depth_stencil_state(const RenderPassInfo &p_pass, const RenderSubpassInfo &p_subpass, const PipelineRasterizationState &p_rasterization, const PipelineDepthStencilState &p_depth_stencil, WebGPU::DepthStencilState &r_state) const {
	if (p_subpass.depth == AttachmentReference::UNUSED) {
		return false;
	}
	r_state.format = p_pass.formats[p_subpass.depth];
	// Depth writes are off when the test is, as they are in Vulkan.
	r_state.depth_write = p_depth_stencil.enable_depth_test && p_depth_stencil.enable_depth_write;
	r_state.depth_compare = p_depth_stencil.enable_depth_test ? static_cast<WebGPU::Compare>(p_depth_stencil.depth_compare_operator) : WebGPU::Compare::ALWAYS;
	if (p_depth_stencil.enable_stencil && WebGPU::format_has_stencil(r_state.format)) {
		r_state.front = stencil_face_from(p_depth_stencil.front_op);
		r_state.back = stencil_face_from(p_depth_stencil.back_op);
		// WebGPU has one mask pair for both faces.
		r_state.stencil_read_mask = p_depth_stencil.front_op.compare_mask;
		r_state.stencil_write_mask = p_depth_stencil.front_op.write_mask;
	} else {
		r_state.stencil_write_mask = 0;
	}
	if (p_rasterization.depth_bias_enabled) {
		r_state.bias = static_cast<int32_t>(p_rasterization.depth_bias_constant_factor);
		r_state.bias_slope = p_rasterization.depth_bias_slope_factor;
		r_state.bias_clamp = p_rasterization.depth_bias_clamp;
	}
	return true;
}

void RenderingDeviceDriverWebGPU::_bake_pass_state(PipelineInfo &r_info, const PipelineColorBlendState &p_blend, const PipelineDepthStencilState &p_depth_stencil, BitField<PipelineDynamicStateFlags> p_dynamic_state) const {
	r_info.bakes_blend_constant = !p_dynamic_state.has_flag(DYNAMIC_STATE_BLEND_CONSTANTS);
	r_info.blend_constant[0] = p_blend.blend_constant.r;
	r_info.blend_constant[1] = p_blend.blend_constant.g;
	r_info.blend_constant[2] = p_blend.blend_constant.b;
	r_info.blend_constant[3] = p_blend.blend_constant.a;
	r_info.bakes_stencil_reference = p_depth_stencil.enable_stencil && !p_dynamic_state.has_flag(DYNAMIC_STATE_STENCIL_REFERENCE);
	r_info.stencil_reference = p_depth_stencil.front_op.reference;
}

RDD::PipelineID RenderingDeviceDriverWebGPU::render_pipeline_create(ShaderID p_shader, VertexFormatID p_vertex_format, RenderPrimitive p_render_primitive, PipelineRasterizationState p_rasterization_state, PipelineMultisampleState p_multisample_state, PipelineDepthStencilState p_depth_stencil_state, PipelineColorBlendState p_blend_state, VectorView<int32_t> p_color_attachments, BitField<PipelineDynamicStateFlags> p_dynamic_state, RenderPassID p_render_pass, uint32_t p_render_subpass, VectorView<PipelineSpecializationConstant> p_specialization_constants) {
	const ShaderInfo *shader = reinterpret_cast<const ShaderInfo *>(p_shader.id);
	const RenderPassInfo *pass = reinterpret_cast<const RenderPassInfo *>(p_render_pass.id);
	ERR_FAIL_INDEX_V(p_render_subpass, pass->subpasses.size(), PipelineID());
	const ShaderStageInfo &vertex = shader->stages[VERTEX_STAGE];
	const ShaderStageInfo &fragment = shader->stages[FRAGMENT_STAGE];
	ERR_FAIL_COND_V_MSG(!vertex.module.is_valid(), PipelineID(), "The shader has no vertex stage.");

	WebGPU::RenderPipelineDesc desc;
	desc.layout = shader->pipeline_layout.get();
	desc.vertex_module = vertex.module.get();
	desc.fragment_module = fragment.module.get();
	desc.vertex_entry = RenderingShaderContainerWebGPU::ENTRY_POINT;
	desc.fragment_entry = RenderingShaderContainerWebGPU::ENTRY_POINT;
	ERR_FAIL_COND_V_MSG(!fixed_function_state(p_render_primitive, p_rasterization_state, p_multisample_state, desc), PipelineID(), "WebGPU draws no adjacency or patch primitives.");
	desc.has_depth_stencil = _depth_stencil_state(*pass, pass->subpasses[p_render_subpass], p_rasterization_state, p_depth_stencil_state, desc.depth_stencil);
	std::optional<std::vector<WebGPU::ColorTarget>> targets = _color_targets(*pass, pass->subpasses[p_render_subpass], p_color_attachments, p_blend_state);
	ERR_FAIL_COND_V(!targets, PipelineID());
	desc.colors = std::move(*targets);
	if (p_vertex_format.id != 0) {
		desc.vertex_buffers = reinterpret_cast<const VertexFormatInfo *>(p_vertex_format.id)->layouts;
	}
	desc.vertex_constants = stage_constants(vertex.override_ids, p_specialization_constants);
	desc.fragment_constants = stage_constants(fragment.override_ids, p_specialization_constants);

	const std::vector<uint32_t> words = WebGPU::render_pipeline_words(desc);
	PipelineInfo *info = pipelines.alloc();
	info->render = WebGPU::render_pipeline_create(words.data(), static_cast<int>(words.size()));
	if (!info->render.is_valid()) {
		pipelines.free(info);
		ERR_FAIL_V_MSG(PipelineID(), "The browser made no render pipeline.");
	}
	if (desc.topology == WebGPU::Topology::LINE_STRIP || desc.topology == WebGPU::Topology::TRIANGLE_STRIP) {
		// The index format a strip is drawn with is part of the pipeline, and only the draw knows it.
		for (const auto &variant : { std::make_pair(1u, &info->strip16), std::make_pair(2u, &info->strip32) }) {
			desc.strip_index_format = variant.first;
			const std::vector<uint32_t> strip_words = WebGPU::render_pipeline_words(desc);
			*variant.second = WebGPU::render_pipeline_create(strip_words.data(), static_cast<int>(strip_words.size()));
		}
	}
	info->shader = shader;
	_bake_pass_state(*info, p_blend_state, p_depth_stencil_state, p_dynamic_state);
	return PipelineID(info);
}

RDD::PipelineID RenderingDeviceDriverWebGPU::compute_pipeline_create(ShaderID p_shader, VectorView<PipelineSpecializationConstant> p_specialization_constants) {
	const ShaderInfo *shader = reinterpret_cast<const ShaderInfo *>(p_shader.id);
	const ShaderStageInfo &stage = shader->stages[COMPUTE_STAGE];
	ERR_FAIL_COND_V_MSG(!stage.module.is_valid(), PipelineID(), "The shader has no compute stage.");
	const std::vector<uint32_t> constants = WebGPU::constant_words(stage_constants(stage.override_ids, p_specialization_constants));
	PipelineInfo *info = pipelines.alloc();
	info->compute = WebGPU::compute_pipeline_create(shader->pipeline_layout, stage.module, RenderingShaderContainerWebGPU::ENTRY_POINT, constants.data());
	if (!info->compute.is_valid()) {
		pipelines.free(info);
		ERR_FAIL_V_MSG(PipelineID(), "The browser made no compute pipeline.");
	}
	info->shader = shader;
	return PipelineID(info);
}

void RenderingDeviceDriverWebGPU::pipeline_free(PipelineID p_pipeline) {
	pipelines.free(reinterpret_cast<PipelineInfo *>(p_pipeline.id));
}
