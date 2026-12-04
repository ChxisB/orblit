/**************************************************************************/
/*  metal3_objects.h                                                      */

#pragma once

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

#include "backends/metal/metal_objects_shared.h"
#include "backends/metal/rendering_device_driver_metal.h"
#include "systems/rendering/rendering_device_driver.h"

#include <Metal/Metal.hpp>

#include <initializer_list>
#include <optional>

namespace MTL3 {

// These types are defined in the global namespace (metal_objects_shared.h / rendering_device_driver_metal.h)
using ::MDAttachment;
using ::MDAttachmentType;
using ::MDCommandBufferBase;
using ::MDCommandBufferStateType;
using ::MDFrameBuffer;
using ::MDRenderPass;
using ::MDRingBuffer;
using ::MDSubpass;
using ::RenderStateBase;

using ::DynamicOffsetLayout;
using ::MDComputePipeline;
using ::MDComputeShader;
using ::MDLibrary;
using ::MDPipeline;
using ::MDPipelineType;
using ::MDRenderPipeline;
using ::MDRenderShader;
using ::MDShader;
using ::MDUniformSet;
using ::ShaderCacheEntry;
using ::ShaderLoadStrategy;
using ::UniformInfo;
using ::UniformSet;

using RDM = ::RenderingDeviceDriverMetal;

struct ResourceUsageEntry {
	StageResourceUsage usage = ResourceUnused;
	uint32_t unused = 0;

	ResourceUsageEntry() {}
	ResourceUsageEntry(StageResourceUsage in_usage) :
			usage(in_usage) {}
};

} // namespace MTL3

template <>
struct is_zero_constructible<MTL3::ResourceUsageEntry> : std::true_type {};

namespace MTL3 {

/*! Track the cumulative usage for a resource during a render or compute pass */
typedef HashMap<MTL::Resource *, ResourceUsageEntry> ResourceToStageUsage;

/*! Track resource and ensure they are resident prior to dispatch or draw commands.
 *
 * The primary purpose of this data structure is to track all the resources that must be made resident prior
 * to issuing the next dispatch or draw command. It aggregates all resources used from argument buffers.
 *
 * As an optimization, this data structure also tracks previous usage for resources, so that
 * it may avoid binding them again in later commands if the resource is already resident and its usage flagged.
 */
struct API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) ResourceTracker {
	// A constant specifying how many iterations a resource can remain in
	// the _previous HashSet before it will be removed permanently.
	//
	// Keeping them in the _previous HashMap reduces churn if resources are regularly
	// bound. 256 is arbitrary, but if an object remains unused for 256 encoders,
	// it will be released.
	static constexpr uint32_t RESOURCE_UNUSED_CLEANUP_COUNT = 256;

	// Used as a scratch buffer to periodically clean up resources from _previous.
	ResourceVector _scratch;
	// Tracks all resources and their prior usage for the duration of the encoder.
	ResourceToStageUsage _previous;
	// Tracks resources for the current command that must be made resident
	ResourceUsageMap _current;

	void merge_from(const ::ResourceUsageMap &in_from);
	void encode(MTL::RenderCommandEncoder *in_enc);
	void encode(MTL::ComputeCommandEncoder *in_enc);
	void reset();
};

struct BindingCache {
	struct BufferBinding {
		MTL::Buffer *buffer;
		NS::UInteger offset;

		bool operator!=(const BufferBinding &in_other) const {
			return buffer != in_other.buffer || offset != in_other.offset;
		}
	};

	static_assert(std::is_trivially_constructible_v<BufferBinding>);

	LocalVector<MTL::Texture *> textures;
	LocalVector<MTL::SamplerState *> samplers;
	LocalVector<BufferBinding> buffers;

	_FORCE_INLINE_ void clear() {
		textures.clear();
		samplers.clear();
		buffers.clear();
	}

private:
	// Returns true if in_vec_arg was resized, and therefore new elements were initialized.
	template <typename T>
	_FORCE_INLINE_ bool ensure_size(LocalVector<T> &in_vec_arg, uint32_t in_required) {
		if (in_vec_arg.size() < in_required) {
			in_vec_arg.resize_initialized(in_required);
			return true;
		}
		return false;
	}

public:
	_FORCE_INLINE_ bool update(NS::Range in_range_arg, MTL::Texture *const *in_values_arg) {
		if (in_range_arg.length == 0) {
			return false;
		}
		uint32_t required = (uint32_t)(in_range_arg.location + in_range_arg.length);
		ensure_size(textures, required);
		bool changed = false;
		for (NS::UInteger i = 0; i < in_range_arg.length; ++i) {
			uint32_t slot = (uint32_t)(in_range_arg.location + i);
			MTL::Texture *value = in_values_arg[i];
			if (textures[slot] != value) {
				textures[slot] = value;
				changed = true;
			}
		}
		return changed;
	}

