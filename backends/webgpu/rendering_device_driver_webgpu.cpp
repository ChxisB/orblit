/**************************************************************************/
/*  rendering_device_driver_webgpu.cpp                                    */
/**************************************************************************/

#include "rendering_device_driver_webgpu.h"

#include "backends/webgpu/webgpu_formats.h"

using RDC = RenderingDeviceCommons;

namespace {

// A key is a limit RenderingDevice asks for and the name of the WebGPU limit that answers it.
struct LimitName {
	RDC::Limit limit;
	const char *name;
};

constexpr LimitName LIMIT_NAMES[] = {
	{ RDC::LIMIT_MAX_BOUND_UNIFORM_SETS, "maxBindGroups" },
	{ RDC::LIMIT_MAX_FRAMEBUFFER_COLOR_ATTACHMENTS, "maxColorAttachments" },
	{ RDC::LIMIT_MAX_TEXTURES_PER_UNIFORM_SET, "maxBindingsPerBindGroup" },
	{ RDC::LIMIT_MAX_SAMPLERS_PER_UNIFORM_SET, "maxBindingsPerBindGroup" },
	{ RDC::LIMIT_MAX_STORAGE_BUFFERS_PER_UNIFORM_SET, "maxBindingsPerBindGroup" },
	{ RDC::LIMIT_MAX_STORAGE_IMAGES_PER_UNIFORM_SET, "maxBindingsPerBindGroup" },
	{ RDC::LIMIT_MAX_UNIFORM_BUFFERS_PER_UNIFORM_SET, "maxBindingsPerBindGroup" },
	{ RDC::LIMIT_MAX_FRAMEBUFFER_HEIGHT, "maxTextureDimension2D" },
	{ RDC::LIMIT_MAX_FRAMEBUFFER_WIDTH, "maxTextureDimension2D" },
	{ RDC::LIMIT_MAX_TEXTURE_ARRAY_LAYERS, "maxTextureArrayLayers" },
	{ RDC::LIMIT_MAX_TEXTURE_SIZE_1D, "maxTextureDimension1D" },
	{ RDC::LIMIT_MAX_TEXTURE_SIZE_2D, "maxTextureDimension2D" },
	{ RDC::LIMIT_MAX_TEXTURE_SIZE_3D, "maxTextureDimension3D" },
	{ RDC::LIMIT_MAX_TEXTURE_SIZE_CUBE, "maxTextureDimension2D" },
	{ RDC::LIMIT_MAX_TEXTURES_PER_SHADER_STAGE, "maxSampledTexturesPerShaderStage" },
	{ RDC::LIMIT_MAX_SAMPLERS_PER_SHADER_STAGE, "maxSamplersPerShaderStage" },
	{ RDC::LIMIT_MAX_STORAGE_BUFFERS_PER_SHADER_STAGE, "maxStorageBuffersPerShaderStage" },
	{ RDC::LIMIT_MAX_STORAGE_IMAGES_PER_SHADER_STAGE, "maxStorageTexturesPerShaderStage" },
	{ RDC::LIMIT_MAX_UNIFORM_BUFFERS_PER_SHADER_STAGE, "maxUniformBuffersPerShaderStage" },
	{ RDC::LIMIT_MAX_UNIFORM_BUFFER_SIZE, "maxUniformBufferBindingSize" },
	{ RDC::LIMIT_MAX_VERTEX_INPUT_ATTRIBUTE_OFFSET, "maxVertexBufferArrayStride" },
	{ RDC::LIMIT_MAX_VERTEX_INPUT_ATTRIBUTES, "maxVertexAttributes" },
	{ RDC::LIMIT_MAX_VERTEX_INPUT_BINDINGS, "maxVertexBuffers" },
	{ RDC::LIMIT_MAX_VERTEX_INPUT_BINDING_STRIDE, "maxVertexBufferArrayStride" },
	{ RDC::LIMIT_MIN_UNIFORM_BUFFER_OFFSET_ALIGNMENT, "minUniformBufferOffsetAlignment" },
	{ RDC::LIMIT_MAX_COMPUTE_SHARED_MEMORY_SIZE, "maxComputeWorkgroupStorageSize" },
	{ RDC::LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_X, "maxComputeWorkgroupsPerDimension" },
	{ RDC::LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Y, "maxComputeWorkgroupsPerDimension" },
	{ RDC::LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Z, "maxComputeWorkgroupsPerDimension" },
	{ RDC::LIMIT_MAX_COMPUTE_WORKGROUP_INVOCATIONS, "maxComputeInvocationsPerWorkgroup" },
	{ RDC::LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_X, "maxComputeWorkgroupSizeX" },
	{ RDC::LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_Y, "maxComputeWorkgroupSizeY" },
	{ RDC::LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_Z, "maxComputeWorkgroupSizeZ" },
	{ RDC::LIMIT_MAX_VIEWPORT_DIMENSIONS_X, "maxTextureDimension2D" },
	{ RDC::LIMIT_MAX_VIEWPORT_DIMENSIONS_Y, "maxTextureDimension2D" },
	{ RDC::LIMIT_MAX_SHADER_VARYINGS, "maxInterStageShaderVariables" },
};

// Two bits of the dynamic offset word hold a frame slice.
constexpr uint32_t MAX_FRAMES = 4;
// Buffer sizes and copies in WebGPU come in multiples of four.
constexpr uint64_t BUFFER_ALIGNMENT = 4;
// A dynamic offset is a multiple of 256 on every adapter, and a frame slice is bound by its offset.
constexpr uint64_t DYNAMIC_ALIGNMENT = 256;

uint64_t aligned_size(uint64_t p_size, uint64_t p_alignment) {
	return (p_size + p_alignment - 1) & ~(p_alignment - 1);
}

uint32_t buffer_usage_flags(BitField<RDD::BufferUsageBits> p_usage, bool p_readback) {
	if (p_readback) {
		return WebGPU::BufferUsage::MAP_READ | WebGPU::BufferUsage::COPY_DST;
	}
	// Every buffer is written with the queue, so every buffer takes copies in.
	uint32_t flags = WebGPU::BufferUsage::COPY_DST;
	const struct {
		RDD::BufferUsageBits bit;
		uint32_t flag;
	} map[] = {
		{ RDD::BUFFER_USAGE_TRANSFER_FROM_BIT, WebGPU::BufferUsage::COPY_SRC },
		{ RDD::BUFFER_USAGE_UNIFORM_BIT, WebGPU::BufferUsage::UNIFORM },
		{ RDD::BUFFER_USAGE_STORAGE_BIT, WebGPU::BufferUsage::STORAGE },
		{ RDD::BUFFER_USAGE_INDEX_BIT, WebGPU::BufferUsage::INDEX },
		{ RDD::BUFFER_USAGE_VERTEX_BIT, WebGPU::BufferUsage::VERTEX },
		{ RDD::BUFFER_USAGE_INDIRECT_BIT, WebGPU::BufferUsage::INDIRECT },
	};
	for (const auto &entry : map) {
		if (p_usage.has_flag(entry.bit)) {
			flags |= entry.flag;
		}
	}
	return flags;
}

uint32_t texture_usage_flags(uint32_t p_usage) {
	const struct {
		uint32_t bits;
		uint32_t flag;
	} map[] = {
		{ RDC::TEXTURE_USAGE_SAMPLING_BIT | RDC::TEXTURE_USAGE_INPUT_ATTACHMENT_BIT, WebGPU::TextureUsage::TEXTURE_BINDING },
		{ RDC::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RDC::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, WebGPU::TextureUsage::RENDER_ATTACHMENT },
		{ RDC::TEXTURE_USAGE_STORAGE_BIT, WebGPU::TextureUsage::STORAGE_BINDING },
		{ RDC::TEXTURE_USAGE_CAN_UPDATE_BIT | RDC::TEXTURE_USAGE_CAN_COPY_TO_BIT, WebGPU::TextureUsage::COPY_DST },
		{ RDC::TEXTURE_USAGE_CAN_COPY_FROM_BIT | RDC::TEXTURE_USAGE_CPU_READ_BIT, WebGPU::TextureUsage::COPY_SRC },
	};
	uint32_t flags = 0;
	for (const auto &entry : map) {
		if (p_usage & entry.bits) {
			flags |= entry.flag;
		}
	}
	return flags;
}

// WebGPU makes a cube map a 2D texture with six layers, so the texture and its view have different dimensions.
bool texture_dimensions(RDC::TextureType p_type, WebGPU::Dimension &r_texture, WebGPU::ViewDimension &r_view) {
	switch (p_type) {
		case RDC::TEXTURE_TYPE_1D:
			r_texture = WebGPU::Dimension::D1;
			r_view = WebGPU::ViewDimension::D1;
			return true;
		case RDC::TEXTURE_TYPE_2D:
			r_texture = WebGPU::Dimension::D2;
			r_view = WebGPU::ViewDimension::D2;
			return true;
		case RDC::TEXTURE_TYPE_3D:
			r_texture = WebGPU::Dimension::D3;
			r_view = WebGPU::ViewDimension::D3;
			return true;
		case RDC::TEXTURE_TYPE_CUBE:
			r_texture = WebGPU::Dimension::D2;
			r_view = WebGPU::ViewDimension::CUBE;
			return true;
		case RDC::TEXTURE_TYPE_2D_ARRAY:
			r_texture = WebGPU::Dimension::D2;
			r_view = WebGPU::ViewDimension::D2_ARRAY;
			return true;
		case RDC::TEXTURE_TYPE_CUBE_ARRAY:
			r_texture = WebGPU::Dimension::D2;
			r_view = WebGPU::ViewDimension::CUBE_ARRAY;
			return true;
		default:
			// WebGPU has no one dimensional array texture.
			return false;
	}
}

WebGPU::ViewDimension slice_dimension(RDC::TextureSliceType p_type) {
	switch (p_type) {
		case RDC::TEXTURE_SLICE_CUBEMAP:
			return WebGPU::ViewDimension::CUBE;
		case RDC::TEXTURE_SLICE_3D:
			return WebGPU::ViewDimension::D3;
		case RDC::TEXTURE_SLICE_2D_ARRAY:
			return WebGPU::ViewDimension::D2_ARRAY;
		default:
			return WebGPU::ViewDimension::D2;
	}
}

WebGPU::Filter filter_from(RDC::SamplerFilter p_filter) {
	return p_filter == RDC::SAMPLER_FILTER_LINEAR ? WebGPU::Filter::LINEAR : WebGPU::Filter::NEAREST;
}

// Border and mirror clamp modes have no WebGPU form. The nearest one is the edge.
WebGPU::AddressMode address_from(RDC::SamplerRepeatMode p_mode) {
	switch (p_mode) {
		case RDC::SAMPLER_REPEAT_MODE_REPEAT:
			return WebGPU::AddressMode::REPEAT;
		case RDC::SAMPLER_REPEAT_MODE_MIRRORED_REPEAT:
			return WebGPU::AddressMode::MIRROR_REPEAT;
		default:
			return WebGPU::AddressMode::CLAMP_TO_EDGE;
	}
}

// The view's data format when it names one. Otherwise the texture's own format stays.
bool view_format(const RDD::TextureView &p_view, WebGPU::Format &r_format) {
	return p_view.format == RDC::DATA_FORMAT_MAX || WebGPU::texture_format_from_data(p_view.format, r_format);
}

} //namespace

