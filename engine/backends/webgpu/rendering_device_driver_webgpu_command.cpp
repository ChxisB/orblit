/**************************************************************************/
/*  rendering_device_driver_webgpu_command.cpp                            */
/**************************************************************************/

#include "engine/backends/webgpu/rendering_device_driver_webgpu.h"

#include "backends/webgpu/webgpu_formats.h"

#include <cstring>
#include <utility>

namespace {

// A load keeps the old contents. A subpass after the first always keeps them, and so does a pass that asked.
// DONT_CARE clears, because a tiled GPU then has nothing to read back.
WebGPU::LoadOp cmd_load_op(bool p_first_use, RenderingDeviceDriver::AttachmentLoadOp p_op) {
	return (!p_first_use || p_op == RenderingDeviceDriver::ATTACHMENT_LOAD_OP_LOAD) ? WebGPU::LoadOp::LOAD : WebGPU::LoadOp::CLEAR;
}

// Only the last subpass may drop the contents, and only when the pass says nobody reads them.
WebGPU::StoreOp cmd_store_op(bool p_last_use, RenderingDeviceDriver::AttachmentStoreOp p_op) {
	return (p_last_use && p_op == RenderingDeviceDriver::ATTACHMENT_STORE_OP_DONT_CARE) ? WebGPU::StoreOp::DISCARD : WebGPU::StoreOp::STORE;
}

// WebGPU rejects a rectangle that leaves the attachment. Vulkan allows one, so the engine may send one.
void cmd_clamp_rect(const Rect2i &p_rect, uint32_t p_width, uint32_t p_height, uint32_t (&r_out)[4]) {
	const int width = static_cast<int>(p_width);
	const int height = static_cast<int>(p_height);
	const int left = CLAMP(p_rect.position.x, 0, width);
	const int top = CLAMP(p_rect.position.y, 0, height);
	const int right = CLAMP(p_rect.position.x + p_rect.size.x, left, width);
	const int bottom = CLAMP(p_rect.position.y + p_rect.size.y, top, height);
	r_out[0] = static_cast<uint32_t>(left);
	r_out[1] = static_cast<uint32_t>(top);
	r_out[2] = static_cast<uint32_t>(right - left);
	r_out[3] = static_cast<uint32_t>(bottom - top);
}

// The size of the arguments an indirect draw reads, which a zero stride stands for.
constexpr uint32_t CMD_DRAW_ARGS_SIZE = 16;
constexpr uint32_t CMD_DRAW_INDEXED_ARGS_SIZE = 20;

} //namespace

/*****************************/
/**** COMMAND POOL/BUFFER ****/
/*****************************/

RDD::CommandPoolID RenderingDeviceDriverWebGPU::command_pool_create(CommandQueueFamilyID p_cmd_queue_family, CommandBufferType p_cmd_buffer_type) {
	return CommandPoolID(command_pools.alloc());
}

bool RenderingDeviceDriverWebGPU::command_pool_reset(CommandPoolID p_cmd_pool) {
	CommandPoolInfo *pool = reinterpret_cast<CommandPoolInfo *>(p_cmd_pool.id);
	for (CommandBufferInfo *buffer : pool->buffers) {
		buffer->reset();
	}
	return true;
}

void RenderingDeviceDriverWebGPU::command_pool_free(CommandPoolID p_cmd_pool) {
	CommandPoolInfo *pool = reinterpret_cast<CommandPoolInfo *>(p_cmd_pool.id);
	for (CommandBufferInfo *buffer : pool->buffers) {
		command_buffers.free(buffer);
	}
	command_pools.free(pool);
}

RDD::CommandBufferID RenderingDeviceDriverWebGPU::command_buffer_create(CommandPoolID p_cmd_pool) {
	CommandPoolInfo *pool = reinterpret_cast<CommandPoolInfo *>(p_cmd_pool.id);
	CommandBufferInfo *buffer = command_buffers.alloc();
	pool->buffers.push_back(buffer);
	return CommandBufferID(buffer);
}

