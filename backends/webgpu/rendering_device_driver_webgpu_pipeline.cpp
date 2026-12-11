/**************************************************************************/
/*  rendering_device_driver_webgpu_pipeline.cpp                           */
/**************************************************************************/

#include "backends/webgpu/rendering_device_driver_webgpu.h"
#include "backends/webgpu/webgpu_formats.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

namespace {

// The WebGPU stencil operation of each RenderingDeviceCommons one, in the order of RenderingDeviceCommons::StencilOperation.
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

// The WebGPU blend factor of each RenderingDeviceCommons one, in the order of RenderingDeviceCommons::BlendFactor. WebGPU has no second color output,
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
bool topology_from(RenderingDeviceCommons::RenderPrimitive in_primitive, WebGPU::Topology &out_topology) {
	switch (in_primitive) {
		case RenderingDeviceCommons::RENDER_PRIMITIVE_POINTS:
			out_topology = WebGPU::Topology::POINT_LIST;
			return true;
		case RenderingDeviceCommons::RENDER_PRIMITIVE_LINES:
			out_topology = WebGPU::Topology::LINE_LIST;
			return true;
		case RenderingDeviceCommons::RENDER_PRIMITIVE_LINESTRIPS:
			out_topology = WebGPU::Topology::LINE_STRIP;
			return true;
		case RenderingDeviceCommons::RENDER_PRIMITIVE_TRIANGLES:
			out_topology = WebGPU::Topology::TRIANGLE_LIST;
			return true;
		case RenderingDeviceCommons::RENDER_PRIMITIVE_TRIANGLE_STRIPS:
		case RenderingDeviceCommons::RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_RESTART_INDEX:
			out_topology = WebGPU::Topology::TRIANGLE_STRIP;
			return true;
		default:
			return false;
	}
}

bool blend_factor_from(RenderingDeviceCommons::BlendFactor in_factor, WebGPU::BlendFactor &out_factor) {
	if (static_cast<size_t>(in_factor) >= std::size(BLEND_FACTORS)) {
		return false;
	}
	out_factor = BLEND_FACTORS[in_factor];
	return true;
}

WebGPU::StencilFace stencil_face_from(const RenderingDeviceCommons::PipelineDepthStencilState::StencilOperationState &in_state_arg) {
	WebGPU::StencilFace face;
	face.compare = static_cast<WebGPU::Compare>(in_state_arg.compare);
	face.fail = STENCIL_OPS[in_state_arg.fail];
	face.depth_fail = STENCIL_OPS[in_state_arg.depth_fail];
	face.pass = STENCIL_OPS[in_state_arg.pass];
	return face;
}

// The blend of one color output, or false for a factor WebGPU cannot read.
bool blend_from(const RenderingDeviceCommons::PipelineColorBlendState::Attachment &in_attachment, WebGPU::ColorTarget &out_target) {
	out_target.write_mask = (in_attachment.write_r ? 1 : 0) | (in_attachment.write_g ? 2 : 0) | (in_attachment.write_b ? 4 : 0) | (in_attachment.write_a ? 8 : 0);
	out_target.blend = in_attachment.enable_blend;
	if (!in_attachment.enable_blend) {
		return true;
	}
	out_target.color.op = static_cast<WebGPU::BlendOp>(in_attachment.color_blend_op);
	out_target.alpha.op = static_cast<WebGPU::BlendOp>(in_attachment.alpha_blend_op);
	return blend_factor_from(in_attachment.src_color_blend_factor, out_target.color.src) && blend_factor_from(in_attachment.dst_color_blend_factor, out_target.color.dst) && blend_factor_from(in_attachment.src_alpha_blend_factor, out_target.alpha.src) && blend_factor_from(in_attachment.dst_alpha_blend_factor, out_target.alpha.dst);
}

// False for a primitive WebGPU has no form of.
bool fixed_function_state(RenderingDeviceCommons::RenderPrimitive in_primitive, const RenderingDeviceCommons::PipelineRasterizationState &in_rasterization, const RenderingDeviceCommons::PipelineMultisampleState &in_multisample, WebGPU::RenderPipelineDesc &out_desc_arg) {
	if (!topology_from(in_primitive, out_desc_arg.topology)) {
		return false;
	}
	out_desc_arg.front_face = in_rasterization.front_face == RenderingDeviceCommons::POLYGON_FRONT_FACE_CLOCKWISE ? WebGPU::FrontFace::CW : WebGPU::FrontFace::CCW;
	out_desc_arg.cull_mode = static_cast<WebGPU::CullMode>(in_rasterization.cull_mode);
	out_desc_arg.samples = 1u << in_multisample.sample_count;
	// WebGPU rejects alpha to coverage on a single sample target.
	out_desc_arg.alpha_to_coverage = in_multisample.enable_alpha_to_coverage && out_desc_arg.samples > 1;
	return true;
}

// A stage may only set a constant its own module declares, so a constant goes to the stages that have it.
std::vector<WebGPU::PipelineConstant> stage_constants(const std::vector<uint32_t> &in_ids, VectorView<RenderingDeviceCommons::PipelineSpecializationConstant> in_values_arg) {
	std::vector<WebGPU::PipelineConstant> constants;
	for (uint32_t i = 0; i < in_values_arg.size(); i++) {
		const RenderingDeviceCommons::PipelineSpecializationConstant &value = in_values_arg[i];
		if (std::find(in_ids.begin(), in_ids.end(), value.constant_id) == in_ids.end()) {
			continue;
		}
		WebGPU::PipelineConstant constant;
		constant.id = value.constant_id;
		switch (value.type) {
			case RenderingDeviceCommons::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_BOOL:
				constant.bits = value.bool_value ? 1 : 0;
				break;
			case RenderingDeviceCommons::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_INT:
				constant.bits = value.int_value;
				break;
			case RenderingDeviceCommons::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_FLOAT:
				constant.is_float = true;
				std::memcpy(&constant.bits, &value.float_value, sizeof(float));
				break;
		}
		constants.push_back(constant);
	}
	return constants;
}

} //namespace

