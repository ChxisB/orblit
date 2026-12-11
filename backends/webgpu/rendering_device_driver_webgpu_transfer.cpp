/**************************************************************************/
/*  rendering_device_driver_webgpu_transfer.cpp                           */
/**************************************************************************/

#include "backends/webgpu/rendering_device_driver_webgpu.h"
#include "backends/webgpu/webgpu_formats.h"

#include <cstring>

namespace {

// RenderingDevice and WebGPU number the aspects alike: color or all, depth, stencil.
WebGPU::Aspect xfer_aspect(RenderingDeviceDriver::TextureAspect in_aspect) {
	return static_cast<WebGPU::Aspect>(in_aspect);
}

WebGPU::Aspect xfer_aspect_bits(BitField<RenderingDeviceDriver::TextureAspectBits> in_bits_arg) {
	const bool depth = in_bits_arg.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
	const bool stencil = in_bits_arg.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL_BIT);
	if (depth && !stencil) {
		return WebGPU::Aspect::DEPTH_ONLY;
	}
	return stencil && !depth ? WebGPU::Aspect::STENCIL_ONLY : WebGPU::Aspect::ALL;
}

// A copy takes four bytes at a time.
uint32_t xfer_copy_size(uint64_t in_size_arg) {
	return static_cast<uint32_t>((in_size_arg + 3) & ~static_cast<uint64_t>(3));
}

// An array copies one layer at a time and a volume copies by depth, so the third coordinate is one or the other.
WebGPU::TexelCopy xfer_texel(int in_texture, bool in_volume, const RenderingDeviceDriver::TextureSubresourceLayers &in_layers, const Vector3i &in_offset_arg) {
	WebGPU::TexelCopy copy;
	copy.texture = in_texture;
	copy.mip = in_layers.mipmap;
	copy.x = in_offset_arg.x;
	copy.y = in_offset_arg.y;
	copy.z = in_volume ? in_offset_arg.z : in_layers.base_layer;
	copy.aspect = xfer_aspect_bits(in_layers.aspect);
	return copy;
}

} //namespace

void RenderingDeviceDriverWebGPU::command_pipeline_barrier(CommandBufferID in_cmd_buffer, BitField<PipelineStageBits> in_src_stages, BitField<PipelineStageBits> in_dst_stages, VectorView<MemoryAccessBarrier> in_memory_barriers, VectorView<BufferBarrier> in_buffer_barriers, VectorView<TextureBarrier> in_texture_barriers, VectorView<AccelerationStructureBarrier> in_acceleration_structure_barriers) {
	// WebGPU tracks every hazard itself. api_trait_get says barriers are not honored, so this is rarely reached.
}

void RenderingDeviceDriverWebGPU::command_clear_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(in_buffer_arg.id);
	cb->stream.clear_buffer(buffer->gpu, static_cast<uint32_t>(in_offset_arg), xfer_copy_size(in_size_arg));
}

void RenderingDeviceDriverWebGPU::command_copy_buffer(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, BufferID in_dst_buffer, VectorView<BufferCopyRegion> in_regions) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const BufferInfo *src = reinterpret_cast<const BufferInfo *>(in_src_buffer.id);
	const BufferInfo *dst = reinterpret_cast<const BufferInfo *>(in_dst_buffer.id);
	for (uint32_t i = 0; i < in_regions.size(); i++) {
		const BufferCopyRegion &region = in_regions[i];
		_upload_range(*src, region.src_offset, region.size);
		cb->stream.copy_buffer_to_buffer(src->gpu, static_cast<uint32_t>(region.src_offset), dst->gpu, static_cast<uint32_t>(region.dst_offset), xfer_copy_size(region.size));
	}
}

void RenderingDeviceDriverWebGPU::command_copy_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<TextureCopyRegion> in_regions) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const TextureInfo *src = reinterpret_cast<const TextureInfo *>(in_src_texture.id);
	const TextureInfo *dst = reinterpret_cast<const TextureInfo *>(in_dst_texture.id);
	const bool volume = src->dimension == WebGPU::ViewDimension::D3;
	uint32_t block_w = 0;
	uint32_t block_h = 0;
	get_compressed_image_format_block_dimensions(src->rd_format, block_w, block_h);
	for (uint32_t i = 0; i < in_regions.size(); i++) {
		const TextureCopyRegion &region = in_regions[i];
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

RenderingDeviceDriverWebGPU::BufferTextureRegion RenderingDeviceDriverWebGPU::_buffer_texture_region(const TextureInfo &in_texture, const BufferTextureCopyRegion &in_region_arg) const {
	uint32_t block_w = 0;
	uint32_t block_h = 0;
	get_compressed_image_format_block_dimensions(in_texture.rd_format, block_w, block_h);
	const bool volume = in_texture.dimension == WebGPU::ViewDimension::D3;

	BufferTextureRegion out;
	out.texel.texture = in_texture.native_texture;
	out.texel.mip = in_region_arg.texture_subresource.mipmap;
	out.texel.x = in_region_arg.texture_offset.x;
	out.texel.y = in_region_arg.texture_offset.y;
	out.texel.z = volume ? in_region_arg.texture_offset.z : in_region_arg.texture_subresource.layer;
	out.texel.aspect = xfer_aspect(in_region_arg.texture_subresource.aspect);
	out.extent.width = STEPIFY(in_region_arg.texture_region_size.x, block_w);
	out.extent.height = STEPIFY(in_region_arg.texture_region_size.y, block_h);
	out.extent.depth = MAX(1, in_region_arg.texture_region_size.z);
	out.layout.offset = static_cast<uint32_t>(in_region_arg.buffer_offset);
	out.layout.bytes_per_row = static_cast<uint32_t>(in_region_arg.row_pitch);
	out.layout.rows_per_image = out.extent.height / block_h;
	return out;
}

void RenderingDeviceDriverWebGPU::command_copy_buffer_to_texture(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<BufferTextureCopyRegion> in_regions) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const BufferInfo *src = reinterpret_cast<const BufferInfo *>(in_src_buffer.id);
	const TextureInfo *dst = reinterpret_cast<const TextureInfo *>(in_dst_texture.id);
	for (uint32_t i = 0; i < in_regions.size(); i++) {
		const BufferTextureRegion region = _buffer_texture_region(*dst, in_regions[i]);
		_upload_range(*src, region.layout.offset, static_cast<uint64_t>(region.layout.bytes_per_row) * region.layout.rows_per_image * region.extent.depth);
		cb->stream.copy_buffer_to_texture(src->gpu, region.layout, region.texel, region.extent);
	}
}

