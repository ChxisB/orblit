/**************************************************************************/
/*  rendering_device_driver_webgpu_command.cpp                            */
/**************************************************************************/

#include "backends/webgpu/rendering_device_driver_webgpu.h"
#include "backends/webgpu/webgpu_formats.h"

#include <cstring>
#include <utility>

namespace {

// A load keeps the old contents. A subpass after the first always keeps them, and so does a pass that asked.
// DONT_CARE clears, because a tiled GPU then has nothing to read back.
WebGPU::LoadOp cmd_load_op(bool in_first_use, RenderingDeviceDriver::AttachmentLoadOp in_op) {
	return (!in_first_use || in_op == RenderingDeviceDriver::ATTACHMENT_LOAD_OP_LOAD) ? WebGPU::LoadOp::LOAD : WebGPU::LoadOp::CLEAR;
}

// Only the last subpass may drop the contents, and only when the pass says nobody reads them.
WebGPU::StoreOp cmd_store_op(bool in_last_use, RenderingDeviceDriver::AttachmentStoreOp in_op) {
	return (in_last_use && in_op == RenderingDeviceDriver::ATTACHMENT_STORE_OP_DONT_CARE) ? WebGPU::StoreOp::DISCARD : WebGPU::StoreOp::STORE;
}

// WebGPU rejects a rectangle that leaves the attachment. Vulkan allows one, so the engine may send one.
void cmd_clamp_rect(const Rect2i &in_rect_arg, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t (&out_out)[4]) {
	const int width = static_cast<int>(in_width_arg);
	const int height = static_cast<int>(in_height_arg);
	const int left = CLAMP(in_rect_arg.position.x, 0, width);
	const int top = CLAMP(in_rect_arg.position.y, 0, height);
	const int right = CLAMP(in_rect_arg.position.x + in_rect_arg.size.x, left, width);
	const int bottom = CLAMP(in_rect_arg.position.y + in_rect_arg.size.y, top, height);
	out_out[0] = static_cast<uint32_t>(left);
	out_out[1] = static_cast<uint32_t>(top);
	out_out[2] = static_cast<uint32_t>(right - left);
	out_out[3] = static_cast<uint32_t>(bottom - top);
}

// The size of the arguments an indirect draw reads, which a zero stride stands for.
constexpr uint32_t CMD_DRAW_ARGS_SIZE = 16;
constexpr uint32_t CMD_DRAW_INDEXED_ARGS_SIZE = 20;

} //namespace

/*****************************/
/**** COMMAND POOL/BUFFER ****/
/*****************************/

RenderingDeviceDriver::CommandPoolID RenderingDeviceDriverWebGPU::command_pool_create(CommandQueueFamilyID in_cmd_queue_family, CommandBufferType in_cmd_buffer_type) {
	return CommandPoolID(command_pools.alloc());
}

bool RenderingDeviceDriverWebGPU::command_pool_reset(CommandPoolID in_cmd_pool) {
	CommandPoolInfo *pool = reinterpret_cast<CommandPoolInfo *>(in_cmd_pool.id);
	for (CommandBufferInfo *buffer : pool->buffers) {
		buffer->reset();
	}
	return true;
}

void RenderingDeviceDriverWebGPU::command_pool_free(CommandPoolID in_cmd_pool) {
	CommandPoolInfo *pool = reinterpret_cast<CommandPoolInfo *>(in_cmd_pool.id);
	for (CommandBufferInfo *buffer : pool->buffers) {
		command_buffers.free(buffer);
	}
	command_pools.free(pool);
}

RenderingDeviceDriver::CommandBufferID RenderingDeviceDriverWebGPU::command_buffer_create(CommandPoolID in_cmd_pool) {
	CommandPoolInfo *pool = reinterpret_cast<CommandPoolInfo *>(in_cmd_pool.id);
	CommandBufferInfo *buffer = command_buffers.alloc();
	pool->buffers.push_back(buffer);
	return CommandBufferID(buffer);
}

