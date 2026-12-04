/**************************************************************************/
/*  rendering_device_driver_metal.cpp                                     */

/**************************************************************************/
/*                                                                        */
/* Portions of this code were derived from MoltenVK.                      */
/*                                                                        */
/* Copyright (c) 2015-2023 The Brenwill Workshop Ltd.                     */
/* (http://www.brenwill.com)                                              */
/*                                                                        */
/* Licensed under the Apache License, Version 2.0 (the "License");        */
/* you may not use this file except in compliance with the License.       */
/* You may obtain a copy of the License at                                */
/*                                                                        */
/*     http://www.apache.org/licenses/LICENSE-2.0                         */
/*                                                                        */
/* Unless required by applicable law or agreed to in writing, software    */
/* distributed under the License is distributed on an "AS IS" BASIS,      */
/* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or        */
/* implied. See the License for the specific language governing           */
/* permissions and limitations under the License.                         */
/**************************************************************************/

#include "rendering_device_driver_metal.h"

#include "backends/apple/foundation_helpers.h"
#include "backends/metal/pixel_formats.h"
#include "backends/metal/rendering_context_driver_metal.h"
#include "backends/metal/rendering_shader_container_metal.h"
#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/hash_map.h"
#include "core/io/marshalls.h"
#include "core/os/os.h"
#include "core/string/ustring.h"

#include <Metal/Metal.hpp>
#include <objc/message.h>
#include <objc/objc.h>
#include <objc/runtime.h>
#include <os/log.h>
#include <os/signpost.h>

#include <algorithm>

#ifndef MTLGPUAddress
typedef uint64_t MTLGPUAddress;
#endif

static bool class_conforms_to_protocol_recursive(Class in_class, Protocol *in_protocol) {
	Class current = in_class;
	while (current != nil) {
		if (class_conformsToProtocol(current, in_protocol)) {
			return true;
		}
		current = class_getSuperclass(current);
	}
	return false;
}

#pragma mark - Logging

extern os_log_t LOG_DRIVER;
// Used for dynamic tracing.
extern os_log_t LOG_INTERVALS;

/*****************/
/**** GENERIC ****/
/*****************/

// RenderingDeviceDriver::CompareOperator == VkCompareOp.
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::COMPARE_OP_NEVER, MTL::CompareFunctionNever));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::COMPARE_OP_LESS, MTL::CompareFunctionLess));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::COMPARE_OP_EQUAL, MTL::CompareFunctionEqual));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::COMPARE_OP_LESS_OR_EQUAL, MTL::CompareFunctionLessEqual));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::COMPARE_OP_GREATER, MTL::CompareFunctionGreater));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::COMPARE_OP_NOT_EQUAL, MTL::CompareFunctionNotEqual));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::COMPARE_OP_GREATER_OR_EQUAL, MTL::CompareFunctionGreaterEqual));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::COMPARE_OP_ALWAYS, MTL::CompareFunctionAlways));

/*****************/
/**** BUFFERS ****/
/*****************/

RenderingDeviceDriver::BufferID RenderingDeviceDriverMetal::buffer_create(uint64_t in_size_arg, BitField<BufferUsageBits> in_usage, MemoryAllocationType in_allocation_type, uint64_t in_frames_drawn) {
	const uint64_t original_size = in_size_arg;
	if (in_usage.has_flag(BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT)) {
		in_size_arg = round_up_to_alignment(in_size_arg, 16u) * _frame_count;
	}

	MTL::ResourceOptions options = 0;
	switch (in_allocation_type) {
		case MEMORY_ALLOCATION_TYPE_CPU:
			options = base_hazard_tracking | MTL::ResourceStorageModeShared;
			break;
		case MEMORY_ALLOCATION_TYPE_GPU:
			if (in_usage.has_flag(BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT)) {
				options = MTL::ResourceHazardTrackingModeUntracked | MTL::ResourceStorageModeShared | MTL::ResourceCPUCacheModeWriteCombined;
			} else {
				options = base_hazard_tracking | MTL::ResourceStorageModePrivate;
			}
			break;
		case MEMORY_ALLOCATION_TYPE_GPU_MAPPABLE:
			options = base_hazard_tracking | MTL::ResourceStorageModeShared;
			break;
	}

	MetalBuffer buffer = allocator->new_buffer(in_size_arg, options);
	RETURN_VALUE_IF_NULL_MSG(buffer.buffer.get(), BufferID(), "Can't create buffer of size: " + itos(in_size_arg));

	BufferInfo *buf_info;
	if (in_usage.has_flag(BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT)) {
		static_assert(sizeof(MetalBufferDynamicInfo) <= sizeof(VersatileResource));
		MetalBufferDynamicInfo *dyn_buffer = VersatileResource::allocate<MetalBufferDynamicInfo>(resources_allocator);
		buf_info = dyn_buffer;
#ifdef DEBUG_ENABLED
		dyn_buffer->last_frame_mapped = in_frames_drawn - 1ul;
#endif
		dyn_buffer->set_frame_index(0u);
		dyn_buffer->size_bytes = round_up_to_alignment(original_size, 16u);
	} else {
		buf_info = VersatileResource::allocate<BufferInfo>(resources_allocator);
	}
	*static_cast<MetalBuffer *>(buf_info) = buffer;

	return BufferID(buf_info);
}

bool RenderingDeviceDriverMetal::buffer_set_texel_format(BufferID in_buffer_arg, DataFormat in_format_arg) {
	// Nothing to do.
	return true;
}

void RenderingDeviceDriverMetal::buffer_free(BufferID in_buffer_arg) {
	BufferInfo *buf_info = (BufferInfo *)in_buffer_arg.id;

	allocator->free_buffer(*buf_info);

	if (buf_info->is_dynamic()) {
		VersatileResource::free(resources_allocator, (MetalBufferDynamicInfo *)buf_info);
	} else {
		VersatileResource::free(resources_allocator, buf_info);
	}
}

uint64_t RenderingDeviceDriverMetal::buffer_get_allocation_size(BufferID in_buffer_arg) {
	const BufferInfo *buf_info = (const BufferInfo *)in_buffer_arg.id;
	return buf_info->buffer.get()->allocatedSize();
}

uint8_t *RenderingDeviceDriverMetal::buffer_map(BufferID in_buffer_arg) {
	const BufferInfo *buf_info = (const BufferInfo *)in_buffer_arg.id;
	RETURN_VALUE_IF_MSG(buf_info->buffer.get()->storageMode() != MTL::StorageModeShared, nullptr, "Unable to map private buffers");
	return (uint8_t *)buf_info->buffer.get()->contents();
}

void RenderingDeviceDriverMetal::buffer_unmap(BufferID in_buffer_arg) {
	// Nothing to do.
}

uint8_t *RenderingDeviceDriverMetal::buffer_persistent_map_advance(BufferID in_buffer_arg, uint64_t in_frames_drawn) {
	MetalBufferDynamicInfo *buf_info = (MetalBufferDynamicInfo *)in_buffer_arg.id;
	RETURN_VALUE_IF_MSG(!buf_info->is_dynamic(), nullptr, "Buffer must have BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT. Use buffer_map() instead.");
#ifdef DEBUG_ENABLED
	RETURN_VALUE_IF_MSG(buf_info->last_frame_mapped == in_frames_drawn, nullptr, "Buffers with BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT must only be mapped once per frame. Otherwise there could be race conditions with the GPU. Amalgamate all data uploading into one map(), use an extra buffer or remove the bit.");
	buf_info->last_frame_mapped = in_frames_drawn;
#endif
	return (uint8_t *)buf_info->buffer.get()->contents() + buf_info->next_frame_index(_frame_count) * buf_info->size_bytes;
}

uint64_t RenderingDeviceDriverMetal::buffer_get_dynamic_offsets(Span<BufferID> in_buffers) {
	uint64_t mask = 0u;
	uint64_t shift = 0u;

	for (const BufferID &buf : in_buffers) {
		const BufferInfo *buf_info = (const BufferInfo *)buf.id;
		if (!buf_info->is_dynamic()) {
			continue;
		}
		mask |= buf_info->frame_index() << shift;
		// We can encode the frame index in 2 bits since frame_count won't be > 4.
		shift += 2UL;
	}

	return mask;
}

uint64_t RenderingDeviceDriverMetal::buffer_get_device_address(BufferID in_buffer_arg) {
	if (__builtin_available(iOS 16.0, macOS 13.0, *)) {
		const BufferInfo *buf_info = (const BufferInfo *)in_buffer_arg.id;
		return buf_info->buffer.get()->gpuAddress();
	} else {
#if DEV_ENABLED
		PRINT_WARNING_ONCE("buffer_get_device_address is not supported on this OS version.");
#endif
		return 0;
	}
}

#pragma mark - Texture

#pragma mark - Format Conversions

static const MTL::TextureType TEXTURE_TYPE[RenderingDeviceDriver::TEXTURE_TYPE_MAX] = {
	MTL::TextureType1D,
	MTL::TextureType2D,
	MTL::TextureType3D,
	MTL::TextureTypeCube,
	MTL::TextureType1DArray,
	MTL::TextureType2DArray,
	MTL::TextureTypeCubeArray,
};

bool RenderingDeviceDriverMetal::is_valid_linear(const TextureFormat &in_format_arg) const {
	MTLFormatType ft = pixel_formats->getFormatType(in_format_arg.format);

	return in_format_arg.texture_type == TEXTURE_TYPE_2D // Linear textures must be 2D textures.
			&& ft != MTLFormatType::DepthStencil && ft != MTLFormatType::Compressed // Linear textures must not be depth/stencil or compressed formats.)
			&& in_format_arg.mipmaps == 1 // Linear textures must have 1 mipmap level.
			&& in_format_arg.array_layers == 1 // Linear textures must have 1 array layer.
			&& in_format_arg.samples == TEXTURE_SAMPLES_1; // Linear textures must have 1 sample.
}

RenderingDeviceDriver::TextureID RenderingDeviceDriverMetal::texture_create(const TextureFormat &in_format_arg, const TextureView &in_view) {
	NS::SharedPtr<MTL::TextureDescriptor> desc = NS::TransferPtr(MTL::TextureDescriptor::alloc()->init());
	desc->setTextureType(TEXTURE_TYPE[in_format_arg.texture_type]);

	PixelFormats &formats = *pixel_formats;
	desc->setPixelFormat((MTL::PixelFormat)formats.getMTLPixelFormat(in_format_arg.format));
	MTLFmtCaps format_caps = formats.getCapabilities(desc->pixelFormat());

	desc->setWidth(in_format_arg.width);
	desc->setHeight(in_format_arg.height);
	desc->setDepth(in_format_arg.depth);
	desc->setMipmapLevelCount(in_format_arg.mipmaps);

	if (in_format_arg.texture_type == TEXTURE_TYPE_1D_ARRAY ||
			in_format_arg.texture_type == TEXTURE_TYPE_2D_ARRAY) {
		desc->setArrayLength(in_format_arg.array_layers);
	} else if (in_format_arg.texture_type == TEXTURE_TYPE_CUBE_ARRAY) {
		desc->setArrayLength(in_format_arg.array_layers / 6);
	}

	// TODO(sgc): Evaluate lossy texture support (perhaps as a project option?)
	//  https://developer.apple.com/videos/play/tech-talks/10876?time=459
	// desc->setCompressionType(MTL::TextureCompressionTypeLossy);

	if (in_format_arg.samples > TEXTURE_SAMPLES_1) {
		SampleCount supported = (*device_properties).find_nearest_supported_sample_count(in_format_arg.samples);

		if (supported > SampleCount1) {
			bool ok = in_format_arg.texture_type == TEXTURE_TYPE_2D || in_format_arg.texture_type == TEXTURE_TYPE_2D_ARRAY;
			if (ok) {
				switch (in_format_arg.texture_type) {
					case TEXTURE_TYPE_2D:
						desc->setTextureType(MTL::TextureType2DMultisample);
						break;
					case TEXTURE_TYPE_2D_ARRAY:
						desc->setTextureType(MTL::TextureType2DMultisampleArray);
						break;
					default:
						break;
				}
				desc->setSampleCount((NS::UInteger)supported);
				if (in_format_arg.mipmaps > 1) {
					// For a buffer-backed or multi-sample texture, the value must be 1.
					PRINT_WARNING("mipmaps == 1 for multi-sample textures");
					desc->setMipmapLevelCount(1);
				}
			} else {
				PRINT_WARNING("Unsupported multi-sample texture type; disabling multi-sample");
			}
		}
	}

	static const MTL::TextureSwizzle COMPONENT_SWIZZLE[TEXTURE_SWIZZLE_MAX] = {
		static_cast<MTL::TextureSwizzle>(255), // IDENTITY
		MTL::TextureSwizzleZero,
		MTL::TextureSwizzleOne,
		MTL::TextureSwizzleRed,
		MTL::TextureSwizzleGreen,
		MTL::TextureSwizzleBlue,
		MTL::TextureSwizzleAlpha,
	};

	MTL::TextureSwizzleChannels swizzle = MTL::TextureSwizzleChannels::Make(
			in_view.swizzle_r != TEXTURE_SWIZZLE_IDENTITY ? COMPONENT_SWIZZLE[in_view.swizzle_r] : MTL::TextureSwizzleRed,
			in_view.swizzle_g != TEXTURE_SWIZZLE_IDENTITY ? COMPONENT_SWIZZLE[in_view.swizzle_g] : MTL::TextureSwizzleGreen,
			in_view.swizzle_b != TEXTURE_SWIZZLE_IDENTITY ? COMPONENT_SWIZZLE[in_view.swizzle_b] : MTL::TextureSwizzleBlue,
			in_view.swizzle_a != TEXTURE_SWIZZLE_IDENTITY ? COMPONENT_SWIZZLE[in_view.swizzle_a] : MTL::TextureSwizzleAlpha);

	// Represents a swizzle operation that is a no-op.
	static MTL::TextureSwizzleChannels IDENTITY_SWIZZLE = MTL::TextureSwizzleChannels::Default();

	bool no_swizzle = memcmp(&IDENTITY_SWIZZLE, &swizzle, sizeof(MTL::TextureSwizzleChannels)) == 0;
	if (!no_swizzle) {
		desc->setSwizzle(swizzle);
	}

	// Usage.

	MTL::ResourceOptions options = 0;
	bool is_linear = false;
#if defined(VISIONOS_ENABLED)
	const bool supports_memoryless = true;
#else
	ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wdeprecated-declarations")
	const bool supports_memoryless = (*device_properties).features.highestFamily >= MTL::GPUFamilyApple2 && (*device_properties).features.highestFamily < MTL::GPUFamilyMac1;
	ORBLIT_CLANG_WARNING_POP
#endif
	if (supports_memoryless && in_format_arg.usage_bits & TEXTURE_USAGE_TRANSIENT_BIT) {
		options = base_hazard_tracking | MTL::ResourceStorageModeMemoryless;
		desc->setStorageMode(MTL::StorageModeMemoryless);
	} else {
		options = base_hazard_tracking | MTL::ResourceCPUCacheModeDefaultCache;
		if (in_format_arg.usage_bits & TEXTURE_USAGE_CPU_READ_BIT) {
			options |= MTL::ResourceStorageModeShared;
			// The user has indicated they want to read from the texture on the CPU,
			// so we'll see if we can use a linear format.
			// A linear format is a texture that is backed by a buffer,
			// which allows for CPU access to the texture data via a pointer.
			is_linear = is_valid_linear(in_format_arg);
		} else {
			options |= MTL::ResourceStorageModePrivate;
		}
	}
	desc->setResourceOptions(options);

	MTL::TextureUsage usage = desc->usage();
	if (in_format_arg.usage_bits & TEXTURE_USAGE_SAMPLING_BIT) {
		usage |= MTL::TextureUsageShaderRead;
	}

	if (in_format_arg.usage_bits & TEXTURE_USAGE_STORAGE_BIT) {
		usage |= MTL::TextureUsageShaderWrite;
	}

	bool can_be_attachment = flags::any(format_caps, (kMTLFmtCapsColorAtt | kMTLFmtCapsDSAtt));

	if (flags::any(in_format_arg.usage_bits, TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) &&
			can_be_attachment) {
		usage |= MTL::TextureUsageRenderTarget;
	}

	if (in_format_arg.usage_bits & TEXTURE_USAGE_INPUT_ATTACHMENT_BIT) {
		usage |= MTL::TextureUsageShaderRead;
	}

	if (in_format_arg.usage_bits & TEXTURE_USAGE_STORAGE_ATOMIC_BIT) {
		RETURN_VALUE_IF_MSG((format_caps & kMTLFmtCapsAtomic) == 0, RenderingDeviceDriver::TextureID(), "Atomic operations on this texture format are not supported.");
		RETURN_VALUE_IF_MSG(!device_properties->features.supports_native_image_atomics, RenderingDeviceDriver::TextureID(), "Atomic operations on textures are not supported on this OS version. Check SUPPORTS_IMAGE_ATOMIC_32_BIT.");
		// If supports_native_image_atomics is true, this condition should always succeed, as it is set the same.
		if (__builtin_available(macOS 14.0, iOS 17.0, tvOS 17.0, *)) {
			usage |= MTL::TextureUsageShaderAtomic;
		}
	}

	if (in_format_arg.usage_bits & TEXTURE_USAGE_VRS_ATTACHMENT_BIT) {
		RETURN_VALUE_AFTER_ERROR_MSG(RenderingDeviceDriver::TextureID(), "unsupported: TEXTURE_USAGE_VRS_ATTACHMENT_BIT");
	}

	if (flags::any(in_format_arg.usage_bits, TEXTURE_USAGE_CAN_UPDATE_BIT | TEXTURE_USAGE_CAN_COPY_TO_BIT) &&
			can_be_attachment && no_swizzle) {
		// Per MoltenVK, can be cleared as a render attachment.
		usage |= MTL::TextureUsageRenderTarget;
	}
	if (in_format_arg.usage_bits & TEXTURE_USAGE_CAN_COPY_FROM_BIT) {
		// Covered by blits.
	}

	// Create texture views with a different component layout.
	if (!in_format_arg.shareable_formats.is_empty()) {
		usage |= MTL::TextureUsagePixelFormatView;
	}

	desc->setUsage(usage);

	// Allocate memory.

	TextureInfo *tex_info = VersatileResource::allocate<TextureInfo>(resources_allocator);
	if (is_linear) {
		// Linear textures are restricted to 2D textures, a single mipmap level and a single array layer.
		MTL::PixelFormat pixel_format = desc->pixelFormat();
		size_t row_alignment = get_texel_buffer_alignment_for_format(in_format_arg.format);
		size_t bytes_per_row = formats.getBytesPerRow(pixel_format, in_format_arg.width);
		bytes_per_row = round_up_to_alignment(bytes_per_row, row_alignment);
		size_t bytes_per_layer = formats.getBytesPerLayer(pixel_format, bytes_per_row, in_format_arg.height);
		size_t byte_count = bytes_per_layer * in_format_arg.depth * in_format_arg.array_layers;

		tex_info->linear_backing = allocator->new_buffer(byte_count, options);
		if (tex_info->linear_backing.buffer) {
			tex_info->texture = NS::TransferPtr(tex_info->linear_backing.buffer->newTexture(desc.get(), 0, bytes_per_row));
		}
	} else {
		*static_cast<MetalTexture *>(tex_info) = allocator->new_texture(desc.get());
	}
	if (!tex_info->texture) {
		allocator->free_buffer(tex_info->linear_backing);
		VersatileResource::free(resources_allocator, tex_info);
		RETURN_VALUE_AFTER_ERROR_MSG(TextureID(), "Unable to create texture.");
	}

	return TextureID(tex_info);
}