RenderingDeviceDriver::RenderPassID RenderingDeviceDriverWebGPU::render_pass_create(VectorView<Attachment> in_attachments, VectorView<Subpass> in_subpasses, VectorView<SubpassDependency> in_subpass_dependencies, uint32_t in_view_count, AttachmentReference in_fragment_density_map_attachment) {
	RETURN_VALUE_IF_MSG(in_view_count > 1, RenderPassID(), "WebGPU has no multiview.");
	RETURN_VALUE_IF_MSG(in_fragment_density_map_attachment.attachment != AttachmentReference::UNUSED, RenderPassID(), "WebGPU has no fragment density map.");
	RenderPassInfo *info = render_passes.alloc();
	for (uint32_t i = 0; i < in_attachments.size(); i++) {
		WebGPU::Format format = WebGPU::Format::RGBA8_UNORM;
		if (!WebGPU::texture_format_from_data(in_attachments[i].format, format)) {
			render_passes.free(info);
			RETURN_VALUE_AFTER_ERROR_MSG(RenderPassID(), vformat("Attachment %d has no WebGPU texture format.", i));
		}
		info->attachments.push_back(in_attachments[i]);
		info->formats.push_back(format);
	}
	for (uint32_t i = 0; i < in_subpasses.size(); i++) {
		RenderSubpassInfo subpass;
		for (const AttachmentReference &color : in_subpasses[i].color_references) {
			subpass.colors.push_back(color.attachment);
		}
		for (const AttachmentReference &resolve : in_subpasses[i].resolve_references) {
			subpass.resolves.push_back(resolve.attachment);
		}
		for (const AttachmentReference &input : in_subpasses[i].input_references) {
			subpass.inputs.push_back(input.attachment);
		}
		subpass.depth = in_subpasses[i].depth_stencil_reference.attachment;
		subpass.depth_read_only = in_subpasses[i].depth_stencil_reference.layout == TEXTURE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
		info->subpasses.push_back(std::move(subpass));
	}
	return RenderPassID(info);
}

void RenderingDeviceDriverWebGPU::render_pass_free(RenderPassID in_render_pass) {
	render_passes.free(reinterpret_cast<RenderPassInfo *>(in_render_pass.id));
}

RenderingDeviceDriver::FramebufferID RenderingDeviceDriverWebGPU::framebuffer_create(RenderPassID in_render_pass, VectorView<TextureID> in_attachments, uint32_t in_width_arg, uint32_t in_height_arg) {
	const RenderPassInfo *pass = reinterpret_cast<const RenderPassInfo *>(in_render_pass.id);
	RETURN_VALUE_IF_MSG(in_attachments.size() != pass->attachments.size(), FramebufferID(), "The framebuffer has a texture for each attachment of its render pass.");
	FramebufferInfo *info = framebuffers.alloc();
	info->render_pass = pass;
	for (uint32_t i = 0; i < in_attachments.size(); i++) {
		info->attachments.push_back(reinterpret_cast<const TextureInfo *>(in_attachments[i].id));
	}
	info->width = in_width_arg;
	info->height = in_height_arg;
	return FramebufferID(info);
}

