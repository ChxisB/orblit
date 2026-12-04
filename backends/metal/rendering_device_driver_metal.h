/**************************************************************************/
/*  rendering_device_driver_metal.h                                       */

#pragma once

#include "backends/metal/metal_allocator.h"
#include "backends/metal/metal_device_profile.h"
#include "backends/metal/metal_objects_shared.h"
#include "core/containers/paged_allocator.h"
#include "systems/rendering/rendering_device_driver.h"

#include <Metal/Metal.hpp>

#include <optional>
#include <variant>

class RenderingShaderContainerFormatMetal;

#ifdef DEBUG_ENABLED
#ifndef _DEBUG
#define _DEBUG
#endif
#endif

class RenderingContextDriverMetal;

namespace MTL3 {
class MDCommandBuffer;
}
namespace MTL4 {
class MDCommandBuffer;
}

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) RenderingDeviceDriverMetal : public RenderingDeviceDriver {
	friend struct ShaderCacheEntry;
	friend class MTL3::MDCommandBuffer;
	friend class MTL4::MDCommandBuffer;
	friend class MDUniformSet;

	template <typename T>
	using Result = std::variant<T, Error>;

public:
	enum SyncMode {
		HazardTracking = 0,
		Barriers,
	};

#pragma mark - Generic

protected:
	RenderingContextDriverMetal *context_driver = nullptr;
	RenderingContextDriver::Device context_device;
	MTL::Device *device = nullptr;
	MetalAllocator *allocator = nullptr;

	uint32_t _frame_count = 1;
	/// frame_index is a cyclic counter derived from the current frame number modulo frame_count,
	/// cycling through values from 0 to frame_count - 1
	uint32_t _frame_index = 0;
	uint32_t _frames_drawn = 0;

	MetalDeviceProperties *device_properties = nullptr;
	MetalDeviceProfile device_profile;
	RenderingShaderContainerFormatMetal *shader_container_format = nullptr;
	PixelFormats *pixel_formats = nullptr;
	std::unique_ptr<MDResourceCache> resource_cache;

	RenderingDeviceDriver::Capabilities capabilities;
	RenderingDeviceDriver::MultiviewCapabilities multiview_capabilities;
	RenderingDeviceDriver::FragmentShadingRateCapabilities fsr_capabilities;
	RenderingDeviceDriver::FragmentDensityMapCapabilities fdm_capabilities;

	NS::SharedPtr<MTL::BinaryArchive> archive;
	uint32_t archive_count = 0;
	// DEV: When true, attempting to create a pipeline will fail if it cannot use the archive.
	bool archive_fail_on_miss = false;

#pragma mark - Copy Queue

	Mutex copy_queue_mutex;
	/// A command queue used for internal copy operations.
	NS::SharedPtr<MTL::CommandQueue> copy_queue;
	// If this is not nullptr, there are pending copy operations.
	NS::SharedPtr<MTL::CommandBuffer> copy_queue_command_buffer;
	NS::SharedPtr<MTL::BlitCommandEncoder> copy_queue_blit_encoder;
	MetalBuffer copy_queue_buffer;
	NS::UInteger copy_queue_buffer_offset = 0;

	_FORCE_INLINE_ NS::UInteger _copy_queue_buffer_available() const {
		return copy_queue_buffer.buffer.get()->length() - copy_queue_buffer_offset;
	}

	/// Marks in_size_arg bytes as consumed from the copy queue buffer, aligning the new offset to 16 bytes.
	_FORCE_INLINE_ void _copy_queue_buffer_consume(NS::UInteger in_size_arg) {
		// Round up the end of the consumed region so the next copy starts aligned and the offset
		// never exceeds the buffer length (which would underflow _copy_queue_buffer_available()).
		copy_queue_buffer_offset = round_up_to_alignment(copy_queue_buffer_offset + in_size_arg, 16);
	}

	/// Returns a pointer to the current position in the copy queue buffer.
	_FORCE_INLINE_ void *_copy_queue_buffer_ptr() const {
		return static_cast<uint8_t *>(copy_queue_buffer.buffer.get()->contents()) + copy_queue_buffer_offset;
	}

	_FORCE_INLINE_ MTL::CommandBuffer *_copy_queue_command_buffer() {
		if (!copy_queue_command_buffer) {
			ASSERT_IN_DEV_BUILD(!copy_queue_blit_encoder);
			copy_queue_command_buffer = NS::RetainPtr(copy_queue.get()->commandBufferWithUnretainedReferences());
		}
		return copy_queue_command_buffer.get();
	}

	_FORCE_INLINE_ MTL::BlitCommandEncoder *_copy_queue_blit_encoder() {
		if (!copy_queue_blit_encoder) {
			MTL::BlitCommandEncoder *enc = _copy_queue_command_buffer()->blitCommandEncoder();
			copy_queue_blit_encoder = NS::RetainPtr(enc);
		}
		return copy_queue_blit_encoder.get();
	}

	void _copy_queue_copy_to_buffer(Span<uint8_t> in_src_data, MTL::Buffer *in_dst_buffer, uint64_t in_dst_offset = 0);
	void _copy_queue_flush();
	Error _copy_queue_initialize();

	NS::SharedPtr<MTL::CaptureScope> device_scope;

	String pipeline_cache_id;

	virtual MTL::CommandQueue *get_command_queue() const = 0;
	ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wunguarded-availability")
	virtual void add_residency_set_to_main_queue(MTL::ResidencySet *in_set_arg) = 0;
	virtual void remove_residency_set_to_main_queue(MTL::ResidencySet *in_set_arg) = 0;
	NS::SharedPtr<MTL::ResidencySet> main_residency_set;
	ORBLIT_CLANG_WARNING_POP

	SyncMode sync_mode = Barriers;
	MTL::ResourceOptions base_hazard_tracking = MTL::ResourceHazardTrackingModeTracked;

	/// Textures imported via texture_create_from_extension. They are not heap-backed,
	/// so barriers mode must make them resident explicitly at encoder creation time.
	Mutex imported_textures_mutex;
	LocalVector<MTL::Texture *> imported_textures;

public:
	void encode_imported_resources(MTL::RenderCommandEncoder *in_enc);
	void encode_imported_resources(MTL::ComputeCommandEncoder *in_enc);

protected:
	virtual Error _create_device();
	/// Resolves the final sync_mode for this driver (may downgrade/upgrade
	/// based on OS support). Called from _initialize() before the allocator
	/// is created, so use_heaps sees the final value.
	virtual void _resolve_sync_mode() {}
	void _check_capabilities();
	Error _initialize(uint32_t in_device_index, uint32_t in_frame_count_arg);

#pragma mark - Shader Cache

	ShaderLoadStrategy _shader_load_strategy = ShaderLoadStrategy::DEFAULT;

	/**
	 * The shader cache is a map of hashes of the Metal source to shader cache entries.
	 *
	 * To prevent unbounded growth of the cache, cache entries are automatically freed when
	 * there are no more references to the MDLibrary associated with the cache entry.
	 */
	HashMap<SHA256Digest, ShaderCacheEntry *> _shader_cache;
	Mutex _shader_cache_lock;
	void shader_cache_free_entry(ShaderCacheEntry *in_entry);
	std::optional<std::shared_ptr<MDLibrary>> shader_cache_get_library(const SHA256Digest &key);
	void shader_cache_set_entry(const SHA256Digest &key, ShaderCacheEntry *in_entry);

public:
	virtual Error initialize(uint32_t in_device_index, uint32_t in_frame_count_arg) override = 0;

#pragma mark - Memory

#pragma mark - Buffers

public:
	struct BufferInfo : MetalBuffer {
		_FORCE_INLINE_ bool is_dynamic() const { return _frame_idx != UINT32_MAX; }
		_FORCE_INLINE_ uint32_t frame_index() const { return _frame_idx; }
		_FORCE_INLINE_ void set_frame_index(uint32_t in_frame_index) { _frame_idx = in_frame_index; }

	protected:
		// If dynamic buffer, then its range is [0; RenderingDeviceDriverMetal::frame_count)
		// else it's UINT32_MAX.
		uint32_t _frame_idx = UINT32_MAX;
	};

	virtual BufferID buffer_create(uint64_t in_size_arg, BitField<BufferUsageBits> in_usage, MemoryAllocationType in_allocation_type, uint64_t in_frames_drawn) override final;
	virtual bool buffer_set_texel_format(BufferID in_buffer_arg, DataFormat in_format_arg) override final;
	virtual void buffer_free(BufferID in_buffer_arg) override final;
	virtual uint64_t buffer_get_allocation_size(BufferID in_buffer_arg) override final;
	virtual uint8_t *buffer_map(BufferID in_buffer_arg) override final;
	virtual void buffer_unmap(BufferID in_buffer_arg) override final;
	virtual uint8_t *buffer_persistent_map_advance(BufferID in_buffer_arg, uint64_t in_frames_drawn) override final;
	virtual uint64_t buffer_get_dynamic_offsets(Span<BufferID> in_buffers) override final;
	virtual uint64_t buffer_get_device_address(BufferID in_buffer_arg) override final;

#pragma mark - Texture

private:
	// Returns true if the texture is a valid linear format.
	bool is_valid_linear(const TextureFormat &in_format_arg) const;

public:
	struct TextureInfo : MetalTexture {
		// Backing buffer for linear (buffer-backed) textures; empty otherwise.
		MetalBuffer linear_backing;
		// True if `texture` stores an MTLRasterizationRateMap in place of a texture.
		// If this flag is set, cast `texture` to MTL::RasterizationRateMap before use.
		bool rasterization_rate_map = false;
		// True for texture_create_from_extension imports (needs explicit
		// residency in Metal 3 barriers mode; see encode_imported_resources).
		bool imported = false;
	};

	virtual TextureID texture_create(const TextureFormat &in_format_arg, const TextureView &in_view) override final;
	virtual TextureID texture_create_from_extension(uint64_t in_native_texture, TextureType in_type_arg, DataFormat in_format_arg, uint32_t in_array_layers, bool in_depth_stencil, uint32_t in_mipmaps) override final;
	virtual TextureID texture_create_shared(TextureID in_original_texture, const TextureView &in_view) override final;
	virtual TextureID texture_create_shared_from_slice(TextureID in_original_texture, const TextureView &in_view, TextureSliceType in_slice_type, uint32_t in_layer, uint32_t in_layers, uint32_t in_mipmap, uint32_t in_mipmaps) override final;
	virtual void texture_free(TextureID in_texture) override final;
	virtual uint64_t texture_get_allocation_size(TextureID in_texture) override final;
	virtual void texture_get_copyable_layout(TextureID in_texture, const TextureSubresource &in_subresource, TextureCopyableLayout *out_layout) override final;
	virtual Vector<uint8_t> texture_get_data(TextureID in_texture, uint32_t in_layer) override final;
	virtual BitField<TextureUsageBits> texture_get_usages_supported_by_format(DataFormat in_format_arg, bool in_cpu_readable) override final;
	virtual bool texture_can_make_shared_with_format(TextureID in_texture, DataFormat in_format_arg, bool &out_raw_reinterpretation) override final;

#pragma mark - Sampler

public:
	virtual SamplerID sampler_create(const SamplerState &in_state_arg) final override;
	virtual void sampler_free(SamplerID in_sampler) final override;
	virtual bool sampler_is_format_supported_for_filter(DataFormat in_format_arg, SamplerFilter in_filter) override final;

#pragma mark - Vertex Array

private:
public:
	virtual VertexFormatID vertex_format_create(Span<VertexAttribute> in_vertex_attribs, const VertexAttributeBindingsMap &in_vertex_bindings) override final;
	virtual void vertex_format_free(VertexFormatID in_vertex_format) override final;

#pragma mark - Barriers

public:
	virtual void command_pipeline_barrier(
			CommandBufferID in_cmd_buffer,
			BitField<PipelineStageBits> in_src_stages,
			BitField<PipelineStageBits> in_dst_stages,
			VectorView<MemoryAccessBarrier> in_memory_barriers,
			VectorView<BufferBarrier> in_buffer_barriers,
			VectorView<TextureBarrier> in_texture_barriers,
			VectorView<AccelerationStructureBarrier> in_acceleration_structure_barriers) override final;

#pragma mark - Fences

public:
	virtual FenceID fence_create() override = 0;
	virtual Error fence_wait(FenceID in_fence) override = 0;
	virtual void fence_free(FenceID in_fence) override = 0;

#pragma mark - Semaphores

public:
	virtual SemaphoreID semaphore_create() override = 0;
	virtual void semaphore_free(SemaphoreID in_semaphore) override = 0;

#pragma mark - Commands
	// ----- QUEUE FAMILY -----

	virtual CommandQueueFamilyID command_queue_family_get(BitField<CommandQueueFamilyBits> in_cmd_queue_family_bits, RenderingContextDriver::SurfaceID in_surface = 0) override final;

	// ----- QUEUE -----

public:
	virtual CommandQueueID command_queue_create(CommandQueueFamilyID in_cmd_queue_family, bool in_identify_as_main_queue = false) override = 0;
	virtual Error command_queue_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) override = 0;
	virtual void command_queue_free(CommandQueueID in_cmd_queue) override = 0;

	// ----- POOL -----

	virtual CommandPoolID command_pool_create(CommandQueueFamilyID in_cmd_queue_family, CommandBufferType in_cmd_buffer_type) override = 0;
	virtual bool command_pool_reset(CommandPoolID in_cmd_pool) override = 0;
	virtual void command_pool_free(CommandPoolID in_cmd_pool) override = 0;

	// ----- BUFFER -----

