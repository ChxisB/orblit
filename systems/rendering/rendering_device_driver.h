/**************************************************************************/
/*  rendering_device_driver.h                                             */

#pragma once

// ***********************************************************************************
// RenderingDeviceDriver - Design principles
// -----------------------------------------
// - Very little validation is done, and normally only in dev or debug builds.
// - Error reporting is generally simple: returning an id of 0 or a false boolean.
// - Certain enums/constants/structs follow Vulkan values/layout. That makes things easier for RDDVulkan (it asserts compatibility).
// - We allocate as little as possible in functions expected to be quick (a counterexample is loading/saving shaders) and use alloca() whenever suitable.
// - We try to back opaque ids with the native ones or memory addresses.
// - When using bookkeeping structures because the actual API id of a resource is not enough, we use a PagedAllocator.
// - Every struct has default initializers.
// - Using VectorView to take array-like arguments. Vector<uint8_t> is an exception (an indiom for "BLOB").
// - If a driver needs some higher-level information (the kind of info RenderingDevice keeps), it shall store a copy of what it needs.
//   There's no backwards communication from the driver to query data from RenderingDevice.
// ***********************************************************************************

#include "core/containers/paged_allocator.h"
#include "core/object/object.h"
#include "systems/rendering/rendering_context_driver.h"
#include "systems/rendering/rendering_device_commons.h"

class RenderingShaderContainer;
class RenderingShaderContainerFormat;

// These utilities help drivers avoid allocations.
#define ALLOCA(m_size) ((m_size != 0) ? alloca(m_size) : nullptr)
#define ALLOCA_ARRAY(m_type, m_count) ((m_type *)ALLOCA(sizeof(m_type) * (m_count)))
#define ALLOCA_SINGLE(m_type) ALLOCA_ARRAY(m_type, 1)

// This helps forwarding certain arrays to the API with confidence.
#define ARRAYS_COMPATIBLE(m_type_a, m_type_b) (sizeof(m_type_a) == sizeof(m_type_b) && alignof(m_type_a) == alignof(m_type_b))
// This is used when you also need to ensure structured types are compatible field-by-field.
// TODO: The fieldwise check is unimplemented, but still this one is useful, as a strong annotation about the needs.
#define ARRAYS_COMPATIBLE_FIELDWISE(m_type_a, m_type_b) ARRAYS_COMPATIBLE(m_type_a, m_type_b)
// Another utility, to make it easy to compare members of different enums, which is not fine with some compilers.
#define ENUM_MEMBERS_EQUAL(m_a, m_b) ((int64_t)m_a == (int64_t)m_b)

// This helps using a single paged allocator for many resource types.
template <typename... RESOURCE_TYPES>
struct VersatileResourceTemplate {
	static constexpr size_t RESOURCE_SIZES[] = { sizeof(RESOURCE_TYPES)... };
	static constexpr size_t MAX_RESOURCE_SIZE = Span<size_t>(RESOURCE_SIZES).max();
	uint8_t data[MAX_RESOURCE_SIZE];

	template <typename T>
	static T *allocate(PagedAllocator<VersatileResourceTemplate, true> &in_allocator) {
		T *obj = (T *)in_allocator.alloc();
		heap_new_in_place(obj, T);
		return obj;
	}

	template <typename T>
	static void free(PagedAllocator<VersatileResourceTemplate, true> &in_allocator, T *in_object) {
		in_object->~T();
		in_allocator.free((VersatileResourceTemplate *)in_object);
	}
};

class RenderingDeviceDriver : public RenderingDeviceCommons {
	ORBLIT_SOFTCLASS(RenderingDeviceDriver, RenderingDeviceCommons);

public:
	struct ID {
		uint64_t id = 0;
		_ALWAYS_INLINE_ ID() = default;
		_ALWAYS_INLINE_ ID(uint64_t in_id_arg) :
				id(in_id_arg) {}
	};

#define DEFINE_ID(m_name) \
	struct m_name##ID : public ID { \
		_ALWAYS_INLINE_ explicit operator bool() const { \
			return id != 0; \
		} \
		_ALWAYS_INLINE_ m_name##ID &operator=(m_name##ID in_other) { \
			id = in_other.id; \
			return *this; \
		} \
		_ALWAYS_INLINE_ bool operator<(const m_name##ID &in_other) const { \
			return id < in_other.id; \
		} \
		_ALWAYS_INLINE_ bool operator==(const m_name##ID &in_other) const { \
			return id == in_other.id; \
		} \
		_ALWAYS_INLINE_ bool operator!=(const m_name##ID &in_other) const { \
			return id != in_other.id; \
		} \
		_ALWAYS_INLINE_ m_name##ID(const m_name##ID &in_other) : ID(in_other.id) {} \
		_ALWAYS_INLINE_ explicit m_name##ID(uint64_t in_int) : ID(in_int) {} \
		_ALWAYS_INLINE_ explicit m_name##ID(void *in_ptr_arg) : ID((uint64_t)in_ptr_arg) {} \
		_ALWAYS_INLINE_ m_name##ID() = default; \
	};

	// Id types declared before anything else to prevent cyclic dependencies between the different concerns.
	DEFINE_ID(Buffer);
	DEFINE_ID(Texture);
	DEFINE_ID(Sampler);
	DEFINE_ID(VertexFormat);
	DEFINE_ID(CommandQueue);
	DEFINE_ID(CommandQueueFamily);
	DEFINE_ID(CommandPool);
	DEFINE_ID(CommandBuffer);
	DEFINE_ID(SwapChain);
	DEFINE_ID(Framebuffer);
	DEFINE_ID(Shader);
	DEFINE_ID(UniformSet);
	DEFINE_ID(Pipeline);
	DEFINE_ID(RenderPass);
	DEFINE_ID(QueryPool);
	DEFINE_ID(Fence);
	DEFINE_ID(Semaphore);
	DEFINE_ID(AccelerationStructure);
	DEFINE_ID(RaytracingPipeline);