bool RenderingDeviceDriverWebGPU::command_buffer_begin(CommandBufferID p_cmd_buffer) {
	reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id)->reset();
	return true;
}

bool RenderingDeviceDriverWebGPU::command_buffer_begin_secondary(CommandBufferID p_cmd_buffer, RenderPassID p_render_pass, uint32_t p_subpass, FramebufferID p_framebuffer) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	cb->reset();
	cb->render_pass = reinterpret_cast<const RenderPassInfo *>(p_render_pass.id);
	cb->framebuffer = reinterpret_cast<const FramebufferInfo *>(p_framebuffer.id);
	cb->subpass = p_subpass;
	return true;
}

void RenderingDeviceDriverWebGPU::command_buffer_end(CommandBufferID p_cmd_buffer) {
	// The words stay in the buffer. The queue runs them when the buffer is submitted.
}

void RenderingDeviceDriverWebGPU::command_buffer_execute_secondary(CommandBufferID p_cmd_buffer, VectorView<CommandBufferID> p_secondary_cmd_buffers) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	for (uint32_t i = 0; i < p_secondary_cmd_buffers.size(); i++) {
		CommandBufferInfo *secondary = reinterpret_cast<CommandBufferInfo *>(p_secondary_cmd_buffers[i].id);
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

int RenderingDeviceDriverWebGPU::_transient_view(CommandBufferInfo &r_cb, const TextureInfo &p_texture, uint32_t p_mip, uint32_t p_layer) {
	WebGPU::TextureViewDesc desc;
	desc.format = p_texture.format;
	desc.dimension = WebGPU::ViewDimension::D2;
	desc.base_mip = p_mip;
	desc.mip_count = 1;
	desc.base_layer = p_layer;
	desc.layer_count = 1;
	r_cb.transient_views.push_back(WebGPU::texture_view_create(p_texture.native_texture, desc));
	return r_cb.transient_views.back().get();
}

int RenderingDeviceDriverWebGPU::_attachment_view(CommandBufferInfo &r_cb, const TextureInfo &p_texture) {
	if (p_texture.mipmaps == 1 && p_texture.layers == 1 && WebGPU::sampled_aspect(p_texture.format) == WebGPU::ViewAspect::ALL) {
		return p_texture.view.get();
	}
	return _transient_view(r_cb, p_texture, 0, 0);
}

void RenderingDeviceDriverWebGPU::_pass_color_attachments(CommandBufferInfo &r_cb, std::vector<WebGPU::ColorAttachment> &r_colors) {
	const RenderPassInfo &pass = *r_cb.render_pass;
	const RenderSubpassInfo &subpass = pass.subpasses[r_cb.subpass];
	for (uint32_t i = 0; i < subpass.colors.size(); i++) {
		// A hole has view 0, so the fragment shader may skip an output.
		WebGPU::ColorAttachment out;
		const uint32_t index = subpass.colors[i];
		if (index != AttachmentReference::UNUSED) {
			const Attachment &attachment = pass.attachments[index];
			out.view = _attachment_view(r_cb, *r_cb.framebuffer->attachments[index]);
			out.load = cmd_load_op(!pass.used_between(0, r_cb.subpass, index), attachment.load_op);
			out.store = cmd_store_op(!pass.used_between(r_cb.subpass + 1, pass.subpasses.size(), index), attachment.store_op);
			if (index < r_cb.clear_values.size()) {
				const Color &color = r_cb.clear_values[index].color;
				const float clear[4] = { color.r, color.g, color.b, color.a };
				std::memcpy(out.clear, clear, sizeof(clear));
			}
			const uint32_t resolve = i < subpass.resolves.size() ? subpass.resolves[i] : AttachmentReference::UNUSED;
			if (resolve != AttachmentReference::UNUSED) {
				out.resolve = _attachment_view(r_cb, *r_cb.framebuffer->attachments[resolve]);
			}
		}
		r_colors.push_back(out);
	}
}

bool RenderingDeviceDriverWebGPU::_pass_depth_attachment(CommandBufferInfo &r_cb, WebGPU::DepthStencilAttachment &r_depth) {
	const RenderPassInfo &pass = *r_cb.render_pass;
	const RenderSubpassInfo &subpass = pass.subpasses[r_cb.subpass];
	const uint32_t index = subpass.depth;
	if (index == AttachmentReference::UNUSED) {
		return false;
	}
	const Attachment &attachment = pass.attachments[index];
	const TextureInfo &texture = *r_cb.framebuffer->attachments[index];
	const bool first = !pass.used_between(0, r_cb.subpass, index);
	const bool last = !pass.used_between(r_cb.subpass + 1, pass.subpasses.size(), index);
	r_depth.view = _attachment_view(r_cb, texture);
	r_depth.depth_load = cmd_load_op(first, attachment.load_op);
	r_depth.depth_store = cmd_store_op(last, attachment.store_op);
	r_depth.depth_read_only = subpass.depth_read_only;
	r_depth.has_stencil = WebGPU::format_has_stencil(texture.format);
	r_depth.stencil_load = cmd_load_op(first, attachment.stencil_load_op);
	r_depth.stencil_store = cmd_store_op(last, attachment.stencil_store_op);
	r_depth.stencil_read_only = subpass.depth_read_only;
	if (index < r_cb.clear_values.size()) {
		r_depth.depth_clear = r_cb.clear_values[index].depth;
		r_depth.stencil_clear = r_cb.clear_values[index].stencil;
	}
	return true;
}

void RenderingDeviceDriverWebGPU::_pass_begin(CommandBufferInfo &r_cb) {
	std::vector<WebGPU::ColorAttachment> colors;
	_pass_color_attachments(r_cb, colors);
	WebGPU::DepthStencilAttachment depth;
	const bool has_depth = _pass_depth_attachment(r_cb, depth);
	r_cb.stream.begin_render_pass(colors.data(), static_cast<uint32_t>(colors.size()), has_depth ? &depth : nullptr);
}

void RenderingDeviceDriverWebGPU::command_begin_render_pass(CommandBufferID p_cmd_buffer, RenderPassID p_render_pass, FramebufferID p_framebuffer, CommandBufferType p_cmd_buffer_type, const Rect2i &p_rect, VectorView<RenderPassClearValue> p_clear_values) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	cb->bindings.reset();
	cb->pipeline = nullptr;
	cb->ring_set = nullptr;
	cb->ring_set_offset_count = 0;
	cb->render_pass = reinterpret_cast<const RenderPassInfo *>(p_render_pass.id);
	cb->framebuffer = reinterpret_cast<const FramebufferInfo *>(p_framebuffer.id);
	cb->subpass = 0;
	cb->clear_values.clear();
	for (uint32_t i = 0; i < p_clear_values.size(); i++) {
		cb->clear_values.push_back(p_clear_values[i]);
	}
	_pass_begin(*cb);
}