public:
	virtual CommandBufferID command_buffer_create(CommandPoolID in_cmd_pool) override = 0;
	virtual bool command_buffer_begin(CommandBufferID in_cmd_buffer) override final;
	virtual bool command_buffer_begin_secondary(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, uint32_t in_subpass, FramebufferID in_framebuffer) override final;
	virtual void command_buffer_end(CommandBufferID in_cmd_buffer) override final;
	virtual void command_buffer_execute_secondary(CommandBufferID in_cmd_buffer, VectorView<CommandBufferID> in_secondary_cmd_buffers) override final;

#pragma mark - Swapchain

protected:
	struct SwapChain {
		RenderingContextDriver::SurfaceID surface = RenderingContextDriver::SurfaceID();
		RenderPassID render_pass;
		DataFormat data_format = DATA_FORMAT_MAX;
		ColorSpace color_space = COLOR_SPACE_MAX;
	};

	RenderPassID _swap_chain_create_render_pass(DataFormat in_format_arg);
	void _swap_chain_release(SwapChain *in_swap_chain);
	void _swap_chain_release_buffers(SwapChain *in_swap_chain);

public:
	virtual SwapChainID swap_chain_create(RenderingContextDriver::SurfaceID in_surface) override final;
	virtual Error swap_chain_resize(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, uint32_t in_desired_framebuffer_count) override final;
	virtual FramebufferID swap_chain_acquire_framebuffer(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, bool &out_resize_required) override final;
	virtual RenderPassID swap_chain_get_render_pass(SwapChainID in_swap_chain) override final;
	virtual DataFormat swap_chain_get_format(SwapChainID in_swap_chain) override final;
	virtual ColorSpace swap_chain_get_color_space(SwapChainID in_swap_chain) override final;
	virtual bool swap_chain_get_hdr_output_supported(SwapChainID in_swap_chain) override final;
	virtual void swap_chain_set_max_fps(SwapChainID in_swap_chain, int in_max_fps) override final;
	virtual void swap_chain_free(SwapChainID in_swap_chain) override final;