RenderingDeviceDriver::TextureID RenderingDeviceDriverMetal::texture_create_from_extension(uint64_t in_native_texture, TextureType in_type_arg, DataFormat in_format_arg, uint32_t in_array_layers, bool in_depth_stencil, uint32_t in_mipmaps) {
	MTL::Texture *res = reinterpret_cast<MTL::Texture *>(in_native_texture);

	TextureInfo *tex_info = VersatileResource::allocate<TextureInfo>(resources_allocator);

	id native_obj = (id)(void *)in_native_texture;
	if (class_conforms_to_protocol_recursive(object_getClass(native_obj), objc_getProtocol("MTLRasterizationRateMap"))) {
		// A rate map is not a texture. Do not create a view, track residency, or set a label.
		tex_info->rasterization_rate_map = true;
		tex_info->texture = NS::RetainPtr(reinterpret_cast<MTL::Texture *>(in_native_texture));
		return TextureID(tex_info);
	}

	tex_info->imported = true;

	// If the requested format is different, we need to create a view.
	MTL::PixelFormat format = (MTL::PixelFormat)pixel_formats->getMTLPixelFormat(in_format_arg);
	if (res->pixelFormat() != format) {
		MTL::TextureSwizzleChannels swizzle = MTL::TextureSwizzleChannels::Default();
		MTL::Texture *view = res->newTextureView(format, res->textureType(), NS::Range::Make(0, res->mipmapLevelCount()), NS::Range::Make(0, in_array_layers), swizzle);
		if (view == nullptr) {
			VersatileResource::free(resources_allocator, tex_info);
			RETURN_VALUE_AFTER_ERROR_MSG(TextureID(), "Unable to create texture view.");
		}
		tex_info->texture = NS::TransferPtr(view);
	} else {
		tex_info->texture = NS::RetainPtr(res);
	}

	{
		MutexLock lock(imported_textures_mutex);
		imported_textures.push_back(tex_info->texture.get());
	}

	if (main_residency_set) {
		main_residency_set->addAllocation(tex_info->texture.get());
		main_residency_set->commit();
	}

	return TextureID(tex_info);
}

RenderingDeviceDriver::TextureID RenderingDeviceDriverMetal::texture_create_shared(TextureID in_original_texture, const TextureView &in_view) {
	TextureInfo *src_info = (TextureInfo *)in_original_texture.id;
	RETURN_VALUE_IF_MSG(src_info->rasterization_rate_map, TextureID(), "Cannot create a shared texture from a rasterization rate map.");

	MTL::Texture *src_texture = src_info->texture.get();

	NS::UInteger slices = src_texture->arrayLength();
	if (src_texture->textureType() == MTL::TextureTypeCube) {
		// Metal expects Cube textures to have a slice count of 6.
		slices = 6;
	} else if (src_texture->textureType() == MTL::TextureTypeCubeArray) {
		// Metal expects Cube Array textures to have 6 slices per layer.
		slices *= 6;
	}

#if DEV_ENABLED
	if (src_texture->sampleCount() > 1) {
		// TODO(sgc): is it ok to create a shared texture from a multi-sample texture?
		PRINT_WARNING("Is it safe to create a shared texture from multi-sample texture?");
	}
#endif

	MTL::PixelFormat format = (MTL::PixelFormat)pixel_formats->getMTLPixelFormat(in_view.format);

	static const MTL::TextureSwizzle component_swizzle[TEXTURE_SWIZZLE_MAX] = {
		static_cast<MTL::TextureSwizzle>(255), // IDENTITY
		MTL::TextureSwizzleZero,
		MTL::TextureSwizzleOne,
		MTL::TextureSwizzleRed,
		MTL::TextureSwizzleGreen,
		MTL::TextureSwizzleBlue,
		MTL::TextureSwizzleAlpha,
	};

#define SWIZZLE(C, CHAN) (in_view.swizzle_##C != TEXTURE_SWIZZLE_IDENTITY ? component_swizzle[in_view.swizzle_##C] : MTL::TextureSwizzle##CHAN)
	MTL::TextureSwizzleChannels swizzle = MTL::TextureSwizzleChannels::Make(SWIZZLE(r, Red), SWIZZLE(g, Green), SWIZZLE(b, Blue), SWIZZLE(a, Alpha));
#undef SWIZZLE
	MTL::Texture *obj = src_texture->newTextureView(format, src_texture->textureType(), NS::Range::Make(0, src_texture->mipmapLevelCount()), NS::Range::Make(0, slices), swizzle);
	RETURN_VALUE_IF_NULL_MSG(obj, TextureID(), "Unable to create shared texture");

	TextureInfo *tex_info = VersatileResource::allocate<TextureInfo>(resources_allocator);
	tex_info->texture = NS::TransferPtr(obj);
	return TextureID(tex_info);
}

RenderingDeviceDriver::TextureID RenderingDeviceDriverMetal::texture_create_shared_from_slice(TextureID in_original_texture, const TextureView &in_view, TextureSliceType in_slice_type, uint32_t in_layer, uint32_t in_layers, uint32_t in_mipmap, uint32_t in_mipmaps) {
	TextureInfo *src_info = (TextureInfo *)in_original_texture.id;
	RETURN_VALUE_IF_MSG(src_info->rasterization_rate_map, TextureID(), "Cannot create a shared texture from a rasterization rate map.");

	MTL::Texture *src_texture = src_info->texture.get();

	static const MTL::TextureType VIEW_TYPES[] = {
		MTL::TextureType1D, // MTLTextureType1D
		MTL::TextureType1D, // MTLTextureType1DArray
		MTL::TextureType2D, // MTLTextureType2D
		MTL::TextureType2D, // MTLTextureType2DArray
		MTL::TextureType2D, // MTLTextureType2DMultisample
		MTL::TextureType2D, // MTLTextureTypeCube
		MTL::TextureType2D, // MTLTextureTypeCubeArray
		MTL::TextureType2D, // MTLTextureType3D
		MTL::TextureType2D, // MTLTextureType2DMultisampleArray
	};

	MTL::TextureType textureType = VIEW_TYPES[src_texture->textureType()];
	switch (in_slice_type) {
		case TEXTURE_SLICE_2D: {
			textureType = MTL::TextureType2D;
		} break;
		case TEXTURE_SLICE_3D: {
			textureType = MTL::TextureType3D;
		} break;
		case TEXTURE_SLICE_CUBEMAP: {
			textureType = MTL::TextureTypeCube;
		} break;
		case TEXTURE_SLICE_2D_ARRAY: {
			textureType = MTL::TextureType2DArray;
		} break;
		case TEXTURE_SLICE_MAX: {
			RETURN_VALUE_AFTER_ERROR_MSG(TextureID(), "Invalid texture slice type");
		} break;
	}

	MTL::PixelFormat format = (MTL::PixelFormat)pixel_formats->getMTLPixelFormat(in_view.format);

	static const MTL::TextureSwizzle component_swizzle[TEXTURE_SWIZZLE_MAX] = {
		static_cast<MTL::TextureSwizzle>(255), // IDENTITY
		MTL::TextureSwizzleZero,
		MTL::TextureSwizzleOne,
		MTL::TextureSwizzleRed,
		MTL::TextureSwizzleGreen,
		MTL::TextureSwizzleBlue,
		MTL::TextureSwizzleAlpha,
	};

#define SWIZZLE(C, CHAN) (in_view.swizzle_##C != TEXTURE_SWIZZLE_IDENTITY ? component_swizzle[in_view.swizzle_##C] : MTL::TextureSwizzle##CHAN)
	MTL::TextureSwizzleChannels swizzle = MTL::TextureSwizzleChannels::Make(SWIZZLE(r, Red), SWIZZLE(g, Green), SWIZZLE(b, Blue), SWIZZLE(a, Alpha));
#undef SWIZZLE
	MTL::Texture *obj = src_texture->newTextureView(format, textureType, NS::Range::Make(in_mipmap, in_mipmaps), NS::Range::Make(in_layer, in_layers), swizzle);
	RETURN_VALUE_IF_NULL_MSG(obj, TextureID(), "Unable to create shared texture");

	TextureInfo *tex_info = VersatileResource::allocate<TextureInfo>(resources_allocator);
	tex_info->texture = NS::TransferPtr(obj);
	return TextureID(tex_info);
}

void RenderingDeviceDriverMetal::texture_free(TextureID in_texture) {
	TextureInfo *tex_info = (TextureInfo *)in_texture.id;
	if (tex_info->imported) {
		MutexLock lock(imported_textures_mutex);
		imported_textures.erase(tex_info->texture.get());

		if (main_residency_set) {
			main_residency_set->removeAllocation(tex_info->texture.get());
			main_residency_set->commit();
		}
	}
	allocator->free_texture(*tex_info);
	allocator->free_buffer(tex_info->linear_backing);
	VersatileResource::free(resources_allocator, tex_info);
}

uint64_t RenderingDeviceDriverMetal::texture_get_allocation_size(TextureID in_texture) {
	TextureInfo *tex_info = (TextureInfo *)in_texture.id;
	if (tex_info->rasterization_rate_map || tex_info->imported || tex_info->texture.get()->parentTexture() != nullptr) {
		return 0;
	}
	return tex_info->texture.get()->allocatedSize();
}

void RenderingDeviceDriverMetal::texture_get_copyable_layout(TextureID in_texture, const TextureSubresource &in_subresource, TextureCopyableLayout *out_layout) {
	TextureInfo *tex_info = (TextureInfo *)in_texture.id;
	RETURN_IF_MSG(tex_info->rasterization_rate_map, "Cannot get copyable layout for rasterization rate map.");

	MTL::Texture *obj = tex_info->texture.get();

	PixelFormats &pf = *pixel_formats;
	DataFormat format = pf.getDataFormat(obj->pixelFormat());

	uint32_t w = MAX(1u, obj->width() >> in_subresource.mipmap);
	uint32_t h = MAX(1u, obj->height() >> in_subresource.mipmap);
	uint32_t d = MAX(1u, obj->depth() >> in_subresource.mipmap);

	uint32_t bw = 0, bh = 0;
	get_compressed_image_format_block_dimensions(format, bw, bh);

	uint32_t sbw = 0, sbh = 0;
	*out_layout = {};
	out_layout->size = get_image_format_required_size(format, w, h, d, 1, &sbw, &sbh);
	out_layout->row_pitch = out_layout->size / ((sbh / bh) * d);
}

Vector<uint8_t> RenderingDeviceDriverMetal::texture_get_data(TextureID in_texture, uint32_t in_layer) {
	TextureInfo *tex_info = (TextureInfo *)in_texture.id;
	RETURN_VALUE_IF_MSG(tex_info->rasterization_rate_map, Vector<uint8_t>(), "Cannot get data for a rasterization rate map.");

	MTL::Texture *obj = tex_info->texture.get();
	RETURN_VALUE_IF_MSG(obj->storageMode() != MTL::StorageModeShared, Vector<uint8_t>(), "Texture must be created with TEXTURE_USAGE_CPU_READ_BIT set.");

	MTL::Buffer *buf = obj->buffer();
	if (buf) {
		RETURN_VALUE_IF_MSG(in_layer > 0, Vector<uint8_t>(), "A linear texture has a single layer.");
		RETURN_VALUE_IF_MSG(obj->mipmapLevelCount() > 1, Vector<uint8_t>(), "A linear texture has a single mipmap level.");
		Vector<uint8_t> image_data;
		image_data.resize_uninitialized(buf->length());
		memcpy(image_data.ptrw(), buf->contents(), buf->length());
		return image_data;
	}

	DataFormat tex_format = pixel_formats->getDataFormat(obj->pixelFormat());
	uint32_t tex_w = obj->width();
	uint32_t tex_h = obj->height();
	uint32_t tex_d = obj->depth();
	uint32_t tex_mipmaps = obj->mipmapLevelCount();

	// Must iteratively copy the texture data to a buffer.

	uint32_t tight_mip_size = get_image_format_required_size(tex_format, tex_w, tex_h, tex_d, tex_mipmaps);

	Vector<uint8_t> image_data;
	image_data.resize(tight_mip_size);

	uint32_t pixel_size = get_image_format_pixel_size(tex_format);
	uint32_t blockw = 0, blockh = 0;
	get_compressed_image_format_block_dimensions(tex_format, blockw, blockh);

	uint8_t *dest_ptr = image_data.ptrw();

	for (uint32_t mm_i = 0; mm_i < tex_mipmaps; mm_i++) {
		uint32_t bw = STEPIFY(tex_w, blockw);
		uint32_t bh = STEPIFY(tex_h, blockh);

		uint32_t bytes_per_row = get_compressed_image_format_pixels_shifted(tex_format, bw * pixel_size);
		uint32_t bytes_per_img = bytes_per_row * bh;
		uint32_t mip_size = bytes_per_img * tex_d;

		obj->getBytes(dest_ptr, bytes_per_row, bytes_per_img, MTL::Region(0, 0, 0, bw, bh, tex_d), mm_i, in_layer);

		dest_ptr += mip_size;

		// Next mipmap level.
		tex_w = MAX(blockw, tex_w >> 1);
		tex_h = MAX(blockh, tex_h >> 1);
		tex_d = MAX(1u, tex_d >> 1);
	}

	// Ensure that the destination pointer is at the end of the image data.
	ASSERT_IN_DEV_BUILD(dest_ptr - image_data.ptr() == image_data.size());

	return image_data;
}