void RenderingDeviceDriverWebGPU::command_end_render_pass(CommandBufferID p_cmd_buffer) {
	reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id)->stream.end_render_pass();
}

void RenderingDeviceDriverWebGPU::command_next_render_subpass(CommandBufferID p_cmd_buffer, CommandBufferType p_cmd_buffer_type) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	cb->stream.end_render_pass();
	cb->subpass++;
	_pass_begin(*cb);
	// A new WebGPU pass has no state, and RenderingDevice does not bind it again.
	cb->bindings.replay(cb->stream);
}

void RenderingDeviceDriverWebGPU::command_render_set_viewport(CommandBufferID p_cmd_buffer, VectorView<Rect2i> p_viewports) {
	ERR_FAIL_COND_MSG(p_viewports.size() == 0, "A render pass needs a viewport.");
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	uint32_t rect[4];
	cmd_clamp_rect(p_viewports[0], cb->framebuffer->width, cb->framebuffer->height, rect);
	const float viewport[4] = { static_cast<float>(rect[0]), static_cast<float>(rect[1]), static_cast<float>(rect[2]), static_cast<float>(rect[3]) };
	cb->bindings.set_viewport(cb->stream, viewport);
}

void RenderingDeviceDriverWebGPU::command_render_set_scissor(CommandBufferID p_cmd_buffer, VectorView<Rect2i> p_scissors) {
	ERR_FAIL_COND_MSG(p_scissors.size() == 0, "A render pass needs a scissor.");
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	uint32_t rect[4];
	cmd_clamp_rect(p_scissors[0], cb->framebuffer->width, cb->framebuffer->height, rect);
	cb->bindings.set_scissor(cb->stream, rect);
}