#pragma mark - Frame Buffer

	virtual FramebufferID framebuffer_create(RenderPassID in_render_pass, VectorView<TextureID> in_attachments, uint32_t in_width_arg, uint32_t in_height_arg) override final;
	virtual void framebuffer_free(FramebufferID in_framebuffer) override final;

#pragma mark - Shader

private:
	// Serialization types need access to private state.

	friend struct ShaderStageData;
	friend struct SpecializationConstantData;
	friend struct UniformData;
	friend struct ShaderBinaryData;
	friend struct PushConstantData;

public:
	virtual ShaderID shader_create_from_container(const Ref<RenderingShaderContainer> &in_shader_container, const Vector<ImmutableSampler> &in_immutable_samplers) override final;
	virtual void shader_free(ShaderID in_shader) override final;
	virtual void shader_destroy_modules(ShaderID in_shader) override final;
	virtual const RenderingShaderContainerFormat &get_shader_container_format() const override final;

#pragma mark - Uniform Set

public:
	virtual UniformSetID uniform_set_create(VectorView<BoundUniform> in_uniforms, ShaderID in_shader, uint32_t in_set_index, int in_linear_pool_index) override final;
	virtual void uniform_set_free(UniformSetID in_uniform_set) override final;
	virtual uint32_t uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count) const override final;