Error RenderingDeviceDriverWebGPU::initialize(uint32_t p_device_index, uint32_t p_frame_count) {
	ERR_FAIL_COND_V_MSG(p_frame_count == 0 || p_frame_count > MAX_FRAMES, ERR_INVALID_PARAMETER, vformat("The frame count %d is outside 1 to %d.", p_frame_count, MAX_FRAMES));
	// The device is asked for before the driver is made, because the browser answers late.
	ERR_FAIL_COND_V_MSG(WebGPU::device_limit("maxBindGroups") == 0, ERR_UNAVAILABLE, "The WebGPU device is not ready.");
	frame_count = p_frame_count;
	ring.emplace(RING_CAPACITY);
	capabilities.device_family = DEVICE_WEBGPU;
	capabilities.version_major = 1;
	capabilities.version_minor = 0;
	return OK;
}

/*****************/
/**** BUFFERS ****/
/*****************/

RDD::BufferID RenderingDeviceDriverWebGPU::buffer_create(uint64_t p_size, BitField<BufferUsageBits> p_usage, MemoryAllocationType p_allocation_type, uint64_t p_frames_drawn) {
	const bool dynamic = p_usage.has_flag(BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT);
	const uint64_t size = aligned_size(p_size, dynamic ? DYNAMIC_ALIGNMENT : BUFFER_ALIGNMENT);
	const uint64_t total = size * (dynamic ? frame_count : 1);
	ERR_FAIL_COND_V_MSG(total > WebGPU::device_limit("maxBufferSize"), BufferID(), vformat("A buffer of %d bytes is over the device limit.", total));
	const bool readback = p_allocation_type == MEMORY_ALLOCATION_TYPE_CPU && p_usage.has_flag(BUFFER_USAGE_TRANSFER_TO_BIT) && !p_usage.has_flag(BUFFER_USAGE_TRANSFER_FROM_BIT);

	BufferInfo *info = buffers.alloc();
	info->gpu = WebGPU::buffer_create(static_cast<uint32_t>(total), buffer_usage_flags(p_usage, readback));
	info->size = size;
	info->dynamic = dynamic;
	info->upload = p_allocation_type == MEMORY_ALLOCATION_TYPE_CPU && p_usage.has_flag(BUFFER_USAGE_TRANSFER_FROM_BIT);
	info->shadow.resize_initialized(total);
	memory_used += total;
	return BufferID(info);
}