void RenderingDeviceDriverWebGPU::command_render_set_blend_constants(CommandBufferID p_cmd_buffer, const Color &p_constants) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const float color[4] = { p_constants.r, p_constants.g, p_constants.b, p_constants.a };
	cb->bindings.set_blend_constant(cb->stream, color);
}

void RenderingDeviceDriverWebGPU::command_render_set_line_width(CommandBufferID p_cmd_buffer, float p_width) {
	// WebGPU draws every line one pixel wide.
}

/*****************/
/**** BINDING ****/
/*****************/

void RenderingDeviceDriverWebGPU::command_bind_render_pipeline(CommandBufferID p_cmd_buffer, PipelineID p_pipeline) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const PipelineInfo *pipeline = reinterpret_cast<const PipelineInfo *>(p_pipeline.id);
	cb->pipeline = pipeline;
	if (pipeline->bakes_blend_constant) {
		cb->bindings.set_blend_constant(cb->stream, pipeline->blend_constant);
	}
	if (pipeline->bakes_stencil_reference) {
		cb->bindings.set_stencil_reference(cb->stream, pipeline->stencil_reference);
	}
}

void RenderingDeviceDriverWebGPU::command_bind_compute_pipeline(CommandBufferID p_cmd_buffer, PipelineID p_pipeline) {
	reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id)->pipeline = reinterpret_cast<const PipelineInfo *>(p_pipeline.id);
}

void RenderingDeviceDriverWebGPU::_bind_ring_set(CommandBufferInfo &r_cb) {
	r_cb.ring_set_offsets[r_cb.ring_set_offset_count] = r_cb.ring_offset;
	r_cb.bindings.set_group(r_cb.stream, RenderingShaderContainerWebGPU::RING_GROUP, r_cb.ring_set->group.get(), r_cb.ring_set_offsets, r_cb.ring_set_offset_count + 1);
}

void RenderingDeviceDriverWebGPU::_bind_sets(CommandBufferInfo &r_cb, VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_dynamic_offsets) {
	uint32_t shift = 0;
	for (uint32_t i = 0; i < p_uniform_sets.size(); i++) {
		UniformSetInfo &set = *reinterpret_cast<UniformSetInfo *>(p_uniform_sets[i].id);
		const SetGroup *group = _set_group(set, *reinterpret_cast<const ShaderInfo *>(p_shader.id), p_first_set_index + i);
		if (group == nullptr) {
			continue;
		}
		uint32_t offsets[WebGPU::PassBindings::MAX_OFFSETS];
		uint32_t count = 0;
		for (const BufferInfo *buffer : group->dynamic_buffers) {
			// Four bits a buffer, the slice that is current. uniform_sets_get_dynamic_offsets packs them.
			offsets[count++] = static_cast<uint32_t>(((p_dynamic_offsets >> shift) & 0xF) * buffer->size);
			shift += 4;
		}
		if (group->has_ring) {
			std::copy(offsets, offsets + count, r_cb.ring_set_offsets);
			r_cb.ring_set_offset_count = count;
			r_cb.ring_set = group;
			_bind_ring_set(r_cb);
		} else {
			r_cb.bindings.set_group(r_cb.stream, p_first_set_index + i, group->group.get(), offsets, count);
		}
	}
}