#pragma mark - Commands

	virtual void command_uniform_set_prepare_for_use(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) override final;

#pragma mark Transfer

public:
	virtual void command_clear_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) override final;
	virtual void command_copy_buffer(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, BufferID in_dst_buffer, VectorView<BufferCopyRegion> in_regions) override final;

	virtual void command_copy_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<TextureCopyRegion> in_regions) override final;
	virtual void command_resolve_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) override final;
	virtual void command_clear_color_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, const Color &in_color, const TextureSubresourceRange &in_subresources) override final;
	virtual void command_clear_depth_stencil_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const TextureSubresourceRange &in_subresources) override final;

	virtual void command_copy_buffer_to_texture(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<BufferTextureCopyRegion> in_regions) override final;
	virtual void command_copy_texture_to_buffer(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, BufferID in_dst_buffer, VectorView<BufferTextureCopyRegion> in_regions) override final;

#pragma mark Pipeline

private:
	Result<NS::SharedPtr<MTL::Function>> _create_function(MDLibrary *in_library, NS::String *in_name_arg, VectorView<PipelineSpecializationConstant> &in_specialization_constants);

public:
	virtual void pipeline_free(PipelineID in_pipeline_id) override final;

	// ----- BINDING -----

	virtual void command_bind_push_constants(CommandBufferID in_cmd_buffer, ShaderID in_shader, uint32_t in_first_index, VectorView<uint32_t> in_data_arg) override final;

	// ----- CACHE -----