bool RenderingDeviceDriverWebGPU::buffer_set_texel_format(BufferID p_buffer, DataFormat p_format) {
	// The engine makes one texel buffer that no shader reads. A shader that does read one fails to translate.
	return true;
}

void RenderingDeviceDriverWebGPU::buffer_free(BufferID p_buffer) {
	BufferInfo *info = reinterpret_cast<BufferInfo *>(p_buffer.id);
	memory_used -= info->shadow.size();
	buffers.free(info);
}

uint64_t RenderingDeviceDriverWebGPU::buffer_get_allocation_size(BufferID p_buffer) {
	return reinterpret_cast<const BufferInfo *>(p_buffer.id)->shadow.size();
}

uint8_t *RenderingDeviceDriverWebGPU::buffer_map(BufferID p_buffer) {
	BufferInfo *info = reinterpret_cast<BufferInfo *>(p_buffer.id);
	ERR_FAIL_COND_V_MSG(info->dynamic, nullptr, "Buffer must NOT have BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT. Use buffer_persistent_map_advance() instead.");
	return info->shadow.ptr();
}

void RenderingDeviceDriverWebGPU::buffer_unmap(BufferID p_buffer) {
	const BufferInfo *info = reinterpret_cast<const BufferInfo *>(p_buffer.id);
	// RenderingDevice maps a whole staging block to fill a few bytes. The copy out of it sends only those bytes.
	if (!info->upload) {
		WebGPU::buffer_write(info->gpu, 0, info->shadow.ptr(), static_cast<uint32_t>(info->shadow.size()));
	}
}