bool RenderingDeviceDriverWebGPU::command_buffer_begin(CommandBufferID in_cmd_buffer) {
	reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id)->reset();
	return true;
}

bool RenderingDeviceDriverWebGPU::command_buffer_begin_secondary(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, uint32_t in_subpass, FramebufferID in_framebuffer) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	cb->reset();
	cb->render_pass = reinterpret_cast<const RenderPassInfo *>(in_render_pass.id);
	cb->framebuffer = reinterpret_cast<const FramebufferInfo *>(in_framebuffer.id);
	cb->subpass = in_subpass;
	return true;
}

void RenderingDeviceDriverWebGPU::command_buffer_end(CommandBufferID in_cmd_buffer) {
	// The words stay in the buffer. The queue runs them when the buffer is submitted.
}

void RenderingDeviceDriverWebGPU::command_buffer_execute_secondary(CommandBufferID in_cmd_buffer, VectorView<CommandBufferID> in_secondary_cmd_buffers) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	for (uint32_t i = 0; i < in_secondary_cmd_buffers.size(); i++) {
		CommandBufferInfo *secondary = reinterpret_cast<CommandBufferInfo *>(in_secondary_cmd_buffers[i].id);
		cb->stream.append(secondary->stream);
		for (WebGPU::TextureView &view : secondary->transient_views) {
			cb->transient_views.push_back(std::move(view));
		}
		secondary->transient_views.clear();
	}
	// The secondary buffers changed state the primary did not see.
	cb->bindings.reset();
}

/**********************/
/**** RENDER PASS *****/
/**********************/

int RenderingDeviceDriverWebGPU::_transient_view(CommandBufferInfo &out_cb, const TextureInfo &in_texture, uint32_t in_mip, uint32_t in_layer) {
	WebGPU::TextureViewDesc desc;
	desc.format = in_texture.format;
	desc.dimension = WebGPU::ViewDimension::D2;
	desc.base_mip = in_mip;
	desc.mip_count = 1;
	desc.base_layer = in_layer;
	desc.layer_count = 1;
	out_cb.transient_views.push_back(WebGPU::texture_view_create(in_texture.native_texture, desc));
	return out_cb.transient_views.back().get();
}

int RenderingDeviceDriverWebGPU::_attachment_view(CommandBufferInfo &out_cb, const TextureInfo &in_texture) {
	if (in_texture.mipmaps == 1 && in_texture.layers == 1 && WebGPU::sampled_aspect(in_texture.format) == WebGPU::ViewAspect::ALL) {
		return in_texture.view.get();
	}
	return _transient_view(out_cb, in_texture, 0, 0);
}

void RenderingDeviceDriverWebGPU::_pass_color_attachments(CommandBufferInfo &out_cb, std::vector<WebGPU::ColorAttachment> &out_colors) {
	const RenderPassInfo &pass = *out_cb.render_pass;
	const RenderSubpassInfo &subpass = pass.subpasses[out_cb.subpass];
	for (uint32_t i = 0; i < subpass.colors.size(); i++) {
		// A hole has view 0, so the fragment shader may skip an output.
		WebGPU::ColorAttachment out;
		const uint32_t index = subpass.colors[i];
		if (index != AttachmentReference::UNUSED) {
			const Attachment &attachment = pass.attachments[index];
			out.view = _attachment_view(out_cb, *out_cb.framebuffer->attachments[index]);
			out.load = cmd_load_op(!pass.used_between(0, out_cb.subpass, index), attachment.load_op);
			out.store = cmd_store_op(!pass.used_between(out_cb.subpass + 1, pass.subpasses.size(), index), attachment.store_op);
			if (index < out_cb.clear_values.size()) {
				const Color &color = out_cb.clear_values[index].color;
				const float clear[4] = { color.r, color.g, color.b, color.a };
				std::memcpy(out.clear, clear, sizeof(clear));
			}
			const uint32_t resolve = i < subpass.resolves.size() ? subpass.resolves[i] : AttachmentReference::UNUSED;
			if (resolve != AttachmentReference::UNUSED) {
				out.resolve = _attachment_view(out_cb, *out_cb.framebuffer->attachments[resolve]);
			}
		}
		out_colors.push_back(out);
	}
}