private:
	String _pipeline_get_cache_path() const;

public:
	virtual bool pipeline_cache_create(const Vector<uint8_t> &in_data_arg) override final;
	virtual void pipeline_cache_free() override final;
	virtual size_t pipeline_cache_query_size() override final;
	virtual Vector<uint8_t> pipeline_cache_serialize() override final;

#pragma mark Rendering

	// ----- SUBPASS -----

	virtual RenderPassID render_pass_create(VectorView<Attachment> in_attachments, VectorView<Subpass> in_subpasses, VectorView<SubpassDependency> in_subpass_dependencies, uint32_t in_view_count, AttachmentReference in_fragment_density_map_attachment) override final;
	virtual void render_pass_free(RenderPassID in_render_pass) override final;

	// ----- COMMANDS -----

public:
	virtual void command_begin_render_pass(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, FramebufferID in_framebuffer, CommandBufferType in_cmd_buffer_type, const Rect2i &in_rect_arg, VectorView<RenderPassClearValue> in_clear_values) override final;
	virtual void command_end_render_pass(CommandBufferID in_cmd_buffer) override final;
	virtual void command_next_render_subpass(CommandBufferID in_cmd_buffer, CommandBufferType in_cmd_buffer_type) override final;
	virtual void command_render_set_viewport(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_viewports) override final;
	virtual void command_render_set_scissor(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_scissors) override final;
	virtual void command_render_clear_attachments(CommandBufferID in_cmd_buffer, VectorView<AttachmentClear> in_attachment_clears, VectorView<Rect2i> in_rects) override final;

	// Binding.
	virtual void command_bind_render_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) override final;
	virtual void command_bind_render_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) override final;

	// Drawing.
	virtual void command_render_draw(CommandBufferID in_cmd_buffer, uint32_t in_vertex_count, uint32_t in_instance_count, uint32_t in_base_vertex, uint32_t in_first_instance) override final;
	virtual void command_render_draw_indexed(CommandBufferID in_cmd_buffer, uint32_t in_index_count, uint32_t in_instance_count, uint32_t in_first_index, int32_t in_vertex_offset, uint32_t in_first_instance) override final;
	virtual void command_render_draw_indexed_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) override final;
	virtual void command_render_draw_indexed_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) override final;
	virtual void command_render_draw_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) override final;
	virtual void command_render_draw_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) override final;

	// Buffer binding.
	virtual void command_render_bind_vertex_buffers(CommandBufferID in_cmd_buffer, uint32_t in_binding_count, const BufferID *in_buffers, const uint64_t *in_offsets, uint64_t in_dynamic_offsets) override final;
	virtual void command_render_bind_index_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, IndexBufferFormat in_format_arg, uint64_t in_offset_arg) override final;

	// Dynamic state.
	virtual void command_render_set_blend_constants(CommandBufferID in_cmd_buffer, const Color &in_constants) override final;
	virtual void command_render_set_line_width(CommandBufferID in_cmd_buffer, float in_width_arg) override final;

	// ----- PIPELINE -----

	virtual PipelineID render_pipeline_create(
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
			VectorView<PipelineSpecializationConstant> in_specialization_constants) override final;