void RenderingDeviceDriverWebGPU::framebuffer_free(FramebufferID in_framebuffer) {
	framebuffers.free(reinterpret_cast<FramebufferInfo *>(in_framebuffer.id));
}

std::optional<std::vector<WebGPU::ColorTarget>> RenderingDeviceDriverWebGPU::_color_targets(const RenderPassInfo &in_pass, const RenderSubpassInfo &in_subpass, VectorView<int32_t> in_slots, const PipelineColorBlendState &in_blend) const {
	RETURN_VALUE_IF(in_slots.size() > in_subpass.colors.size() || in_slots.size() > in_blend.attachments.size(), std::nullopt);
	std::vector<WebGPU::ColorTarget> targets(in_slots.size());
	for (uint32_t i = 0; i < in_slots.size(); i++) {
		// A hole lets the fragment shader skip an output.
		if (in_slots[i] == ATTACHMENT_UNUSED) {
			targets[i].present = false;
			continue;
		}
		targets[i].format = in_pass.formats[in_subpass.colors[i]];
		RETURN_VALUE_IF_MSG(!blend_from(in_blend.attachments[i], targets[i]), std::nullopt, vformat("Color output %d blends with a factor WebGPU does not have.", i));
	}
	return targets;
}

bool RenderingDeviceDriverWebGPU::_depth_stencil_state(const RenderPassInfo &in_pass, const RenderSubpassInfo &in_subpass, const PipelineRasterizationState &in_rasterization, const PipelineDepthStencilState &in_depth_stencil, WebGPU::DepthStencilState &out_state_arg) const {
	if (in_subpass.depth == AttachmentReference::UNUSED) {
		return false;
	}
	out_state_arg.format = in_pass.formats[in_subpass.depth];
	// Depth writes are off when the test is, as they are in Vulkan.
	out_state_arg.depth_write = in_depth_stencil.enable_depth_test && in_depth_stencil.enable_depth_write;
	out_state_arg.depth_compare = in_depth_stencil.enable_depth_test ? static_cast<WebGPU::Compare>(in_depth_stencil.depth_compare_operator) : WebGPU::Compare::ALWAYS;
	if (in_depth_stencil.enable_stencil && WebGPU::format_has_stencil(out_state_arg.format)) {
		out_state_arg.front = stencil_face_from(in_depth_stencil.front_op);
		out_state_arg.back = stencil_face_from(in_depth_stencil.back_op);
		// WebGPU has one mask pair for both faces.
		out_state_arg.stencil_read_mask = in_depth_stencil.front_op.compare_mask;
		out_state_arg.stencil_write_mask = in_depth_stencil.front_op.write_mask;
	} else {
		out_state_arg.stencil_write_mask = 0;
	}
	if (in_rasterization.depth_bias_enabled) {
		out_state_arg.bias = static_cast<int32_t>(in_rasterization.depth_bias_constant_factor);
		out_state_arg.bias_slope = in_rasterization.depth_bias_slope_factor;
		out_state_arg.bias_clamp = in_rasterization.depth_bias_clamp;
	}
	return true;
}

void RenderingDeviceDriverWebGPU::_bake_pass_state(PipelineInfo &out_info_arg, const PipelineColorBlendState &in_blend, const PipelineDepthStencilState &in_depth_stencil, BitField<PipelineDynamicStateFlags> in_dynamic_state) const {
	out_info_arg.bakes_blend_constant = !in_dynamic_state.has_flag(DYNAMIC_STATE_BLEND_CONSTANTS);
	out_info_arg.blend_constant[0] = in_blend.blend_constant.r;
	out_info_arg.blend_constant[1] = in_blend.blend_constant.g;
	out_info_arg.blend_constant[2] = in_blend.blend_constant.b;
	out_info_arg.blend_constant[3] = in_blend.blend_constant.a;
	out_info_arg.bakes_stencil_reference = in_depth_stencil.enable_stencil && !in_dynamic_state.has_flag(DYNAMIC_STATE_STENCIL_REFERENCE);
	out_info_arg.stencil_reference = in_depth_stencil.front_op.reference;
}

