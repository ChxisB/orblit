/**************************************************************************/
/*  rendering_device_driver_webgpu_transfer.cpp                           */
/**************************************************************************/

#include "engine/backends/webgpu/rendering_device_driver_webgpu.h"

#include "backends/webgpu/webgpu_formats.h"

#include <cstring>

namespace {

// RenderingDevice and WebGPU number the aspects alike: color or all, depth, stencil.
WebGPU::Aspect xfer_aspect(RenderingDeviceDriver::TextureAspect p_aspect) {
	return static_cast<WebGPU::Aspect>(p_aspect);
}

WebGPU::Aspect xfer_aspect_bits(BitField<RenderingDeviceDriver::TextureAspectBits> p_bits) {
	const bool depth = p_bits.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
	const bool stencil = p_bits.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL_BIT);
	if (depth && !stencil) {
		return WebGPU::Aspect::DEPTH_ONLY;
	}
	return stencil && !depth ? WebGPU::Aspect::STENCIL_ONLY : WebGPU::Aspect::ALL;
}

// A copy takes four bytes at a time.
uint32_t xfer_copy_size(uint64_t p_size) {
	return static_cast<uint32_t>((p_size + 3) & ~static_cast<uint64_t>(3));
}

// An array copies one layer at a time and a volume copies by depth, so the third coordinate is one or the other.
WebGPU::TexelCopy xfer_texel(int p_texture, bool p_volume, const RenderingDeviceDriver::TextureSubresourceLayers &p_layers, const Vector3i &p_offset) {
	WebGPU::TexelCopy copy;
	copy.texture = p_texture;
	copy.mip = p_layers.mipmap;
	copy.x = p_offset.x;
	copy.y = p_offset.y;
	copy.z = p_volume ? p_offset.z : p_layers.base_layer;
	copy.aspect = xfer_aspect_bits(p_layers.aspect);
	return copy;
}

} //namespace

void RenderingDeviceDriverWebGPU::command_pipeline_barrier(CommandBufferID p_cmd_buffer, BitField<PipelineStageBits> p_src_stages, BitField<PipelineStageBits> p_dst_stages, VectorView<MemoryAccessBarrier> p_memory_barriers, VectorView<BufferBarrier> p_buffer_barriers, VectorView<TextureBarrier> p_texture_barriers, VectorView<AccelerationStructureBarrier> p_acceleration_structure_barriers) {
	// WebGPU tracks every hazard itself. api_trait_get says barriers are not honored, so this is rarely reached.
}

void RenderingDeviceDriverWebGPU::command_clear_buffer(CommandBufferID p_cmd_buffer, BufferID p_buffer, uint64_t p_offset, uint64_t p_size) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(p_buffer.id);
	cb->stream.clear_buffer(buffer->gpu, static_cast<uint32_t>(p_offset), xfer_copy_size(p_size));
}

void RenderingDeviceDriverWebGPU::command_copy_buffer(CommandBufferID p_cmd_buffer, BufferID p_src_buffer, BufferID p_dst_buffer, VectorView<BufferCopyRegion> p_regions) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const BufferInfo *src = reinterpret_cast<const BufferInfo *>(p_src_buffer.id);
	const BufferInfo *dst = reinterpret_cast<const BufferInfo *>(p_dst_buffer.id);
	for (uint32_t i = 0; i < p_regions.size(); i++) {
		const BufferCopyRegion &region = p_regions[i];
		_upload_range(*src, region.src_offset, region.size);
		cb->stream.copy_buffer_to_buffer(src->gpu, static_cast<uint32_t>(region.src_offset), dst->gpu, static_cast<uint32_t>(region.dst_offset), xfer_copy_size(region.size));
	}
}