#pragma mark - Compute

	// ----- COMMANDS -----

	virtual void command_begin_compute_pass(CommandBufferID in_cmd_buffer) override final;
	virtual void command_end_compute_pass(CommandBufferID in_cmd_buffer) override final;

	// Binding.
	virtual void command_bind_compute_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) override final;
	virtual void command_bind_compute_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) override final;

	// Dispatching.
	virtual void command_compute_dispatch(CommandBufferID in_cmd_buffer, uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) override final;
	virtual void command_compute_dispatch_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg) override final;

	// ----- PIPELINE -----

	virtual PipelineID compute_pipeline_create(ShaderID in_shader, VectorView<PipelineSpecializationConstant> in_specialization_constants) override final;

#pragma mark - Raytracing

	// ----- ACCELERATION STRUCTURE -----

	virtual AccelerationStructureID blas_create(VectorView<AccelerationStructureGeometry> in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg) override final;
	virtual AccelerationStructureID tlas_create(uint32_t in_max_instance_count, BitField<AccelerationStructureFlagBits> in_flags_arg) override final;
	virtual void acceleration_structure_instance_write(uint8_t *out_driver_instance, const AccelerationStructureInstance &in_instance) override final;
	virtual void acceleration_structure_free(AccelerationStructureID in_acceleration_structure) override final;
	virtual uint32_t acceleration_structure_get_scratch_size_bytes(AccelerationStructureID in_acceleration_structure) override final;

	// ----- PIPELINE -----

	virtual RaytracingPipelineID raytracing_pipeline_create(VectorView<PipelineShader> in_shaders, VectorView<uint32_t> in_raygen_shader_indices, VectorView<uint32_t> in_miss_shader_indices, VectorView<HitGroup> in_hit_groups, uint32_t in_max_trace_recursion_depth, ShaderID in_layout_defining_shader) override final;
	virtual void raytracing_pipeline_free(RaytracingPipelineID in_pipeline) override final;

	virtual bool raytracing_pipeline_get_shader_group_handles(RaytracingPipelineID in_pipeline, uint32_t in_group_index_offset, VectorView<uint32_t> in_group_indices, uint8_t *out_data_arg, uint32_t in_data_stride_bytes) override final;

	// ----- COMMANDS -----

	virtual void command_build_blas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer) override final;
	virtual void command_build_tlas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer, BufferID in_instance_buffer, uint32_t in_instance_offset, uint32_t in_instance_count) override final;
	virtual void command_bind_raytracing_pipeline(CommandBufferID in_cmd_buffer, RaytracingPipelineID in_pipeline) override final;
	virtual void command_bind_raytracing_uniform_set(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) override final;
	virtual void command_trace_rays(CommandBufferID in_cmd_buffer, const ShaderBindingTable &in_raygen_sbt, const ShaderBindingTable &in_miss_sbt, const ShaderBindingTable &in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth) override final;

#pragma mark - Queries

	// ----- TIMESTAMP -----

	// Basic.
	virtual QueryPoolID timestamp_query_pool_create(uint32_t in_query_count) override;
	virtual void timestamp_query_pool_free(QueryPoolID in_pool_id) override;
	virtual void timestamp_query_pool_get_results(QueryPoolID in_pool_id, uint32_t in_query_count, uint64_t *out_results) override;
	virtual uint64_t timestamp_query_result_to_time(uint64_t in_result) override;

	// Commands.
	virtual void command_timestamp_query_pool_reset(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_query_count) override;
	virtual void command_timestamp_write(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_index) override;