RenderingDeviceDriver::PipelineID RenderingDeviceDriverWebGPU::render_pipeline_create(ShaderID in_shader, VertexFormatID in_vertex_format, RenderPrimitive in_render_primitive, PipelineRasterizationState in_rasterization_state, PipelineMultisampleState in_multisample_state, PipelineDepthStencilState in_depth_stencil_state, PipelineColorBlendState in_blend_state, VectorView<int32_t> in_color_attachments, BitField<PipelineDynamicStateFlags> in_dynamic_state, RenderPassID in_render_pass, uint32_t in_render_subpass, VectorView<PipelineSpecializationConstant> in_specialization_constants) {
	const ShaderInfo *shader = reinterpret_cast<const ShaderInfo *>(in_shader.id);
	const RenderPassInfo *pass = reinterpret_cast<const RenderPassInfo *>(in_render_pass.id);
	RETURN_VALUE_IF_BAD_INDEX(in_render_subpass, pass->subpasses.size(), PipelineID());
	const ShaderStageInfo &vertex = shader->stages[VERTEX_STAGE];
	const ShaderStageInfo &fragment = shader->stages[FRAGMENT_STAGE];
	RETURN_VALUE_IF_MSG(!vertex.module.is_valid(), PipelineID(), "The shader has no vertex stage.");

	WebGPU::RenderPipelineDesc desc;
	desc.layout = shader->pipeline_layout.get();
	desc.vertex_module = vertex.module.get();
	desc.fragment_module = fragment.module.get();
	desc.vertex_entry = RenderingShaderContainerWebGPU::ENTRY_POINT;
	desc.fragment_entry = RenderingShaderContainerWebGPU::ENTRY_POINT;
	RETURN_VALUE_IF_MSG(!fixed_function_state(in_render_primitive, in_rasterization_state, in_multisample_state, desc), PipelineID(), "WebGPU draws no adjacency or patch primitives.");
	desc.has_depth_stencil = _depth_stencil_state(*pass, pass->subpasses[in_render_subpass], in_rasterization_state, in_depth_stencil_state, desc.depth_stencil);
	std::optional<std::vector<WebGPU::ColorTarget>> targets = _color_targets(*pass, pass->subpasses[in_render_subpass], in_color_attachments, in_blend_state);
	RETURN_VALUE_IF(!targets, PipelineID());
	desc.colors = std::move(*targets);
	if (in_vertex_format.id != 0) {
		desc.vertex_buffers = reinterpret_cast<const VertexFormatInfo *>(in_vertex_format.id)->layouts;
	}
	desc.vertex_constants = stage_constants(vertex.override_ids, in_specialization_constants);
	desc.fragment_constants = stage_constants(fragment.override_ids, in_specialization_constants);

	const std::vector<uint32_t> words = WebGPU::render_pipeline_words(desc);
	PipelineInfo *info = pipelines.alloc();
	info->render = WebGPU::render_pipeline_create(words.data(), static_cast<int>(words.size()));
	if (!info->render.is_valid()) {
		pipelines.free(info);
		RETURN_VALUE_AFTER_ERROR_MSG(PipelineID(), "The browser made no render pipeline.");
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
	_bake_pass_state(*info, in_blend_state, in_depth_stencil_state, in_dynamic_state);
	return PipelineID(info);
}

RenderingDeviceDriver::PipelineID RenderingDeviceDriverWebGPU::compute_pipeline_create(ShaderID in_shader, VectorView<PipelineSpecializationConstant> in_specialization_constants) {
	const ShaderInfo *shader = reinterpret_cast<const ShaderInfo *>(in_shader.id);
	const ShaderStageInfo &stage = shader->stages[COMPUTE_STAGE];
	RETURN_VALUE_IF_MSG(!stage.module.is_valid(), PipelineID(), "The shader has no compute stage.");
	const std::vector<uint32_t> constants = WebGPU::constant_words(stage_constants(stage.override_ids, in_specialization_constants));
	PipelineInfo *info = pipelines.alloc();
	info->compute = WebGPU::compute_pipeline_create(shader->pipeline_layout, stage.module, RenderingShaderContainerWebGPU::ENTRY_POINT, constants.data());
	if (!info->compute.is_valid()) {
		pipelines.free(info);
		RETURN_VALUE_AFTER_ERROR_MSG(PipelineID(), "The browser made no compute pipeline.");
	}
	info->shader = shader;
	return PipelineID(info);
}

void RenderingDeviceDriverWebGPU::pipeline_free(PipelineID in_pipeline) {
	pipelines.free(reinterpret_cast<PipelineInfo *>(in_pipeline.id));
}