bool RenderingDeviceDriverWebGPU::_pass_depth_attachment(CommandBufferInfo &out_cb, WebGPU::DepthStencilAttachment &out_depth) {
	const RenderPassInfo &pass = *out_cb.render_pass;
	const RenderSubpassInfo &subpass = pass.subpasses[out_cb.subpass];
	const uint32_t index = subpass.depth;
	if (index == AttachmentReference::UNUSED) {
		return false;
	}
	const Attachment &attachment = pass.attachments[index];
	const TextureInfo &texture = *out_cb.framebuffer->attachments[index];
	const bool first = !pass.used_between(0, out_cb.subpass, index);
	const bool last = !pass.used_between(out_cb.subpass + 1, pass.subpasses.size(), index);
	out_depth.view = _attachment_view(out_cb, texture);
	out_depth.depth_load = cmd_load_op(first, attachment.load_op);
	out_depth.depth_store = cmd_store_op(last, attachment.store_op);
	out_depth.depth_read_only = subpass.depth_read_only;
	out_depth.has_stencil = WebGPU::format_has_stencil(texture.format);
	out_depth.stencil_load = cmd_load_op(first, attachment.stencil_load_op);
	out_depth.stencil_store = cmd_store_op(last, attachment.stencil_store_op);
	out_depth.stencil_read_only = subpass.depth_read_only;
	if (index < out_cb.clear_values.size()) {
		out_depth.depth_clear = out_cb.clear_values[index].depth;
		out_depth.stencil_clear = out_cb.clear_values[index].stencil;
	}
	return true;
}

void RenderingDeviceDriverWebGPU::_pass_begin(CommandBufferInfo &out_cb) {
	std::vector<WebGPU::ColorAttachment> colors;
	_pass_color_attachments(out_cb, colors);
	WebGPU::DepthStencilAttachment depth;
	const bool has_depth = _pass_depth_attachment(out_cb, depth);
	out_cb.stream.begin_render_pass(colors.data(), static_cast<uint32_t>(colors.size()), has_depth ? &depth : nullptr);
}

void RenderingDeviceDriverWebGPU::command_begin_render_pass(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, FramebufferID in_framebuffer, CommandBufferType in_cmd_buffer_type, const Rect2i &in_rect_arg, VectorView<RenderPassClearValue> in_clear_values) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	cb->bindings.reset();
	cb->pipeline = nullptr;
	cb->ring_set = nullptr;
	cb->ring_set_offset_count = 0;
	cb->render_pass = reinterpret_cast<const RenderPassInfo *>(in_render_pass.id);
	cb->framebuffer = reinterpret_cast<const FramebufferInfo *>(in_framebuffer.id);
	cb->subpass = 0;
	cb->clear_values.clear();
	for (uint32_t i = 0; i < in_clear_values.size(); i++) {
		cb->clear_values.push_back(in_clear_values[i]);
	}
	_pass_begin(*cb);
}

void RenderingDeviceDriverWebGPU::command_end_render_pass(CommandBufferID in_cmd_buffer) {
	reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id)->stream.end_render_pass();
}

void RenderingDeviceDriverWebGPU::command_next_render_subpass(CommandBufferID in_cmd_buffer, CommandBufferType in_cmd_buffer_type) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	cb->stream.end_render_pass();
	cb->subpass++;
	_pass_begin(*cb);
	// A new WebGPU pass has no state, and RenderingDevice does not bind it again.
	cb->bindings.replay(cb->stream);
}