BitField<RenderingDeviceDriver::TextureUsageBits> RenderingDeviceDriverMetal::texture_get_usages_supported_by_format(DataFormat in_format_arg, bool in_cpu_readable) {
	PixelFormats &pf = *pixel_formats;
	if (pf.getMTLPixelFormat(in_format_arg) == MTL::PixelFormatInvalid) {
		return 0;
	}

	MTLFmtCaps caps = pf.getCapabilities(in_format_arg);

	// Everything supported by default makes an all-or-nothing check easier for the caller.
	BitField<RenderingDeviceDriver::TextureUsageBits> supported = INT64_MAX;
	supported.clear_flag(TEXTURE_USAGE_VRS_ATTACHMENT_BIT); // No VRS support for Metal.

	if (!flags::any(caps, kMTLFmtCapsColorAtt)) {
		supported.clear_flag(TEXTURE_USAGE_COLOR_ATTACHMENT_BIT);
	}
	if (!flags::any(caps, kMTLFmtCapsDSAtt)) {
		supported.clear_flag(TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
	}
	if (!flags::any(caps, kMTLFmtCapsRead)) {
		supported.clear_flag(TEXTURE_USAGE_SAMPLING_BIT);
	}
	if (!flags::any(caps, kMTLFmtCapsAtomic)) {
		supported.clear_flag(TEXTURE_USAGE_STORAGE_ATOMIC_BIT);
	}

	return supported;
}

bool RenderingDeviceDriverMetal::texture_can_make_shared_with_format(TextureID in_texture, DataFormat in_format_arg, bool &out_raw_reinterpretation) {
	out_raw_reinterpretation = false;
	return true;
}

#pragma mark - Sampler

static const MTL::CompareFunction COMPARE_OPERATORS[RenderingDeviceDriver::COMPARE_OP_MAX] = {
	MTL::CompareFunctionNever,
	MTL::CompareFunctionLess,
	MTL::CompareFunctionEqual,
	MTL::CompareFunctionLessEqual,
	MTL::CompareFunctionGreater,
	MTL::CompareFunctionNotEqual,
	MTL::CompareFunctionGreaterEqual,
	MTL::CompareFunctionAlways,
};

static const MTL::StencilOperation STENCIL_OPERATIONS[RenderingDeviceDriver::STENCIL_OP_MAX] = {
	MTL::StencilOperationKeep,
	MTL::StencilOperationZero,
	MTL::StencilOperationReplace,
	MTL::StencilOperationIncrementClamp,
	MTL::StencilOperationDecrementClamp,
	MTL::StencilOperationInvert,
	MTL::StencilOperationIncrementWrap,
	MTL::StencilOperationDecrementWrap,
};

static const MTL::BlendFactor BLEND_FACTORS[RenderingDeviceDriver::BLEND_FACTOR_MAX] = {
	MTL::BlendFactorZero,
	MTL::BlendFactorOne,
	MTL::BlendFactorSourceColor,
	MTL::BlendFactorOneMinusSourceColor,
	MTL::BlendFactorDestinationColor,
	MTL::BlendFactorOneMinusDestinationColor,
	MTL::BlendFactorSourceAlpha,
	MTL::BlendFactorOneMinusSourceAlpha,
	MTL::BlendFactorDestinationAlpha,
	MTL::BlendFactorOneMinusDestinationAlpha,
	MTL::BlendFactorBlendColor,
	MTL::BlendFactorOneMinusBlendColor,
	MTL::BlendFactorBlendAlpha,
	MTL::BlendFactorOneMinusBlendAlpha,
	MTL::BlendFactorSourceAlphaSaturated,
	MTL::BlendFactorSource1Color,
	MTL::BlendFactorOneMinusSource1Color,
	MTL::BlendFactorSource1Alpha,
	MTL::BlendFactorOneMinusSource1Alpha,
};
static const MTL::BlendOperation BLEND_OPERATIONS[RenderingDeviceDriver::BLEND_OP_MAX] = {
	MTL::BlendOperationAdd,
	MTL::BlendOperationSubtract,
	MTL::BlendOperationReverseSubtract,
	MTL::BlendOperationMin,
	MTL::BlendOperationMax,
};

static const MTL::SamplerAddressMode ADDRESS_MODES[RenderingDeviceDriver::SAMPLER_REPEAT_MODE_MAX] = {
	MTL::SamplerAddressModeRepeat,
	MTL::SamplerAddressModeMirrorRepeat,
	MTL::SamplerAddressModeClampToEdge,
	MTL::SamplerAddressModeClampToBorderColor,
	MTL::SamplerAddressModeMirrorClampToEdge,
};

static const MTL::SamplerBorderColor SAMPLER_BORDER_COLORS[RenderingDeviceDriver::SAMPLER_BORDER_COLOR_MAX] = {
	MTL::SamplerBorderColorTransparentBlack,
	MTL::SamplerBorderColorTransparentBlack,
	MTL::SamplerBorderColorOpaqueBlack,
	MTL::SamplerBorderColorOpaqueBlack,
	MTL::SamplerBorderColorOpaqueWhite,
	MTL::SamplerBorderColorOpaqueWhite,
};

RenderingDeviceDriver::SamplerID RenderingDeviceDriverMetal::sampler_create(const SamplerState &in_state_arg) {
	NS::SharedPtr<MTL::SamplerDescriptor> desc = NS::TransferPtr(MTL::SamplerDescriptor::alloc()->init());
	desc->setSupportArgumentBuffers(true);

	desc->setMagFilter(in_state_arg.mag_filter == SAMPLER_FILTER_LINEAR ? MTL::SamplerMinMagFilterLinear : MTL::SamplerMinMagFilterNearest);
	desc->setMinFilter(in_state_arg.min_filter == SAMPLER_FILTER_LINEAR ? MTL::SamplerMinMagFilterLinear : MTL::SamplerMinMagFilterNearest);
	desc->setMipFilter(in_state_arg.mip_filter == SAMPLER_FILTER_LINEAR ? MTL::SamplerMipFilterLinear : MTL::SamplerMipFilterNearest);

	MTL::SamplerAddressMode address_u = ADDRESS_MODES[in_state_arg.repeat_u];
	MTL::SamplerAddressMode address_v = ADDRESS_MODES[in_state_arg.repeat_v];
	MTL::SamplerAddressMode address_w = ADDRESS_MODES[in_state_arg.repeat_w];

	if (!device_properties->features.supports_border_color) {
		// Default to clamp to edge if border color is not supported.
		if (address_u == MTL::SamplerAddressModeClampToBorderColor) {
			address_u = MTL::SamplerAddressModeClampToEdge;
		}
		if (address_v == MTL::SamplerAddressModeClampToBorderColor) {
			address_v = MTL::SamplerAddressModeClampToEdge;
		}
		if (address_w == MTL::SamplerAddressModeClampToBorderColor) {
			address_w = MTL::SamplerAddressModeClampToEdge;
		}
	}

	desc->setSAddressMode(address_u);
	desc->setTAddressMode(address_v);
	desc->setRAddressMode(address_w);

	if (in_state_arg.use_anisotropy) {
		desc->setMaxAnisotropy(in_state_arg.anisotropy_max);
	}

	desc->setCompareFunction(COMPARE_OPERATORS[in_state_arg.compare_op]);

	desc->setLodMinClamp(in_state_arg.min_lod);
	desc->setLodMaxClamp(in_state_arg.max_lod);

	if (device_properties->features.supports_border_color) {
		desc->setBorderColor(SAMPLER_BORDER_COLORS[in_state_arg.border_color]);
	}

	desc->setNormalizedCoordinates(!in_state_arg.unnormalized_uvw);

#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000 || __IPHONE_OS_VERSION_MAX_ALLOWED >= 260000 || __TV_OS_VERSION_MAX_ALLOWED >= 260000 || __VISION_OS_VERSION_MAX_ALLOWED >= 260000
	if (in_state_arg.lod_bias != 0.0) {
		if (__builtin_available(macOS 26.0, iOS 26.0, tvOS 26.0, visionOS 26.0, *)) {
			desc->setLodBias(in_state_arg.lod_bias);
		}
	}
#endif

	MTL::SamplerState *obj = device->newSamplerState(desc.get());
	RETURN_VALUE_IF_NULL_MSG(obj, SamplerID(), "newSamplerState failed");
	return SamplerID(reinterpret_cast<uint64_t>(obj));
}

void RenderingDeviceDriverMetal::sampler_free(SamplerID in_sampler) {
	MTL::SamplerState *obj = reinterpret_cast<MTL::SamplerState *>(in_sampler.id);
	obj->release();
}

bool RenderingDeviceDriverMetal::sampler_is_format_supported_for_filter(DataFormat in_format_arg, SamplerFilter in_filter) {
	switch (in_filter) {
		case SAMPLER_FILTER_NEAREST:
			return true;
		case SAMPLER_FILTER_LINEAR: {
			MTLFmtCaps caps = pixel_formats->getCapabilities(in_format_arg);
			return flags::any(caps, kMTLFmtCapsFilter);
		}
	}
}

#pragma mark - Vertex Array

RenderingDeviceDriver::VertexFormatID RenderingDeviceDriverMetal::vertex_format_create(Span<VertexAttribute> in_vertex_attribs, const VertexAttributeBindingsMap &in_vertex_bindings) {
	MTL::VertexDescriptor *desc = MTL::VertexDescriptor::vertexDescriptor();

	for (const VertexAttributeBindingsMap::KV &kv : in_vertex_bindings) {
		uint32_t idx = get_metal_buffer_index_for_vertex_attribute_binding(kv.key);
		MTL::VertexBufferLayoutDescriptor *ld = desc->layouts()->object(idx);
		if (kv.value.stride != 0) {
			ld->setStepFunction(kv.value.frequency == VERTEX_FREQUENCY_VERTEX ? MTL::VertexStepFunctionPerVertex : MTL::VertexStepFunctionPerInstance);
			ld->setStepRate(1);
			ld->setStride(kv.value.stride);
		} else {
			ld->setStepFunction(MTL::VertexStepFunctionConstant);
			ld->setStepRate(0);
			ld->setStride(0);
		}
		ASSERT_IN_DEV_BUILD(ld->stride() == desc->layouts()->object(idx)->stride());
	}

	for (const VertexAttribute &vf : in_vertex_attribs) {
		MTL::VertexAttributeDescriptor *attr = desc->attributes()->object(vf.location);
		attr->setFormat((MTL::VertexFormat)pixel_formats->getMTLVertexFormat(vf.format));
		attr->setOffset(vf.offset);
		uint32_t idx = get_metal_buffer_index_for_vertex_attribute_binding(vf.binding);
		attr->setBufferIndex(idx);
		if (vf.stride == 0) {
			// Constant attribute, so we must determine the stride to satisfy Metal API.
			uint32_t stride = desc->layouts()->object(idx)->stride();
			desc->layouts()->object(idx)->setStride(std::max(stride, vf.offset + pixel_formats->getBytesPerBlock(vf.format)));
		}
	}

	desc->retain();
	return VertexFormatID(reinterpret_cast<uint64_t>(desc));
}

void RenderingDeviceDriverMetal::vertex_format_free(VertexFormatID in_vertex_format) {
	MTL::VertexDescriptor *obj = reinterpret_cast<MTL::VertexDescriptor *>(in_vertex_format.id);
	obj->release();
}

#pragma mark - Barriers

void RenderingDeviceDriverMetal::command_pipeline_barrier(
		CommandBufferID in_cmd_buffer,
		BitField<PipelineStageBits> in_src_stages,
		BitField<PipelineStageBits> in_dst_stages,
		VectorView<MemoryAccessBarrier> in_memory_barriers,
		VectorView<BufferBarrier> in_buffer_barriers,
		VectorView<TextureBarrier> in_texture_barriers,
		VectorView<AccelerationStructureBarrier> in_acceleration_structure_barriers) {
	MDCommandBufferBase *obj = (MDCommandBufferBase *)(in_cmd_buffer.id);
	obj->pipeline_barrier(in_src_stages, in_dst_stages, in_memory_barriers, in_buffer_barriers, in_texture_barriers, in_acceleration_structure_barriers);
}

#pragma mark - Queues

RenderingDeviceDriver::CommandQueueFamilyID RenderingDeviceDriverMetal::command_queue_family_get(BitField<CommandQueueFamilyBits> in_cmd_queue_family_bits, RenderingContextDriver::SurfaceID in_surface) {
	if (in_cmd_queue_family_bits.has_flag(COMMAND_QUEUE_FAMILY_GRAPHICS_BIT) || (in_surface != 0)) {
		return CommandQueueFamilyID(COMMAND_QUEUE_FAMILY_GRAPHICS_BIT);
	} else if (in_cmd_queue_family_bits.has_flag(COMMAND_QUEUE_FAMILY_COMPUTE_BIT)) {
		return CommandQueueFamilyID(COMMAND_QUEUE_FAMILY_COMPUTE_BIT);
	} else if (in_cmd_queue_family_bits.has_flag(COMMAND_QUEUE_FAMILY_TRANSFER_BIT)) {
		return CommandQueueFamilyID(COMMAND_QUEUE_FAMILY_TRANSFER_BIT);
	} else {
		return CommandQueueFamilyID();
	}
}

#pragma mark - Command Buffers

bool RenderingDeviceDriverMetal::command_buffer_begin(CommandBufferID in_cmd_buffer) {
	MDCommandBufferBase *obj = (MDCommandBufferBase *)(in_cmd_buffer.id);
	obj->begin();
	return true;
}

bool RenderingDeviceDriverMetal::command_buffer_begin_secondary(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, uint32_t in_subpass, FramebufferID in_framebuffer) {
	RETURN_VALUE_AFTER_ERROR_MSG(false, "not implemented");
}

void RenderingDeviceDriverMetal::command_buffer_end(CommandBufferID in_cmd_buffer) {
	MDCommandBufferBase *obj = (MDCommandBufferBase *)(in_cmd_buffer.id);
	obj->end();
}

void RenderingDeviceDriverMetal::command_buffer_execute_secondary(CommandBufferID in_cmd_buffer, VectorView<CommandBufferID> in_secondary_cmd_buffers) {
	RETURN_AFTER_ERROR_MSG("not implemented");
}

#pragma mark - Swap Chain

void RenderingDeviceDriverMetal::_swap_chain_release(SwapChain *in_swap_chain) {
	_swap_chain_release_buffers(in_swap_chain);

	if (in_swap_chain->render_pass.id != 0) {
		render_pass_free(in_swap_chain->render_pass);
		in_swap_chain->render_pass = RenderPassID();
	}
}

void RenderingDeviceDriverMetal::_swap_chain_release_buffers(SwapChain *in_swap_chain) {
}

RenderingDeviceDriver::SwapChainID RenderingDeviceDriverMetal::swap_chain_create(RenderingContextDriver::SurfaceID in_surface) {
	const RenderingContextDriverMetal::Surface *surface = (RenderingContextDriverMetal::Surface *)(in_surface);
	if (sync_mode != HazardTracking) {
		if (__builtin_available(macOS 26.0, iOS 26.0, tvOS 26.0, visionOS 26.0, *)) {
			add_residency_set_to_main_queue(surface->get_residency_set());
		}
	}

	SwapChain *swap_chain = heap_new(SwapChain);
	swap_chain->surface = in_surface;
	return SwapChainID(swap_chain);
}

RenderingDeviceDriver::RenderPassID RenderingDeviceDriverMetal::_swap_chain_create_render_pass(RenderingDeviceDriver::DataFormat in_format_arg) {
	// Create the render pass that will be used to draw to the swap chain's framebuffers.
	RenderingDeviceDriver::Attachment attachment;
	attachment.format = in_format_arg;
	attachment.samples = RenderingDeviceDriver::TEXTURE_SAMPLES_1;
	attachment.load_op = RenderingDeviceDriver::ATTACHMENT_LOAD_OP_CLEAR;
	attachment.store_op = RenderingDeviceDriver::ATTACHMENT_STORE_OP_STORE;

	RenderingDeviceDriver::Subpass subpass;
	RenderingDeviceDriver::AttachmentReference color_ref;
	color_ref.attachment = 0;
	color_ref.aspect.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT);
	subpass.color_references.push_back(color_ref);

	return render_pass_create(attachment, subpass, {}, 1, RenderingDeviceDriver::AttachmentReference());
}

Error RenderingDeviceDriverMetal::swap_chain_resize(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, uint32_t in_desired_framebuffer_count) {
	ASSERT_IN_DEV_BUILD(in_cmd_queue.id != 0);
	ASSERT_IN_DEV_BUILD(in_swap_chain.id != 0);

	SwapChain *swap_chain = (SwapChain *)(in_swap_chain.id);
	RenderingContextDriverMetal::Surface *surface = (RenderingContextDriverMetal::Surface *)(swap_chain->surface);

	DataFormat new_data_format = DATA_FORMAT_MAX;
	ColorSpace new_color_space = COLOR_SPACE_MAX;
	RETURN_IF_ERROR(surface->resize(in_desired_framebuffer_count, new_data_format, new_color_space));

	if (new_data_format != swap_chain->data_format) {
		_swap_chain_release(swap_chain);
		swap_chain->render_pass = _swap_chain_create_render_pass(new_data_format);
		if (!swap_chain->render_pass) {
			return ERR_INVALID_DATA;
		}
	}

	swap_chain->data_format = new_data_format;
	swap_chain->color_space = new_color_space;

	// Once everything's been created correctly, indicate the surface no longer needs to be resized.
	context_driver->surface_set_needs_resize(swap_chain->surface, false);

	return OK;
}

RenderingDeviceDriver::FramebufferID RenderingDeviceDriverMetal::swap_chain_acquire_framebuffer(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, bool &out_resize_required) {
	ASSERT_IN_DEV_BUILD(in_cmd_queue.id != 0);
	ASSERT_IN_DEV_BUILD(in_swap_chain.id != 0);

	SwapChain *swap_chain = (SwapChain *)(in_swap_chain.id);
	if (context_driver->surface_get_needs_resize(swap_chain->surface)) {
		out_resize_required = true;
		return FramebufferID();
	}

	RenderingContextDriverMetal::Surface *metal_surface = (RenderingContextDriverMetal::Surface *)(swap_chain->surface);
	return metal_surface->acquire_next_frame_buffer();
}

RenderingDeviceDriver::RenderPassID RenderingDeviceDriverMetal::swap_chain_get_render_pass(SwapChainID in_swap_chain) {
	const SwapChain *swap_chain = (const SwapChain *)(in_swap_chain.id);
	return swap_chain->render_pass;
}

RenderingDeviceDriver::DataFormat RenderingDeviceDriverMetal::swap_chain_get_format(SwapChainID in_swap_chain) {
	const SwapChain *swap_chain = (const SwapChain *)(in_swap_chain.id);
	return swap_chain->data_format;
}

RenderingDeviceDriver::ColorSpace RenderingDeviceDriverMetal::swap_chain_get_color_space(SwapChainID in_swap_chain) {
	const SwapChain *swap_chain = (const SwapChain *)(in_swap_chain.id);
	return swap_chain->color_space;
}

bool RenderingDeviceDriverMetal::swap_chain_get_hdr_output_supported(SwapChainID in_swap_chain) {
	// Our minimum supported version of metal requires support for EDR.
	return true;
}

void RenderingDeviceDriverMetal::swap_chain_set_max_fps(SwapChainID in_swap_chain, int in_max_fps) {
	SwapChain *swap_chain = (SwapChain *)(in_swap_chain.id);
	RenderingContextDriverMetal::Surface *metal_surface = (RenderingContextDriverMetal::Surface *)(swap_chain->surface);
	metal_surface->set_max_fps(in_max_fps);
}

void RenderingDeviceDriverMetal::swap_chain_free(SwapChainID in_swap_chain) {
	SwapChain *swap_chain = (SwapChain *)(in_swap_chain.id);
	if (sync_mode != HazardTracking) {
		if (__builtin_available(macOS 26.0, iOS 26.0, tvOS 26.0, visionOS 26.0, *)) {
			RenderingContextDriverMetal::Surface *surface = (RenderingContextDriverMetal::Surface *)(swap_chain->surface);
			remove_residency_set_to_main_queue(surface->get_residency_set());
		}
	}
	_swap_chain_release(swap_chain);
	heap_delete(swap_chain);
}

#pragma mark - Frame buffer

RenderingDeviceDriver::FramebufferID RenderingDeviceDriverMetal::framebuffer_create(RenderPassID in_render_pass, VectorView<TextureID> in_attachments, uint32_t in_width_arg, uint32_t in_height_arg) {
	MDRenderPass *pass = (MDRenderPass *)(in_render_pass.id);

	Vector<MTL::Texture *> textures;
	textures.resize(in_attachments.size());
	MTL::RasterizationRateMap *rasterization_rate_map = nullptr;

	for (uint32_t i = 0; i < in_attachments.size(); i += 1) {
		const MDAttachment &a = pass->attachments[i];
		TextureInfo *tex_info = (TextureInfo *)in_attachments[i].id;
		if (tex_info->rasterization_rate_map) {
			rasterization_rate_map = reinterpret_cast<MTL::RasterizationRateMap *>(tex_info->texture.get());
			textures.write[i] = nullptr;
		} else {
			textures.write[i] = tex_info->texture.get();
		}
		if (a.samples > 1) {
			MTL::Texture *tex = textures[i];
			if (tex != nullptr && tex->sampleCount() != a.samples) {
#if DEV_ENABLED
				PRINT_WARNING("Mismatched sample count for attachment " + itos(i) + "; expected " + itos(a.samples) + ", got " + itos(tex->sampleCount()));
#endif
			}
		}
	}

	MDFrameBufferTexture *fb = heap_new(MDFrameBufferTexture(textures, Size2i(in_width_arg, in_height_arg)));
	fb->rasterization_rate_map = rasterization_rate_map;
	return FramebufferID(fb);
}

void RenderingDeviceDriverMetal::framebuffer_free(FramebufferID in_framebuffer) {
	MDFrameBuffer *obj = (MDFrameBuffer *)(in_framebuffer.id);
	heap_delete(obj);
}

#pragma mark - Shader

void RenderingDeviceDriverMetal::shader_cache_free_entry(ShaderCacheEntry *in_entry) {
	MutexLock lock(_shader_cache_lock);
	// Only remove the map slot if it still refers to this exact entry. A concurrent
	// creation for the same hash may have replaced it, in which case that newer entry
	// (and its library) must be left untouched.
	if (ShaderCacheEntry **pentry = _shader_cache.getptr(in_entry->key); pentry != nullptr && *pentry == in_entry) {
		_shader_cache.erase(in_entry->key);
	}
	heap_delete(in_entry);
}