public:
	/*****************/
	/**** GENERIC ****/
	/*****************/

	virtual Error initialize(uint32_t in_device_index, uint32_t in_frame_count_arg) = 0;

	/****************/
	/**** MEMORY ****/
	/****************/

	enum MemoryAllocationType {
		MEMORY_ALLOCATION_TYPE_CPU, // For images, CPU allocation also means linear, GPU is tiling optimal.
		MEMORY_ALLOCATION_TYPE_GPU,
		MEMORY_ALLOCATION_TYPE_GPU_MAPPABLE, // Supported on UMA devices or discrete devices with ReBAR.
	};

	/*****************/
	/**** BUFFERS ****/
	/*****************/

	enum BufferUsageBits {
		BUFFER_USAGE_TRANSFER_FROM_BIT = (1 << 0),
		BUFFER_USAGE_TRANSFER_TO_BIT = (1 << 1),
		BUFFER_USAGE_TEXEL_BIT = (1 << 2),
		BUFFER_USAGE_UNIFORM_BIT = (1 << 4),
		BUFFER_USAGE_STORAGE_BIT = (1 << 5),
		BUFFER_USAGE_INDEX_BIT = (1 << 6),
		BUFFER_USAGE_VERTEX_BIT = (1 << 7),
		BUFFER_USAGE_INDIRECT_BIT = (1 << 8),
		BUFFER_USAGE_SHADER_BINDING_TABLE_BIT = (1 << 10),
		BUFFER_USAGE_DEVICE_ADDRESS_BIT = (1 << 17),
		BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT = (1 << 19),
		BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT = (1 << 20),
		// There are no Vulkan-equivalent. Try to use unused/unclaimed bits.
		BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT = (1 << 31),
	};

	enum {
		BUFFER_WHOLE_SIZE = ~0ULL
	};

	/** Allocates a new GPU buffer. Must be destroyed with buffer_free().
	 * @param in_size_arg The size in bytes of the buffer.
	 * @param in_usage Usage flags.
	 * @param in_allocation_type See MemoryAllocationType.
	 * @param in_frames_drawn Used for debug checks when BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT is set.
	 * @return the buffer.
	 */
	virtual BufferID buffer_create(uint64_t in_size_arg, BitField<BufferUsageBits> in_usage, MemoryAllocationType in_allocation_type, uint64_t in_frames_drawn) = 0;
	// Only for a buffer with BUFFER_USAGE_TEXEL_BIT.
	virtual bool buffer_set_texel_format(BufferID in_buffer_arg, DataFormat in_format_arg) = 0;
	virtual void buffer_free(BufferID in_buffer_arg) = 0;
	virtual uint64_t buffer_get_allocation_size(BufferID in_buffer_arg) = 0;
	virtual uint8_t *buffer_map(BufferID in_buffer_arg) = 0;
	virtual void buffer_unmap(BufferID in_buffer_arg) = 0;
	virtual uint8_t *buffer_persistent_map_advance(BufferID in_buffer_arg, uint64_t in_frames_drawn) = 0;
	virtual uint64_t buffer_get_dynamic_offsets(Span<BufferID> in_buffers) = 0;
	virtual void buffer_flush(BufferID in_buffer_arg) {}
	// Only for a buffer with BUFFER_USAGE_DEVICE_ADDRESS_BIT.
	virtual uint64_t buffer_get_device_address(BufferID in_buffer_arg) = 0;

	/*****************/
	/**** TEXTURE ****/
	/*****************/

	struct TextureView {
		DataFormat format = DATA_FORMAT_MAX;
		TextureSwizzle swizzle_r = TEXTURE_SWIZZLE_R;
		TextureSwizzle swizzle_g = TEXTURE_SWIZZLE_G;
		TextureSwizzle swizzle_b = TEXTURE_SWIZZLE_B;
		TextureSwizzle swizzle_a = TEXTURE_SWIZZLE_A;
	};

	enum TextureLayout {
		TEXTURE_LAYOUT_UNDEFINED,
		TEXTURE_LAYOUT_GENERAL,
		TEXTURE_LAYOUT_STORAGE_OPTIMAL,
		TEXTURE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
		TEXTURE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
		TEXTURE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		TEXTURE_LAYOUT_COPY_SRC_OPTIMAL,
		TEXTURE_LAYOUT_COPY_DST_OPTIMAL,
		TEXTURE_LAYOUT_RESOLVE_SRC_OPTIMAL,
		TEXTURE_LAYOUT_RESOLVE_DST_OPTIMAL,
		TEXTURE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL,
		TEXTURE_LAYOUT_FRAGMENT_DENSITY_MAP_ATTACHMENT_OPTIMAL,
		TEXTURE_LAYOUT_MAX
	};

	enum TextureAspect {
		TEXTURE_ASPECT_COLOR = 0,
		TEXTURE_ASPECT_DEPTH = 1,
		TEXTURE_ASPECT_STENCIL = 2,
		TEXTURE_ASPECT_MAX
	};

	enum TextureUsageMethod {
		TEXTURE_USAGE_VRS_FRAGMENT_SHADING_RATE_BIT = TEXTURE_USAGE_MAX_BIT << 1,
		TEXTURE_USAGE_VRS_FRAGMENT_DENSITY_MAP_BIT = TEXTURE_USAGE_MAX_BIT << 2,
	};

	enum TextureAspectBits {
		TEXTURE_ASPECT_COLOR_BIT = (1 << TEXTURE_ASPECT_COLOR),
		TEXTURE_ASPECT_DEPTH_BIT = (1 << TEXTURE_ASPECT_DEPTH),
		TEXTURE_ASPECT_STENCIL_BIT = (1 << TEXTURE_ASPECT_STENCIL),
	};

	struct TextureSubresource {
		TextureAspect aspect = TEXTURE_ASPECT_COLOR;
		uint32_t layer = 0;
		uint32_t mipmap = 0;
	};

	struct TextureSubresourceLayers {
		BitField<TextureAspectBits> aspect = {};
		uint32_t mipmap = 0;
		uint32_t base_layer = 0;
		uint32_t layer_count = 0;
	};

	struct TextureSubresourceRange {
		BitField<TextureAspectBits> aspect = {};
		uint32_t base_mipmap = 0;
		uint32_t mipmap_count = 0;
		uint32_t base_layer = 0;
		uint32_t layer_count = 0;
	};

	struct TextureCopyableLayout {
		uint64_t size = 0;
		uint64_t row_pitch = 0;
	};

	virtual TextureID texture_create(const TextureFormat &in_format_arg, const TextureView &in_view) = 0;
	virtual TextureID texture_create_from_extension(uint64_t in_native_texture, TextureType in_type_arg, DataFormat in_format_arg, uint32_t in_array_layers, bool in_depth_stencil, uint32_t in_mipmaps) = 0;
	// texture_create_shared_*() can only use original, non-view textures as original. RenderingDevice is responsible for ensuring that.
	virtual TextureID texture_create_shared(TextureID in_original_texture, const TextureView &in_view) = 0;
	virtual TextureID texture_create_shared_from_slice(TextureID in_original_texture, const TextureView &in_view, TextureSliceType in_slice_type, uint32_t in_layer, uint32_t in_layers, uint32_t in_mipmap, uint32_t in_mipmaps) = 0;
	virtual void texture_free(TextureID in_texture) = 0;
	virtual uint64_t texture_get_allocation_size(TextureID in_texture) = 0;
	// Returns a texture layout for buffer <-> texture copies. If you are copying multiple texture subresources to/from the same buffer,
	// you are responsible for correctly aligning the start offset for every buffer region. See API_TRAIT_TEXTURE_TRANSFER_ALIGNMENT.
	virtual void texture_get_copyable_layout(TextureID in_texture, const TextureSubresource &in_subresource, TextureCopyableLayout *out_layout) = 0;
	// Returns the data of a texture layer for a CPU texture that was created with TEXTURE_USAGE_CPU_READ_BIT.
	virtual Vector<uint8_t> texture_get_data(TextureID in_texture, uint32_t in_layer) = 0;
	virtual BitField<TextureUsageBits> texture_get_usages_supported_by_format(DataFormat in_format_arg, bool in_cpu_readable) = 0;
	virtual bool texture_can_make_shared_with_format(TextureID in_texture, DataFormat in_format_arg, bool &out_raw_reinterpretation) = 0;

	/*****************/
	/**** SAMPLER ****/
	/*****************/

	virtual SamplerID sampler_create(const SamplerState &in_state_arg) = 0;
	virtual void sampler_free(SamplerID in_sampler) = 0;
	virtual bool sampler_is_format_supported_for_filter(DataFormat in_format_arg, SamplerFilter in_filter) = 0;

	/**********************/
	/**** VERTEX ARRAY ****/
	/**********************/

	virtual VertexFormatID vertex_format_create(Span<VertexAttribute> in_vertex_attribs, const VertexAttributeBindingsMap &in_vertex_bindings) = 0;
	virtual void vertex_format_free(VertexFormatID in_vertex_format) = 0;

	/******************/
	/**** BARRIERS ****/
	/******************/

	enum PipelineStageBits {
		PIPELINE_STAGE_TOP_OF_PIPE_BIT = (1 << 0),
		PIPELINE_STAGE_DRAW_INDIRECT_BIT = (1 << 1),
		PIPELINE_STAGE_VERTEX_INPUT_BIT = (1 << 2),
		PIPELINE_STAGE_VERTEX_SHADER_BIT = (1 << 3),
		PIPELINE_STAGE_TESSELLATION_CONTROL_SHADER_BIT = (1 << 4),
		PIPELINE_STAGE_TESSELLATION_EVALUATION_SHADER_BIT = (1 << 5),
		PIPELINE_STAGE_GEOMETRY_SHADER_BIT = (1 << 6),
		PIPELINE_STAGE_FRAGMENT_SHADER_BIT = (1 << 7),
		PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT = (1 << 8),
		PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT = (1 << 9),
		PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT = (1 << 10),
		PIPELINE_STAGE_COMPUTE_SHADER_BIT = (1 << 11),
		PIPELINE_STAGE_COPY_BIT = (1 << 12),
		PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT = (1 << 13),
		PIPELINE_STAGE_RESOLVE_BIT = (1 << 14),
		PIPELINE_STAGE_ALL_GRAPHICS_BIT = (1 << 15),
		PIPELINE_STAGE_ALL_COMMANDS_BIT = (1 << 16),
		PIPELINE_STAGE_CLEAR_STORAGE_BIT = (1 << 17),
		PIPELINE_STAGE_RAY_TRACING_SHADER_BIT = (1 << 21),
		PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT = (1 << 22),
		PIPELINE_STAGE_FRAGMENT_DENSITY_PROCESS_BIT = (1 << 23),
		PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT = (1 << 25),
	};

	enum BarrierAccessBits {
		BARRIER_ACCESS_INDIRECT_COMMAND_READ_BIT = (1 << 0),
		BARRIER_ACCESS_INDEX_READ_BIT = (1 << 1),
		BARRIER_ACCESS_VERTEX_ATTRIBUTE_READ_BIT = (1 << 2),
		BARRIER_ACCESS_UNIFORM_READ_BIT = (1 << 3),
		BARRIER_ACCESS_INPUT_ATTACHMENT_READ_BIT = (1 << 4),
		BARRIER_ACCESS_SHADER_READ_BIT = (1 << 5),
		BARRIER_ACCESS_SHADER_WRITE_BIT = (1 << 6),
		BARRIER_ACCESS_COLOR_ATTACHMENT_READ_BIT = (1 << 7),
		BARRIER_ACCESS_COLOR_ATTACHMENT_WRITE_BIT = (1 << 8),
		BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT = (1 << 9),
		BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT = (1 << 10),
		BARRIER_ACCESS_COPY_READ_BIT = (1 << 11),
		BARRIER_ACCESS_COPY_WRITE_BIT = (1 << 12),
		BARRIER_ACCESS_HOST_READ_BIT = (1 << 13),
		BARRIER_ACCESS_HOST_WRITE_BIT = (1 << 14),
		BARRIER_ACCESS_MEMORY_READ_BIT = (1 << 15),
		BARRIER_ACCESS_MEMORY_WRITE_BIT = (1 << 16),
		BARRIER_ACCESS_ACCELERATION_STRUCTURE_READ_BIT = (1 << 21),
		BARRIER_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT = (1 << 22),
		BARRIER_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT = (1 << 23),
		BARRIER_ACCESS_FRAGMENT_DENSITY_MAP_ATTACHMENT_READ_BIT = (1 << 24),
		BARRIER_ACCESS_RESOLVE_READ_BIT = (1 << 25),
		BARRIER_ACCESS_RESOLVE_WRITE_BIT = (1 << 26),
		BARRIER_ACCESS_STORAGE_CLEAR_BIT = (1 << 27),
	};

	// "MemoryBarrier" conflicts with Windows header defines
	struct MemoryAccessBarrier {
		BitField<BarrierAccessBits> src_access = {};
		BitField<BarrierAccessBits> dst_access = {};
	};

	struct BufferBarrier {
		BufferID buffer;
		BitField<BarrierAccessBits> src_access = {};
		BitField<BarrierAccessBits> dst_access = {};
		uint64_t offset = 0;
		uint64_t size = 0;
	};

	struct TextureBarrier {
		TextureID texture;
		BitField<BarrierAccessBits> src_access = {};
		BitField<BarrierAccessBits> dst_access = {};
		TextureLayout prev_layout = TEXTURE_LAYOUT_UNDEFINED;
		TextureLayout next_layout = TEXTURE_LAYOUT_UNDEFINED;
		TextureSubresourceRange subresources;
	};

	struct AccelerationStructureBarrier {
		AccelerationStructureID acceleration_structure;
		BitField<BarrierAccessBits> src_access;
		BitField<BarrierAccessBits> dst_access;
		uint64_t offset = 0;
		uint64_t size = 0;
	};

	virtual void command_pipeline_barrier(
			CommandBufferID in_cmd_buffer,
			BitField<PipelineStageBits> in_src_stages,
			BitField<PipelineStageBits> in_dst_stages,
			VectorView<MemoryAccessBarrier> in_memory_barriers,
			VectorView<BufferBarrier> in_buffer_barriers,
			VectorView<TextureBarrier> in_texture_barriers,
			VectorView<AccelerationStructureBarrier> in_acceleration_structure_barriers) = 0;

	/****************/
	/**** FENCES ****/
	/****************/

	virtual FenceID fence_create() = 0;
	virtual Error fence_wait(FenceID in_fence) = 0;
	virtual void fence_free(FenceID in_fence) = 0;

	/********************/
	/**** SEMAPHORES ****/
	/********************/

	virtual SemaphoreID semaphore_create() = 0;
	virtual void semaphore_free(SemaphoreID in_semaphore) = 0;

	/*************************/
	/**** COMMAND BUFFERS ****/
	/*************************/

	// ----- QUEUE FAMILY -----

	enum CommandQueueFamilyBits {
		COMMAND_QUEUE_FAMILY_GRAPHICS_BIT = 0x1,
		COMMAND_QUEUE_FAMILY_COMPUTE_BIT = 0x2,
		COMMAND_QUEUE_FAMILY_TRANSFER_BIT = 0x4
	};

	// The requested command queue family must support all specified bits or it'll fail to return a valid family otherwise. If a valid surface is specified, the queue must support presenting to it.
	// It is valid to specify no bits and a valid surface: in this case, the dedicated presentation queue family will be the preferred option.
	virtual CommandQueueFamilyID command_queue_family_get(BitField<CommandQueueFamilyBits> in_cmd_queue_family_bits, RenderingContextDriver::SurfaceID in_surface = 0) = 0;

	// ----- QUEUE -----

	virtual CommandQueueID command_queue_create(CommandQueueFamilyID in_cmd_queue_family, bool in_identify_as_main_queue = false) = 0;
	virtual Error command_queue_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) = 0;
	virtual void command_queue_free(CommandQueueID in_cmd_queue) = 0;

	// ----- POOL -----

	enum CommandBufferType {
		COMMAND_BUFFER_TYPE_PRIMARY,
		COMMAND_BUFFER_TYPE_SECONDARY,
	};

	virtual CommandPoolID command_pool_create(CommandQueueFamilyID in_cmd_queue_family, CommandBufferType in_cmd_buffer_type) = 0;
	virtual bool command_pool_reset(CommandPoolID in_cmd_pool) = 0;
	virtual void command_pool_free(CommandPoolID in_cmd_pool) = 0;

	// ----- BUFFER -----

	virtual CommandBufferID command_buffer_create(CommandPoolID in_cmd_pool) = 0;
	virtual bool command_buffer_begin(CommandBufferID in_cmd_buffer) = 0;
	virtual bool command_buffer_begin_secondary(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, uint32_t in_subpass, FramebufferID in_framebuffer) = 0;
	virtual void command_buffer_end(CommandBufferID in_cmd_buffer) = 0;
	virtual void command_buffer_execute_secondary(CommandBufferID in_cmd_buffer, VectorView<CommandBufferID> in_secondary_cmd_buffers) = 0;

	/********************/
	/**** SWAP CHAIN ****/
	/********************/

	// The swap chain won't be valid for use until it is resized at least once.
	virtual SwapChainID swap_chain_create(RenderingContextDriver::SurfaceID in_surface) = 0;

	// The swap chain must not be in use when a resize is requested. Wait until all rendering associated to the swap chain is finished before resizing it.
	virtual Error swap_chain_resize(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, uint32_t in_desired_framebuffer_count) = 0;

	// Acquire the framebuffer that can be used for drawing. This must be called only once every time a new frame will be rendered.
	virtual FramebufferID swap_chain_acquire_framebuffer(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, bool &out_resize_required) = 0;

	// Retrieve the render pass that can be used to draw on the swap chain's framebuffers.
	virtual RenderPassID swap_chain_get_render_pass(SwapChainID in_swap_chain) = 0;

	// Retrieve the rotation in degrees to apply as a pre-transform. Usually 0 on PC. May be 0, 90, 180 & 270 on Android.
	virtual int swap_chain_get_pre_rotation_degrees(SwapChainID in_swap_chain) { return 0; }

	// Retrieve the format used by the swap chain's framebuffers.
	virtual DataFormat swap_chain_get_format(SwapChainID in_swap_chain) = 0;

	// Retrieve the color space used by the swap chain's framebuffers.
	virtual ColorSpace swap_chain_get_color_space(SwapChainID in_swap_chain) = 0;

	// Retrieve whether the swapchain supports our preferred HDR formats.
	virtual bool swap_chain_get_hdr_output_supported(SwapChainID in_swap_chain) = 0;

	// Tells the swapchain the max_fps so it can use the proper frame pacing.
	// Android uses this with Swappy library. Some implementations or platforms may ignore this hint.
	virtual void swap_chain_set_max_fps(SwapChainID in_swap_chain, int in_max_fps) {}

	// Wait until all rendering associated to the swap chain is finished before deleting it.
	virtual void swap_chain_free(SwapChainID in_swap_chain) = 0;

	/*********************/
	/**** FRAMEBUFFER ****/
	/*********************/

	virtual FramebufferID framebuffer_create(RenderPassID in_render_pass, VectorView<TextureID> in_attachments, uint32_t in_width_arg, uint32_t in_height_arg) = 0;
	virtual void framebuffer_free(FramebufferID in_framebuffer) = 0;

	/****************/
	/**** SHADER ****/
	/****************/

	struct ImmutableSampler {
		UniformType type = UNIFORM_TYPE_MAX;
		uint32_t binding = 0xffffffff; // Binding index as specified in shader.
		LocalVector<ID> ids;
	};

	// Creates a Pipeline State Object (PSO) out of the shader and all the input data it needs.
	// Immutable samplers can be embedded when creating the pipeline layout on the condition they remain valid and unchanged, so they don't need to be
	// specified when creating uniform sets PSO resource for binding.
	virtual ShaderID shader_create_from_container(const Ref<RenderingShaderContainer> &in_shader_container, const Vector<ImmutableSampler> &in_immutable_samplers) = 0;
	// Only meaningful if API_TRAIT_SHADER_CHANGE_INVALIDATION is SHADER_CHANGE_INVALIDATION_ALL_OR_NONE_ACCORDING_TO_LAYOUT_HASH.
	virtual uint32_t shader_get_layout_hash(ShaderID in_shader) { return 0; }
	virtual void shader_free(ShaderID in_shader) = 0;
	virtual void shader_destroy_modules(ShaderID in_shader) = 0;