void RenderingDeviceDriverWebGPU::_upload_range(const BufferInfo &p_buffer, uint64_t p_offset, uint64_t p_size) const {
	if (!p_buffer.upload) {
		return;
	}
	// The write needs a multiple of four for both ends.
	const uint64_t begin = p_offset & ~(BUFFER_ALIGNMENT - 1);
	const uint64_t end = MIN(aligned_size(p_offset + p_size, BUFFER_ALIGNMENT), p_buffer.shadow.size());
	WebGPU::buffer_write(p_buffer.gpu, static_cast<uint32_t>(begin), p_buffer.shadow.ptr() + begin, static_cast<uint32_t>(end - begin));
}

uint8_t *RenderingDeviceDriverWebGPU::buffer_persistent_map_advance(BufferID p_buffer, uint64_t p_frames_drawn) {
	BufferInfo *info = reinterpret_cast<BufferInfo *>(p_buffer.id);
	ERR_FAIL_COND_V_MSG(!info->dynamic, nullptr, "Buffer must have BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT. Use buffer_map() instead.");
	info->slice = (info->slice + 1) % frame_count;
	return info->shadow.ptr() + info->slice * info->size;
}

uint64_t RenderingDeviceDriverWebGPU::buffer_get_dynamic_offsets(Span<BufferID> p_buffers) {
	uint64_t mask = 0;
	uint64_t shift = 0;
	for (const BufferID &buffer : p_buffers) {
		const BufferInfo *info = reinterpret_cast<const BufferInfo *>(buffer.id);
		if (info->dynamic) {
			mask |= static_cast<uint64_t>(info->slice) << shift;
			shift += 2;
		}
	}
	return mask;
}

void RenderingDeviceDriverWebGPU::buffer_flush(BufferID p_buffer) {
	const BufferInfo *info = reinterpret_cast<const BufferInfo *>(p_buffer.id);
	if (info->dynamic) {
		const uint64_t offset = info->slice * info->size;
		WebGPU::buffer_write(info->gpu, static_cast<uint32_t>(offset), info->shadow.ptr() + offset, static_cast<uint32_t>(info->size));
	}
}

uint64_t RenderingDeviceDriverWebGPU::buffer_get_device_address(BufferID p_buffer) {
	// has_feature reports no device address, so RenderingDevice never asks.
	ERR_FAIL_V_MSG(0, "WebGPU has no buffer device address.");
}

/*****************/
/**** TEXTURE ****/
/*****************/