	_FORCE_INLINE_ bool update(NS::Range in_range_arg, MTL::SamplerState *const *in_values_arg) {
		if (in_range_arg.length == 0) {
			return false;
		}
		uint32_t required = (uint32_t)(in_range_arg.location + in_range_arg.length);
		ensure_size(samplers, required);
		bool changed = false;
		for (NS::UInteger i = 0; i < in_range_arg.length; ++i) {
			uint32_t slot = (uint32_t)(in_range_arg.location + i);
			MTL::SamplerState *value = in_values_arg[i];
			if (samplers[slot] != value) {
				samplers[slot] = value;
				changed = true;
			}
		}
		return changed;
	}

	_FORCE_INLINE_ bool update(NS::Range in_range_arg, MTL::Buffer *const *in_values_arg, const NS::UInteger *in_offsets) {
		if (in_range_arg.length == 0) {
			return false;
		}
		uint32_t required = (uint32_t)(in_range_arg.location + in_range_arg.length);
		ensure_size(buffers, required);
		BufferBinding *buffers_ptr = buffers.ptr() + in_range_arg.location;
		bool changed = false;
		for (NS::UInteger i = 0; i < in_range_arg.length; ++i) {
			BufferBinding &binding = *buffers_ptr;
			BufferBinding new_binding = {
				.buffer = in_values_arg[i],
				.offset = in_offsets[i],
			};
			if (binding != new_binding) {
				binding = new_binding;
				changed = true;
			}
			++buffers_ptr;
		}
		return changed;
	}

	_FORCE_INLINE_ bool update(MTL::Buffer *in_buffer_arg, NS::UInteger in_offset_arg, uint32_t in_index) {
		uint32_t required = in_index + 1;
		ensure_size(buffers, required);
		BufferBinding &binding = buffers.ptr()[in_index];
		BufferBinding new_binding = {
			.buffer = in_buffer_arg,
			.offset = in_offset_arg,
		};
		if (binding != new_binding) {
			binding = new_binding;
			return true;
		}
		return false;
	}

	_FORCE_INLINE_ void invalidate_buffer(uint32_t in_index) {
		if (!ensure_size(buffers, in_index + 1)) {
			buffers.ptr()[in_index] = {
				.buffer = nullptr,
				.offset = 0,
			};
		}
	}
};

// A type used to encode resources directly to a MTLCommandEncoder
struct DirectEncoder {
	MTL::CommandEncoder *encoder;
	BindingCache &cache;
	enum Mode {
		RENDER,
		COMPUTE
	};
	Mode mode;

	void set(MTL::Buffer **in_buffers, const NS::UInteger *in_offsets, NS::Range in_range_arg);
	void set(MTL::Buffer *in_buffer_arg, NS::UInteger in_offset_arg, uint32_t in_index);
	void set(MTL::Texture **in_textures, NS::Range in_range_arg);
	void set(MTL::SamplerState **in_samplers, NS::Range in_range_arg);

	DirectEncoder(MTL::CommandEncoder *in_encoder, BindingCache &in_cache, Mode in_mode) :
			encoder(in_encoder), cache(in_cache), mode(in_mode) {}
};

// A pool of GPU timestamps, backed by a timestamp counter sample buffer.
//
// The sample buffer uses shared storage, so results are resolved on the CPU and
// no blit pass is required to make them readable.
class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) QueryPool {
	NS::SharedPtr<MTL::CounterSampleBuffer> sample_buffer;
	// A one byte private buffer, filled by the timestamp encoder so it always
	// carries at least one command.
	NS::SharedPtr<MTL::Buffer> dummy_buffer;
	// The counter sample buffer timestamp domain is not queryable, so it is
	// correlated against the CPU clock. queryTimestampFrequency() describes the
	// Metal 4 counter heap domain instead, and is roughly 33x off here.
	MTL::Device *device = nullptr;
	MTL::Timestamp cpu_base = 0;
	MTL::Timestamp gpu_base = 0;
	double timestamp_to_nano = 0.0;
	uint32_t count = 0;