void RenderingDeviceDriverWebGPU::command_bind_render_uniform_sets(CommandBufferID p_cmd_buffer, VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count, uint32_t p_dynamic_offsets) {
	_bind_sets(*reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id), p_uniform_sets, p_shader, p_first_set_index, p_dynamic_offsets);
}

void RenderingDeviceDriverWebGPU::command_bind_compute_uniform_sets(CommandBufferID p_cmd_buffer, VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count, uint32_t p_dynamic_offsets) {
	_bind_sets(*reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id), p_uniform_sets, p_shader, p_first_set_index, p_dynamic_offsets);
}

void RenderingDeviceDriverWebGPU::command_bind_push_constants(CommandBufferID p_cmd_buffer, ShaderID p_shader, uint32_t p_first_index, VectorView<uint32_t> p_data) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	constexpr uint32_t WORDS = PUSH_CONSTANT_SIZE / sizeof(uint32_t);
	ERR_FAIL_COND_MSG(p_first_index > WORDS || p_data.size() > WORDS - p_first_index, "Push constants are larger than the WebGPU ring window.");
	std::memcpy(cb->push_data + p_first_index, p_data.ptr(), p_data.size() * sizeof(uint32_t));
	cb->ring_dirty = true;
}

void RenderingDeviceDriverWebGPU::_sync_ring(CommandBufferInfo &r_cb, const ShaderInfo &p_shader) {
	if (!p_shader.has_ring) {
		return;
	}
	if (r_cb.ring_dirty) {
		r_cb.ring_dirty = false;
		const uint32_t offset = ring->push(r_cb.push_data, PUSH_CONSTANT_SIZE);
		if (offset == WebGPU::UniformRing::FULL) {
			// The draw reads the last constants that fit. The ring counts the overflow.
			ERR_PRINT_ONCE("The WebGPU push constant ring is full.");
		} else {
			r_cb.ring_offset = offset;
		}
	}
	if (p_shader.ring_group.is_valid()) {
		r_cb.ring_set = nullptr;
		r_cb.bindings.set_group(r_cb.stream, RenderingShaderContainerWebGPU::RING_GROUP, p_shader.ring_group.get(), &r_cb.ring_offset, 1);
	} else if (r_cb.ring_set != nullptr) {
		_bind_ring_set(r_cb);
	}
}

void RenderingDeviceDriverWebGPU::command_render_bind_vertex_buffers(CommandBufferID p_cmd_buffer, uint32_t p_binding_count, const BufferID *p_buffers, const uint64_t *p_offsets, uint64_t p_dynamic_offsets) {
	ERR_FAIL_COND(p_binding_count > WebGPU::PassBindings::VERTEX_SLOTS);
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	uint32_t shift = 0;
	for (uint32_t i = 0; i < p_binding_count; i++) {
		const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(p_buffers[i].id);
		uint64_t offset = p_offsets[i];
		if (buffer->dynamic) {
			// Two bits a dynamic buffer, as buffer_get_dynamic_offsets packs them.
			offset += ((p_dynamic_offsets >> shift) & 0x3) * buffer->size;
			shift += 2;
		}
		cb->bindings.set_vertex_buffer(cb->stream, i, buffer->gpu.get(), static_cast<uint32_t>(offset));
	}
}

void RenderingDeviceDriverWebGPU::command_render_bind_index_buffer(CommandBufferID p_cmd_buffer, BufferID p_buffer, IndexBufferFormat p_format, uint64_t p_offset) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(p_buffer.id);
	cb->index_format = p_format == INDEX_BUFFER_FORMAT_UINT16 ? WebGPU::IndexFormat::UINT16 : WebGPU::IndexFormat::UINT32;
	cb->bindings.set_index_buffer(cb->stream, buffer->gpu.get(), cb->index_format, static_cast<uint32_t>(p_offset));
}

/***************/
/**** DRAWS ****/
/***************/