std::optional<std::shared_ptr<MDLibrary>> RenderingDeviceDriverMetal::shader_cache_get_library(const SHA256Digest &key) {
	MutexLock lock(_shader_cache_lock);

	if (ShaderCacheEntry **p = _shader_cache.getptr(key); p != nullptr) {
		if (std::shared_ptr<MDLibrary> lib = (*p)->library.lock()) {
			return lib;
		}
		// Library was released; remove stale cache entry and recreate.
		_shader_cache.erase(key);
	}

	return std::nullopt;
}

void RenderingDeviceDriverMetal::shader_cache_set_entry(const SHA256Digest &key, ShaderCacheEntry *in_entry) {
	MutexLock lock(_shader_cache_lock);
	_shader_cache[key] = in_entry;
}

template <typename T, typename U>
struct is_layout_compatible
		: std::bool_constant<
				  sizeof(T) == sizeof(U) &&
				  alignof(T) == alignof(U) &&
				  std::is_trivially_copyable_v<T> &&
				  std::is_trivially_copyable_v<U>> {};
static_assert(is_layout_compatible<UniformInfo::Indexes, RenderingShaderContainerMetal::UniformData::Indexes>::value, "UniformInfo::Indexes layout does not match RenderingShaderContainerMetal::UniformData::Indexes layout");

API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0))
static void update_uniform_info(const RenderingShaderContainerMetal::UniformData &in_data_arg, UniformInfo &out_ui) {
	out_ui.active_stages = in_data_arg.active_stages;
	out_ui.dataType = static_cast<MTL::DataType>(in_data_arg.data_type);
	memcpy(&out_ui.slot, &in_data_arg.slot, sizeof(UniformInfo::Indexes));
	memcpy(&out_ui.arg_buffer, &in_data_arg.arg_buffer, sizeof(UniformInfo::Indexes));
	out_ui.access = static_cast<MTL::BindingAccess>(in_data_arg.access);
	out_ui.usage = static_cast<MTL::ResourceUsage>(in_data_arg.usage);
	out_ui.textureType = static_cast<MTL::TextureType>(in_data_arg.texture_type);
	out_ui.imageFormat = in_data_arg.image_format;
	out_ui.arrayLength = in_data_arg.array_length;
	out_ui.isMultisampled = in_data_arg.is_multisampled;
}

RenderingDeviceDriver::ShaderID RenderingDeviceDriverMetal::shader_create_from_container(const Ref<RenderingShaderContainer> &in_shader_container, const Vector<ImmutableSampler> &in_immutable_samplers) {
	Ref<RenderingShaderContainerMetal> shader_container = in_shader_container;
	using RSCM = RenderingShaderContainerMetal;

	if (shader_container->is_invalid()) {
		PRINT_WARNING("Metal shader container is invalid and will be recompiled.");
		return RenderingDeviceDriver::ShaderID();
	}

	CharString shader_name = shader_container->shader_name;
	RSCM::HeaderData &mtl_reflection_data = shader_container->mtl_reflection_data;
	Vector<RenderingShaderContainer::Shader> &shaders = shader_container->shaders;
	Vector<RSCM::StageData> &mtl_shaders = shader_container->mtl_shaders;

	// We need to regenerate the shader if the cache is moved to an incompatible device or argument buffer support differs.
	RETURN_VALUE_IF_MSG(!device_properties->features.argument_buffers_supported() && mtl_reflection_data.uses_argument_buffers(),
			RenderingDeviceDriver::ShaderID(),
			"Shader was compiled with argument buffers enabled, but this device does not support them");

	RETURN_VALUE_IF_MSG(device_properties->features.msl_max_version < mtl_reflection_data.msl_version,
			RenderingDeviceDriver::ShaderID(),
			"Shader was compiled for a newer version of Metal");

	MTL::GPUFamily compiled_gpu_family = static_cast<MTL::GPUFamily>(mtl_reflection_data.profile.gpu);
	RETURN_VALUE_IF_MSG(device_properties->features.highestFamily < compiled_gpu_family,
			RenderingDeviceDriver::ShaderID(),
			"Shader was generated for a newer Apple GPU");

	NS::SharedPtr<MTL::CompileOptions> options = NS::TransferPtr(MTL::CompileOptions::alloc()->init());
	uint32_t major = mtl_reflection_data.msl_version / 10000;
	uint32_t minor = (mtl_reflection_data.msl_version / 100) % 100;
	options->setLanguageVersion(MTL::LanguageVersion((major << 0x10) + minor));
	if (__builtin_available(macOS 15.0, iOS 18.0, tvOS 18.0, visionOS 2.0, *)) {
		options->setEnableLogging(mtl_reflection_data.needs_debug_logging());
	}

	HashMap<RenderingDeviceDriver::ShaderStage, std::shared_ptr<MDLibrary>> libraries;

	PipelineType pipeline_type = PIPELINE_TYPE_RASTERIZATION;
	Vector<uint8_t> decompressed_code;
	for (uint32_t shader_index = 0; shader_index < shaders.size(); shader_index++) {
		const RenderingShaderContainer::Shader &shader = shaders[shader_index];
		const RSCM::StageData &shader_data = mtl_shaders[shader_index];

		if (shader.shader_stage == RenderingDeviceDriver::ShaderStage::SHADER_STAGE_COMPUTE) {
			pipeline_type = PIPELINE_TYPE_COMPUTE;
		}
		if (std::optional<std::shared_ptr<MDLibrary>> lib = shader_cache_get_library(shader_data.hash); lib) {
			libraries[shader.shader_stage] = std::move(*lib);
			continue;
		}

		if (shader.code_decompressed_size > 0) {
			decompressed_code.resize(shader.code_decompressed_size);
			bool decompressed = shader_container->decompress_code(shader.code_compressed_bytes.ptr(), shader.code_compressed_bytes.size(), shader.code_compression_flags, decompressed_code.ptrw(), decompressed_code.size());
			RETURN_VALUE_IF_MSG(!decompressed, RenderingDeviceDriver::ShaderID(), vformat("Failed to decompress code on shader stage %s.", String(RenderingDeviceDriver::SHADER_STAGE_NAMES[shader.shader_stage])));
		} else {
			decompressed_code = shader.code_compressed_bytes;
		}

		ShaderCacheEntry *cd = heap_new(ShaderCacheEntry(*this, shader_data.hash));
		cd->name = shader_name;
		cd->stage = shader.shader_stage;

		NS::SharedPtr<NS::String> source = NS::TransferPtr(NS::String::alloc()->init((void *)decompressed_code.ptr(), shader_data.source_size, NS::UTF8StringEncoding));

		std::shared_ptr<MDLibrary> library;
		if (shader_data.library_size > 0) {
			RETURN_VALUE_IF_MSG(mtl_reflection_data.os_min_version > device_properties->os_version,
					RenderingDeviceDriver::ShaderID(),
					"Metal shader binary was generated for a newer target OS");
			dispatch_data_t binary = dispatch_data_create(decompressed_code.ptr() + shader_data.source_size, shader_data.library_size, dispatch_get_main_queue(), DISPATCH_DATA_DESTRUCTOR_DEFAULT);
			library = MDLibrary::create(cd, device,
#if DEV_ENABLED
					source.get(),
#endif
					binary);
		} else {
			options->setPreserveInvariance(shader_data.is_position_invariant);
#if __MAC_OS_X_VERSION_MIN_REQUIRED >= 150000 || __IPHONE_OS_VERSION_MIN_REQUIRED >= 180000 || __TV_OS_VERSION_MIN_REQUIRED >= 180000 || defined(VISIONOS_ENABLED)
			options->setMathMode(MTL::MathModeFast);
#else
			options->setFastMathEnabled(true);
#endif
			library = MDLibrary::create(cd, device, source.get(), options.get(), _shader_load_strategy);
		}

		shader_cache_set_entry(shader_data.hash, cd);
		libraries[shader.shader_stage] = library;
	}

	ShaderReflection refl = shader_container->get_shader_reflection();
	RSCM::MetalShaderReflection mtl_refl = shader_container->get_metal_shader_reflection();

	Vector<UniformSet> uniform_sets;
	uint32_t uniform_sets_count = mtl_refl.uniform_sets.size();
	uniform_sets.resize(uniform_sets_count);

	DynamicOffsetLayout dynamic_offset_layout;
	uint8_t dynamic_offset = 0;

	// Create sets.
	for (uint32_t i = 0; i < uniform_sets_count; i++) {
		UniformSet &set = uniform_sets.write[i];
		const Vector<ShaderUniform> &refl_set = refl.uniform_sets.ptr()[i];
		const Vector<RSCM::UniformData> &mtl_set = mtl_refl.uniform_sets.ptr()[i];
		uint32_t set_size = mtl_set.size();
		set.uniforms.resize(set_size);

		uint8_t dynamic_count = 0;

		LocalVector<UniformInfo>::Iterator iter = set.uniforms.begin();
		for (uint32_t j = 0; j < set_size; j++) {
			const ShaderUniform &uniform = refl_set.ptr()[j];
			const RSCM::UniformData &bind = mtl_set.ptr()[j];

			switch (uniform.type) {
				case UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC:
				case UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC: {
					set.dynamic_uniforms.push_back(j);
					dynamic_count++;
				} break;
				default: {
				} break;
			}

			UniformInfo &ui = *iter;
			++iter;
			update_uniform_info(bind, ui);
			ui.binding = uniform.binding;
			set.active_stages.set_flag(ui.active_stages);

			if (ui.arg_buffer.texture == UINT32_MAX && ui.arg_buffer.buffer == UINT32_MAX && ui.arg_buffer.sampler == UINT32_MAX) {
				// No bindings.
				continue;
			}
#define VAL(x) (x == UINT32_MAX ? 0 : x)
			uint32_t max = std::max({ VAL(ui.arg_buffer.texture), VAL(ui.arg_buffer.buffer), VAL(ui.arg_buffer.sampler) });
			max += ui.arrayLength > 0 ? ui.arrayLength - 1 : 0;
			set.buffer_size = std::max(set.buffer_size, (max + 1) * (uint32_t)sizeof(uint64_t));
#undef VAL
		}

		if (dynamic_count > 0) {
			dynamic_offset_layout.set_offset_count(i, dynamic_offset, dynamic_count);
			dynamic_offset += dynamic_count;
		}
	}

	MDShader *shader = nullptr;
	if (pipeline_type == PIPELINE_TYPE_COMPUTE) {
		MDComputeShader *cs = new MDComputeShader(
				shader_name,
				uniform_sets,
				mtl_reflection_data.uses_argument_buffers(),
				libraries[RenderingDeviceDriver::ShaderStage::SHADER_STAGE_COMPUTE]);

		cs->local = MTL::Size(refl.compute_local_size[0], refl.compute_local_size[1], refl.compute_local_size[2]);
		shader = cs;
	} else {
		MDRenderShader *rs = new MDRenderShader(
				shader_name,
				uniform_sets,
				mtl_reflection_data.needs_view_mask_buffer(),
				mtl_reflection_data.uses_argument_buffers(),
				libraries[RenderingDeviceDriver::ShaderStage::SHADER_STAGE_VERTEX],
				libraries[RenderingDeviceDriver::ShaderStage::SHADER_STAGE_FRAGMENT]);
		shader = rs;
	}

	shader->push_constants.stage_binding = mtl_reflection_data.push_constant_binding;
	shader->push_constants.size = refl.push_constant_size;
	shader->dynamic_offset_layout = dynamic_offset_layout;

	return RenderingDeviceDriver::ShaderID(shader);
}

void RenderingDeviceDriverMetal::shader_free(ShaderID in_shader) {
	MDShader *obj = (MDShader *)in_shader.id;
	delete obj;
}

void RenderingDeviceDriverMetal::shader_destroy_modules(ShaderID in_shader) {
	// TODO.
}

/*********************/
/**** UNIFORM SET ****/
/*********************/

RenderingDeviceDriver::UniformSetID RenderingDeviceDriverMetal::uniform_set_create(VectorView<BoundUniform> in_uniforms, ShaderID in_shader, uint32_t in_set_index, int in_linear_pool_index) {
	//in_linear_pool_index = -1; // TODO:? Linear pools not implemented or not supported by API backend.

	MDShader *shader = (MDShader *)(in_shader.id);
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_set_index, shader->sets.size(), UniformSetID(), "Set index out of range");
	const UniformSet &shader_set = shader->sets.get(in_set_index);
	MDUniformSet *set = heap_new(MDUniformSet);
	// Determine if there are any dynamic uniforms in this set.
	bool is_dynamic = !shader_set.dynamic_uniforms.is_empty();

	Vector<uint8_t> arg_buffer_data;

	if (device_properties->features.argument_buffers_supported()) {
		arg_buffer_data.resize(shader_set.buffer_size);

		// If argument buffers are enabled, we have already verified availability, so we can skip the runtime check.
		ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wunguarded-availability-new")
		uint64_t *ptr = (uint64_t *)arg_buffer_data.ptrw();

		HashMap<MTL::Resource *, StageResourceUsage, HashMapHasherDefault> bound_resources;
		auto add_usage = [&bound_resources](MTL::Resource *res, BitField<RenderingDeviceDriver::ShaderStage> stage, MTL::ResourceUsage usage) {
			StageResourceUsage *sru = bound_resources.getptr(res);
			if (sru == nullptr) {
				sru = &bound_resources.insert(res, ResourceUnused)->value;
			}
			if (stage.has_flag(RenderingDeviceDriver::SHADER_STAGE_VERTEX_BIT)) {
				*sru |= stage_resource_usage(RenderingDeviceDriver::SHADER_STAGE_VERTEX, usage);
			}
			if (stage.has_flag(RenderingDeviceDriver::SHADER_STAGE_FRAGMENT_BIT)) {
				*sru |= stage_resource_usage(RenderingDeviceDriver::SHADER_STAGE_FRAGMENT, usage);
			}
			if (stage.has_flag(RenderingDeviceDriver::SHADER_STAGE_COMPUTE_BIT)) {
				*sru |= stage_resource_usage(RenderingDeviceDriver::SHADER_STAGE_COMPUTE, usage);
			}
		};
#define ADD_USAGE(res, stage, usage) \
	if (sync_mode == HazardTracking) { \
		add_usage(res, stage, usage); \
	}

		// Ensure the argument buffer exists for this set as some shader pipelines may
		// have been generated with argument buffers enabled.
		for (uint32_t i = 0; i < in_uniforms.size(); i += 1) {
			const BoundUniform &uniform = in_uniforms[i];
			const UniformInfo &ui = shader_set.uniforms[i];
			const UniformInfo::Indexes &idx = ui.arg_buffer;

			switch (uniform.type) {
				case UNIFORM_TYPE_SAMPLER: {
					size_t count = uniform.ids.size();
					for (size_t j = 0; j < count; j += 1) {
						MTL::SamplerState *sampler = reinterpret_cast<MTL::SamplerState *>(uniform.ids[j].id);
						*(MTL::ResourceID *)(ptr + idx.sampler + j) = sampler->gpuResourceID();
					}
				} break;
				case UNIFORM_TYPE_SAMPLER_WITH_TEXTURE: {
					uint32_t count = uniform.ids.size() / 2;
					for (uint32_t j = 0; j < count; j += 1) {
						MTL::SamplerState *sampler = reinterpret_cast<MTL::SamplerState *>(uniform.ids[j * 2 + 0].id);
						MTL::Texture *texture = ((TextureInfo *)uniform.ids[j * 2 + 1].id)->texture.get();
						*(MTL::ResourceID *)(ptr + idx.texture + j) = texture->gpuResourceID();
						*(MTL::ResourceID *)(ptr + idx.sampler + j) = sampler->gpuResourceID();

						ADD_USAGE(texture, ui.active_stages, ui.usage);
					}
				} break;
				case UNIFORM_TYPE_TEXTURE: {
					size_t count = uniform.ids.size();
					for (size_t j = 0; j < count; j += 1) {
						MTL::Texture *texture = ((TextureInfo *)uniform.ids[j].id)->texture.get();
						*(MTL::ResourceID *)(ptr + idx.texture + j) = texture->gpuResourceID();

						ADD_USAGE(texture, ui.active_stages, ui.usage);
					}
				} break;
				case UNIFORM_TYPE_IMAGE: {
					size_t count = uniform.ids.size();
					for (size_t j = 0; j < count; j += 1) {
						MTL::Texture *texture = ((TextureInfo *)uniform.ids[j].id)->texture.get();
						*(MTL::ResourceID *)(ptr + idx.texture + j) = texture->gpuResourceID();
						ADD_USAGE(texture, ui.active_stages, ui.usage);

						if (idx.buffer != UINT32_MAX) {
							// Emulated atomic image access.
							MTL::Texture *parent = texture->parentTexture();
							MTL::Buffer *buffer = (parent ? parent : texture)->buffer();
							*(MTLGPUAddress *)(ptr + idx.buffer + j) = buffer->gpuAddress();

							ADD_USAGE(buffer, ui.active_stages, ui.usage);
						}
					}
				} break;
				case UNIFORM_TYPE_TEXTURE_BUFFER: {
					PRINT_ERROR("not implemented: UNIFORM_TYPE_TEXTURE_BUFFER");
				} break;
				case UNIFORM_TYPE_SAMPLER_WITH_TEXTURE_BUFFER: {
					PRINT_ERROR("not implemented: UNIFORM_TYPE_SAMPLER_WITH_TEXTURE_BUFFER");
				} break;
				case UNIFORM_TYPE_IMAGE_BUFFER: {
					CRASH_ALWAYS_MSG("not implemented: UNIFORM_TYPE_IMAGE_BUFFER");
				} break;
				case UNIFORM_TYPE_STORAGE_BUFFER:
				case UNIFORM_TYPE_UNIFORM_BUFFER: {
					const BufferInfo *buffer = (const BufferInfo *)uniform.ids[0].id;
					*(MTLGPUAddress *)(ptr + idx.buffer) = buffer->buffer.get()->gpuAddress();

					ADD_USAGE(buffer->buffer.get(), ui.active_stages, ui.usage);
				} break;
				case UNIFORM_TYPE_INPUT_ATTACHMENT: {
					size_t count = uniform.ids.size();
					for (size_t j = 0; j < count; j += 1) {
						MTL::Texture *texture = ((TextureInfo *)uniform.ids[j].id)->texture.get();
						*(MTL::ResourceID *)(ptr + idx.texture + j) = texture->gpuResourceID();

						ADD_USAGE(texture, ui.active_stages, ui.usage);
					}
				} break;
				case UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC:
				case UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC: {
					// Encode the base GPU address (frame 0); it will be updated at bind time.
					const MetalBufferDynamicInfo *buffer = (const MetalBufferDynamicInfo *)uniform.ids[0].id;
					*(MTLGPUAddress *)(ptr + idx.buffer) = buffer->buffer.get()->gpuAddress();

					ADD_USAGE(buffer->buffer.get(), ui.active_stages, ui.usage);
				} break;
				default: {
					ASSERT_IN_DEV_BUILD(false);
				}
			}
		}

#undef ADD_USAGE

		if (sync_mode == HazardTracking) {
			for (const KeyValue<MTL::Resource *, StageResourceUsage> &keyval : bound_resources) {
				ResourceVector *resources = set->usage_to_resources.getptr(keyval.value);
				if (resources == nullptr) {
					resources = &set->usage_to_resources.insert(keyval.value, ResourceVector())->value;
				}
				int64_t pos = resources->span().bisect(keyval.key, true);
				if (pos == resources->size() || (*resources)[pos] != keyval.key) {
					resources->insert(pos, keyval.key);
				}
			}
		}

		if (!is_dynamic) {
			set->arg_buffer = allocator->new_buffer(shader_set.buffer_size, base_hazard_tracking | MTL::ResourceStorageModePrivate);
#if DEV_ENABLED
			char label[64];
			snprintf(label, sizeof(label), "Uniform Set %u", in_set_index);
			set->arg_buffer.buffer->setLabel(NS::String::string(label, NS::UTF8StringEncoding));
#endif
			_copy_queue_copy_to_buffer(arg_buffer_data, set->arg_buffer.buffer.get());
		} else {
			// Store the arg buffer data for dynamic uniform sets.
			// It will be copied and updated at bind time.
			set->arg_buffer_data = arg_buffer_data;
		}

		ORBLIT_CLANG_WARNING_POP
	}
	Vector<BoundUniform> bound_uniforms;
	bound_uniforms.resize(in_uniforms.size());
	for (uint32_t i = 0; i < in_uniforms.size(); i += 1) {
		bound_uniforms.write[i] = in_uniforms[i];
	}
	set->uniforms = bound_uniforms;

	return UniformSetID(set);
}