void RenderingDeviceDriverWebGPU::command_render_set_viewport(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_viewports) {
	RETURN_IF_MSG(in_viewports.size() == 0, "A render pass needs a viewport.");
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	uint32_t rect[4];
	cmd_clamp_rect(in_viewports[0], cb->framebuffer->width, cb->framebuffer->height, rect);
	const float viewport[4] = { static_cast<float>(rect[0]), static_cast<float>(rect[1]), static_cast<float>(rect[2]), static_cast<float>(rect[3]) };
	cb->bindings.set_viewport(cb->stream, viewport);
}

void RenderingDeviceDriverWebGPU::command_render_set_scissor(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_scissors) {
	RETURN_IF_MSG(in_scissors.size() == 0, "A render pass needs a scissor.");
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	uint32_t rect[4];
	cmd_clamp_rect(in_scissors[0], cb->framebuffer->width, cb->framebuffer->height, rect);
	cb->bindings.set_scissor(cb->stream, rect);
}

void RenderingDeviceDriverWebGPU::command_render_set_blend_constants(CommandBufferID in_cmd_buffer, const Color &in_constants) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const float color[4] = { in_constants.r, in_constants.g, in_constants.b, in_constants.a };
	cb->bindings.set_blend_constant(cb->stream, color);
}

void RenderingDeviceDriverWebGPU::command_render_set_line_width(CommandBufferID in_cmd_buffer, float in_width_arg) {
	// WebGPU draws every line one pixel wide.
}

/*****************/
/**** BINDING ****/
/*****************/

void RenderingDeviceDriverWebGPU::command_bind_render_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const PipelineInfo *pipeline = reinterpret_cast<const PipelineInfo *>(in_pipeline.id);
	cb->pipeline = pipeline;
	if (pipeline->bakes_blend_constant) {
		cb->bindings.set_blend_constant(cb->stream, pipeline->blend_constant);
	}
	if (pipeline->bakes_stencil_reference) {
		cb->bindings.set_stencil_reference(cb->stream, pipeline->stencil_reference);
	}
}

void RenderingDeviceDriverWebGPU::command_bind_compute_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) {
	reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id)->pipeline = reinterpret_cast<const PipelineInfo *>(in_pipeline.id);
}

void RenderingDeviceDriverWebGPU::_bind_ring_set(CommandBufferInfo &out_cb) {
	out_cb.ring_set_offsets[out_cb.ring_set_offset_count] = out_cb.ring_offset;
	out_cb.bindings.set_group(out_cb.stream, RenderingShaderContainerWebGPU::RING_GROUP, out_cb.ring_set->group.get(), out_cb.ring_set_offsets, out_cb.ring_set_offset_count + 1);
}

void RenderingDeviceDriverWebGPU::_bind_sets(CommandBufferInfo &out_cb, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_dynamic_offsets) {
	uint32_t shift = 0;
	for (uint32_t i = 0; i < in_uniform_sets.size(); i++) {
		UniformSetInfo &set = *reinterpret_cast<UniformSetInfo *>(in_uniform_sets[i].id);
		const SetGroup *group = _set_group(set, *reinterpret_cast<const ShaderInfo *>(in_shader.id), in_first_set_index + i);
		if (group == nullptr) {
			continue;
		}
		uint32_t offsets[WebGPU::PassBindings::MAX_OFFSETS];
		uint32_t count = 0;
		for (const BufferInfo *buffer : group->dynamic_buffers) {
			// Four bits a buffer, the slice that is current. uniform_sets_get_dynamic_offsets packs them.
			offsets[count++] = static_cast<uint32_t>(((in_dynamic_offsets >> shift) & 0xF) * buffer->size);
			shift += 4;
		}
		if (group->has_ring) {
			std::copy(offsets, offsets + count, out_cb.ring_set_offsets);
			out_cb.ring_set_offset_count = count;
			out_cb.ring_set = group;
			_bind_ring_set(out_cb);
		} else {
			out_cb.bindings.set_group(out_cb.stream, in_first_set_index + i, group->group.get(), offsets, count);
		}
	}
}