void RenderingDeviceDriverWebGPU::command_copy_texture_to_buffer(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, BufferID in_dst_buffer, VectorView<BufferTextureCopyRegion> in_regions) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const TextureInfo *src = reinterpret_cast<const TextureInfo *>(in_src_texture.id);
	const BufferInfo *dst = reinterpret_cast<const BufferInfo *>(in_dst_buffer.id);
	for (uint32_t i = 0; i < in_regions.size(); i++) {
		const BufferTextureRegion region = _buffer_texture_region(*src, in_regions[i]);
		cb->stream.copy_texture_to_buffer(region.texel, dst->gpu, region.layout, region.extent);
	}
}

void RenderingDeviceDriverWebGPU::_empty_pass(CommandBufferInfo &out_cb, const WebGPU::ColorAttachment *in_color, const WebGPU::DepthStencilAttachment *in_depth) {
	out_cb.stream.begin_render_pass(in_color, in_color != nullptr ? 1 : 0, in_depth);
	out_cb.stream.end_render_pass();
}

void RenderingDeviceDriverWebGPU::command_clear_color_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, const Color &in_color, const TextureSubresourceRange &in_subresources) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const TextureInfo *texture = reinterpret_cast<const TextureInfo *>(in_texture.id);
	// WebGPU clears a texture by loading it as an attachment, one mip and one layer at a time.
	for (uint32_t mip = 0; mip < in_subresources.mipmap_count; mip++) {
		for (uint32_t layer = 0; layer < in_subresources.layer_count; layer++) {
			WebGPU::ColorAttachment attachment;
			attachment.view = _transient_view(*cb, *texture, in_subresources.base_mipmap + mip, in_subresources.base_layer + layer);
			attachment.load = WebGPU::LoadOp::CLEAR;
			attachment.store = WebGPU::StoreOp::STORE;
			const float clear[4] = { in_color.r, in_color.g, in_color.b, in_color.a };
			std::memcpy(attachment.clear, clear, sizeof(clear));
			_empty_pass(*cb, &attachment, nullptr);
		}
	}
}

void RenderingDeviceDriverWebGPU::command_clear_depth_stencil_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const TextureSubresourceRange &in_subresources) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const TextureInfo *texture = reinterpret_cast<const TextureInfo *>(in_texture.id);
	// An aspect the caller left out keeps its contents.
	const bool clear_depth = in_subresources.aspect.has_flag(TEXTURE_ASPECT_DEPTH_BIT);
	const bool clear_stencil = in_subresources.aspect.has_flag(TEXTURE_ASPECT_STENCIL_BIT);
	for (uint32_t mip = 0; mip < in_subresources.mipmap_count; mip++) {
		for (uint32_t layer = 0; layer < in_subresources.layer_count; layer++) {
			WebGPU::DepthStencilAttachment attachment;
			attachment.view = _transient_view(*cb, *texture, in_subresources.base_mipmap + mip, in_subresources.base_layer + layer);
			attachment.depth_load = clear_depth ? WebGPU::LoadOp::CLEAR : WebGPU::LoadOp::LOAD;
			attachment.depth_clear = in_depth;
			attachment.has_stencil = WebGPU::format_has_stencil(texture->format);
			attachment.stencil_load = clear_stencil ? WebGPU::LoadOp::CLEAR : WebGPU::LoadOp::LOAD;
			attachment.stencil_clear = in_stencil;
			_empty_pass(*cb, nullptr, &attachment);
		}
	}
}

void RenderingDeviceDriverWebGPU::command_resolve_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) {
	CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffer.id);
	const TextureInfo *src = reinterpret_cast<const TextureInfo *>(in_src_texture.id);
	const TextureInfo *dst = reinterpret_cast<const TextureInfo *>(in_dst_texture.id);
	// A pass that loads the multisampled texture and drops it resolves it into the target.
	WebGPU::ColorAttachment attachment;
	attachment.view = _transient_view(*cb, *src, in_src_mipmap, in_src_layer);
	attachment.resolve = _transient_view(*cb, *dst, in_dst_mipmap, in_dst_layer);
	attachment.load = WebGPU::LoadOp::LOAD;
	attachment.store = WebGPU::StoreOp::DISCARD;
	_empty_pass(*cb, &attachment, nullptr);
}