public:
	/*********************/
	/**** UNIFORM SET ****/
	/*********************/

	struct BoundUniform {
		UniformType type = UNIFORM_TYPE_MAX;
		uint32_t binding = 0xffffffff; // Binding index as specified in shader.
		LocalVector<ID> ids;
		// Flag to indicate  that this is an immutable sampler so it is skipped when creating uniform
		// sets, as it would be set previously when creating the pipeline layout.
		bool immutable_sampler = false;

		_FORCE_INLINE_ bool is_dynamic() const {
			return type == UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC || type == UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC;
		}
	};

	virtual UniformSetID uniform_set_create(VectorView<BoundUniform> in_uniforms, ShaderID in_shader, uint32_t in_set_index, int in_linear_pool_index) = 0;
	virtual void linear_uniform_set_pools_reset(int in_linear_pool_index) {}
	virtual void uniform_set_free(UniformSetID in_uniform_set) = 0;
	virtual bool uniform_sets_have_linear_pools() const { return false; }
	virtual uint32_t uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count) const = 0;

	// ----- COMMANDS -----

	virtual void command_uniform_set_prepare_for_use(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) = 0;

	/******************/
	/**** TRANSFER ****/
	/******************/

	struct BufferCopyRegion {
		uint64_t src_offset = 0;
		uint64_t dst_offset = 0;
		uint64_t size = 0;
	};

	struct TextureCopyRegion {
		TextureSubresourceLayers src_subresources;
		Vector3i src_offset;
		TextureSubresourceLayers dst_subresources;
		Vector3i dst_offset;
		Vector3i size;
	};

	struct BufferTextureCopyRegion {
		uint64_t buffer_offset = 0;
		uint64_t row_pitch = 0;
		TextureSubresource texture_subresource;
		Vector3i texture_offset;
		Vector3i texture_region_size;
	};

	virtual void command_clear_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) = 0;
	virtual void command_copy_buffer(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, BufferID in_dst_buffer, VectorView<BufferCopyRegion> in_regions) = 0;

	virtual void command_copy_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<TextureCopyRegion> in_regions) = 0;
	virtual void command_resolve_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) = 0;
	virtual void command_clear_color_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, const Color &in_color, const TextureSubresourceRange &in_subresources) = 0;
	virtual void command_clear_depth_stencil_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const TextureSubresourceRange &in_subresources) = 0;

	virtual void command_copy_buffer_to_texture(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<BufferTextureCopyRegion> in_regions) = 0;
	virtual void command_copy_texture_to_buffer(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, BufferID in_dst_buffer, VectorView<BufferTextureCopyRegion> in_regions) = 0;

	/******************/
	/**** PIPELINE ****/
	/******************/

	virtual void pipeline_free(PipelineID in_pipeline) = 0;

	// ----- BINDING -----

	virtual void command_bind_push_constants(CommandBufferID in_cmd_buffer, ShaderID in_shader, uint32_t in_first_index, VectorView<uint32_t> in_data_arg) = 0;

	// ----- CACHE -----

	virtual bool pipeline_cache_create(const Vector<uint8_t> &in_data_arg) = 0;
	virtual void pipeline_cache_free() = 0;
	virtual size_t pipeline_cache_query_size() = 0;
	virtual Vector<uint8_t> pipeline_cache_serialize() = 0;

	/*******************/
	/**** RENDERING ****/
	/*******************/

	// ----- SUBPASS -----

	enum AttachmentLoadOp {
		ATTACHMENT_LOAD_OP_LOAD = 0,
		ATTACHMENT_LOAD_OP_CLEAR = 1,
		ATTACHMENT_LOAD_OP_DONT_CARE = 2,
	};

	enum AttachmentStoreOp {
		ATTACHMENT_STORE_OP_STORE = 0,
		ATTACHMENT_STORE_OP_DONT_CARE = 1,
	};

	struct Attachment {
		DataFormat format = DATA_FORMAT_MAX;
		TextureSamples samples = TEXTURE_SAMPLES_MAX;
		AttachmentLoadOp load_op = ATTACHMENT_LOAD_OP_DONT_CARE;
		AttachmentStoreOp store_op = ATTACHMENT_STORE_OP_DONT_CARE;
		AttachmentLoadOp stencil_load_op = ATTACHMENT_LOAD_OP_DONT_CARE;
		AttachmentStoreOp stencil_store_op = ATTACHMENT_STORE_OP_DONT_CARE;
		TextureLayout initial_layout = TEXTURE_LAYOUT_UNDEFINED;
		TextureLayout final_layout = TEXTURE_LAYOUT_UNDEFINED;
	};

	struct AttachmentReference {
		static constexpr uint32_t UNUSED = 0xffffffff;
		uint32_t attachment = UNUSED;
		TextureLayout layout = TEXTURE_LAYOUT_UNDEFINED;
		BitField<TextureAspectBits> aspect = {};
	};

	struct Subpass {
		LocalVector<AttachmentReference> input_references;
		LocalVector<AttachmentReference> color_references;
		AttachmentReference depth_stencil_reference;
		AttachmentReference depth_resolve_reference;
		LocalVector<AttachmentReference> resolve_references;
		LocalVector<uint32_t> preserve_attachments;
		AttachmentReference fragment_shading_rate_reference;
		Size2i fragment_shading_rate_texel_size;
	};

	struct SubpassDependency {
		uint32_t src_subpass = 0xffffffff;
		uint32_t dst_subpass = 0xffffffff;
		BitField<PipelineStageBits> src_stages = {};
		BitField<PipelineStageBits> dst_stages = {};
		BitField<BarrierAccessBits> src_access = {};
		BitField<BarrierAccessBits> dst_access = {};
	};

	virtual RenderPassID render_pass_create(VectorView<Attachment> in_attachments, VectorView<Subpass> in_subpasses, VectorView<SubpassDependency> in_subpass_dependencies, uint32_t in_view_count, AttachmentReference in_fragment_density_map_attachment) = 0;
	virtual void render_pass_free(RenderPassID in_render_pass) = 0;

	// ----- COMMANDS -----

	union RenderPassClearValue {
		Color color = {};
		struct {
			float depth;
			uint32_t stencil;
		};

		RenderPassClearValue() {}
	};

	struct AttachmentClear {
		BitField<TextureAspectBits> aspect = {};
		uint32_t color_attachment = 0xffffffff;
		RenderPassClearValue value;
	};

	virtual void command_begin_render_pass(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, FramebufferID in_framebuffer, CommandBufferType in_cmd_buffer_type, const Rect2i &in_rect_arg, VectorView<RenderPassClearValue> in_clear_values) = 0;
	virtual void command_end_render_pass(CommandBufferID in_cmd_buffer) = 0;
	virtual void command_next_render_subpass(CommandBufferID in_cmd_buffer, CommandBufferType in_cmd_buffer_type) = 0;
	virtual void command_render_set_viewport(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_viewports) = 0;
	virtual void command_render_set_scissor(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_scissors) = 0;
	virtual void command_render_clear_attachments(CommandBufferID in_cmd_buffer, VectorView<AttachmentClear> in_attachment_clears, VectorView<Rect2i> in_rects) = 0;

	// Binding.
	virtual void command_bind_render_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) = 0;
	virtual void command_bind_render_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) = 0;

	// Drawing.
	virtual void command_render_draw(CommandBufferID in_cmd_buffer, uint32_t in_vertex_count, uint32_t in_instance_count, uint32_t in_base_vertex, uint32_t in_first_instance) = 0;
	virtual void command_render_draw_indexed(CommandBufferID in_cmd_buffer, uint32_t in_index_count, uint32_t in_instance_count, uint32_t in_first_index, int32_t in_vertex_offset, uint32_t in_first_instance) = 0;
	virtual void command_render_draw_indexed_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) = 0;
	virtual void command_render_draw_indexed_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) = 0;
	virtual void command_render_draw_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) = 0;
	virtual void command_render_draw_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) = 0;

	// Buffer binding.
	virtual void command_render_bind_vertex_buffers(CommandBufferID in_cmd_buffer, uint32_t in_binding_count, const BufferID *in_buffers, const uint64_t *in_offsets, uint64_t in_dynamic_offsets) = 0;
	virtual void command_render_bind_index_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, IndexBufferFormat in_format_arg, uint64_t in_offset_arg) = 0;

	// Dynamic state.
	virtual void command_render_set_blend_constants(CommandBufferID in_cmd_buffer, const Color &in_constants) = 0;
	virtual void command_render_set_line_width(CommandBufferID in_cmd_buffer, float in_width_arg) = 0;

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
			VectorView<PipelineSpecializationConstant> in_specialization_constants) = 0;

	/*****************/
	/**** COMPUTE ****/
	/*****************/

	// ----- COMMANDS -----

	virtual void command_begin_compute_pass(CommandBufferID in_cmd_buffer);
	virtual void command_end_compute_pass(CommandBufferID in_cmd_buffer);

	// Binding.
	virtual void command_bind_compute_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) = 0;
	virtual void command_bind_compute_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) = 0;

	// Dispatching.
	virtual void command_compute_dispatch(CommandBufferID in_cmd_buffer, uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) = 0;
	virtual void command_compute_dispatch_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg) = 0;

	// ----- PIPELINE -----

	virtual PipelineID compute_pipeline_create(ShaderID in_shader, VectorView<PipelineSpecializationConstant> in_specialization_constants) = 0;

	/********************/
	/**** RAYTRACING ****/
	/********************/

	// ----- ACCELERATION STRUCTURE -----

	struct AccelerationStructureGeometry {
		BitField<AccelerationStructureGeometryFlagBits> flags = {};
		BufferID vertex_buffer;
		uint32_t vertex_offset = 0;
		uint32_t vertex_stride = 0;
		uint32_t vertex_count = 0;
		DataFormat vertex_format = DATA_FORMAT_MAX;
		BufferID index_buffer;
		uint32_t index_offset = 0;
		uint32_t index_count = 0;
		IndexBufferFormat index_format = {};
	};

	virtual AccelerationStructureID blas_create(VectorView<AccelerationStructureGeometry> in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg) = 0;

	struct AccelerationStructureInstance {
		Transform3D transform;
		uint32_t id = 0;
		uint8_t mask = 0;
		uint32_t hit_sbt_offset = 0;
		BitField<AccelerationStructureInstanceFlagBits> flags = {};
		AccelerationStructureID blas;
	};

	virtual AccelerationStructureID tlas_create(uint32_t in_max_instance_count, BitField<AccelerationStructureFlagBits> in_flags_arg) = 0;
	virtual void acceleration_structure_instance_write(uint8_t *out_driver_instance, const AccelerationStructureInstance &in_instance) = 0;

	virtual void acceleration_structure_free(AccelerationStructureID in_acceleration_structure) = 0;
	virtual uint32_t acceleration_structure_get_scratch_size_bytes(AccelerationStructureID in_acceleration_structure) = 0;

	// ----- PIPELINE -----

	struct PipelineShader {
		ShaderID shader;
		VectorView<PipelineSpecializationConstant> specialization_constants;
		ShaderStage shader_stage = {};
	};

	struct HitGroup {
		uint32_t closest_hit_shader_index = UINT32_MAX;
		uint32_t any_hit_shader_index = UINT32_MAX;
		uint32_t intersection_shader_index = UINT32_MAX;
	};

	virtual RaytracingPipelineID raytracing_pipeline_create(VectorView<PipelineShader> in_shaders, VectorView<uint32_t> in_raygen_shader_indices, VectorView<uint32_t> in_miss_shader_indices, VectorView<HitGroup> in_hit_groups, uint32_t in_max_trace_recursion_depth, ShaderID in_layout_defining_shader) = 0;
	virtual void raytracing_pipeline_free(RaytracingPipelineID in_pipeline) = 0;

	virtual bool raytracing_pipeline_get_shader_group_handles(RaytracingPipelineID in_pipeline, uint32_t in_group_index_offset, VectorView<uint32_t> in_group_indices, uint8_t *out_data_arg, uint32_t in_data_stride_bytes) = 0;

	// ----- COMMANDS -----

	virtual void command_build_blas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer) = 0;
	virtual void command_build_tlas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer, BufferID in_instance_buffer, uint32_t in_instance_offset, uint32_t in_instance_count) = 0;
	virtual void command_bind_raytracing_pipeline(CommandBufferID in_cmd_buffer, RaytracingPipelineID in_pipeline) = 0;
	virtual void command_bind_raytracing_uniform_set(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) = 0;

	struct ShaderBindingTable {
		BufferID buffer;
		uint32_t offset = 0;
		uint32_t stride = 0;
		uint32_t size = 0;
	};

	virtual void command_trace_rays(CommandBufferID in_cmd_buffer, const ShaderBindingTable &in_raygen_sbt, const ShaderBindingTable &in_miss_sbt, const ShaderBindingTable &in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth) = 0;

	/******************/
	/**** CALLBACK ****/
	/******************/

	typedef void (*DriverCallback)(RenderingDeviceDriver *in_driver, CommandBufferID in_command_buffer, void *in_userdata);

	/*****************/
	/**** QUERIES ****/
	/*****************/

	// ----- TIMESTAMP -----

	// Basic.
	virtual QueryPoolID timestamp_query_pool_create(uint32_t in_query_count) = 0;
	virtual void timestamp_query_pool_free(QueryPoolID in_pool_id) = 0;
	virtual void timestamp_query_pool_get_results(QueryPoolID in_pool_id, uint32_t in_query_count, uint64_t *out_results) = 0;
	virtual uint64_t timestamp_query_result_to_time(uint64_t in_result) = 0;

	// Commands.
	virtual void command_timestamp_query_pool_reset(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_query_count) = 0;
	virtual void command_timestamp_write(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_index) = 0;

	/****************/
	/**** LABELS ****/
	/****************/

	virtual void command_begin_label(CommandBufferID in_cmd_buffer, const char *in_label_name, const Color &in_color) = 0;
	virtual void command_end_label(CommandBufferID in_cmd_buffer) = 0;

	// Marks the start/end of a coherent batch of commands. Drivers may use this
	// to flush incidental encoder state (e.g. a still-open blit encoder used for
	// housekeeping copies) so subsequent commands start fresh. Default no-op.
	virtual void command_group_begin(CommandBufferID in_cmd_buffer) {}
	virtual void command_group_end(CommandBufferID in_cmd_buffer) {}

	/****************/
	/**** DEBUG *****/
	/****************/
	virtual void command_insert_breadcrumb(CommandBufferID in_cmd_buffer, uint32_t in_data_arg) = 0;

	/********************/
	/**** SUBMISSION ****/
	/********************/

	virtual void begin_segment(uint32_t in_frame_index, uint32_t in_frames_drawn) = 0;
	virtual void end_segment() = 0;

	/**************/
	/**** MISC ****/
	/**************/

	enum ObjectType {
		OBJECT_TYPE_TEXTURE,
		OBJECT_TYPE_SAMPLER,
		OBJECT_TYPE_BUFFER,
		OBJECT_TYPE_SHADER,
		OBJECT_TYPE_UNIFORM_SET,
		OBJECT_TYPE_PIPELINE,
		OBJECT_TYPE_ACCELERATION_STRUCTURE,
		OBJECT_TYPE_RAYTRACING_PIPELINE,
	};

	struct MultiviewCapabilities {
		bool is_supported = false;
		bool geometry_shader_is_supported = false;
		bool tessellation_shader_is_supported = false;
		uint32_t max_view_count = 0;
		uint32_t max_instance_count = 0;
	};

	struct FragmentShadingRateCapabilities {
		Size2i min_texel_size;
		Size2i max_texel_size;
		Size2i max_fragment_size;
		bool pipeline_supported = false;
		bool primitive_supported = false;
		bool attachment_supported = false;
	};

	struct FragmentDensityMapCapabilities {
		Size2i min_texel_size;
		Size2i max_texel_size;
		Size2i offset_granularity;
		bool attachment_supported = false;
		bool dynamic_attachment_supported = false;
		bool non_subsampled_images_supported = false;
		bool invocations_supported = false;
		bool offset_supported = false;
	};

	enum ApiTrait {
		API_TRAIT_HONORS_PIPELINE_BARRIERS,
		API_TRAIT_SHADER_CHANGE_INVALIDATION,
		API_TRAIT_TEXTURE_TRANSFER_ALIGNMENT,
		API_TRAIT_TEXTURE_DATA_ROW_PITCH_STEP,
		API_TRAIT_SECONDARY_VIEWPORT_SCISSOR,
		API_TRAIT_BUFFER_CLEARS_WITH_COPY_ENGINE,
		API_TRAIT_TEXTURE_CLEARS_WITH_COPY_ENGINE,
		API_TRAIT_USE_GENERAL_IN_COPY_QUEUES,
		API_TRAIT_BUFFERS_REQUIRE_TRANSITIONS,
		API_TRAIT_TEXTURES_REQUIRE_LAYOUT_TRANSITIONS,
		API_TRAIT_TEXTURE_OUTPUTS_REQUIRE_CLEARS,
		API_TRAIT_ACCELERATION_STRUCTURE_INSTANCE_SIZE,
		API_TRAIT_SHADER_GROUP_HANDLE_SIZE,
		API_TRAIT_SHADER_GROUP_BASE_ALIGNMENT,
		API_TRAIT_SHADER_GROUP_HANDLE_ALIGNMENT,
	};

	enum ShaderChangeInvalidation {
		SHADER_CHANGE_INVALIDATION_ALL_BOUND_UNIFORM_SETS,
		// What Vulkan does.
		SHADER_CHANGE_INVALIDATION_INCOMPATIBLE_SETS_PLUS_CASCADE,
		// What D3D12 does.
		SHADER_CHANGE_INVALIDATION_ALL_OR_NONE_ACCORDING_TO_LAYOUT_HASH,
	};

	enum DeviceFamily {
		DEVICE_UNKNOWN,
		DEVICE_OPENGL,
		DEVICE_VULKAN,
		DEVICE_DIRECTX,
		DEVICE_METAL,
		DEVICE_WEBGPU,
	};

	struct Capabilities {
		DeviceFamily device_family = DEVICE_UNKNOWN;
		uint32_t version_major = 1;
		uint32_t version_minor = 0;
	};

	virtual void set_object_name(ObjectType in_type_arg, ID in_driver_id, const String &in_name_arg) = 0;
	virtual uint64_t get_resource_native_handle(DriverResource in_type_arg, ID in_driver_id) = 0;
	virtual uint64_t get_total_memory_used() = 0;
	virtual uint64_t get_lazily_memory_used() = 0;
	virtual uint64_t limit_get(Limit in_limit) = 0;
	virtual uint64_t api_trait_get(ApiTrait in_trait);
	virtual bool has_feature(Features in_feature) = 0;
	virtual const MultiviewCapabilities &get_multiview_capabilities() = 0;
	virtual const FragmentShadingRateCapabilities &get_fragment_shading_rate_capabilities() = 0;
	virtual const FragmentDensityMapCapabilities &get_fragment_density_map_capabilities() = 0;
	virtual String get_api_name() const = 0;
	virtual String get_api_version() const = 0;
	virtual String get_pipeline_cache_uuid() const = 0;
	virtual const Capabilities &get_capabilities() const = 0;
	virtual const RenderingShaderContainerFormat &get_shader_container_format() const = 0;

	virtual bool is_composite_alpha_supported(CommandQueueID in_queue_arg) const { return false; }

	virtual DriverWorkarounds get_driver_workarounds() const { return DriverWorkarounds(); }

	/******************/

	virtual ~RenderingDeviceDriver();
};