RDD::TextureID RenderingDeviceDriverWebGPU::_texture_shared_create(const TextureInfo &p_original, const TextureView &p_view, const WebGPU::TextureViewDesc &p_desc) {
	WebGPU::TextureViewDesc desc = p_desc;
	desc.format = p_original.format;
	ERR_FAIL_COND_V_MSG(!view_format(p_view, desc.format), TextureID(), "WebGPU has no texture format for this view.");
	desc.aspect = WebGPU::sampled_aspect(desc.format);

	TextureInfo *info = textures.alloc();
	info->view = WebGPU::texture_view_create(p_original.texture, desc);
	info->native_texture = p_original.native_texture;
	info->format = desc.format;
	info->dimension = desc.dimension;
	info->rd_format = p_view.format == DATA_FORMAT_MAX ? p_original.rd_format : p_view.format;
	info->width = MAX(1u, p_original.width >> desc.base_mip);
	info->height = MAX(1u, p_original.height >> desc.base_mip);
	info->depth = p_original.depth;
	info->layers = desc.layer_count;
	info->mipmaps = desc.mip_count;
	return TextureID(info);
}

RDD::TextureID RenderingDeviceDriverWebGPU::texture_create(const TextureFormat &p_format, const TextureView &p_view) {
	WebGPU::TextureDesc desc;
	ERR_FAIL_COND_V_MSG(!WebGPU::texture_format_from_data(p_format.format, desc.format), TextureID(), vformat("WebGPU has no texture format for %s.", FORMAT_NAMES[p_format.format]));
	WebGPU::TextureViewDesc view_desc;
	ERR_FAIL_COND_V_MSG(!texture_dimensions(p_format.texture_type, desc.dimension, view_desc.dimension), TextureID(), "WebGPU has no one dimensional array texture.");
	const char *feature = WebGPU::format_feature(desc.format);
	ERR_FAIL_COND_V_MSG(feature != nullptr && !WebGPU::device_has_feature(feature), TextureID(), vformat("The format %s needs the device feature %s.", FORMAT_NAMES[p_format.format], feature));
	view_desc.format = desc.format;
	ERR_FAIL_COND_V_MSG(!view_format(p_view, view_desc.format), TextureID(), "WebGPU has no texture format for this view.");
	view_desc.aspect = WebGPU::sampled_aspect(view_desc.format);

	const bool is_3d = p_format.texture_type == TEXTURE_TYPE_3D;
	// WebGPU wants a compressed texture to be a whole number of blocks. A smaller image already fills one block.
	uint32_t block_w = 0;
	uint32_t block_h = 0;
	get_compressed_image_format_block_dimensions(p_format.format, block_w, block_h);
	desc.width = STEPIFY(p_format.width, block_w);
	desc.height = STEPIFY(p_format.height, block_h);
	desc.depth_or_layers = is_3d ? p_format.depth : p_format.array_layers;
	desc.mips = p_format.mipmaps;
	desc.samples = TEXTURE_SAMPLES_COUNT[p_format.samples];
	desc.usage = texture_usage_flags(p_format.usage_bits);
	// A clear draws an empty pass, which needs the render attachment usage. Only a clear asks for a copy target.
	const bool renderable = WebGPU::format_is_renderable(desc.format) || WebGPU::format_has_depth(desc.format) || WebGPU::format_has_stencil(desc.format);
	const bool can_clear = (p_format.usage_bits & TEXTURE_USAGE_CAN_COPY_TO_BIT) && renderable && p_format.texture_type != TEXTURE_TYPE_1D && p_format.texture_type != TEXTURE_TYPE_3D;
	if (can_clear) {
		desc.usage |= WebGPU::TextureUsage::RENDER_ATTACHMENT;
	}
	for (const DataFormat &shareable : p_format.shareable_formats) {
		WebGPU::Format other;
		if (WebGPU::texture_format_from_data(shareable, other) && other != desc.format) {
			desc.view_format = other;
			break;
		}
	}
	view_desc.mip_count = p_format.mipmaps;
	view_desc.layer_count = is_3d ? 1 : p_format.array_layers;

	TextureInfo *info = textures.alloc();
	info->texture = WebGPU::texture_create(desc);
	info->view = WebGPU::texture_view_create(info->texture, view_desc);
	info->owns_texture = true;
	info->native_texture = info->texture.get();
	info->format = desc.format;
	info->view_format = desc.view_format;
	info->dimension = view_desc.dimension;
	info->rd_format = p_format.format;
	info->width = p_format.width;
	info->height = p_format.height;
	info->depth = is_3d ? p_format.depth : 1;
	info->layers = view_desc.layer_count;
	info->mipmaps = p_format.mipmaps;
	const uint64_t per_layer = get_image_format_required_size(p_format.format, p_format.width, p_format.height, info->depth, p_format.mipmaps);
	info->allocation_size = per_layer * info->layers * desc.samples;
	memory_used += info->allocation_size;
	return TextureID(info);
}