void RenderingDeviceDriverMetal::uniform_set_free(UniformSetID in_uniform_set) {
	MDUniformSet *obj = (MDUniformSet *)in_uniform_set.id;
	allocator->free_buffer(obj->arg_buffer);
	heap_delete(obj);
}

uint32_t RenderingDeviceDriverMetal::uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count) const {
	const MDShader *shader = (const MDShader *)in_shader.id;
	const DynamicOffsetLayout layout = shader->dynamic_offset_layout;

	if (layout.is_empty()) {
		return 0u;
	}

	uint32_t mask = 0u;

	for (uint32_t i = 0; i < in_set_count; i++) {
		const uint32_t index = in_first_set_index + i;
		uint32_t shift = layout.get_offset_index_shift(index);
		const uint32_t count = layout.get_count(index);
		ASSERT_IN_DEV_BUILD(shader->sets[index].dynamic_uniforms.size() == count);
		if (count == 0) {
			continue;
		}

		const MDUniformSet *usi = (const MDUniformSet *)in_uniform_sets[i].id;
		for (uint32_t uniform_index : shader->sets[index].dynamic_uniforms) {
			const RenderingDeviceDriver::BoundUniform &uniform = usi->uniforms[uniform_index];
			ASSERT_IN_DEV_BUILD(uniform.is_dynamic());
			const MetalBufferDynamicInfo *buf_info = (const MetalBufferDynamicInfo *)uniform.ids[0].id;
			mask |= buf_info->frame_index() << shift;
			shift += 4u;
		}
	}

	return mask;
}

void RenderingDeviceDriverMetal::command_uniform_set_prepare_for_use(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) {
}

#pragma mark - Transfer

void RenderingDeviceDriverMetal::command_clear_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) {
	MDCommandBufferBase *cmd = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cmd->clear_buffer(in_buffer_arg, in_offset_arg, in_size_arg);
}

void RenderingDeviceDriverMetal::command_copy_buffer(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, BufferID in_dst_buffer, VectorView<BufferCopyRegion> in_regions) {
	MDCommandBufferBase *cmd = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cmd->copy_buffer(in_src_buffer, in_dst_buffer, in_regions);
}

void RenderingDeviceDriverMetal::command_copy_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<TextureCopyRegion> in_regions) {
	MDCommandBufferBase *cmd = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cmd->copy_texture(in_src_texture, in_dst_texture, in_regions);
}

void RenderingDeviceDriverMetal::command_resolve_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->resolve_texture(in_src_texture, in_src_texture_layout, in_src_layer, in_src_mipmap, in_dst_texture, in_dst_texture_layout, in_dst_layer, in_dst_mipmap);
}

void RenderingDeviceDriverMetal::command_clear_color_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, const Color &in_color, const TextureSubresourceRange &in_subresources) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->clear_color_texture(in_texture, in_texture_layout, in_color, in_subresources);
}

void RenderingDeviceDriverMetal::command_clear_depth_stencil_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const TextureSubresourceRange &in_subresources) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->clear_depth_stencil_texture(in_texture, in_texture_layout, in_depth, in_stencil, in_subresources);
}

void RenderingDeviceDriverMetal::command_copy_buffer_to_texture(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<BufferTextureCopyRegion> in_regions) {
	MDCommandBufferBase *cmd = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cmd->copy_buffer_to_texture(in_src_buffer, in_dst_texture, in_regions);
}

void RenderingDeviceDriverMetal::command_copy_texture_to_buffer(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, BufferID in_dst_buffer, VectorView<BufferTextureCopyRegion> in_regions) {
	MDCommandBufferBase *cmd = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cmd->copy_texture_to_buffer(in_src_texture, in_dst_buffer, in_regions);
}

#pragma mark - Pipeline

void RenderingDeviceDriverMetal::pipeline_free(PipelineID in_pipeline_id) {
	MDPipeline *obj = (MDPipeline *)(in_pipeline_id.id);
	delete obj;
}

// ----- BINDING -----

void RenderingDeviceDriverMetal::command_bind_push_constants(CommandBufferID in_cmd_buffer, ShaderID in_shader, uint32_t in_dst_first_index, VectorView<uint32_t> in_data_arg) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->encode_push_constant_data(in_shader, in_data_arg);
}

// ----- CACHE -----

String RenderingDeviceDriverMetal::_pipeline_get_cache_path() const {
	String path = OS::get_singleton()->get_user_data_dir() + "/metal/pipelines";
	path += "." + context_device.name.validate_filename().replace_char(' ', '_').to_lower();
	if (Engine::get_singleton()->is_editor_hint()) {
		path += ".editor";
	}
	path += ".cache";

	return path;
}

bool RenderingDeviceDriverMetal::pipeline_cache_create(const Vector<uint8_t> &in_data_arg) {
	return false;
	// TODO: Convert to metal-cpp when pipeline caching is re-enabled
	// CharString path = _pipeline_get_cache_path().utf8();
	// NS::SharedPtr<MTL::BinaryArchiveDescriptor> desc = NS::TransferPtr(MTL::BinaryArchiveDescriptor::alloc()->init());
	// NS::Error *error = nullptr;
	// archive = NS::TransferPtr(device->newBinaryArchive(desc.get(), &error));
	// return true;
}

void RenderingDeviceDriverMetal::pipeline_cache_free() {
	archive = nullptr;
}

size_t RenderingDeviceDriverMetal::pipeline_cache_query_size() {
	return archive_count * 1024;
}

Vector<uint8_t> RenderingDeviceDriverMetal::pipeline_cache_serialize() {
	if (!archive) {
		return Vector<uint8_t>();
	}

	// TODO: Convert to metal-cpp when pipeline caching is re-enabled
	// CharString path = _pipeline_get_cache_path().utf8();
	// NS::URL *target = NS::URL::fileURLWithPath(NS::String::string(path.get_data(), NS::UTF8StringEncoding));
	// NS::Error *error = nullptr;
	// if (archive->serializeToURL(target, &error)) {
	//     return Vector<uint8_t>();
	// } else {
	//     print_line(error->localizedDescription()->utf8String());
	//     return Vector<uint8_t>();
	// }
	return Vector<uint8_t>();
}

#pragma mark - Rendering

// ----- SUBPASS -----

RenderingDeviceDriver::RenderPassID RenderingDeviceDriverMetal::render_pass_create(VectorView<Attachment> in_attachments, VectorView<Subpass> in_subpasses, VectorView<SubpassDependency> in_subpass_dependencies, uint32_t in_view_count, AttachmentReference in_fragment_density_map_attachment) {
	PixelFormats &pf = *pixel_formats;

	size_t subpass_count = in_subpasses.size();

#ifdef DEV_ENABLED
	// This loop validates the assumption that Orblit configures subpass N is
	// dependent on all prior subpasses (transitively).
	for (uint32_t i = 0; i < in_subpass_dependencies.size(); i++) {
		const SubpassDependency &dep = in_subpass_dependencies[i];
		// If this asserts, then MDCommandBuffer::render_next_subpass will need
		// to be updated, as it assumes subpass N must complete before N+1 starts.
		ASSERT_IN_DEV_BUILD(dep.src_subpass < dep.dst_subpass && "unimplemented: subpass dependency not covered by the sequential subpass fence chain");
	}
#endif

	LocalVector<MDSubpass> subpasses;
	subpasses.resize(subpass_count);
	for (uint32_t i = 0; i < subpass_count; i++) {
		MDSubpass &subpass = subpasses[i];
		subpass.subpass_index = i;
		subpass.view_count = in_view_count;
		subpass.input_references = in_subpasses[i].input_references;
		subpass.color_references = in_subpasses[i].color_references;
		subpass.depth_stencil_reference = in_subpasses[i].depth_stencil_reference;
		subpass.resolve_references = in_subpasses[i].resolve_references;
		subpass.depth_resolve_reference = in_subpasses[i].depth_resolve_reference;
	}

	static const MTL::LoadAction LOAD_ACTIONS[] = {
		MTL::LoadActionLoad, // ATTACHMENT_LOAD_OP_LOAD
		MTL::LoadActionClear, // ATTACHMENT_LOAD_OP_CLEAR
		MTL::LoadActionDontCare, // ATTACHMENT_LOAD_OP_DONT_CARE
	};

	static const MTL::StoreAction STORE_ACTIONS[] = {
		MTL::StoreActionStore, // ATTACHMENT_STORE_OP_STORE
		MTL::StoreActionDontCare, // ATTACHMENT_STORE_OP_DONT_CARE
	};

	LocalVector<MDAttachment> attachments;
	attachments.resize(in_attachments.size());

	for (uint32_t i = 0; i < in_attachments.size(); i++) {
		const Attachment &a = in_attachments[i];
		MDAttachment &mda = attachments[i];
		MTL::PixelFormat format = pf.getMTLPixelFormat(a.format);
		mda.format = format;
		if (a.samples > TEXTURE_SAMPLES_1) {
			mda.samples = (*device_properties).find_nearest_supported_sample_count(a.samples);
		}
		mda.loadAction = LOAD_ACTIONS[a.load_op];
		mda.storeAction = STORE_ACTIONS[a.store_op];
		bool is_depth = pf.isDepthFormat(format);
		if (is_depth) {
			mda.type |= MDAttachmentType::Depth;
		}
		bool is_stencil = pf.isStencilFormat(format);
		if (is_stencil) {
			mda.type |= MDAttachmentType::Stencil;
			mda.stencilLoadAction = LOAD_ACTIONS[a.stencil_load_op];
			mda.stencilStoreAction = STORE_ACTIONS[a.stencil_store_op];
		}
		if (!is_depth && !is_stencil) {
			mda.type |= MDAttachmentType::Color;
		}
	}
	MDRenderPass *obj = heap_new(MDRenderPass(std::move(attachments), std::move(subpasses)));
	return RenderPassID(obj);
}

void RenderingDeviceDriverMetal::render_pass_free(RenderPassID in_render_pass) {
	MDRenderPass *obj = (MDRenderPass *)(in_render_pass.id);
	heap_delete(obj);
}

// ----- COMMANDS -----

void RenderingDeviceDriverMetal::command_begin_render_pass(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, FramebufferID in_framebuffer, CommandBufferType in_cmd_buffer_type, const Rect2i &in_rect_arg, VectorView<RenderPassClearValue> in_clear_values) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_begin_pass(in_render_pass, in_framebuffer, in_cmd_buffer_type, in_rect_arg, in_clear_values);
}

void RenderingDeviceDriverMetal::command_end_render_pass(CommandBufferID in_cmd_buffer) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_end_pass();
}

void RenderingDeviceDriverMetal::command_next_render_subpass(CommandBufferID in_cmd_buffer, CommandBufferType in_cmd_buffer_type) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_next_subpass();
}

void RenderingDeviceDriverMetal::command_render_set_viewport(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_viewports) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_set_viewport(in_viewports);
}

void RenderingDeviceDriverMetal::command_render_set_scissor(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_scissors) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_set_scissor(in_scissors);
}

void RenderingDeviceDriverMetal::command_render_clear_attachments(CommandBufferID in_cmd_buffer, VectorView<AttachmentClear> in_attachment_clears, VectorView<Rect2i> in_rects) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_clear_attachments(in_attachment_clears, in_rects);
}

void RenderingDeviceDriverMetal::command_bind_render_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->bind_pipeline(in_pipeline);
}

void RenderingDeviceDriverMetal::command_bind_render_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_bind_uniform_sets(in_uniform_sets, in_shader, in_first_set_index, in_set_count, in_dynamic_offsets);
}

void RenderingDeviceDriverMetal::command_render_draw(CommandBufferID in_cmd_buffer, uint32_t in_vertex_count, uint32_t in_instance_count, uint32_t in_base_vertex, uint32_t in_first_instance) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_draw(in_vertex_count, in_instance_count, in_base_vertex, in_first_instance);
}

void RenderingDeviceDriverMetal::command_render_draw_indexed(CommandBufferID in_cmd_buffer, uint32_t in_index_count, uint32_t in_instance_count, uint32_t in_first_index, int32_t in_vertex_offset, uint32_t in_first_instance) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_draw_indexed(in_index_count, in_instance_count, in_first_index, in_vertex_offset, in_first_instance);
}

void RenderingDeviceDriverMetal::command_render_draw_indexed_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_draw_indexed_indirect(in_indirect_buffer, in_offset_arg, in_draw_count, in_stride_arg);
}

void RenderingDeviceDriverMetal::command_render_draw_indexed_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_draw_indexed_indirect_count(in_indirect_buffer, in_offset_arg, in_count_buffer, in_count_buffer_offset, in_max_draw_count, in_stride_arg);
}

void RenderingDeviceDriverMetal::command_render_draw_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_draw_indirect(in_indirect_buffer, in_offset_arg, in_draw_count, in_stride_arg);
}

void RenderingDeviceDriverMetal::command_render_draw_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_draw_indirect_count(in_indirect_buffer, in_offset_arg, in_count_buffer, in_count_buffer_offset, in_max_draw_count, in_stride_arg);
}

void RenderingDeviceDriverMetal::command_render_bind_vertex_buffers(CommandBufferID in_cmd_buffer, uint32_t in_binding_count, const BufferID *in_buffers, const uint64_t *in_offsets, uint64_t in_dynamic_offsets) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_bind_vertex_buffers(in_binding_count, in_buffers, in_offsets, in_dynamic_offsets);
}

void RenderingDeviceDriverMetal::command_render_bind_index_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, IndexBufferFormat in_format_arg, uint64_t in_offset_arg) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_bind_index_buffer(in_buffer_arg, in_format_arg, in_offset_arg);
}

void RenderingDeviceDriverMetal::command_render_set_blend_constants(CommandBufferID in_cmd_buffer, const Color &in_constants) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->render_set_blend_constants(in_constants);
}

void RenderingDeviceDriverMetal::command_render_set_line_width(CommandBufferID in_cmd_buffer, float in_width_arg) {
	if (!Math::is_equal_approx(in_width_arg, 1.0f)) {
		RETURN_AFTER_ERROR_MSG("Setting line widths other than 1.0 is not supported by the Metal rendering driver.");
	}
}

// ----- PIPELINE -----

RenderingDeviceDriverMetal::Result<NS::SharedPtr<MTL::Function>> RenderingDeviceDriverMetal::_create_function(MDLibrary *in_library, NS::String *in_name_arg, VectorView<PipelineSpecializationConstant> &in_specialization_constants) {
	MTL::Library *library = in_library->get_library();
	if (!library) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_CANT_CREATE, "Failed to compile Metal library");
	}

	MTL::Function *function = library->newFunction(in_name_arg);
	RETURN_VALUE_IF_NULL_MSG(function, ERR_CANT_CREATE, "No function named main0");

	NS::Dictionary *constants_dict = function->functionConstantsDictionary();
	if (constants_dict->count() == 0) {
		return NS::TransferPtr(function);
	}

	LocalVector<MTL::FunctionConstant *> constants;
	NS::Enumerator<NS::String> *keys = constants_dict->keyEnumerator<NS::String>();
	while (NS::String *key = keys->nextObject()) {
		constants.push_back(constants_dict->object<MTL::FunctionConstant>(key));
	}

	// Check if already sorted by index.
	bool is_sorted = true;
	for (NS::UInteger i = 1; i < constants.size(); i++) {
		MTL::FunctionConstant *prev = constants[i - 1];
		MTL::FunctionConstant *curr = constants[i];
		if (prev->index() > curr->index()) {
			is_sorted = false;
			break;
		}
	}

	if (!is_sorted) {
		struct Comparator {
			bool operator()(const MTL::FunctionConstant *p, const MTL::FunctionConstant *q) const {
				return p->index() < q->index();
			}
		};

		constants.sort_custom<Comparator>();
	}

	// Build a sorted list of specialization constants by constant_id.
	uint32_t *indexes = (uint32_t *)alloca(in_specialization_constants.size() * sizeof(uint32_t));
	for (uint32_t i = 0; i < in_specialization_constants.size(); i++) {
		indexes[i] = i;
	}
	std::sort(indexes, &indexes[in_specialization_constants.size()], [&](int a, int b) {
		return in_specialization_constants[a].constant_id < in_specialization_constants[b].constant_id;
	});

	NS::SharedPtr<MTL::FunctionConstantValues> constantValues = NS::TransferPtr(MTL::FunctionConstantValues::alloc()->init());

	// Merge the sorted constants from the function with the sorted user constants.
	NS::UInteger i = 0;
	uint32_t j = 0;
	while (i < constants.size() && j < in_specialization_constants.size()) {
		MTL::FunctionConstant *curr = (MTL::FunctionConstant *)constants[i];
		const PipelineSpecializationConstant &sc = in_specialization_constants[indexes[j]];
		if (curr->index() == sc.constant_id) {
			switch (curr->type()) {
				case MTL::DataTypeBool:
				case MTL::DataTypeFloat:
				case MTL::DataTypeInt:
				case MTL::DataTypeUInt: {
					constantValues->setConstantValue(&sc.int_value, curr->type(), sc.constant_id);
				} break;
				default:
					RETURN_VALUE_AFTER_ERROR_MSG(NS::TransferPtr(function), "Invalid specialization constant type");
			}
			i++;
			j++;
		} else if (curr->index() < sc.constant_id) {
			i++;
		} else {
			j++;
		}
	}

	// Handle R32UI_ALIGNMENT_CONSTANT_ID if present.
	if (i < constants.size()) {
		MTL::FunctionConstant *curr = constants[i];
		if (curr->index() == R32UI_ALIGNMENT_CONSTANT_ID) {
			uint32_t alignment = 16; // TODO(sgc): is this always correct?
			constantValues->setConstantValue(&alignment, curr->type(), curr->index());
			i++;
		}
	}

	NS::Error *err = nullptr;
	function->release();
	function = library->newFunction(in_name_arg, constantValues.get(), &err);
	RETURN_VALUE_IF_NULL_MSG(function, ERR_CANT_CREATE, String("specialized function failed: ") + (err ? err->localizedDescription()->utf8String() : "unknown error"));

	return NS::TransferPtr(function);
}