void RenderingDeviceDriverWebGPU::command_bind_render_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) {
	_bind_sets(*reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id), in_uniform_sets, in_shader, in_first_set_index, in_dynamic_offsets);
}

void RenderingDeviceDriverWebGPU::command_bind_compute_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) {
	_bind_sets(*reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id), in_uniform_sets, in_shader, in_first_set_index, in_dynamic_offsets);
}

void RenderingDeviceDriverWebGPU::command_bind_push_constants(CommandBufferID in_cmd_buffer, ShaderID in_shader, uint32_t in_first_index, VectorView<uint32_t> in_data_arg) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	constexpr uint32_t WORDS = PUSH_CONSTANT_SIZE / sizeof(uint32_t);
	RETURN_IF_MSG(in_first_index > WORDS || in_data_arg.size() > WORDS - in_first_index, "Push constants are larger than the WebGPU ring window.");
	std::memcpy(cb->push_data + in_first_index, in_data_arg.ptr(), in_data_arg.size() * sizeof(uint32_t));
	cb->ring_dirty = true;
}

void RenderingDeviceDriverWebGPU::_sync_ring(CommandBufferInfo &out_cb, const ShaderInfo &in_shader) {
	if (!in_shader.has_ring) {
		return;
	}
	if (out_cb.ring_dirty) {
		out_cb.ring_dirty = false;
		const uint32_t offset = ring->push(out_cb.push_data, PUSH_CONSTANT_SIZE);
		if (offset == WebGPU::UniformRing::FULL) {
			// The draw reads the last constants that fit. The ring counts the overflow.
			PRINT_ERROR_ONCE("The WebGPU push constant ring is full.");
		} else {
			out_cb.ring_offset = offset;
		}
	}
	if (in_shader.ring_group.is_valid()) {
		out_cb.ring_set = nullptr;
		out_cb.bindings.set_group(out_cb.stream, RenderingShaderContainerWebGPU::RING_GROUP, in_shader.ring_group.get(), &out_cb.ring_offset, 1);
	} else if (out_cb.ring_set != nullptr) {
		_bind_ring_set(out_cb);
	}
}

void RenderingDeviceDriverWebGPU::command_render_bind_vertex_buffers(CommandBufferID in_cmd_buffer, uint32_t in_binding_count, const BufferID *in_buffers, const uint64_t *in_offsets, uint64_t in_dynamic_offsets) {
	RETURN_IF(in_binding_count > WebGPU::PassBindings::VERTEX_SLOTS);
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	uint32_t shift = 0;
	for (uint32_t i = 0; i < in_binding_count; i++) {
		const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(in_buffers[i].id);
		uint64_t offset = in_offsets[i];
		if (buffer->dynamic) {
			// Two bits a dynamic buffer, as buffer_get_dynamic_offsets packs them.
			offset += ((in_dynamic_offsets >> shift) & 0x3) * buffer->size;
			shift += 2;
		}
		cb->bindings.set_vertex_buffer(cb->stream, i, buffer->gpu.get(), static_cast<uint32_t>(offset));
	}
}

void RenderingDeviceDriverWebGPU::command_render_bind_index_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, IndexBufferFormat in_format_arg, uint64_t in_offset_arg) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(in_buffer_arg.id);
	cb->index_format = in_format_arg == INDEX_BUFFER_FORMAT_UINT16 ? WebGPU::IndexFormat::UINT16 : WebGPU::IndexFormat::UINT32;
	cb->bindings.set_index_buffer(cb->stream, buffer->gpu.get(), cb->index_format, static_cast<uint32_t>(in_offset_arg));
}

/***************/
/**** DRAWS ****/
/***************/