void RenderingDeviceDriverWebGPU::_prepare_draw(CommandBufferInfo &r_cb, bool p_indexed) {
	DEV_ASSERT(r_cb.pipeline != nullptr);
	const PipelineInfo &pipeline = *r_cb.pipeline;
	int handle = pipeline.render.get();
	if (p_indexed) {
		// A strip topology holds its index format in the pipeline. Other topologies have no variants.
		const WebGPU::RenderPipeline &strip = r_cb.index_format == WebGPU::IndexFormat::UINT16 ? pipeline.strip16 : pipeline.strip32;
		if (strip.is_valid()) {
			handle = strip.get();
		}
	}
	r_cb.bindings.set_pipeline(r_cb.stream, handle);
	_sync_ring(r_cb, *pipeline.shader);
}

void RenderingDeviceDriverWebGPU::command_render_draw(CommandBufferID p_cmd_buffer, uint32_t p_vertex_count, uint32_t p_instance_count, uint32_t p_base_vertex, uint32_t p_first_instance) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	_prepare_draw(*cb, false);
	cb->stream.draw(p_vertex_count, p_instance_count, p_base_vertex, p_first_instance);
}

void RenderingDeviceDriverWebGPU::command_render_draw_indexed(CommandBufferID p_cmd_buffer, uint32_t p_index_count, uint32_t p_instance_count, uint32_t p_first_index, int32_t p_vertex_offset, uint32_t p_first_instance) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	_prepare_draw(*cb, true);
	cb->stream.draw_indexed(p_index_count, p_instance_count, p_first_index, p_vertex_offset, p_first_instance);
}

void RenderingDeviceDriverWebGPU::command_render_draw_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, uint32_t p_draw_count, uint32_t p_stride) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(p_indirect_buffer.id);
	const uint32_t stride = p_stride != 0 ? p_stride : CMD_DRAW_ARGS_SIZE;
	_prepare_draw(*cb, false);
	for (uint32_t i = 0; i < p_draw_count; i++) {
		cb->stream.draw_indirect(buffer->gpu, static_cast<uint32_t>(p_offset + static_cast<uint64_t>(i) * stride));
	}
}

void RenderingDeviceDriverWebGPU::command_render_draw_indexed_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, uint32_t p_draw_count, uint32_t p_stride) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(p_indirect_buffer.id);
	const uint32_t stride = p_stride != 0 ? p_stride : CMD_DRAW_INDEXED_ARGS_SIZE;
	_prepare_draw(*cb, true);
	for (uint32_t i = 0; i < p_draw_count; i++) {
		cb->stream.draw_indexed_indirect(buffer->gpu, static_cast<uint32_t>(p_offset + static_cast<uint64_t>(i) * stride));
	}
}

/*****************/
/**** COMPUTE ****/
/*****************/

void RenderingDeviceDriverWebGPU::command_begin_compute_pass(CommandBufferID p_cmd_buffer) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	cb->bindings.reset();
	cb->pipeline = nullptr;
	cb->ring_set = nullptr;
	cb->ring_set_offset_count = 0;
	cb->stream.begin_compute_pass();
}

void RenderingDeviceDriverWebGPU::command_end_compute_pass(CommandBufferID p_cmd_buffer) {
	reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id)->stream.end_compute_pass();
}

void RenderingDeviceDriverWebGPU::_prepare_dispatch(CommandBufferInfo &r_cb) {
	DEV_ASSERT(r_cb.pipeline != nullptr);
	r_cb.bindings.set_pipeline(r_cb.stream, r_cb.pipeline->compute.get());
	_sync_ring(r_cb, *r_cb.pipeline->shader);
}

void RenderingDeviceDriverWebGPU::command_compute_dispatch(CommandBufferID p_cmd_buffer, uint32_t p_x_groups, uint32_t p_y_groups, uint32_t p_z_groups) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	_prepare_dispatch(*cb);
	cb->stream.dispatch(p_x_groups, p_y_groups, p_z_groups);
}

void RenderingDeviceDriverWebGPU::command_compute_dispatch_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(p_indirect_buffer.id);
	_prepare_dispatch(*cb);
	cb->stream.dispatch_indirect(buffer->gpu, static_cast<uint32_t>(p_offset));
}