RDD::TextureID RenderingDeviceDriverWebGPU::texture_create_from_extension(uint64_t p_native_texture, TextureType p_type, DataFormat p_format, uint32_t p_array_layers, bool p_depth_stencil, uint32_t p_mipmaps) {
	// No platform hands the engine a WebGPU texture, so RenderingDevice never asks.
	ERR_FAIL_V_MSG(TextureID(), "WebGPU cannot wrap a native texture.");
}

RDD::TextureID RenderingDeviceDriverWebGPU::texture_create_shared(TextureID p_original_texture, const TextureView &p_view) {
	const TextureInfo *original = reinterpret_cast<const TextureInfo *>(p_original_texture.id);
	WebGPU::TextureViewDesc desc;
	desc.dimension = original->dimension;
	desc.mip_count = original->mipmaps;
	desc.layer_count = original->layers;
	return _texture_shared_create(*original, p_view, desc);
}

RDD::TextureID RenderingDeviceDriverWebGPU::texture_create_shared_from_slice(TextureID p_original_texture, const TextureView &p_view, TextureSliceType p_slice_type, uint32_t p_layer, uint32_t p_layers, uint32_t p_mipmap, uint32_t p_mipmaps) {
	WebGPU::TextureViewDesc desc;
	desc.dimension = slice_dimension(p_slice_type);
	desc.base_mip = p_mipmap;
	desc.mip_count = p_mipmaps;
	desc.base_layer = p_layer;
	desc.layer_count = p_layers;
	return _texture_shared_create(*reinterpret_cast<const TextureInfo *>(p_original_texture.id), p_view, desc);
}

void RenderingDeviceDriverWebGPU::texture_free(TextureID p_texture) {
	TextureInfo *info = reinterpret_cast<TextureInfo *>(p_texture.id);
	if (info->owns_texture) {
		memory_used -= info->allocation_size;
	}
	textures.free(info);
}

uint64_t RenderingDeviceDriverWebGPU::texture_get_allocation_size(TextureID p_texture) {
	return reinterpret_cast<const TextureInfo *>(p_texture.id)->allocation_size;
}

void RenderingDeviceDriverWebGPU::texture_get_copyable_layout(TextureID p_texture, const TextureSubresource &p_subresource, TextureCopyableLayout *r_layout) {
	const TextureInfo *info = reinterpret_cast<const TextureInfo *>(p_texture.id);
	const uint32_t w = MAX(1u, info->width >> p_subresource.mipmap);
	const uint32_t h = MAX(1u, info->height >> p_subresource.mipmap);
	const uint32_t d = MAX(1u, info->depth >> p_subresource.mipmap);

	uint32_t block_w = 0;
	uint32_t block_h = 0;
	get_compressed_image_format_block_dimensions(info->rd_format, block_w, block_h);
	uint32_t rows_w = 0;
	uint32_t rows_h = 0;
	const uint64_t tight_size = get_image_format_required_size(info->rd_format, w, h, d, 1, &rows_w, &rows_h);
	const uint64_t rows = (rows_h / block_h) * d;
	// A copy of more than one row needs a pitch that is a multiple of 256 bytes.
	*r_layout = {};
	r_layout->row_pitch = STEPIFY(tight_size / rows, 256);
	r_layout->size = r_layout->row_pitch * rows;
}

Vector<uint8_t> RenderingDeviceDriverWebGPU::texture_get_data(TextureID p_texture, uint32_t p_layer) {
	// The browser gives texture data back only through an asynchronous map, which the command layer adds.
	ERR_FAIL_V_MSG(Vector<uint8_t>(), "WebGPU cannot read a texture back at once.");
}