void RenderingDeviceDriverWebGPU::_prepare_draw(CommandBufferInfo &out_cb, bool in_indexed) {
	ASSERT_IN_DEV_BUILD(out_cb.pipeline != nullptr);
	const PipelineInfo &pipeline = *out_cb.pipeline;
	int handle = pipeline.render.get();
	if (in_indexed) {
		// A strip topology holds its index format in the pipeline. Other topologies have no variants.
		const WebGPU::RenderPipeline &strip = out_cb.index_format == WebGPU::IndexFormat::UINT16 ? pipeline.strip16 : pipeline.strip32;
		if (strip.is_valid()) {
			handle = strip.get();
		}
	}
	out_cb.bindings.set_pipeline(out_cb.stream, handle);
	_sync_ring(out_cb, *pipeline.shader);
}

void RenderingDeviceDriverWebGPU::command_render_draw(CommandBufferID in_cmd_buffer, uint32_t in_vertex_count, uint32_t in_instance_count, uint32_t in_base_vertex, uint32_t in_first_instance) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	_prepare_draw(*cb, false);
	cb->stream.draw(in_vertex_count, in_instance_count, in_base_vertex, in_first_instance);
}

void RenderingDeviceDriverWebGPU::command_render_draw_indexed(CommandBufferID in_cmd_buffer, uint32_t in_index_count, uint32_t in_instance_count, uint32_t in_first_index, int32_t in_vertex_offset, uint32_t in_first_instance) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	_prepare_draw(*cb, true);
	cb->stream.draw_indexed(in_index_count, in_instance_count, in_first_index, in_vertex_offset, in_first_instance);
}

void RenderingDeviceDriverWebGPU::command_render_draw_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(in_indirect_buffer.id);
	const uint32_t stride = in_stride_arg != 0 ? in_stride_arg : CMD_DRAW_ARGS_SIZE;
	_prepare_draw(*cb, false);
	for (uint32_t i = 0; i < in_draw_count; i++) {
		cb->stream.draw_indirect(buffer->gpu, static_cast<uint32_t>(in_offset_arg + static_cast<uint64_t>(i) * stride));
	}
}

void RenderingDeviceDriverWebGPU::command_render_draw_indexed_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(in_indirect_buffer.id);
	const uint32_t stride = in_stride_arg != 0 ? in_stride_arg : CMD_DRAW_INDEXED_ARGS_SIZE;
	_prepare_draw(*cb, true);
	for (uint32_t i = 0; i < in_draw_count; i++) {
		cb->stream.draw_indexed_indirect(buffer->gpu, static_cast<uint32_t>(in_offset_arg + static_cast<uint64_t>(i) * stride));
	}
}

/*****************/
/**** COMPUTE ****/
/*****************/

void RenderingDeviceDriverWebGPU::command_begin_compute_pass(CommandBufferID in_cmd_buffer) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	cb->bindings.reset();
	cb->pipeline = nullptr;
	cb->ring_set = nullptr;
	cb->ring_set_offset_count = 0;
	cb->stream.begin_compute_pass();
}

void RenderingDeviceDriverWebGPU::command_end_compute_pass(CommandBufferID in_cmd_buffer) {
	reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id)->stream.end_compute_pass();
}

void RenderingDeviceDriverWebGPU::_prepare_dispatch(CommandBufferInfo &out_cb) {
	ASSERT_IN_DEV_BUILD(out_cb.pipeline != nullptr);
	out_cb.bindings.set_pipeline(out_cb.stream, out_cb.pipeline->compute.get());
	_sync_ring(out_cb, *out_cb.pipeline->shader);
}

void RenderingDeviceDriverWebGPU::command_compute_dispatch(CommandBufferID in_cmd_buffer, uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	_prepare_dispatch(*cb);
	cb->stream.dispatch(in_x_groups, in_y_groups, in_z_groups);
}

void RenderingDeviceDriverWebGPU::command_compute_dispatch_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(in_indirect_buffer.id);
	_prepare_dispatch(*cb);
	cb->stream.dispatch_indirect(buffer->gpu, static_cast<uint32_t>(in_offset_arg));
}