// RenderingDeviceDriver::PolygonCullMode == MTL::CullMode.
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::POLYGON_CULL_DISABLED, MTL::CullModeNone));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::POLYGON_CULL_FRONT, MTL::CullModeFront));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::POLYGON_CULL_BACK, MTL::CullModeBack));

// RenderingDeviceDriver::StencilOperation == MTL::StencilOperation.
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::STENCIL_OP_KEEP, MTL::StencilOperationKeep));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::STENCIL_OP_ZERO, MTL::StencilOperationZero));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::STENCIL_OP_REPLACE, MTL::StencilOperationReplace));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::STENCIL_OP_INCREMENT_AND_CLAMP, MTL::StencilOperationIncrementClamp));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::STENCIL_OP_DECREMENT_AND_CLAMP, MTL::StencilOperationDecrementClamp));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::STENCIL_OP_INVERT, MTL::StencilOperationInvert));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::STENCIL_OP_INCREMENT_AND_WRAP, MTL::StencilOperationIncrementWrap));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::STENCIL_OP_DECREMENT_AND_WRAP, MTL::StencilOperationDecrementWrap));

// RenderingDeviceDriver::BlendOperation == MTL::BlendOperation.
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::BLEND_OP_ADD, MTL::BlendOperationAdd));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::BLEND_OP_SUBTRACT, MTL::BlendOperationSubtract));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::BLEND_OP_REVERSE_SUBTRACT, MTL::BlendOperationReverseSubtract));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::BLEND_OP_MINIMUM, MTL::BlendOperationMin));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDeviceDriver::BLEND_OP_MAXIMUM, MTL::BlendOperationMax));

RenderingDeviceDriver::PipelineID RenderingDeviceDriverMetal::render_pipeline_create(
		ShaderID in_shader,
		VertexFormatID in_vertex_format,
		RenderPrimitive in_render_primitive,
		PipelineRasterizationState in_rasterization_state,
		PipelineMultisampleState in_multisample_state,
		PipelineDepthStencilState in_depth_stencil_state,
		PipelineColorBlendState in_blend_state,
		VectorView<int32_t> in_color_attachments,
		BitField<PipelineDynamicStateFlags> in_dynamic_state,
		RenderPassID in_render_pass,
		uint32_t in_render_subpass,
		VectorView<PipelineSpecializationConstant> in_specialization_constants) {
	MDRenderShader *shader = (MDRenderShader *)(in_shader.id);
	MTL::VertexDescriptor *vert_desc = reinterpret_cast<MTL::VertexDescriptor *>(in_vertex_format.id);
	MDRenderPass *pass = (MDRenderPass *)(in_render_pass.id);

	os_signpost_id_t reflect_id = os_signpost_id_make_with_pointer(LOG_INTERVALS, shader);
	os_signpost_interval_begin(LOG_INTERVALS, reflect_id, "render_pipeline_create", "shader_name=%{public}s", shader->name.get_data());
	DEFER([=]() {
		os_signpost_interval_end(LOG_INTERVALS, reflect_id, "render_pipeline_create");
	});

	os_signpost_event_emit(LOG_DRIVER, OS_SIGNPOST_ID_EXCLUSIVE, "create_pipeline");

	NS::SharedPtr<MTL::RenderPipelineDescriptor> desc = NS::TransferPtr(MTL::RenderPipelineDescriptor::alloc()->init());

	{
		const MDSubpass &subpass = pass->subpasses[in_render_subpass];
		for (uint32_t i = 0; i < subpass.color_references.size(); i++) {
			uint32_t attachment = subpass.color_references[i].attachment;
			if (attachment != AttachmentReference::UNUSED) {
				const MDAttachment &a = pass->attachments[attachment];
				desc->colorAttachments()->object(i)->setPixelFormat(a.format);
			}
		}

		if (subpass.depth_stencil_reference.attachment != AttachmentReference::UNUSED) {
			uint32_t attachment = subpass.depth_stencil_reference.attachment;
			const MDAttachment &a = pass->attachments[attachment];

			if (a.type & MDAttachmentType::Depth) {
				desc->setDepthAttachmentPixelFormat(a.format);
			}

			if (a.type & MDAttachmentType::Stencil) {
				desc->setStencilAttachmentPixelFormat(a.format);
			}
		}
	}

	desc->setVertexDescriptor(vert_desc);
	desc->setLabel(conv::to_nsstring(shader->name));

	if (shader->uses_argument_buffers) {
		// Set mutability of argument buffers.
		for (uint32_t i = 0; i < shader->sets.size(); i++) {
			const UniformSet &set = shader->sets[i];
			const MTL::Mutability mutability = set.dynamic_uniforms.is_empty() ? MTL::MutabilityImmutable : MTL::MutabilityMutable;
			desc->vertexBuffers()->object(i)->setMutability(mutability);
			desc->fragmentBuffers()->object(i)->setMutability(mutability);
		}
	}

	// Input assembly & tessellation.

	MDRenderPipeline *pipeline = new MDRenderPipeline();

	switch (in_render_primitive) {
		case RENDER_PRIMITIVE_POINTS:
			desc->setInputPrimitiveTopology(MTL::PrimitiveTopologyClassPoint);
			break;
		case RENDER_PRIMITIVE_LINES:
		case RENDER_PRIMITIVE_LINES_WITH_ADJACENCY:
		case RENDER_PRIMITIVE_LINESTRIPS_WITH_ADJACENCY:
		case RENDER_PRIMITIVE_LINESTRIPS:
			desc->setInputPrimitiveTopology(MTL::PrimitiveTopologyClassLine);
			break;
		case RENDER_PRIMITIVE_TRIANGLES:
		case RENDER_PRIMITIVE_TRIANGLE_STRIPS:
		case RENDER_PRIMITIVE_TRIANGLES_WITH_ADJACENCY:
		case RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_AJACENCY:
		case RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_RESTART_INDEX:
			desc->setInputPrimitiveTopology(MTL::PrimitiveTopologyClassTriangle);
			break;
		case RENDER_PRIMITIVE_TESSELATION_PATCH:
			desc->setMaxTessellationFactor(in_rasterization_state.patch_control_points);
			desc->setTessellationPartitionMode(MTL::TessellationPartitionModeInteger);
			RETURN_VALUE_AFTER_ERROR_MSG(PipelineID(), "tessellation not implemented");
			break;
		case RENDER_PRIMITIVE_MAX:
		default:
			desc->setInputPrimitiveTopology(MTL::PrimitiveTopologyClassUnspecified);
			break;
	}

	switch (in_render_primitive) {
		case RENDER_PRIMITIVE_POINTS:
			pipeline->raster_state.render_primitive = MTL::PrimitiveTypePoint;
			break;
		case RENDER_PRIMITIVE_LINES:
		case RENDER_PRIMITIVE_LINES_WITH_ADJACENCY:
			pipeline->raster_state.render_primitive = MTL::PrimitiveTypeLine;
			break;
		case RENDER_PRIMITIVE_LINESTRIPS:
		case RENDER_PRIMITIVE_LINESTRIPS_WITH_ADJACENCY:
			pipeline->raster_state.render_primitive = MTL::PrimitiveTypeLineStrip;
			break;
		case RENDER_PRIMITIVE_TRIANGLES:
		case RENDER_PRIMITIVE_TRIANGLES_WITH_ADJACENCY:
			pipeline->raster_state.render_primitive = MTL::PrimitiveTypeTriangle;
			break;
		case RENDER_PRIMITIVE_TRIANGLE_STRIPS:
		case RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_AJACENCY:
		case RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_RESTART_INDEX:
			pipeline->raster_state.render_primitive = MTL::PrimitiveTypeTriangleStrip;
			break;
		default:
			break;
	}

	// Rasterization.
	desc->setRasterizationEnabled(!in_rasterization_state.discard_primitives);
	pipeline->raster_state.clip_mode = in_rasterization_state.enable_depth_clamp ? MTL::DepthClipModeClamp : MTL::DepthClipModeClip;
	pipeline->raster_state.fill_mode = in_rasterization_state.wireframe ? MTL::TriangleFillModeLines : MTL::TriangleFillModeFill;

	static const MTL::CullMode CULL_MODE[3] = {
		MTL::CullModeNone,
		MTL::CullModeFront,
		MTL::CullModeBack,
	};
	pipeline->raster_state.cull_mode = CULL_MODE[in_rasterization_state.cull_mode];
	pipeline->raster_state.winding = (in_rasterization_state.front_face == POLYGON_FRONT_FACE_CLOCKWISE) ? MTL::WindingClockwise : MTL::WindingCounterClockwise;
	pipeline->raster_state.depth_bias.enabled = in_rasterization_state.depth_bias_enabled;
	pipeline->raster_state.depth_bias.depth_bias = in_rasterization_state.depth_bias_constant_factor;
	pipeline->raster_state.depth_bias.slope_scale = in_rasterization_state.depth_bias_slope_factor;
	pipeline->raster_state.depth_bias.clamp = in_rasterization_state.depth_bias_clamp;
	// In Metal there is no line width.
	if (!Math::is_equal_approx(in_rasterization_state.line_width, 1.0f)) {
		PRINT_WARNING("unsupported: line width");
	}

	// Multisample.
	if (in_multisample_state.enable_sample_shading) {
		PRINT_WARNING("unsupported: multi-sample shading");
	}

	if (in_multisample_state.sample_count > TEXTURE_SAMPLES_1) {
		pipeline->sample_count = (*device_properties).find_nearest_supported_sample_count(in_multisample_state.sample_count);
	}
	desc->setRasterSampleCount(static_cast<NS::UInteger>(pipeline->sample_count));
	desc->setAlphaToCoverageEnabled(in_multisample_state.enable_alpha_to_coverage);
	desc->setAlphaToOneEnabled(in_multisample_state.enable_alpha_to_one);

	// Depth buffer.
	bool depth_enabled = in_depth_stencil_state.enable_depth_test && desc->depthAttachmentPixelFormat() != MTL::PixelFormatInvalid;
	bool stencil_enabled = in_depth_stencil_state.enable_stencil && desc->stencilAttachmentPixelFormat() != MTL::PixelFormatInvalid;

	if (depth_enabled || stencil_enabled) {
		NS::SharedPtr<MTL::DepthStencilDescriptor> ds_desc = NS::TransferPtr(MTL::DepthStencilDescriptor::alloc()->init());

		pipeline->raster_state.depth_test.enabled = depth_enabled;
		ds_desc->setDepthWriteEnabled(in_depth_stencil_state.enable_depth_write);
		ds_desc->setDepthCompareFunction(COMPARE_OPERATORS[in_depth_stencil_state.depth_compare_operator]);
		if (in_depth_stencil_state.enable_depth_range) {
			PRINT_WARNING("unsupported: depth range");
		}

		if (stencil_enabled) {
			pipeline->raster_state.stencil.enabled = true;
			pipeline->raster_state.stencil.front_reference = in_depth_stencil_state.front_op.reference;
			pipeline->raster_state.stencil.back_reference = in_depth_stencil_state.back_op.reference;

			{
				// Front.
				NS::SharedPtr<MTL::StencilDescriptor> sd = NS::TransferPtr(MTL::StencilDescriptor::alloc()->init());
				sd->setStencilFailureOperation(STENCIL_OPERATIONS[in_depth_stencil_state.front_op.fail]);
				sd->setDepthStencilPassOperation(STENCIL_OPERATIONS[in_depth_stencil_state.front_op.pass]);
				sd->setDepthFailureOperation(STENCIL_OPERATIONS[in_depth_stencil_state.front_op.depth_fail]);
				sd->setStencilCompareFunction(COMPARE_OPERATORS[in_depth_stencil_state.front_op.compare]);
				sd->setReadMask(in_depth_stencil_state.front_op.compare_mask);
				sd->setWriteMask(in_depth_stencil_state.front_op.write_mask);
				ds_desc->setFrontFaceStencil(sd.get());
			}
			{
				// Back.
				NS::SharedPtr<MTL::StencilDescriptor> sd = NS::TransferPtr(MTL::StencilDescriptor::alloc()->init());
				sd->setStencilFailureOperation(STENCIL_OPERATIONS[in_depth_stencil_state.back_op.fail]);
				sd->setDepthStencilPassOperation(STENCIL_OPERATIONS[in_depth_stencil_state.back_op.pass]);
				sd->setDepthFailureOperation(STENCIL_OPERATIONS[in_depth_stencil_state.back_op.depth_fail]);
				sd->setStencilCompareFunction(COMPARE_OPERATORS[in_depth_stencil_state.back_op.compare]);
				sd->setReadMask(in_depth_stencil_state.back_op.compare_mask);
				sd->setWriteMask(in_depth_stencil_state.back_op.write_mask);
				ds_desc->setBackFaceStencil(sd.get());
			}
		}

		pipeline->depth_stencil = NS::TransferPtr(device->newDepthStencilState(ds_desc.get()));
		RETURN_VALUE_IF_MSG(!pipeline->depth_stencil, PipelineID(), "Failed to create depth stencil state");
	} else {
		// TODO(sgc): FB13671991 raised as Apple docs state calling setDepthStencilState:nil is valid, but currently generates an exception
		pipeline->depth_stencil = NS::RetainPtr(get_resource_cache().get_depth_stencil_state(false, false));
	}
	pipeline->raster_state.depth_stencil = pipeline->depth_stencil.get();

	// Blend state.
	{
		for (uint32_t i = 0; i < in_color_attachments.size(); i++) {
			if (in_color_attachments[i] == ATTACHMENT_UNUSED) {
				continue;
			}

			const PipelineColorBlendState::Attachment &bs = in_blend_state.attachments[i];

			MTL::RenderPipelineColorAttachmentDescriptor *ca_desc = desc->colorAttachments()->object(in_color_attachments[i]);
			ca_desc->setBlendingEnabled(bs.enable_blend);

			ca_desc->setSourceRGBBlendFactor(BLEND_FACTORS[bs.src_color_blend_factor]);
			ca_desc->setDestinationRGBBlendFactor(BLEND_FACTORS[bs.dst_color_blend_factor]);
			ca_desc->setRgbBlendOperation(BLEND_OPERATIONS[bs.color_blend_op]);

			ca_desc->setSourceAlphaBlendFactor(BLEND_FACTORS[bs.src_alpha_blend_factor]);
			ca_desc->setDestinationAlphaBlendFactor(BLEND_FACTORS[bs.dst_alpha_blend_factor]);
			ca_desc->setAlphaBlendOperation(BLEND_OPERATIONS[bs.alpha_blend_op]);

			MTL::ColorWriteMask writeMask = MTL::ColorWriteMaskNone;
			if (bs.write_r) {
				writeMask |= MTL::ColorWriteMaskRed;
			}
			if (bs.write_g) {
				writeMask |= MTL::ColorWriteMaskGreen;
			}
			if (bs.write_b) {
				writeMask |= MTL::ColorWriteMaskBlue;
			}
			if (bs.write_a) {
				writeMask |= MTL::ColorWriteMaskAlpha;
			}
			ca_desc->setWriteMask(writeMask);
		}

		pipeline->raster_state.blend.r = in_blend_state.blend_constant.r;
		pipeline->raster_state.blend.g = in_blend_state.blend_constant.g;
		pipeline->raster_state.blend.b = in_blend_state.blend_constant.b;
		pipeline->raster_state.blend.a = in_blend_state.blend_constant.a;
	}

	// Dynamic state.

	if (in_dynamic_state.has_flag(DYNAMIC_STATE_DEPTH_BIAS)) {
		pipeline->raster_state.depth_bias.enabled = true;
	}

	if (in_dynamic_state.has_flag(DYNAMIC_STATE_BLEND_CONSTANTS)) {
		pipeline->raster_state.blend.enabled = true;
	}

	if (in_dynamic_state.has_flag(DYNAMIC_STATE_DEPTH_BOUNDS)) {
		// TODO(sgc): ??
	}

	if (in_dynamic_state.has_flag(DYNAMIC_STATE_STENCIL_COMPARE_MASK)) {
		// TODO(sgc): ??
	}

	if (in_dynamic_state.has_flag(DYNAMIC_STATE_STENCIL_WRITE_MASK)) {
		// TODO(sgc): ??
	}

	if (in_dynamic_state.has_flag(DYNAMIC_STATE_STENCIL_REFERENCE)) {
		pipeline->raster_state.stencil.enabled = true;
	}

	if (shader->vert) {
		Result<NS::SharedPtr<MTL::Function>> function_or_err = _create_function(shader->vert.get(), MTLSTR("main0"), in_specialization_constants);
		RETURN_VALUE_IF(std::holds_alternative<Error>(function_or_err), PipelineID());
		desc->setVertexFunction(std::get<NS::SharedPtr<MTL::Function>>(function_or_err).get());
	}

	if (shader->frag) {
		Result<NS::SharedPtr<MTL::Function>> function_or_err = _create_function(shader->frag.get(), MTLSTR("main0"), in_specialization_constants);
		RETURN_VALUE_IF(std::holds_alternative<Error>(function_or_err), PipelineID());
		desc->setFragmentFunction(std::get<NS::SharedPtr<MTL::Function>>(function_or_err).get());
	}

	MTL::PipelineOption options = MTL::PipelineOptionNone;
	MTL::BinaryArchive *arc = archive.get();
	if (arc) {
		NS::SharedPtr<NS::Array> archives = NS::TransferPtr(NS::Array::array(reinterpret_cast<NS::Object *const *>(&arc), 1)->retain());
		desc->setBinaryArchives(archives.get());
		if (archive_fail_on_miss) {
			options |= MTL::PipelineOptionFailOnBinaryArchiveMiss;
		}
	}

	NS::Error *error = nullptr;
	pipeline->state = NS::TransferPtr(device->newRenderPipelineState(desc.get(), options, nullptr, &error));
	pipeline->shader = shader;

	RETURN_VALUE_IF_MSG(error != nullptr, PipelineID(), String("error creating pipeline: ") + error->localizedDescription()->utf8String());
	RETURN_VALUE_IF_MSG(!pipeline->state, PipelineID(), "Failed to create render pipeline state");

	if (arc) {
		if (arc->addRenderPipelineFunctions(desc.get(), &error)) {
			archive_count += 1;
		} else {
			print_error(error->localizedDescription()->utf8String());
		}
	}

	return PipelineID(pipeline);
}