#pragma mark - Labels

	virtual void command_begin_label(CommandBufferID in_cmd_buffer, const char *in_label_name, const Color &in_color) override final;
	virtual void command_end_label(CommandBufferID in_cmd_buffer) override final;
	virtual void command_group_end(CommandBufferID in_cmd_buffer) override final;

#pragma mark - Debug

	virtual void command_insert_breadcrumb(CommandBufferID in_cmd_buffer, uint32_t in_data_arg) override final;

#pragma mark - Submission

	virtual void begin_segment(uint32_t in_frame_index, uint32_t in_frames_drawn) override final;
	virtual void end_segment() override final;

#pragma mark - Miscellaneous

	virtual void set_object_name(ObjectType in_type_arg, ID in_driver_id, const String &in_name_arg) override final;
	virtual uint64_t get_resource_native_handle(DriverResource in_type_arg, ID in_driver_id) override final;
	virtual uint64_t get_total_memory_used() override final;
	virtual uint64_t get_lazily_memory_used() override final;
	virtual uint64_t limit_get(Limit in_limit) override final;
	virtual uint64_t api_trait_get(ApiTrait in_trait) override final;
	virtual bool has_feature(Features in_feature) override final;
	virtual const MultiviewCapabilities &get_multiview_capabilities() override final;
	virtual const FragmentShadingRateCapabilities &get_fragment_shading_rate_capabilities() override final;
	virtual const FragmentDensityMapCapabilities &get_fragment_density_map_capabilities() override final;
	virtual String get_api_version() const override final;
	virtual String get_pipeline_cache_uuid() const override final;
	virtual const Capabilities &get_capabilities() const override final;
	virtual bool is_composite_alpha_supported(CommandQueueID in_queue_arg) const override final;

	// Metal-specific.
	MTL::Device *get_device() const { return device; }
	MetalAllocator *get_allocator() const { return allocator; }
	PixelFormats &get_pixel_formats() const { return *pixel_formats; }
	MDResourceCache &get_resource_cache() const { return *resource_cache; }
	const MetalDeviceProperties &get_device_properties() const { return *device_properties; }

	_FORCE_INLINE_ uint32_t get_metal_buffer_index_for_vertex_attribute_binding(uint32_t in_binding) {
		return (device_properties->limits.maxPerStageBufferCount - 1) - in_binding;
	}

	size_t get_texel_buffer_alignment_for_format(RenderingDeviceDriver::DataFormat in_format_arg) const;
	size_t get_texel_buffer_alignment_for_format(MTL::PixelFormat in_format_arg) const;

	_FORCE_INLINE_ uint32_t frame_count() const { return _frame_count; }
	_FORCE_INLINE_ uint32_t frame_index() const { return _frame_index; }
	_FORCE_INLINE_ uint32_t frames_drawn() const { return _frames_drawn; }

private:
	/*********************/
	/**** BOOKKEEPING ****/
	/*********************/

	using VersatileResource = VersatileResourceTemplate<
			BufferInfo,
			TextureInfo>;
	PagedAllocator<VersatileResource, true> resources_allocator;

	/******************/

public:
	RenderingDeviceDriverMetal(RenderingContextDriverMetal *in_context_driver);
	~RenderingDeviceDriverMetal();
};

// Defined outside because we need to forward declare it in metal3_objects.h
struct API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) MetalBufferDynamicInfo : public RenderingDeviceDriverMetal::BufferInfo {
	uint64_t size_bytes; // Contains the real buffer size / frame_count.
	uint32_t next_frame_index(uint32_t in_frame_count_arg) {
		// This is the next frame index to use for this buffer.
		_frame_idx = (_frame_idx + 1u) % in_frame_count_arg;
		return _frame_idx;
	}
#ifdef DEBUG_ENABLED
	// For tracking that a persistent buffer isn't mapped twice in the same frame.
	uint64_t last_frame_mapped = 0;
#endif
};