	QueryPool() = default;

	// Resolves the GPU to CPU tick ratio on first use, once enough time has
	// elapsed since creation for the correlation to be meaningful.
	double _resolve_timestamp_to_nano();

public:
	// Returns nullptr if the device does not expose the timestamp counter set.
	static QueryPool *create(MTL::Device *in_device_arg, uint32_t in_count);

	MTL::CounterSampleBuffer *get_sample_buffer() const { return sample_buffer.get(); }
	MTL::Buffer *get_dummy_buffer() const { return dummy_buffer.get(); }
	uint32_t get_count() const { return count; }

	void get_results(uint32_t in_count, uint64_t *out_results);
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) MDCommandBuffer : public MDCommandBufferBase {
	friend class MDUniformSet;

private:
#pragma mark - Common State

	BindingCache binding_cache;

#pragma mark - Argument Buffer Ring Allocator

	using Alloc = MDRingBuffer::Allocation;

	// Used for argument buffers that contain dynamic uniforms.
	MDRingBuffer _scratch;

	/// Allocates from the ring buffer for dynamic argument buffers.
	Alloc allocate_arg_buffer(uint32_t in_size_arg);

	// Heaps made resident on this command buffer's encoders (barriers mode only).
	LocalVector<MTL::Heap *> _resident_heaps;
	uint64_t _resident_heaps_generation = 0;

	void _encode_residency(MTL::RenderCommandEncoder *in_enc);
	void _encode_residency(MTL::ComputeCommandEncoder *in_enc);

#pragma mark - Synchronization

	RDM::SyncMode sync_mode = RDM::SyncMode::Barriers;

	void _fence_wait(MTL::RenderCommandEncoder *in_enc);
	void _fence_wait(MTL::ComputeCommandEncoder *in_enc);
	void _fence_wait(MTL::BlitCommandEncoder *in_enc);
	void _fence_update(MTL::RenderCommandEncoder *in_enc);
	void _fence_update(MTL::ComputeCommandEncoder *in_enc);
	void _fence_update(MTL::BlitCommandEncoder *in_enc);

	void reset();

	MTL::CommandQueue *queue = nullptr;
	NS::SharedPtr<MTL::CommandBuffer> commandBuffer;
	bool state_begin = false;

	MTL::CommandBuffer *command_buffer();

	void _end_compute_dispatch();
	void _end_inline_render();
	void _end_blit();
	void _pop_active_encoder_labels();
	void _set_inline_render_encoder(MTL::RenderCommandEncoder *in_encoder);
	MTL::BlitCommandEncoder *_ensure_blit_encoder();

	enum class CopySource {
		Buffer,
		Texture,
	};
	void _copy_texture_buffer(CopySource in_source,
			RenderingDeviceDriver::TextureID in_texture,
			RenderingDeviceDriver::BufferID in_buffer_arg,
			VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_regions);

#pragma mark - Render

	void _render_set_dirty_state();
	void _render_bind_uniform_sets();
	void _set_arg_buffer(MTL::RenderCommandEncoder *in_enc, const UniformSet &in_shader_set, MTL::Buffer *in_buffer_arg, uint32_t in_offset_arg, uint32_t in_set_index);
	void _bind_uniforms_argument_buffers(MDUniformSet *in_set_arg, MDShader *in_shader, uint32_t in_set_index, uint32_t in_dynamic_offsets);
	void _bind_uniforms_direct(MDUniformSet *in_set_arg, MDShader *in_shader, DirectEncoder in_enc, uint32_t in_set_index, uint32_t in_dynamic_offsets);

#pragma mark - Compute

	void _compute_set_dirty_state();
	void _compute_bind_uniform_sets();
	void _bind_uniforms_argument_buffers_compute(MDUniformSet *in_set_arg, MDShader *in_shader, uint32_t in_set_index, uint32_t in_dynamic_offsets);

protected:
	void mark_push_constants_dirty() override;
	RenderStateBase &get_render_state_base() override { return render; }
	uint32_t get_current_view_count() const override { return render.get_subpass().view_count; }
	MDRenderPass *get_render_pass() const override { return render.pass; }
	MDFrameBuffer *get_frame_buffer() const override { return render.frameBuffer; }
	const MDSubpass &get_current_subpass() const override { return render.get_subpass(); }
	LocalVector<RenderingDeviceDriver::RenderPassClearValue> &get_clear_values() override { return render.clear_values; }
	const Rect2i &get_render_area() const override { return render.render_area; }
	void end_render_encoding() override {
		_fence_update(render.encoder.get());
		render.end_encoding();
	}

public:
	struct RenderState : public RenderStateBase {
		MDRenderPass *pass = nullptr;
		MDFrameBuffer *frameBuffer = nullptr;
		MDRenderPipeline *pipeline = nullptr;
		LocalVector<RenderingDeviceDriver::RenderPassClearValue> clear_values;
		MDSubpass *current_subpass = nullptr;
		Rect2i render_area;
		bool is_rendering_entire_area = false;
		NS::SharedPtr<MTL::RenderPassDescriptor> desc;
		NS::SharedPtr<MTL::RenderCommandEncoder> encoder;
		MTL::Buffer *index_buffer = nullptr; // Buffer is owned by RenderingDeviceDriver.
		MTL::IndexType index_type = MTL::IndexTypeUInt16;
		uint32_t index_offset = 0;
		LocalVector<MTL::Buffer *> vertex_buffers;
		LocalVector<NS::UInteger> vertex_offsets;
		ResourceTracker resource_tracker;

		LocalVector<MDUniformSet *> uniform_sets;
		uint32_t dynamic_offsets = 0;
		// Bit mask of the uniform sets that are dirty, to prevent redundant binding.
		uint64_t uniform_set_mask = 0;

		enum ArgBufferStage {
			ARG_BUFFER_STAGE_VERTEX,
			ARG_BUFFER_STAGE_FRAGMENT,
			ARG_BUFFER_STAGE_MAX,
		};
		BindingCache arg_buffer_cache[ARG_BUFFER_STAGE_MAX];

		MDRenderPipeline::RasterState encoder_raster;
		MDRenderPipeline::RasterState raster_state;

		_FORCE_INLINE_ void clear_arg_buffer_cache() {
			for (BindingCache &cache : arg_buffer_cache) {
				cache.clear();
			}
		}

		_FORCE_INLINE_ void reset();
		void end_encoding();

		_ALWAYS_INLINE_ const MDSubpass &get_subpass() const {
			ASSERT_IN_DEV_BUILD(current_subpass != nullptr);
			return *current_subpass;
		}

		_FORCE_INLINE_ void mark_viewport_dirty() {
			if (viewports.is_empty()) {
				return;
			}
			dirty.set_flag(DirtyFlag::DIRTY_VIEWPORT);
		}

		_FORCE_INLINE_ void mark_scissors_dirty() {
			if (scissors.is_empty()) {
				return;
			}
			dirty.set_flag(DirtyFlag::DIRTY_SCISSOR);
		}

		_FORCE_INLINE_ void mark_vertex_dirty() {
			if (vertex_buffers.is_empty()) {
				return;
			}
			dirty.set_flag(DirtyFlag::DIRTY_VERTEX);
		}

		_FORCE_INLINE_ void mark_uniforms_dirty(std::initializer_list<uint32_t> l) {
			if (uniform_sets.is_empty()) {
				return;
			}
			for (uint32_t i : l) {
				if (i < uniform_sets.size() && uniform_sets[i] != nullptr) {
					uniform_set_mask |= 1 << i;
				}
			}
			dirty.set_flag(DirtyFlag::DIRTY_UNIFORMS);
		}

		_FORCE_INLINE_ void mark_uniforms_dirty() {
			if (uniform_sets.is_empty()) {
				return;
			}
			for (uint32_t i = 0; i < uniform_sets.size(); i++) {
				if (uniform_sets[i] != nullptr) {
					uniform_set_mask |= 1 << i;
				}
			}
			dirty.set_flag(DirtyFlag::DIRTY_UNIFORMS);
		}

		MTL::ScissorRect clip_to_render_area(MTL::ScissorRect in_rect_arg) const {
			uint32_t raLeft = render_area.position.x;
			uint32_t raRight = raLeft + render_area.size.width;
			uint32_t raBottom = render_area.position.y;
			uint32_t raTop = raBottom + render_area.size.height;

			in_rect_arg.x = CLAMP(in_rect_arg.x, raLeft, MAX(raRight - 1, raLeft));
			in_rect_arg.y = CLAMP(in_rect_arg.y, raBottom, MAX(raTop - 1, raBottom));
			in_rect_arg.width = MIN(in_rect_arg.width, raRight - in_rect_arg.x);
			in_rect_arg.height = MIN(in_rect_arg.height, raTop - in_rect_arg.y);

			return in_rect_arg;
		}

		Rect2i clip_to_render_area(Rect2i in_rect_arg) const {
			int32_t raLeft = render_area.position.x;
			int32_t raRight = raLeft + render_area.size.width;
			int32_t raBottom = render_area.position.y;
			int32_t raTop = raBottom + render_area.size.height;

			in_rect_arg.position.x = CLAMP(in_rect_arg.position.x, raLeft, MAX(raRight - 1, raLeft));
			in_rect_arg.position.y = CLAMP(in_rect_arg.position.y, raBottom, MAX(raTop - 1, raBottom));
			in_rect_arg.size.width = MIN(in_rect_arg.size.width, raRight - in_rect_arg.position.x);
			in_rect_arg.size.height = MIN(in_rect_arg.size.height, raTop - in_rect_arg.position.y);

			return in_rect_arg;
		}

	} render;

	// State specific for a compute pass.
	struct ComputeState {
		MDComputePipeline *pipeline = nullptr;
		NS::SharedPtr<MTL::ComputeCommandEncoder> encoder;
		ResourceTracker resource_tracker;
		// clang-format off
		enum DirtyFlag: uint16_t {
			DIRTY_NONE     = 0,
			DIRTY_PIPELINE = 1 << 0, //! pipeline state
			DIRTY_UNIFORMS = 1 << 1, //! uniform sets
			DIRTY_PUSH     = 1 << 2, //! push constants
			DIRTY_ALL      = (1 << 3) - 1,
		};
		// clang-format on
		BitField<DirtyFlag> dirty = DIRTY_NONE;

		LocalVector<MDUniformSet *> uniform_sets;
		uint32_t dynamic_offsets = 0;
		// Bit mask of the uniform sets that are dirty, to prevent redundant binding.
		uint64_t uniform_set_mask = 0;

		_FORCE_INLINE_ void reset();
		void end_encoding();

		_FORCE_INLINE_ void mark_uniforms_dirty() {
			if (uniform_sets.is_empty()) {
				return;
			}
			for (uint32_t i = 0; i < uniform_sets.size(); i++) {
				if (uniform_sets[i] != nullptr) {
					uniform_set_mask |= 1 << i;
				}
			}
			dirty.set_flag(DirtyFlag::DIRTY_UNIFORMS);
		}
	} compute;

	struct {
		NS::SharedPtr<MTL::RenderCommandEncoder> encoder;

		_FORCE_INLINE_ void reset() {
			encoder.reset();
		}
	} inline_render;

	// State specific to a blit pass.
	struct {
		NS::SharedPtr<MTL::BlitCommandEncoder> encoder;
		_FORCE_INLINE_ void reset() {
			encoder.reset();
		}
	} blit;

	_FORCE_INLINE_ MTL::CommandBuffer *get_command_buffer() const {
		return commandBuffer.get();
	}

	void _begin() override;
	void _commit() override;
	void _end() override;

	void bind_pipeline(RenderingDeviceDriver::PipelineID in_pipeline) override;

#pragma mark - Render Commands

	void render_bind_uniform_sets(VectorView<RenderingDeviceDriver::UniformSetID> in_uniform_sets, RenderingDeviceDriver::ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) override;
	void render_clear_attachments(VectorView<RenderingDeviceDriver::AttachmentClear> in_attachment_clears, VectorView<Rect2i> in_rects) override;
	void render_begin_pass(RenderingDeviceDriver::RenderPassID in_render_pass,
			RenderingDeviceDriver::FramebufferID in_frameBuffer,
			RenderingDeviceDriver::CommandBufferType in_cmd_buffer_type,
			const Rect2i &in_rect_arg,
			VectorView<RenderingDeviceDriver::RenderPassClearValue> in_clear_values) override;
	void render_next_subpass() override;
	void render_draw(uint32_t in_vertex_count,
			uint32_t in_instance_count,
			uint32_t in_base_vertex,
			uint32_t in_first_instance) override;
	void render_bind_vertex_buffers(uint32_t in_binding_count, const RenderingDeviceDriver::BufferID *in_buffers, const uint64_t *in_offsets, uint64_t in_dynamic_offsets) override;
	void render_bind_index_buffer(RenderingDeviceDriver::BufferID in_buffer_arg, RenderingDeviceDriver::IndexBufferFormat in_format_arg, uint64_t in_offset_arg) override;

	void render_draw_indexed(uint32_t in_index_count,
			uint32_t in_instance_count,
			uint32_t in_first_index,
			int32_t in_vertex_offset,
			uint32_t in_first_instance) override;

	void render_draw_indexed_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) override;
	void render_draw_indexed_indirect_count(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, RenderingDeviceDriver::BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) override;
	void render_draw_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) override;
	void render_draw_indirect_count(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, RenderingDeviceDriver::BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) override;

	void render_end_pass() override;