#pragma mark - Compute

// ----- COMMANDS -----

void RenderingDeviceDriverMetal::command_begin_compute_pass(CommandBufferID in_cmd_buffer) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->compute_begin_pass();
}

void RenderingDeviceDriverMetal::command_end_compute_pass(CommandBufferID in_cmd_buffer) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->compute_end_pass();
}

void RenderingDeviceDriverMetal::command_bind_compute_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->bind_pipeline(in_pipeline);
}

void RenderingDeviceDriverMetal::command_bind_compute_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->compute_bind_uniform_sets(in_uniform_sets, in_shader, in_first_set_index, in_set_count, in_dynamic_offsets);
}

void RenderingDeviceDriverMetal::command_compute_dispatch(CommandBufferID in_cmd_buffer, uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->compute_dispatch(in_x_groups, in_y_groups, in_z_groups);
}

void RenderingDeviceDriverMetal::command_compute_dispatch_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->compute_dispatch_indirect(in_indirect_buffer, in_offset_arg);
}

// ----- PIPELINE -----

RenderingDeviceDriver::PipelineID RenderingDeviceDriverMetal::compute_pipeline_create(ShaderID in_shader, VectorView<PipelineSpecializationConstant> in_specialization_constants) {
	MDComputeShader *shader = (MDComputeShader *)(in_shader.id);

	os_signpost_id_t reflect_id = os_signpost_id_make_with_pointer(LOG_INTERVALS, shader);
	os_signpost_interval_begin(LOG_INTERVALS, reflect_id, "compute_pipeline_create", "shader_name=%{public}s", shader->name.get_data());
	DEFER([=]() {
		os_signpost_interval_end(LOG_INTERVALS, reflect_id, "compute_pipeline_create");
	});

	os_signpost_event_emit(LOG_DRIVER, OS_SIGNPOST_ID_EXCLUSIVE, "create_pipeline");

	Result<NS::SharedPtr<MTL::Function>> function_or_err = _create_function(shader->kernel.get(), MTLSTR("main0"), in_specialization_constants);
	RETURN_VALUE_IF(std::holds_alternative<Error>(function_or_err), PipelineID());
	NS::SharedPtr<MTL::Function> function = std::get<NS::SharedPtr<MTL::Function>>(function_or_err);

	NS::SharedPtr<MTL::ComputePipelineDescriptor> desc = NS::TransferPtr(MTL::ComputePipelineDescriptor::alloc()->init());
	desc->setComputeFunction(function.get());
	desc->setLabel(conv::to_nsstring(shader->name));

	if (shader->uses_argument_buffers) {
		// Set mutability of argument buffers.
		for (uint32_t i = 0; i < shader->sets.size(); i++) {
			const UniformSet &set = shader->sets[i];
			const MTL::Mutability mutability = set.dynamic_uniforms.is_empty() ? MTL::MutabilityImmutable : MTL::MutabilityMutable;
			desc->buffers()->object(i)->setMutability(mutability);
		}
	}

	MTL::PipelineOption options = MTL::PipelineOptionNone;
	MTL::BinaryArchive *arc = archive.get();
	if (arc) {
		NS::SharedPtr<NS::Array> archives = NS::TransferPtr(NS::Array::array(reinterpret_cast<NS::Object *const *>(&arc), 1)->retain());
		desc->setBinaryArchives(archives.get());
		if (archive_fail_on_miss) {
			options |= MTL::PipelineOptionFailOnBinaryArchiveMiss;
		}
	}

	NS::Error *error = nullptr;
	NS::SharedPtr<MTL::ComputePipelineState> state = NS::TransferPtr(device->newComputePipelineState(desc.get(), options, nullptr, &error));
	RETURN_VALUE_IF_MSG(error != nullptr, PipelineID(), String("error creating pipeline: ") + error->localizedDescription()->utf8String());
	RETURN_VALUE_IF_MSG(!state, PipelineID(), "Failed to create compute pipeline state");

	MDComputePipeline *pipeline = new MDComputePipeline(state);
	pipeline->compute_state.local = shader->local;
	pipeline->shader = shader;

	if (arc) {
		if (arc->addComputePipelineFunctions(desc.get(), &error)) {
			archive_count += 1;
		} else {
			print_error(error->localizedDescription()->utf8String());
		}
	}

	return PipelineID(pipeline);
}

#pragma mark - Raytracing

// ----- ACCELERATION STRUCTURE -----

RenderingDeviceDriver::AccelerationStructureID RenderingDeviceDriverMetal::blas_create(VectorView<AccelerationStructureGeometry> in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg) {
	RETURN_VALUE_AFTER_ERROR_MSG(AccelerationStructureID(), "Ray tracing is not currently supported by the Metal driver.");
}

RenderingDeviceDriver::AccelerationStructureID RenderingDeviceDriverMetal::tlas_create(uint32_t in_max_instance_count, BitField<AccelerationStructureFlagBits> in_flags_arg) {
	RETURN_VALUE_AFTER_ERROR_MSG(AccelerationStructureID(), "Ray tracing is not currently supported by the Metal driver.");
}

void RenderingDeviceDriverMetal::acceleration_structure_instance_write(uint8_t *out_driver_instance, const AccelerationStructureInstance &in_instance) {
	RETURN_AFTER_ERROR_MSG("Ray tracing is not currently supported by the Metal driver.");
}

void RenderingDeviceDriverMetal::acceleration_structure_free(RenderingDeviceDriver::AccelerationStructureID in_acceleration_structure) {
	RETURN_AFTER_ERROR_MSG("Ray tracing is not currently supported by the Metal driver.");
}

uint32_t RenderingDeviceDriverMetal::acceleration_structure_get_scratch_size_bytes(AccelerationStructureID in_acceleration_structure) {
	RETURN_VALUE_AFTER_ERROR_MSG(0, "Ray tracing is not currently supported by the Metal driver.");
}

// ----- PIPELINE -----

RenderingDeviceDriver::RaytracingPipelineID RenderingDeviceDriverMetal::raytracing_pipeline_create(VectorView<PipelineShader> in_shaders, VectorView<uint32_t> in_raygen_shader_indices, VectorView<uint32_t> in_miss_shader_indices, VectorView<HitGroup> in_hit_groups, uint32_t in_max_trace_recursion_depth, ShaderID in_layout_defining_shader) {
	RETURN_VALUE_AFTER_ERROR_MSG(RaytracingPipelineID(), "Ray tracing is not currently supported by the Metal driver.");
}

void RenderingDeviceDriverMetal::raytracing_pipeline_free(RenderingDeviceDriver::RaytracingPipelineID in_pipeline) {
	RETURN_AFTER_ERROR_MSG("Ray tracing is not currently supported by the Metal driver.");
}

bool RenderingDeviceDriverMetal::raytracing_pipeline_get_shader_group_handles(RaytracingPipelineID in_pipeline, uint32_t in_group_index_offset, VectorView<uint32_t> in_group_indices, uint8_t *out_data_arg, uint32_t in_data_stride_bytes) {
	RETURN_VALUE_AFTER_ERROR_MSG(false, "Ray tracing is not currently supported by the Metal driver.");
}

// ----- COMMANDS -----

void RenderingDeviceDriverMetal::command_build_blas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer) {
	RETURN_AFTER_ERROR_MSG("Ray tracing is not currently supported by the Metal driver.");
}

void RenderingDeviceDriverMetal::command_build_tlas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer, BufferID in_instance_buffer, uint32_t in_instance_offset, uint32_t in_instance_count) {
	RETURN_AFTER_ERROR_MSG("Ray tracing is not currently supported by the Metal driver.");
}

void RenderingDeviceDriverMetal::command_bind_raytracing_pipeline(CommandBufferID in_cmd_buffer, RaytracingPipelineID in_pipeline) {
	RETURN_AFTER_ERROR_MSG("Ray tracing is not currently supported by the Metal driver.");
}

void RenderingDeviceDriverMetal::command_bind_raytracing_uniform_set(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) {
	RETURN_AFTER_ERROR_MSG("Ray tracing is not currently supported by the Metal driver.");
}

void RenderingDeviceDriverMetal::command_trace_rays(CommandBufferID in_cmd_buffer, const ShaderBindingTable &in_raygen_sbt, const ShaderBindingTable &in_miss_sbt, const ShaderBindingTable &in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth) {
	RETURN_AFTER_ERROR_MSG("Ray tracing is not currently supported by the Metal driver.");
}

#pragma mark - Queries

// ----- TIMESTAMP -----

RenderingDeviceDriver::QueryPoolID RenderingDeviceDriverMetal::timestamp_query_pool_create(uint32_t in_query_count) {
	return QueryPoolID(1);
}

void RenderingDeviceDriverMetal::timestamp_query_pool_free(QueryPoolID in_pool_id) {
}

void RenderingDeviceDriverMetal::timestamp_query_pool_get_results(QueryPoolID in_pool_id, uint32_t in_query_count, uint64_t *out_results) {
	// Metal doesn't support timestamp queries, so we just clear the buffer.
	bzero(out_results, in_query_count * sizeof(uint64_t));
}

uint64_t RenderingDeviceDriverMetal::timestamp_query_result_to_time(uint64_t in_result) {
	return in_result;
}

void RenderingDeviceDriverMetal::command_timestamp_query_pool_reset(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_query_count) {
}

void RenderingDeviceDriverMetal::command_timestamp_write(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_index) {
}

#pragma mark - Labels

void RenderingDeviceDriverMetal::command_begin_label(CommandBufferID in_cmd_buffer, const char *in_label_name, const Color &in_color) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->begin_label(in_label_name, in_color);
}

void RenderingDeviceDriverMetal::command_end_label(CommandBufferID in_cmd_buffer) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	cb->end_label();
}

void RenderingDeviceDriverMetal::command_group_end(CommandBufferID in_cmd_buffer) {
	MDCommandBufferBase *cb = (MDCommandBufferBase *)(in_cmd_buffer.id);
	// Closing the encoder here is what guarantees no encoder straddles a level
	// boundary, which is what makes per-encoder fences sufficient.
	cb->end();
	cb->advance_sync_level();
}

#pragma mark - Debug

void RenderingDeviceDriverMetal::command_insert_breadcrumb(CommandBufferID in_cmd_buffer, uint32_t in_data_arg) {
	// TODO: Implement.
}

#pragma mark - Submission

void RenderingDeviceDriverMetal::begin_segment(uint32_t in_frame_index, uint32_t in_frames_drawn) {
	_frame_index = in_frame_index;
	_frames_drawn = in_frames_drawn;
}

void RenderingDeviceDriverMetal::end_segment() {
	MutexLock lock(copy_queue_mutex);
	_copy_queue_flush();
}

#pragma mark - Misc

void RenderingDeviceDriverMetal::set_object_name(ObjectType in_type_arg, ID in_driver_id, const String &in_name_arg) {
	NS::String *label = conv::to_nsstring(in_name_arg);

	switch (in_type_arg) {
		case OBJECT_TYPE_TEXTURE: {
			TextureInfo *tex_info = (TextureInfo *)in_driver_id.id;
			if (!tex_info->rasterization_rate_map) {
				tex_info->texture.get()->setLabel(label);
			}
		} break;
		case OBJECT_TYPE_SAMPLER: {
			// Can't set label after creation.
		} break;
		case OBJECT_TYPE_BUFFER: {
			const BufferInfo *buf_info = (const BufferInfo *)in_driver_id.id;
			buf_info->buffer.get()->setLabel(label);
		} break;
		case OBJECT_TYPE_SHADER: {
			MDShader *shader = (MDShader *)(in_driver_id.id);
			if (MDRenderShader *rs = dynamic_cast<MDRenderShader *>(shader); rs != nullptr) {
				rs->vert->set_label(label);
				rs->frag->set_label(label);
			} else if (MDComputeShader *cs = dynamic_cast<MDComputeShader *>(shader); cs != nullptr) {
				cs->kernel->set_label(label);
			} else {
				ASSERT_IN_DEV_BUILD(false);
			}
		} break;
		case OBJECT_TYPE_UNIFORM_SET: {
			MDUniformSet *set = (MDUniformSet *)(in_driver_id.id);
			set->arg_buffer.buffer->setLabel(label);
		} break;
		case OBJECT_TYPE_PIPELINE: {
			// Can't set label after creation.
		} break;
		default: {
			ASSERT_IN_DEV_BUILD(false);
		}
	}
}

uint64_t RenderingDeviceDriverMetal::get_resource_native_handle(DriverResource in_type_arg, ID in_driver_id) {
	switch (in_type_arg) {
		case DRIVER_RESOURCE_LOGICAL_DEVICE: {
			return (uint64_t)(uintptr_t)device;
		}
		case DRIVER_RESOURCE_PHYSICAL_DEVICE: {
			return 0;
		}
		case DRIVER_RESOURCE_TOPMOST_OBJECT: {
			return 0;
		}
		case DRIVER_RESOURCE_COMMAND_QUEUE: {
			return (uint64_t)(uintptr_t)get_command_queue();
		}
		case DRIVER_RESOURCE_QUEUE_FAMILY: {
			return 0;
		}
		case DRIVER_RESOURCE_TEXTURE: {
			if (in_driver_id.id == 0) {
				return 0;
			}
			TextureInfo *tex_info = (TextureInfo *)in_driver_id.id;
			return (uint64_t)(uintptr_t)tex_info->texture.get();
		}
		case DRIVER_RESOURCE_TEXTURE_VIEW: {
			if (in_driver_id.id == 0) {
				return 0;
			}
			TextureInfo *tex_info = (TextureInfo *)in_driver_id.id;
			return (uint64_t)(uintptr_t)tex_info->texture.get();
		}
		case DRIVER_RESOURCE_TEXTURE_DATA_FORMAT: {
			return 0;
		}
		case DRIVER_RESOURCE_SAMPLER: {
			return in_driver_id.id;
		}
		case DRIVER_RESOURCE_UNIFORM_SET: {
			return 0;
		}
		case DRIVER_RESOURCE_BUFFER: {
			if (in_driver_id.id == 0) {
				return 0;
			}
			const BufferInfo *buf_info = (const BufferInfo *)in_driver_id.id;
			return (uint64_t)(uintptr_t)buf_info->buffer.get();
		}
		case DRIVER_RESOURCE_COMPUTE_PIPELINE: {
			MDComputePipeline *pipeline = (MDComputePipeline *)(in_driver_id.id);
			return (uint64_t)(uintptr_t)pipeline->state.get();
		}
		case DRIVER_RESOURCE_RENDER_PIPELINE: {
			MDRenderPipeline *pipeline = (MDRenderPipeline *)(in_driver_id.id);
			return (uint64_t)(uintptr_t)pipeline->state.get();
		}
		default: {
			return 0;
		}
	}
}

void RenderingDeviceDriverMetal::_copy_queue_copy_to_buffer(Span<uint8_t> in_src_data, MTL::Buffer *in_dst_buffer, uint64_t in_dst_offset) {
	MutexLock lock(copy_queue_mutex);
	if (_copy_queue_buffer_available() < in_src_data.size()) {
		_copy_queue_flush();
	}

	MTL::BlitCommandEncoder *blit_encoder = _copy_queue_blit_encoder();

	memcpy(_copy_queue_buffer_ptr(), in_src_data.ptr(), in_src_data.size());

	blit_encoder->copyFromBuffer(copy_queue_buffer.buffer.get(), copy_queue_buffer_offset, in_dst_buffer, in_dst_offset, in_src_data.size());

	_copy_queue_buffer_consume(in_src_data.size());
}

void RenderingDeviceDriverMetal::_copy_queue_flush() {
	if (!copy_queue_blit_encoder) {
		return;
	}

	copy_queue_blit_encoder.get()->endEncoding();
	copy_queue_blit_encoder.reset();
	copy_queue_command_buffer.get()->commit();
	copy_queue_command_buffer.get()->waitUntilCompleted();
	copy_queue_command_buffer.reset();
	copy_queue_buffer_offset = 0;
}

Error RenderingDeviceDriverMetal::_copy_queue_initialize() {
	ASSERT_IN_DEV_BUILD(!copy_queue);

	copy_queue = NS::TransferPtr(device->newCommandQueue());
	copy_queue.get()->setLabel(MTLSTR("Copy Command Queue"));
	RETURN_VALUE_IF(!copy_queue, ERR_CANT_CREATE);

	// Reserve 64 KiB for copy commands. If the buffer fills, it will be flushed automatically.
	copy_queue_buffer = allocator->new_buffer(64 * 1024, MTL::ResourceStorageModeShared | MTL::ResourceHazardTrackingModeUntracked);
	copy_queue_buffer.buffer.get()->setLabel(MTLSTR("Copy Command Scratch Buffer"));

	return OK;
}

uint64_t RenderingDeviceDriverMetal::get_total_memory_used() {
	return device->currentAllocatedSize();
}

uint64_t RenderingDeviceDriverMetal::get_lazily_memory_used() {
	return 0; // TODO: Track this (grep for memoryless in Orblit's Metal backend).
}