void RenderingDeviceDriverWebGPU::command_copy_texture(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, VectorView<TextureCopyRegion> p_regions) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const TextureInfo *src = reinterpret_cast<const TextureInfo *>(p_src_texture.id);
	const TextureInfo *dst = reinterpret_cast<const TextureInfo *>(p_dst_texture.id);
	const bool volume = src->dimension == WebGPU::ViewDimension::D3;
	uint32_t block_w = 0;
	uint32_t block_h = 0;
	get_compressed_image_format_block_dimensions(src->rd_format, block_w, block_h);
	for (uint32_t i = 0; i < p_regions.size(); i++) {
		const TextureCopyRegion &region = p_regions[i];
		// A compressed texture copies whole blocks, and a small mip holds a partial one.
		WebGPU::Extent extent;
		extent.width = STEPIFY(region.size.x, block_w);
		extent.height = STEPIFY(region.size.y, block_h);
		extent.depth = volume ? region.size.z : region.src_subresources.layer_count;
		cb->stream.copy_texture_to_texture(
				xfer_texel(src->native_texture, volume, region.src_subresources, region.src_offset),
				xfer_texel(dst->native_texture, volume, region.dst_subresources, region.dst_offset),
				extent);
	}
}

RenderingDeviceDriverWebGPU::BufferTextureRegion RenderingDeviceDriverWebGPU::_buffer_texture_region(const TextureInfo &p_texture, const BufferTextureCopyRegion &p_region) const {
	uint32_t block_w = 0;
	uint32_t block_h = 0;
	get_compressed_image_format_block_dimensions(p_texture.rd_format, block_w, block_h);
	const bool volume = p_texture.dimension == WebGPU::ViewDimension::D3;

	BufferTextureRegion out;
	out.texel.texture = p_texture.native_texture;
	out.texel.mip = p_region.texture_subresource.mipmap;
	out.texel.x = p_region.texture_offset.x;
	out.texel.y = p_region.texture_offset.y;
	out.texel.z = volume ? p_region.texture_offset.z : p_region.texture_subresource.layer;
	out.texel.aspect = xfer_aspect(p_region.texture_subresource.aspect);
	out.extent.width = STEPIFY(p_region.texture_region_size.x, block_w);
	out.extent.height = STEPIFY(p_region.texture_region_size.y, block_h);
	out.extent.depth = MAX(1, p_region.texture_region_size.z);
	out.layout.offset = static_cast<uint32_t>(p_region.buffer_offset);
	out.layout.bytes_per_row = static_cast<uint32_t>(p_region.row_pitch);
	out.layout.rows_per_image = out.extent.height / block_h;
	return out;
}

void RenderingDeviceDriverWebGPU::command_copy_buffer_to_texture(CommandBufferID p_cmd_buffer, BufferID p_src_buffer, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, VectorView<BufferTextureCopyRegion> p_regions) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const BufferInfo *src = reinterpret_cast<const BufferInfo *>(p_src_buffer.id);
	const TextureInfo *dst = reinterpret_cast<const TextureInfo *>(p_dst_texture.id);
	for (uint32_t i = 0; i < p_regions.size(); i++) {
		const BufferTextureRegion region = _buffer_texture_region(*dst, p_regions[i]);
		_upload_range(*src, region.layout.offset, static_cast<uint64_t>(region.layout.bytes_per_row) * region.layout.rows_per_image * region.extent.depth);
		cb->stream.copy_buffer_to_texture(src->gpu, region.layout, region.texel, region.extent);
	}
}

void RenderingDeviceDriverWebGPU::command_copy_texture_to_buffer(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, BufferID p_dst_buffer, VectorView<BufferTextureCopyRegion> p_regions) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const TextureInfo *src = reinterpret_cast<const TextureInfo *>(p_src_texture.id);
	const BufferInfo *dst = reinterpret_cast<const BufferInfo *>(p_dst_buffer.id);
	for (uint32_t i = 0; i < p_regions.size(); i++) {
		const BufferTextureRegion region = _buffer_texture_region(*src, p_regions[i]);
		cb->stream.copy_texture_to_buffer(region.texel, dst->gpu, region.layout, region.extent);
	}
}