#pragma mark - Compute Commands

	void compute_begin_pass() override;
	void compute_end_pass() override;
	void compute_bind_uniform_sets(VectorView<RenderingDeviceDriver::UniformSetID> in_uniform_sets, RenderingDeviceDriver::ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) override;
	void compute_dispatch(uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) override;
	void compute_dispatch_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg) override;

#pragma mark - Transfer

private:
	MTL::RenderCommandEncoder *get_new_render_encoder_with_descriptor(MTL::RenderPassDescriptor *in_desc_arg);

public:
	void resolve_texture(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, RenderingDeviceDriver::TextureID in_dst_texture, RenderingDeviceDriver::TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) override;
	void clear_color_texture(RenderingDeviceDriver::TextureID in_texture, RenderingDeviceDriver::TextureLayout in_texture_layout, const Color &in_color, const RenderingDeviceDriver::TextureSubresourceRange &in_subresources) override;
	void clear_depth_stencil_texture(RenderingDeviceDriver::TextureID in_texture, RenderingDeviceDriver::TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const RenderingDeviceDriver::TextureSubresourceRange &in_subresources) override;
	void clear_buffer(RenderingDeviceDriver::BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) override;
	void copy_buffer(RenderingDeviceDriver::BufferID in_src_buffer, RenderingDeviceDriver::BufferID in_dst_buffer, VectorView<RenderingDeviceDriver::BufferCopyRegion> in_regions) override;
	void copy_texture(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::TextureID in_dst_texture, VectorView<RenderingDeviceDriver::TextureCopyRegion> in_regions) override;
	void copy_buffer_to_texture(RenderingDeviceDriver::BufferID in_src_buffer, RenderingDeviceDriver::TextureID in_dst_texture, VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_regions) override;
	void copy_texture_to_buffer(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::BufferID in_dst_buffer, VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_regions) override;