uint64_t RenderingDeviceDriverMetal::limit_get(Limit in_limit) {
	const MetalDeviceProperties &props = (*device_properties);
	const MetalLimits &limits = props.limits;
	uint64_t safe_unbounded = ((uint64_t)1 << 30);
#if defined(DEV_ENABLED)
#define UNKNOWN(NAME) \
	case NAME: \
		PRINT_WARNING_ONCE("Returning maximum value for unknown limit " #NAME "."); \
		return safe_unbounded;
#else
#define UNKNOWN(NAME) \
	case NAME: \
		return safe_unbounded
#endif

	// clang-format off
	switch (in_limit) {
		case LIMIT_MAX_BOUND_UNIFORM_SETS:
			return limits.maxBoundDescriptorSets;
		case LIMIT_MAX_FRAMEBUFFER_COLOR_ATTACHMENTS:
			return limits.maxColorAttachments;
		case LIMIT_MAX_TEXTURES_PER_UNIFORM_SET:
			return limits.maxTexturesPerArgumentBuffer;
		case LIMIT_MAX_SAMPLERS_PER_UNIFORM_SET:
			return limits.maxSamplersPerArgumentBuffer;
		case LIMIT_MAX_STORAGE_BUFFERS_PER_UNIFORM_SET:
			return limits.maxBuffersPerArgumentBuffer;
		case LIMIT_MAX_STORAGE_IMAGES_PER_UNIFORM_SET:
			return limits.maxTexturesPerArgumentBuffer;
		case LIMIT_MAX_UNIFORM_BUFFERS_PER_UNIFORM_SET:
			return limits.maxBuffersPerArgumentBuffer;
		case LIMIT_MAX_DRAW_INDEXED_INDEX:
			return limits.maxDrawIndexedIndexValue;
		case LIMIT_MAX_FRAMEBUFFER_HEIGHT:
			return limits.maxFramebufferHeight;
		case LIMIT_MAX_FRAMEBUFFER_WIDTH:
			return limits.maxFramebufferWidth;
		case LIMIT_MAX_TEXTURE_ARRAY_LAYERS:
			return limits.maxImageArrayLayers;
		case LIMIT_MAX_TEXTURE_SIZE_1D:
			return limits.maxImageDimension1D;
		case LIMIT_MAX_TEXTURE_SIZE_2D:
			return limits.maxImageDimension2D;
		case LIMIT_MAX_TEXTURE_SIZE_3D:
			return limits.maxImageDimension3D;
		case LIMIT_MAX_TEXTURE_SIZE_CUBE:
			return limits.maxImageDimensionCube;
		case LIMIT_MAX_TEXTURES_PER_SHADER_STAGE:
			return limits.maxTexturesPerArgumentBuffer;
		case LIMIT_MAX_SAMPLERS_PER_SHADER_STAGE:
			return limits.maxSamplersPerArgumentBuffer;
		case LIMIT_MAX_STORAGE_BUFFERS_PER_SHADER_STAGE:
			return limits.maxBuffersPerArgumentBuffer;
		case LIMIT_MAX_STORAGE_IMAGES_PER_SHADER_STAGE:
			return limits.maxTexturesPerArgumentBuffer;
		case LIMIT_MAX_UNIFORM_BUFFERS_PER_SHADER_STAGE:
			return limits.maxBuffersPerArgumentBuffer;
		case LIMIT_MAX_PUSH_CONSTANT_SIZE:
			return limits.maxBufferLength;
		case LIMIT_MAX_UNIFORM_BUFFER_SIZE:
			return limits.maxBufferLength;
		case LIMIT_MAX_VERTEX_INPUT_ATTRIBUTE_OFFSET:
			return limits.maxVertexDescriptorLayoutStride;
		case LIMIT_MAX_VERTEX_INPUT_ATTRIBUTES:
			return limits.maxVertexInputAttributes;
		case LIMIT_MAX_VERTEX_INPUT_BINDINGS:
			return limits.maxVertexInputBindings;
		case LIMIT_MAX_VERTEX_INPUT_BINDING_STRIDE:
			return limits.maxVertexInputBindingStride;
		case LIMIT_MIN_UNIFORM_BUFFER_OFFSET_ALIGNMENT:
			return limits.minUniformBufferOffsetAlignment;
		case LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_X:
			return limits.maxComputeWorkGroupCount.width;
		case LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Y:
			return limits.maxComputeWorkGroupCount.height;
		case LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Z:
			return limits.maxComputeWorkGroupCount.depth;
		case LIMIT_MAX_COMPUTE_WORKGROUP_INVOCATIONS:
			return std::max({ limits.maxThreadsPerThreadGroup.width, limits.maxThreadsPerThreadGroup.height, limits.maxThreadsPerThreadGroup.depth });
		case LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_X:
			return limits.maxThreadsPerThreadGroup.width;
		case LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_Y:
			return limits.maxThreadsPerThreadGroup.height;
		case LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_Z:
			return limits.maxThreadsPerThreadGroup.depth;
		case LIMIT_MAX_COMPUTE_SHARED_MEMORY_SIZE:
			return limits.maxThreadGroupMemoryAllocation;
		case LIMIT_MAX_VIEWPORT_DIMENSIONS_X:
			return limits.maxViewportDimensionX;
		case LIMIT_MAX_VIEWPORT_DIMENSIONS_Y:
			return limits.maxViewportDimensionY;
		case LIMIT_SUBGROUP_SIZE:
			// MoltenVK sets the subgroupSize to the same as the maxSubgroupSize.
			return limits.maxSubgroupSize;
		case LIMIT_SUBGROUP_MIN_SIZE:
			return limits.minSubgroupSize;
		case LIMIT_SUBGROUP_MAX_SIZE:
			return limits.maxSubgroupSize;
		case LIMIT_SUBGROUP_IN_SHADERS:
			return (uint64_t)limits.subgroupSupportedShaderStages;
		case LIMIT_SUBGROUP_OPERATIONS:
			return (uint64_t)limits.subgroupSupportedOperations;
		case LIMIT_METALFX_TEMPORAL_SCALER_MIN_SCALE:
			return (uint64_t)((1.0 / limits.temporalScalerInputContentMaxScale) * 1000'000);
		case LIMIT_METALFX_TEMPORAL_SCALER_MAX_SCALE:
			return (uint64_t)((1.0 / limits.temporalScalerInputContentMinScale) * 1000'000);
		case LIMIT_MAX_SHADER_VARYINGS:
			return limits.maxShaderVaryings;
		default: {
#ifdef DEV_ENABLED
			PRINT_WARNING("Returning maximum value for unknown limit " + itos(in_limit) + ".");
#endif
			return safe_unbounded;
		}
	}
	// clang-format on
	return 0;
}

uint64_t RenderingDeviceDriverMetal::api_trait_get(ApiTrait in_trait) {
	switch (in_trait) {
		case API_TRAIT_HONORS_PIPELINE_BARRIERS:
			return sync_mode == Barriers;
		case API_TRAIT_BUFFER_CLEARS_WITH_COPY_ENGINE:
			return true;
		case API_TRAIT_TEXTURE_CLEARS_WITH_COPY_ENGINE:
			return false;
		case API_TRAIT_TEXTURES_REQUIRE_LAYOUT_TRANSITIONS:
			return false;
		default:
			return RenderingDeviceDriver::api_trait_get(in_trait);
	}
}

bool RenderingDeviceDriverMetal::has_feature(Features in_feature) {
	switch (in_feature) {
		case SUPPORTS_HALF_FLOAT:
			return true;
		case SUPPORTS_FRAGMENT_SHADER_WITH_ONLY_SIDE_EFFECTS:
			return true;
		case SUPPORTS_BUFFER_DEVICE_ADDRESS:
			return device_properties->features.supports_gpu_address;
		case SUPPORTS_METALFX_SPATIAL:
			return device_properties->features.metal_fx_spatial;
		case SUPPORTS_METALFX_TEMPORAL:
			return device_properties->features.metal_fx_temporal;
		case SUPPORTS_HDR_OUTPUT:
			return true;
		case SUPPORTS_IMAGE_ATOMIC_32_BIT:
			return device_properties->features.supports_native_image_atomics;
		case SUPPORTS_VULKAN_MEMORY_MODEL:
			return true;
		case SUPPORTS_POINT_SIZE:
			return true;
		case SUPPORTS_FRAMEBUFFER_DEPTH_RESOLVE:
			return device_properties->features.supports_msaa_depth_resolve;
		case SUPPORTS_RASTERIZATION_RATE_MAP: {
			bool is_supported = device->supportsRasterizationRateMap(1);
#if defined(VISIONOS_ENABLED)
			// We need to support 2 layers on visionOS. Using more than 2 layers shouldn't be needed.
			is_supported &= device->supportsRasterizationRateMap(2);
#endif
			return is_supported;
		}
		case SUPPORTS_GPU_MAPPABLE_BUFFER:
			return true;
		default:
			return false;
	}
}

const RenderingDeviceDriver::MultiviewCapabilities &RenderingDeviceDriverMetal::get_multiview_capabilities() {
	return multiview_capabilities;
}

const RenderingDeviceDriver::FragmentShadingRateCapabilities &RenderingDeviceDriverMetal::get_fragment_shading_rate_capabilities() {
	return fsr_capabilities;
}

const RenderingDeviceDriver::FragmentDensityMapCapabilities &RenderingDeviceDriverMetal::get_fragment_density_map_capabilities() {
	return fdm_capabilities;
}

String RenderingDeviceDriverMetal::get_api_version() const {
	return vformat("%d.%d", capabilities.version_major, capabilities.version_minor);
}

String RenderingDeviceDriverMetal::get_pipeline_cache_uuid() const {
	return pipeline_cache_id;
}

const RenderingDeviceDriver::Capabilities &RenderingDeviceDriverMetal::get_capabilities() const {
	return capabilities;
}

bool RenderingDeviceDriverMetal::is_composite_alpha_supported(CommandQueueID in_queue_arg) const {
	// The CAMetalLayer.opaque property is configured according to this global setting.
	return OS::get_singleton()->is_layered_allowed();
}

size_t RenderingDeviceDriverMetal::get_texel_buffer_alignment_for_format(RenderingDeviceDriver::DataFormat in_format_arg) const {
	return device->minimumLinearTextureAlignmentForPixelFormat(pixel_formats->getMTLPixelFormat(in_format_arg));
}

size_t RenderingDeviceDriverMetal::get_texel_buffer_alignment_for_format(MTL::PixelFormat in_format_arg) const {
	return device->minimumLinearTextureAlignmentForPixelFormat(in_format_arg);
}

/******************/

RenderingDeviceDriverMetal::RenderingDeviceDriverMetal(RenderingContextDriverMetal *in_context_driver) :
		context_driver(in_context_driver) {
	ASSERT_IN_DEV_BUILD(in_context_driver != nullptr);
	if (String res = OS::get_singleton()->get_environment("ORBLIT_MTL_ARCHIVE_FAIL_ON_MISS"); res == "1") {
		archive_fail_on_miss = true;
	}

	// Barriers is the default; "none" selects native hazard tracking.
	// Unrecognized values intentionally keep the default.
	if (String res = OS::get_singleton()->get_environment("ORBLIT_MTL_SYNC_MODE"); res == U"none") {
		sync_mode = HazardTracking;
	}

#if TARGET_OS_OSX
	if (String res = OS::get_singleton()->get_environment("ORBLIT_MTL_SHADER_LOAD_STRATEGY"); res == U"lazy") {
		_shader_load_strategy = ShaderLoadStrategy::LAZY;
	}
#else
	// Always use the lazy strategy on other OSs like iOS, tvOS, or visionOS.
	_shader_load_strategy = ShaderLoadStrategy::LAZY;
#endif
}

RenderingDeviceDriverMetal::~RenderingDeviceDriverMetal() {
	for (KeyValue<SHA256Digest, ShaderCacheEntry *> &kv : _shader_cache) {
		heap_delete(kv.value);
	}

	heap_delete(shader_container_format);
	heap_delete(pixel_formats);
	heap_delete(device_properties);

	if (allocator != nullptr) {
		allocator->free_buffer(copy_queue_buffer);

#ifdef DEBUG_ENABLED
		if (OS::get_singleton()->is_stdout_verbose()) {
			MetalAllocatorStats stats;
			allocator->get_stats(stats);
			const char *pool_names[3] = { "private", "shared", "shared_wc" };
			for (uint32_t i = 0; i < 3; i++) {
				const MetalAllocatorStats::Pool &p = stats.pools[i];
				print_verbose(vformat("Metal allocator pool %s: %d blocks, %s reserved, %s used, %d live allocations, %d dedicated (%s).",
						pool_names[i], p.block_count, String::humanize_size(p.reserved_bytes), String::humanize_size(p.used_bytes),
						p.allocation_count, p.dedicated_count, String::humanize_size(p.dedicated_bytes)));
			}
		}
#endif

		heap_delete(allocator);
		allocator = nullptr;
	}
}

#pragma mark - Initialization

Error RenderingDeviceDriverMetal::_create_device() {
	device = context_driver->get_metal_device();

	device_scope = NS::TransferPtr(MTL::CaptureManager::sharedCaptureManager()->newCaptureScope(device));
	device_scope->setLabel(MTLSTR("Orblit Frame"));
	device_scope->beginScope(); // Allow Xcode to capture the first frame, if desired.

	return OK;
}

void RenderingDeviceDriverMetal::encode_imported_resources(MTL::RenderCommandEncoder *in_enc) {
	MutexLock lock(imported_textures_mutex);
	if (!imported_textures.is_empty()) {
		in_enc->useResources((const MTL::Resource *const *)imported_textures.ptr(), imported_textures.size(), MTL::ResourceUsageRead, MTL::RenderStageVertex | MTL::RenderStageFragment);
	}
}

void RenderingDeviceDriverMetal::encode_imported_resources(MTL::ComputeCommandEncoder *in_enc) {
	MutexLock lock(imported_textures_mutex);
	if (!imported_textures.is_empty()) {
		in_enc->useResources((const MTL::Resource *const *)imported_textures.ptr(), imported_textures.size(), MTL::ResourceUsageRead);
	}
}

void RenderingDeviceDriverMetal::_check_capabilities() {
	capabilities.device_family = DEVICE_METAL;
	parse_msl_version(device_properties->features.msl_target_version, capabilities.version_major, capabilities.version_minor);
}

API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0))
static MetalDeviceProfile device_profile_from_properties(MetalDeviceProperties *in_device_properties) {
	using DP = MetalDeviceProfile;
	NS::OperatingSystemVersion os_version = NS::ProcessInfo::processInfo()->operatingSystemVersion();
	MetalDeviceProfile res;
	res.min_os_version = MinOsVersion(os_version.majorVersion, os_version.minorVersion, os_version.patchVersion);
#if TARGET_OS_OSX
	res.platform = DP::Platform::macOS;
#elif TARGET_OS_IPHONE
	res.platform = DP::Platform::iOS;
#elif TARGET_OS_VISION
	res.platform = DP::Platform::visionOS;
#else
#error "Unsupported Apple platform"
#endif
	res.features = {
		.msl_version = in_device_properties->features.msl_target_version,
		.use_argument_buffers = in_device_properties->features.argument_buffers_enabled(),
		.simdPermute = in_device_properties->features.simdPermute,
	};

	// highestFamily will only be set to an Apple GPU family
	switch (in_device_properties->features.highestFamily) {
		case MTL::GPUFamilyApple1:
			res.gpu = DP::GPU::Apple1;
			break;
		case MTL::GPUFamilyApple2:
			res.gpu = DP::GPU::Apple2;
			break;
		case MTL::GPUFamilyApple3:
			res.gpu = DP::GPU::Apple3;
			break;
		case MTL::GPUFamilyApple4:
			res.gpu = DP::GPU::Apple4;
			break;
		case MTL::GPUFamilyApple5:
			res.gpu = DP::GPU::Apple5;
			break;
		case MTL::GPUFamilyApple6:
			res.gpu = DP::GPU::Apple6;
			break;
		case MTL::GPUFamilyApple7:
			res.gpu = DP::GPU::Apple7;
			break;
		case MTL::GPUFamilyApple8:
			res.gpu = DP::GPU::Apple8;
			break;
		case MTL::GPUFamilyApple9:
			res.gpu = DP::GPU::Apple9;
			break;
		default: {
			// Programming error if the default case is hit.
			CRASH_ALWAYS_MSG("Unsupported GPU family");
		} break;
	}

	return res;
}

Error RenderingDeviceDriverMetal::_initialize(uint32_t in_device_index, uint32_t in_frame_count_arg) {
	context_device = context_driver->device_get(in_device_index);
	Error err = _create_device();
	RETURN_VALUE_IF(err, ERR_CANT_CREATE);

	// Must be resolved before the allocator is created, so use_heaps sees the
	// final sync_mode.
	_resolve_sync_mode();

	// Must be created before _copy_queue_initialize(), which sources its scratch
	// buffer from the allocator. Barriers mode implies heap suballocation:
	// on Metal 3 it is the residency mechanism (useHeaps), and Metal 4 always
	// runs barriers.
	bool use_heaps = sync_mode == Barriers;
	allocator = MetalAllocator::create(device, use_heaps);
	if (use_heaps) {
		print_verbose("Metal: heap suballocation enabled.");
	}

	device_properties = heap_new(MetalDeviceProperties(device));
	pixel_formats = heap_new(PixelFormats(device, device_properties->features));
	device_profile = device_profile_from_properties(device_properties);
	resource_cache = std::make_unique<MDResourceCache>(device, *pixel_formats, device_properties->limits.maxPerStageBufferCount);
	shader_container_format = heap_new(RenderingShaderContainerFormatMetal(&device_profile));

	_check_capabilities();

	err = _copy_queue_initialize();
	RETURN_VALUE_IF(err, ERR_CANT_CREATE);

	_frame_count = in_frame_count_arg;

	// Set the pipeline cache ID based on the Metal version.
	pipeline_cache_id = "metal-driver-" + get_api_version();

	if (device_properties->features.layeredRendering) {
		multiview_capabilities.is_supported = true;
		multiview_capabilities.max_view_count = device_properties->limits.maxViewports;
		// NOTE: I'm not sure what the limit is as I don't see it referenced anywhere
		multiview_capabilities.max_instance_count = UINT32_MAX;

		print_verbose("- Metal multiview supported:");
		print_verbose("  max view count: " + itos(multiview_capabilities.max_view_count));
		print_verbose("  max instances: " + itos(multiview_capabilities.max_instance_count));
	} else {
		print_verbose("- Metal multiview not supported");
	}

	// The Metal renderer requires Apple4 family. This is 2017 era A11 chips and newer.
	if (device_properties->features.highestFamily < MTL::GPUFamilyApple4) {
		String error_string = vformat("Your Apple GPU does not support the following features, which are required to use Metal-based renderers in Orblit:\n\n");
		if (!device_properties->features.imageCubeArray) {
			error_string += "- No support for image cube arrays.\n";
		}

#if defined(APPLE_EMBEDDED_ENABLED)
		// Apple Embedded platforms exports currently don't exit themselves when this method returns `ERR_CANT_CREATE`.
		OS::get_singleton()->alert(error_string + "\nClick OK to exit (black screen will be visible).");
#else
		OS::get_singleton()->alert(error_string + "\nClick OK to exit.");
#endif

		return ERR_CANT_CREATE;
	}

	return OK;
}

const RenderingShaderContainerFormat &RenderingDeviceDriverMetal::get_shader_container_format() const {
	return *shader_container_format;
}