BitField<RDC::TextureUsageBits> RenderingDeviceDriverWebGPU::texture_get_usages_supported_by_format(DataFormat p_format, bool p_cpu_readable) {
	WebGPU::Format format;
	if (!WebGPU::texture_format_from_data(p_format, format)) {
		return 0;
	}
	const char *feature = WebGPU::format_feature(format);
	if (feature != nullptr && !WebGPU::device_has_feature(feature)) {
		return 0;
	}
	BitField<TextureUsageBits> usage = TEXTURE_USAGE_SAMPLING_BIT | TEXTURE_USAGE_CAN_UPDATE_BIT | TEXTURE_USAGE_CAN_COPY_FROM_BIT | TEXTURE_USAGE_CAN_COPY_TO_BIT;
	if (p_cpu_readable) {
		usage.set_flag(TEXTURE_USAGE_CPU_READ_BIT);
	}
	if (WebGPU::format_is_renderable(format)) {
		usage.set_flag(TEXTURE_USAGE_COLOR_ATTACHMENT_BIT);
		usage.set_flag(TEXTURE_USAGE_INPUT_ATTACHMENT_BIT);
	}
	if (WebGPU::format_has_depth(format) || WebGPU::format_has_stencil(format)) {
		usage.set_flag(TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
		usage.set_flag(TEXTURE_USAGE_INPUT_ATTACHMENT_BIT);
	}
	if (WebGPU::format_is_storage(format)) {
		usage.set_flag(TEXTURE_USAGE_STORAGE_BIT);
	}
	return usage;
}

bool RenderingDeviceDriverWebGPU::texture_can_make_shared_with_format(TextureID p_texture, DataFormat p_format, bool &r_raw_reinterpretation) {
	r_raw_reinterpretation = false;
	const TextureInfo *info = reinterpret_cast<const TextureInfo *>(p_texture.id);
	WebGPU::Format format;
	// A view reads the texture as its own format or as the twin named when the texture was made.
	return WebGPU::texture_format_from_data(p_format, format) && (format == info->format || format == info->view_format);
}

/*****************/
/**** SAMPLER ****/
/*****************/

RDD::SamplerID RenderingDeviceDriverWebGPU::sampler_create(const SamplerState &p_state) {
	WebGPU::SamplerDesc desc;
	desc.min_filter = filter_from(p_state.min_filter);
	desc.mag_filter = filter_from(p_state.mag_filter);
	desc.mip_filter = filter_from(p_state.mip_filter);
	desc.address_u = address_from(p_state.repeat_u);
	desc.address_v = address_from(p_state.repeat_v);
	desc.address_w = address_from(p_state.repeat_w);
	if (p_state.enable_compare) {
		desc.compare = 1 + static_cast<uint32_t>(p_state.compare_op);
	}
	desc.lod_min = p_state.min_lod;
	desc.lod_max = MIN(p_state.max_lod, 32.0f);
	// WebGPU asks for linear filters on all three whenever the sampler is anisotropic.
	if (p_state.use_anisotropy && desc.min_filter == WebGPU::Filter::LINEAR && desc.mag_filter == WebGPU::Filter::LINEAR && desc.mip_filter == WebGPU::Filter::LINEAR) {
		desc.anisotropy = CLAMP(static_cast<uint32_t>(p_state.anisotropy_max), 1u, 16u);
	}
	SamplerInfo *info = samplers.alloc();
	info->gpu = WebGPU::sampler_create(desc);
	return SamplerID(info);
}

void RenderingDeviceDriverWebGPU::sampler_free(SamplerID p_sampler) {
	samplers.free(reinterpret_cast<SamplerInfo *>(p_sampler.id));
}

bool RenderingDeviceDriverWebGPU::sampler_is_format_supported_for_filter(DataFormat p_format, SamplerFilter p_filter) {
	WebGPU::Format format;
	return WebGPU::texture_format_from_data(p_format, format) && (p_filter == SAMPLER_FILTER_NEAREST || WebGPU::format_is_filterable(format));
}

/**********************/
/**** VERTEX ARRAY ****/
/**********************/

RDD::VertexFormatID RenderingDeviceDriverWebGPU::vertex_format_create(Span<VertexAttribute> p_vertex_attribs, const VertexAttributeBindingsMap &p_vertex_bindings) {
	uint32_t slots = 0;
	for (const VertexAttributeBindingsMap::KV &binding : p_vertex_bindings) {
		slots = MAX(slots, binding.key + 1);
	}
	VertexFormatInfo *info = vertex_formats.alloc();
	info->layouts.resize(slots);
	for (const VertexAttributeBindingsMap::KV &binding : p_vertex_bindings) {
		WebGPU::VertexBufferLayout &layout = info->layouts[binding.key];
		layout.stride = binding.value.stride;
		layout.step = binding.value.frequency == VERTEX_FREQUENCY_INSTANCE ? WebGPU::StepMode::INSTANCE : WebGPU::StepMode::VERTEX;
	}
	for (uint32_t i = 0; i < p_vertex_attribs.size(); i++) {
		const VertexAttribute &attribute = p_vertex_attribs[i];
		const uint32_t slot = attribute.binding == UINT32_MAX ? i : attribute.binding;
		WebGPU::VertexAttribute converted;
		if (slot >= slots || !WebGPU::vertex_format_from_data(attribute.format, converted.format)) {
			vertex_formats.free(info);
			ERR_FAIL_V_MSG(VertexFormatID(), vformat("Vertex attribute %d has no WebGPU form.", i));
		}
		converted.offset = attribute.offset;
		converted.location = attribute.location;
		info->layouts[slot].attributes.push_back(converted);
	}
	return VertexFormatID(info);
}

void RenderingDeviceDriverWebGPU::vertex_format_free(VertexFormatID p_vertex_format) {
	vertex_formats.free(reinterpret_cast<VertexFormatInfo *>(p_vertex_format.id));
}

/**************/
/**** MISC ****/
/**************/

void RenderingDeviceDriverWebGPU::set_object_name(ObjectType p_type, ID p_driver_id, const String &p_name) {
	// Browser labels are set at creation, and the handles here carry none.
}

uint64_t RenderingDeviceDriverWebGPU::get_resource_native_handle(DriverResource p_type, ID p_driver_id) {
	switch (p_type) {
		case DRIVER_RESOURCE_TEXTURE:
			return reinterpret_cast<const TextureInfo *>(p_driver_id.id)->native_texture;
		case DRIVER_RESOURCE_TEXTURE_VIEW:
			return reinterpret_cast<const TextureInfo *>(p_driver_id.id)->view.get();
		case DRIVER_RESOURCE_SAMPLER:
			return reinterpret_cast<const SamplerInfo *>(p_driver_id.id)->gpu.get();
		case DRIVER_RESOURCE_BUFFER:
			return reinterpret_cast<const BufferInfo *>(p_driver_id.id)->gpu.get();
		default:
			return 0;
	}
}

uint64_t RenderingDeviceDriverWebGPU::get_total_memory_used() {
	return memory_used;
}

uint64_t RenderingDeviceDriverWebGPU::get_lazily_memory_used() {
	return 0;
}

uint64_t RenderingDeviceDriverWebGPU::limit_get(Limit p_limit) {
	for (const LimitName &entry : LIMIT_NAMES) {
		if (entry.limit == p_limit) {
			return WebGPU::device_limit(entry.name);
		}
	}
	switch (p_limit) {
		case LIMIT_MAX_DRAW_INDEXED_INDEX:
			return UINT32_MAX;
		case LIMIT_MAX_PUSH_CONSTANT_SIZE:
			return PUSH_CONSTANT_SIZE;
		default:
			// Subgroup limits and the rest report nothing until the translator writes the operations.
			return 0;
	}
}

uint64_t RenderingDeviceDriverWebGPU::api_trait_get(ApiTrait p_trait) {
	switch (p_trait) {
		case API_TRAIT_HONORS_PIPELINE_BARRIERS:
		case API_TRAIT_BUFFERS_REQUIRE_TRANSITIONS:
		case API_TRAIT_TEXTURES_REQUIRE_LAYOUT_TRANSITIONS:
		case API_TRAIT_TEXTURE_OUTPUTS_REQUIRE_CLEARS:
		case API_TRAIT_TEXTURE_CLEARS_WITH_COPY_ENGINE:
			return 0;
		case API_TRAIT_TEXTURE_TRANSFER_ALIGNMENT:
			// The largest block of any format.
			return 16;
		case API_TRAIT_TEXTURE_DATA_ROW_PITCH_STEP:
			return 256;
		default:
			return RenderingDeviceDriver::api_trait_get(p_trait);
	}
}

bool RenderingDeviceDriverWebGPU::has_feature(Features p_feature) {
	return p_feature == SUPPORTS_HALF_FLOAT && WebGPU::device_has_feature("shader-f16");
}

const RDD::MultiviewCapabilities &RenderingDeviceDriverWebGPU::get_multiview_capabilities() {
	return multiview_capabilities;
}

const RDD::FragmentShadingRateCapabilities &RenderingDeviceDriverWebGPU::get_fragment_shading_rate_capabilities() {
	return fragment_shading_rate_capabilities;
}

const RDD::FragmentDensityMapCapabilities &RenderingDeviceDriverWebGPU::get_fragment_density_map_capabilities() {
	return fragment_density_map_capabilities;
}

String RenderingDeviceDriverWebGPU::get_api_name() const {
	return "WebGPU";
}

String RenderingDeviceDriverWebGPU::get_api_version() const {
	return "1.0";
}

String RenderingDeviceDriverWebGPU::get_pipeline_cache_uuid() const {
	// The browser keeps its own pipeline cache. The engine has nothing to save.
	return String();
}

const RDD::Capabilities &RenderingDeviceDriverWebGPU::get_capabilities() const {
	return capabilities;
}