#pragma mark - Timestamp

	void timestamp_write(QueryPool *in_pool, uint32_t in_index);

#pragma mark - Synchronization

	void pipeline_barrier(BitField<RenderingDeviceDriver::PipelineStageBits> in_src_stages,
			BitField<RenderingDeviceDriver::PipelineStageBits> in_dst_stages,
			VectorView<RenderingDeviceDriver::MemoryAccessBarrier> in_memory_barriers,
			VectorView<RenderingDeviceDriver::BufferBarrier> in_buffer_barriers,
			VectorView<RenderingDeviceDriver::TextureBarrier> in_texture_barriers,
			VectorView<RenderingDeviceDriver::AccelerationStructureBarrier> in_acceleration_structure_barriers) override;

#pragma mark - Debugging

	void begin_label(const char *in_label_name, const Color &in_color) override;
	void end_label() override;

	MDCommandBuffer(MTL::CommandQueue *in_queue_arg, ::RenderingDeviceDriverMetal *in_device_driver);
	MDCommandBuffer() = default;
};

} // namespace MTL3

// C++ helper to get mipmap level size from texture
_FORCE_INLINE_ static MTL::Size mipmapLevelSizeFromTexture(MTL::Texture *in_tex, NS::UInteger in_level) {
	MTL::Size lvlSize;
	lvlSize.width = MAX(in_tex->width() >> in_level, 1UL);
	lvlSize.height = MAX(in_tex->height() >> in_level, 1UL);
	lvlSize.depth = MAX(in_tex->depth() >> in_level, 1UL);
	return lvlSize;
}