void RenderingDeviceDriverWebGPU::_empty_pass(CommandBufferInfo &r_cb, const WebGPU::ColorAttachment *p_color, const WebGPU::DepthStencilAttachment *p_depth) {
	r_cb.stream.begin_render_pass(p_color, p_color != nullptr ? 1 : 0, p_depth);
	r_cb.stream.end_render_pass();
}

void RenderingDeviceDriverWebGPU::command_clear_color_texture(CommandBufferID p_cmd_buffer, TextureID p_texture, TextureLayout p_texture_layout, const Color &p_color, const TextureSubresourceRange &p_subresources) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const TextureInfo *texture = reinterpret_cast<const TextureInfo *>(p_texture.id);
	// WebGPU clears a texture by loading it as an attachment, one mip and one layer at a time.
	for (uint32_t mip = 0; mip < p_subresources.mipmap_count; mip++) {
		for (uint32_t layer = 0; layer < p_subresources.layer_count; layer++) {
			WebGPU::ColorAttachment attachment;
			attachment.view = _transient_view(*cb, *texture, p_subresources.base_mipmap + mip, p_subresources.base_layer + layer);
			attachment.load = WebGPU::LoadOp::CLEAR;
			attachment.store = WebGPU::StoreOp::STORE;
			const float clear[4] = { p_color.r, p_color.g, p_color.b, p_color.a };
			std::memcpy(attachment.clear, clear, sizeof(clear));
			_empty_pass(*cb, &attachment, nullptr);
		}
	}
}

void RenderingDeviceDriverWebGPU::command_clear_depth_stencil_texture(CommandBufferID p_cmd_buffer, TextureID p_texture, TextureLayout p_texture_layout, float p_depth, uint8_t p_stencil, const TextureSubresourceRange &p_subresources) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const TextureInfo *texture = reinterpret_cast<const TextureInfo *>(p_texture.id);
	// An aspect the caller left out keeps its contents.
	const bool clear_depth = p_subresources.aspect.has_flag(TEXTURE_ASPECT_DEPTH_BIT);
	const bool clear_stencil = p_subresources.aspect.has_flag(TEXTURE_ASPECT_STENCIL_BIT);
	for (uint32_t mip = 0; mip < p_subresources.mipmap_count; mip++) {
		for (uint32_t layer = 0; layer < p_subresources.layer_count; layer++) {
			WebGPU::DepthStencilAttachment attachment;
			attachment.view = _transient_view(*cb, *texture, p_subresources.base_mipmap + mip, p_subresources.base_layer + layer);
			attachment.depth_load = clear_depth ? WebGPU::LoadOp::CLEAR : WebGPU::LoadOp::LOAD;
			attachment.depth_clear = p_depth;
			attachment.has_stencil = WebGPU::format_has_stencil(texture->format);
			attachment.stencil_load = clear_stencil ? WebGPU::LoadOp::CLEAR : WebGPU::LoadOp::LOAD;
			attachment.stencil_clear = p_stencil;
			_empty_pass(*cb, nullptr, &attachment);
		}
	}
}

void RenderingDeviceDriverWebGPU::command_resolve_texture(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, uint32_t p_src_layer, uint32_t p_src_mipmap, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, uint32_t p_dst_layer, uint32_t p_dst_mipmap) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffer.id);
	const TextureInfo *src = reinterpret_cast<const TextureInfo *>(p_src_texture.id);
	const TextureInfo *dst = reinterpret_cast<const TextureInfo *>(p_dst_texture.id);
	// A pass that loads the multisampled texture and drops it resolves it into the target.
	WebGPU::ColorAttachment attachment;
	attachment.view = _transient_view(*cb, *src, p_src_mipmap, p_src_layer);
	attachment.resolve = _transient_view(*cb, *dst, p_dst_mipmap, p_dst_layer);
	attachment.load = WebGPU::LoadOp::LOAD;
	attachment.store = WebGPU::StoreOp::DISCARD;
	_empty_pass(*cb, &attachment, nullptr);
}
