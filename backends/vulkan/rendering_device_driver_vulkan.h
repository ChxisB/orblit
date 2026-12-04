/**************************************************************************/
/*  rendering_device_driver_vulkan.h                                      */

#pragma once

#include "backends/vulkan/rendering_context_driver_vulkan.h"
#include "backends/vulkan/rendering_shader_container_vulkan.h"
#include "core/containers/hash_map.h"
#include "core/containers/paged_allocator.h"
#include "core/containers/rb_map.h"
#include "systems/rendering/rendering_device_driver.h"

#ifdef DEBUG_ENABLED
#ifndef _MSC_VER
#define _DEBUG
#endif
#endif
#include <plugins/re-spirv/re-spirv.h>
#include <plugins/vulkan/vk_mem_alloc.h>

#include <backends/vulkan/vulkan.h>

class FileAccess;

// Design principles:
// - Vulkan structs are zero-initialized and fields not requiring a non-zero value are omitted (except in cases where expresivity reasons apply).
class RenderingDeviceDriverVulkan : public RenderingDeviceDriver {
	/*****************/
	/**** GENERIC ****/
	/*****************/

	struct CommandQueue;
	struct SwapChain;
	struct CommandBufferInfo;
	struct RenderPassInfo;
	struct Framebuffer;

	struct Queue {
		VkQueue queue = VK_NULL_HANDLE;
		uint32_t virtual_count = 0;
		BinaryMutex submit_mutex;
	};

	struct SubgroupCapabilities {
		uint32_t size = 0;
		uint32_t min_size = 0;
		uint32_t max_size = 0;
		VkShaderStageFlags supported_stages = 0;
		VkSubgroupFeatureFlags supported_operations = 0;
		VkBool32 quad_operations_in_all_stages = false;
		bool size_control_is_supported = false;

		uint32_t supported_stages_flags_rd() const;
		String supported_stages_desc() const;
		uint32_t supported_operations_flags_rd() const;
		String supported_operations_desc() const;
	};

	struct ShaderCapabilities {
		bool shader_float16_is_supported = false;
		bool shader_int8_is_supported = false;
	};

	struct StorageBufferCapabilities {
		bool storage_buffer_16_bit_access_is_supported = false;
		bool uniform_and_storage_buffer_16_bit_access_is_supported = false;
		bool storage_push_constant_16_is_supported = false;
		bool storage_input_output_16 = false;
	};

	struct AccelerationStructureCapabilities {
		bool acceleration_structure_support = false;
		uint32_t min_acceleration_structure_scratch_offset_alignment = 0;
	};

	struct RaytracingCapabilities {
		bool raytracing_pipeline_support = false;
		uint32_t shader_group_handle_size = 0;
		uint32_t shader_group_handle_alignment = 0;
		uint32_t shader_group_handle_size_aligned = 0;
		uint32_t shader_group_base_alignment = 0;
		bool validation = false;
	};

	struct DeviceFunctions {
		PFN_vkCreateSwapchainKHR CreateSwapchainKHR = nullptr;
		PFN_vkDestroySwapchainKHR DestroySwapchainKHR = nullptr;
		PFN_vkGetSwapchainImagesKHR GetSwapchainImagesKHR = nullptr;
		PFN_vkAcquireNextImageKHR AcquireNextImageKHR = nullptr;
		PFN_vkQueuePresentKHR QueuePresentKHR = nullptr;
		PFN_vkCreateRenderPass2KHR CreateRenderPass2KHR = nullptr;
		PFN_vkCmdEndRenderPass2KHR EndRenderPass2KHR = nullptr;

		// Debug marker extensions.
		PFN_vkCmdDebugMarkerBeginEXT CmdDebugMarkerBeginEXT = nullptr;
		PFN_vkCmdDebugMarkerEndEXT CmdDebugMarkerEndEXT = nullptr;
		PFN_vkCmdDebugMarkerInsertEXT CmdDebugMarkerInsertEXT = nullptr;
		PFN_vkDebugMarkerSetObjectNameEXT DebugMarkerSetObjectNameEXT = nullptr;

		// Debug device fault.
		PFN_vkGetDeviceFaultInfoEXT GetDeviceFaultInfoEXT = nullptr;

		// Raytracing extensions.
		PFN_vkCreateAccelerationStructureKHR CreateAccelerationStructureKHR = nullptr;
		PFN_vkDestroyAccelerationStructureKHR DestroyAccelerationStructureKHR = nullptr;
		PFN_vkGetAccelerationStructureBuildSizesKHR GetAccelerationStructureBuildSizesKHR = nullptr;
		PFN_vkCmdBuildAccelerationStructuresKHR CmdBuildAccelerationStructuresKHR = nullptr;
		PFN_vkCreateRayTracingPipelinesKHR CreateRaytracingPipelinesKHR = nullptr;
		PFN_vkGetRayTracingShaderGroupHandlesKHR GetRayTracingShaderGroupHandlesKHR = nullptr;
		PFN_vkCmdTraceRaysKHR CmdTraceRaysKHR = nullptr;
	};
	// Debug marker extensions.
	VkDebugReportObjectTypeEXT _convert_to_debug_report_objectType(VkObjectType in_object_type);

	VkDevice vk_device = VK_NULL_HANDLE;
	RenderingContextDriverVulkan *context_driver = nullptr;
	RenderingContextDriver::Device context_device = {};
	uint32_t frame_count = 1;
	VkPhysicalDevice physical_device = VK_NULL_HANDLE;
	VkPhysicalDeviceProperties physical_device_properties = {};
	VkPhysicalDeviceFeatures physical_device_features = {};
	VkPhysicalDeviceFeatures requested_device_features = {};
	HashMap<CharString, bool> requested_device_extensions;
	HashSet<CharString> enabled_device_extension_names;
	TightLocalVector<TightLocalVector<Queue>> queue_families;
	TightLocalVector<VkQueueFamilyProperties> queue_family_properties;
	RenderingDeviceDriver::Capabilities device_capabilities;
	SubgroupCapabilities subgroup_capabilities;
	MultiviewCapabilities multiview_capabilities;
	FragmentShadingRateCapabilities fsr_capabilities;
	FragmentDensityMapCapabilities fdm_capabilities;
	ShaderCapabilities shader_capabilities;
	StorageBufferCapabilities storage_buffer_capabilities;
	RenderingShaderContainerFormatVulkan shader_container_format;
	bool buffer_device_address_support = false;
	bool vulkan_memory_model_support = false;
	bool vulkan_memory_model_device_scope_support = false;
	AccelerationStructureCapabilities acceleration_structure_capabilities;
	bool ray_query_support = false;
	RaytracingCapabilities raytracing_capabilities;
	bool pipeline_cache_control_support = false;
	bool device_fault_support = false;
	bool framebuffer_depth_resolve = false;
#if defined(VK_TRACK_DEVICE_MEMORY)
	bool device_memory_report_support = false;
#endif
	bool device_local_host_visible_host_coherent_memory_support = false;
#if defined(SWAPPY_FRAME_PACING_ENABLED)
	// Swappy frame pacer for Android.
	bool swappy_frame_pacer_enable = false;
	uint8_t swappy_mode = 2; // See default value for display/window/frame_pacing/android/swappy_mode.
#endif
	DeviceFunctions device_functions;

	struct PendingFlushes {
		LocalVector<VmaAllocation> allocations;
		LocalVector<VkDeviceSize> offsets;
		LocalVector<VkDeviceSize> sizes;
	};

	PendingFlushes pending_flushes;

	struct PipelineStatistics {
		Ref<FileAccess> file_access;
		Mutex file_access_mutex;
	};

	PipelineStatistics pipeline_statistics;
	DriverWorkarounds driver_workarounds;
	BinaryMutex *powervr_rogue_shader_crash_workaround_mutex = nullptr;

	void _register_requested_device_extension(const CharString &in_extension_name, bool in_required);
	Error _initialize_device_extensions();
	void _check_driver_workarounds(const VkPhysicalDeviceProperties &in_device_properties, const VkPhysicalDeviceDriverPropertiesKHR *in_driver_properties);
	void _get_device_properties();
	Error _check_device_features();
	Error _check_device_capabilities();
	void _choose_vrs_capabilities();
	Error _add_queue_create_info(LocalVector<VkDeviceQueueCreateInfo> &out_queue_create_info);
	Error _initialize_device(const LocalVector<VkDeviceQueueCreateInfo> &in_queue_create_info);
	Error _initialize_allocator();
	Error _initialize_pipeline_cache();
	VkResult _create_render_pass(VkDevice in_device_arg, const VkRenderPassCreateInfo2 *in_create_info, const VkAllocationCallbacks *in_allocator, VkRenderPass *in_render_pass);
	bool _release_image_semaphore(CommandQueue *in_command_queue, uint32_t in_semaphore_index, bool in_release_on_swap_chain);
	bool _recreate_image_semaphore(CommandQueue *in_command_queue, uint32_t in_semaphore_index, bool in_release_on_swap_chain);
	void _set_object_name(VkObjectType in_object_type, uint64_t in_object_handle, String in_object_name);

public:
	Error initialize(uint32_t in_device_index, uint32_t in_frame_count_arg) override final;

private:
	/****************/
	/**** MEMORY ****/
	/****************/

	VmaAllocator allocator = nullptr;
	HashMap<uint32_t, VmaPool> small_allocs_pools;

	VmaPool _find_or_create_small_allocs_pool(uint32_t in_mem_type_index);

private:
#if defined(DEBUG_ENABLED) || defined(DEV_ENABLED)
	// It's a circular buffer.
	BufferID breadcrumb_buffer;
	uint32_t breadcrumb_offset = 0u;
	uint32_t breadcrumb_id = 0u;
#endif

public:
	/*****************/
	/**** BUFFERS ****/
	/*****************/
	struct BufferInfo {
		VkBuffer vk_buffer = VK_NULL_HANDLE;
		struct {
			VmaAllocation handle = nullptr;
			uint64_t size = UINT64_MAX;
		} allocation;
		uint64_t size = 0;
		VkBufferView vk_view = VK_NULL_HANDLE; // For texel buffers.
		// If dynamic buffer, then its range is [0; RenderingDeviceDriverVulkan::frame_count)
		// else it's UINT32_MAX.
		uint32_t frame_idx = UINT32_MAX;

		bool is_dynamic() const { return frame_idx != UINT32_MAX; }
	};

	struct BufferDynamicInfo : BufferInfo {
		uint8_t *persistent_ptr = nullptr;
#ifdef DEBUG_ENABLED
		// For tracking that a persistent buffer isn't mapped twice in the same frame.
		uint64_t last_frame_mapped = 0;
#endif
	};

	virtual BufferID buffer_create(uint64_t in_size_arg, BitField<BufferUsageBits> in_usage, MemoryAllocationType in_allocation_type, uint64_t in_frames_drawn) override final;
	virtual bool buffer_set_texel_format(BufferID in_buffer_arg, DataFormat in_format_arg) override final;
	virtual void buffer_free(BufferID in_buffer_arg) override final;
	virtual uint64_t buffer_get_allocation_size(BufferID in_buffer_arg) override final;
	virtual uint8_t *buffer_map(BufferID in_buffer_arg) override final;
	virtual void buffer_unmap(BufferID in_buffer_arg) override final;
	virtual uint8_t *buffer_persistent_map_advance(BufferID in_buffer_arg, uint64_t in_frames_drawn) override final;
	virtual uint64_t buffer_get_dynamic_offsets(Span<BufferID> in_buffers) override final;
	virtual void buffer_flush(BufferID in_buffer_arg) override final;
	virtual uint64_t buffer_get_device_address(BufferID in_buffer_arg) override final;

	/*****************/
	/**** TEXTURE ****/
	/*****************/

	struct TextureInfo {
		VkImage vk_image = VK_NULL_HANDLE;
		VkImageView vk_view = VK_NULL_HANDLE;
		DataFormat rd_format = DATA_FORMAT_MAX;
		VkImageCreateInfo vk_create_info = {};
		VkImageViewCreateInfo vk_view_create_info = {};
		struct {
			VmaAllocation handle = nullptr;
			VmaAllocationInfo info = {};
		} allocation; // All 0/null if just a view.
		bool is_subsampled = false;
#ifdef DEBUG_ENABLED
		bool created_from_extension = false;
		bool transient = false;
#endif
	};

	VkSampleCountFlagBits _ensure_supported_sample_count(TextureSamples in_requested_sample_count);

public:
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

	/*****************/
	/**** SAMPLER ****/
	/*****************/
public:
	virtual SamplerID sampler_create(const SamplerState &in_state_arg) final override;
	virtual void sampler_free(SamplerID in_sampler) final override;
	virtual bool sampler_is_format_supported_for_filter(DataFormat in_format_arg, SamplerFilter in_filter) override final;

	/**********************/
	/**** VERTEX ARRAY ****/
	/**********************/
private:
	struct VertexFormatInfo {
		TightLocalVector<VkVertexInputBindingDescription> vk_bindings;
		TightLocalVector<VkVertexInputAttributeDescription> vk_attributes;
		VkPipelineVertexInputStateCreateInfo vk_create_info = {};
	};

public:
	virtual VertexFormatID vertex_format_create(Span<VertexAttribute> in_vertex_attribs, const VertexAttributeBindingsMap &in_vertex_bindings) override final;
	virtual void vertex_format_free(VertexFormatID in_vertex_format) override final;

	/******************/
	/**** BARRIERS ****/
	/******************/

	virtual void command_pipeline_barrier(
			CommandBufferID in_cmd_buffer,
			BitField<PipelineStageBits> in_src_stages,
			BitField<PipelineStageBits> in_dst_stages,
			VectorView<MemoryAccessBarrier> in_memory_barriers,
			VectorView<BufferBarrier> in_buffer_barriers,
			VectorView<TextureBarrier> in_texture_barriers,
			VectorView<AccelerationStructureBarrier> in_acceleration_structure_barriers) override final;

	/****************/
	/**** FENCES ****/
	/****************/

private:
	struct Fence {
		VkFence vk_fence = VK_NULL_HANDLE;
		CommandQueue *queue_signaled_from = nullptr;
	};

public:
	virtual FenceID fence_create() override final;
	virtual Error fence_wait(FenceID in_fence) override final;
	virtual void fence_free(FenceID in_fence) override final;

	/********************/
	/**** SEMAPHORES ****/
	/********************/

	virtual SemaphoreID semaphore_create() override final;
	virtual void semaphore_free(SemaphoreID in_semaphore) override final;

	/******************/
	/**** COMMANDS ****/
	/******************/

	// ----- QUEUE FAMILY -----

	virtual CommandQueueFamilyID command_queue_family_get(BitField<CommandQueueFamilyBits> in_cmd_queue_family_bits, RenderingContextDriver::SurfaceID in_surface = 0) override final;

	// ----- QUEUE -----
private:
	struct CommandQueue {
		LocalVector<VkSemaphore> image_semaphores;
		LocalVector<SwapChain *> image_semaphores_swap_chains;
		LocalVector<uint32_t> pending_semaphores_for_execute;
		LocalVector<uint32_t> pending_semaphores_for_fence;
		LocalVector<uint32_t> free_image_semaphores;
		LocalVector<Pair<Fence *, uint32_t>> image_semaphores_for_fences;
		uint32_t queue_family = 0;
		uint32_t queue_index = 0;
	};

public:
	virtual CommandQueueID command_queue_create(CommandQueueFamilyID in_cmd_queue_family, bool in_identify_as_main_queue = false) override final;
	virtual Error command_queue_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) override final;
	virtual void command_queue_free(CommandQueueID in_cmd_queue) override final;

private:
	// ----- POOL -----

	struct CommandPool {
		VkCommandPool vk_command_pool = VK_NULL_HANDLE;
		CommandBufferType buffer_type = COMMAND_BUFFER_TYPE_PRIMARY;
		LocalVector<CommandBufferInfo *> command_buffers_created;
	};

public:
	virtual CommandPoolID command_pool_create(CommandQueueFamilyID in_cmd_queue_family, CommandBufferType in_cmd_buffer_type) override final;
	virtual bool command_pool_reset(CommandPoolID in_cmd_pool) override final;
	virtual void command_pool_free(CommandPoolID in_cmd_pool) override final;

private:
	// ----- BUFFER -----

	struct CommandBufferInfo {
		VkCommandBuffer vk_command_buffer = VK_NULL_HANDLE;
		Framebuffer *active_framebuffer = nullptr;
		RenderPassInfo *active_render_pass = nullptr;
	};

public:
	virtual CommandBufferID command_buffer_create(CommandPoolID in_cmd_pool) override final;
	virtual bool command_buffer_begin(CommandBufferID in_cmd_buffer) override final;
	virtual bool command_buffer_begin_secondary(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, uint32_t in_subpass, FramebufferID in_framebuffer) override final;
	virtual void command_buffer_end(CommandBufferID in_cmd_buffer) override final;
	virtual void command_buffer_execute_secondary(CommandBufferID in_cmd_buffer, VectorView<CommandBufferID> in_secondary_cmd_buffers) override final;

	/********************/
	/**** SWAP CHAIN ****/
	/********************/

private:
	struct SwapChain {
		VkSwapchainKHR vk_swapchain = VK_NULL_HANDLE;
		RenderingContextDriver::SurfaceID surface = RenderingContextDriver::SurfaceID();
		VkFormat format = VK_FORMAT_UNDEFINED;
		VkColorSpaceKHR color_space = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
		RenderingDeviceDriver::ColorSpace rdd_color_space = RenderingDeviceDriver::COLOR_SPACE_REC709_NONLINEAR_SRGB;
		TightLocalVector<VkImage> images;
		TightLocalVector<VkImageView> image_views;
		TightLocalVector<VkSemaphore> present_semaphores;
		TightLocalVector<FramebufferID> framebuffers;
		LocalVector<CommandQueue *> command_queues_acquired;
		LocalVector<uint32_t> command_queues_acquired_semaphores;
		RenderPassID render_pass;
		int pre_transform_rotation_degrees = 0;
		uint32_t image_index = 0;
#ifdef ANDROID_ENABLED
		uint64_t refresh_duration = 0;
#endif
	};

	bool _determine_swap_chain_format(RenderingContextDriver::SurfaceID in_surface, VkFormat &out_format, VkColorSpaceKHR &out_color_space_arg, RenderingDeviceDriver::ColorSpace &out_rdd_color_space);
	void _swap_chain_release(SwapChain *in_swap_chain);

public:
	virtual SwapChainID swap_chain_create(RenderingContextDriver::SurfaceID in_surface) override final;
	virtual Error swap_chain_resize(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, uint32_t in_desired_framebuffer_count) override final;
	virtual FramebufferID swap_chain_acquire_framebuffer(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, bool &out_resize_required) override final;
	virtual RenderPassID swap_chain_get_render_pass(SwapChainID in_swap_chain) override final;
	virtual int swap_chain_get_pre_rotation_degrees(SwapChainID in_swap_chain) override final;
	virtual DataFormat swap_chain_get_format(SwapChainID in_swap_chain) override final;
	virtual ColorSpace swap_chain_get_color_space(SwapChainID in_swap_chain) override final;
	virtual bool swap_chain_get_hdr_output_supported(SwapChainID in_swap_chain) override final;
	virtual void swap_chain_set_max_fps(SwapChainID in_swap_chain, int in_max_fps) override final;
	virtual void swap_chain_free(SwapChainID in_swap_chain) override final;

private:
	/*********************/
	/**** FRAMEBUFFER ****/
	/*********************/

	struct Framebuffer {
		VkFramebuffer vk_framebuffer = VK_NULL_HANDLE;

		// Only filled in if the framebuffer uses a fragment density map with offsets. Unused otherwise.
		uint32_t fragment_density_map_offsets_layers = 0;

		// Only filled in by a framebuffer created by a swap chain. Unused otherwise.
		VkImage swap_chain_image = VK_NULL_HANDLE;
		VkImageSubresourceRange swap_chain_image_subresource_range = {};
		bool swap_chain_acquired = false;
	};

public:
	virtual FramebufferID framebuffer_create(RenderPassID in_render_pass, VectorView<TextureID> in_attachments, uint32_t in_width_arg, uint32_t in_height_arg) override final;
	virtual void framebuffer_free(FramebufferID in_framebuffer) override final;

	/****************/
	/**** SHADER ****/
	/****************/
private:
	struct ShaderInfo {
		String name;
		VkShaderStageFlags vk_push_constant_stages = 0;
		TightLocalVector<VkPipelineShaderStageCreateInfo> vk_stages_create_info;
		TightLocalVector<VkDescriptorSetLayout> vk_descriptor_set_layouts;
		TightLocalVector<respv::Shader> respv_stage_shaders;
		TightLocalVector<Vector<uint8_t>> spirv_stage_bytes;
		TightLocalVector<uint64_t> original_stage_size;
		VkPipelineLayout vk_pipeline_layout = VK_NULL_HANDLE;
	};

public:
	virtual ShaderID shader_create_from_container(const Ref<RenderingShaderContainer> &in_shader_container, const Vector<ImmutableSampler> &in_immutable_samplers) override final;
	virtual void shader_free(ShaderID in_shader) override final;

	virtual void shader_destroy_modules(ShaderID in_shader) override final;
	/*********************/
	/**** UNIFORM SET ****/
	/*********************/

	// Descriptor sets require allocation from a pool.
	// The documentation on how to use pools properly
	// is scarce, and the documentation is strange.
	//
	// Basically, you can mix and match pools as you
	// like, but you'll run into fragmentation issues.
	// Because of this, the recommended approach is to
	// create a pool for every descriptor set type, as
	// this prevents fragmentation.
	//
	// This is implemented here as a having a list of
	// pools (each can contain up to 64 sets) for each
	// set layout. The amount of sets for each type
	// is used as the key.

private:
	static const uint32_t MAX_UNIFORM_POOL_ELEMENT = 65535;

	struct DescriptorSetPoolKey {
		uint16_t uniform_type[UNIFORM_TYPE_MAX] = {};

		bool operator<(const DescriptorSetPoolKey &in_other) const {
			return memcmp(uniform_type, in_other.uniform_type, sizeof(uniform_type)) < 0;
		}
	};

	using DescriptorSetPools = RBMap<DescriptorSetPoolKey, HashMap<VkDescriptorPool, uint32_t>>;
	DescriptorSetPools descriptor_set_pools;
	uint32_t max_descriptor_sets_per_pool = 0;

	HashMap<int, DescriptorSetPools> linear_descriptor_set_pools;
	bool linear_descriptor_pools_enabled = true;
	VkDescriptorPool _descriptor_set_pool_create(const DescriptorSetPoolKey &in_key, bool in_linear_pool);
	void _descriptor_set_pool_unreference(DescriptorSetPools::Iterator in_pool_sets_it, VkDescriptorPool in_vk_descriptor_pool, int in_linear_pool_index);

	// Global flag to toggle usage of immutable sampler when creating pipeline layouts.
	// It cannot change after creating the PSOs, since we need to skipping samplers when creating uniform sets.
	bool immutable_samplers_enabled = true;

	struct UniformSetInfo {
		VkDescriptorSet vk_descriptor_set = VK_NULL_HANDLE;
		VkDescriptorPool vk_descriptor_pool = VK_NULL_HANDLE;
		VkDescriptorPool vk_linear_descriptor_pool = VK_NULL_HANDLE;
		DescriptorSetPools::Iterator pool_sets_it;
		TightLocalVector<const BufferInfo *, uint32_t> dynamic_buffers;
	};

	bool adreno_5xx_empty_descriptor_set_layout_workaround = false;

public:
	virtual UniformSetID uniform_set_create(VectorView<BoundUniform> in_uniforms, ShaderID in_shader, uint32_t in_set_index, int in_linear_pool_index) override final;
	virtual void linear_uniform_set_pools_reset(int in_linear_pool_index) override final;
	virtual void uniform_set_free(UniformSetID in_uniform_set) override final;
	virtual bool uniform_sets_have_linear_pools() const override final;
	virtual uint32_t uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count) const override final;

	// ----- COMMANDS -----

	virtual void command_uniform_set_prepare_for_use(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) override final;

	/******************/
	/**** TRANSFER ****/
	/******************/

	virtual void command_clear_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) override final;
	virtual void command_copy_buffer(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, BufferID in_dst_buffer, VectorView<BufferCopyRegion> in_regions) override final;

	virtual void command_copy_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<TextureCopyRegion> in_regions) override final;
	virtual void command_resolve_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) override final;
	virtual void command_clear_color_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, const Color &in_color, const TextureSubresourceRange &in_subresources) override final;
	virtual void command_clear_depth_stencil_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const TextureSubresourceRange &in_subresources) override final;

	virtual void command_copy_buffer_to_texture(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<BufferTextureCopyRegion> in_regions) override final;
	virtual void command_copy_texture_to_buffer(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, BufferID in_dst_buffer, VectorView<BufferTextureCopyRegion> in_regions) override final;

	/******************/
	/**** PIPELINE ****/
	/******************/
private:
	struct PipelineCacheHeader {
		uint32_t magic = 0;
		uint32_t data_size = 0;
		uint64_t data_hash = 0;
		uint32_t vendor_id = 0;
		uint32_t device_id = 0;
		uint32_t driver_version = 0;
		uint8_t uuid[VK_UUID_SIZE] = {};
		uint8_t driver_abi = 0;
	};

	struct PipelineCache {
		String file_path;
		size_t current_size = 0;
		Vector<uint8_t> buffer; // Header then data.
		VkPipelineCache vk_cache = VK_NULL_HANDLE;
	};

	static int caching_instance_count;
	PipelineCache pipelines_cache;
	String pipeline_cache_id;
	HashMap<uint64_t, bool> has_comp_alpha;

public:
	virtual void pipeline_free(PipelineID in_pipeline) override final;

	// ----- BINDING -----

	virtual void command_bind_push_constants(CommandBufferID in_cmd_buffer, ShaderID in_shader, uint32_t in_first_index, VectorView<uint32_t> in_data_arg) override final;

	// ----- CACHE -----

	virtual bool pipeline_cache_create(const Vector<uint8_t> &in_data_arg) override final;
	virtual void pipeline_cache_free() override final;
	virtual size_t pipeline_cache_query_size() override final;
	virtual Vector<uint8_t> pipeline_cache_serialize() override final;

	/*******************/
	/**** RENDERING ****/
	/*******************/

private:
	// ----- SUBPASS -----

	struct RenderPassInfo {
		VkRenderPass vk_render_pass = VK_NULL_HANDLE;
		bool uses_fragment_density_map = false;
	};

public:
	virtual RenderPassID render_pass_create(VectorView<Attachment> in_attachments, VectorView<Subpass> in_subpasses, VectorView<SubpassDependency> in_subpass_dependencies, uint32_t in_view_count, AttachmentReference in_fragment_density_map_attachment) override final;
	virtual void render_pass_free(RenderPassID in_render_pass) override final;

	// ----- COMMANDS -----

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

	/*****************/
	/**** COMPUTE ****/
	/*****************/

	// ----- COMMANDS -----

	// Binding.
	virtual void command_bind_compute_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) override final;
	virtual void command_bind_compute_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) override final;

	// Dispatching.
	virtual void command_compute_dispatch(CommandBufferID in_cmd_buffer, uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) override final;
	virtual void command_compute_dispatch_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg) override final;

	// ----- PIPELINE -----

	virtual PipelineID compute_pipeline_create(ShaderID in_shader, VectorView<PipelineSpecializationConstant> in_specialization_constants) override final;

	/********************/
	/**** RAYTRACING ****/
	/********************/

	// ----- ACCELERATION STRUCTURE -----

	struct AccelerationStructureInfo {
		VkAccelerationStructureKHR vk_acceleration_structure = VK_NULL_HANDLE;
		// Buffer used for the structure
		RenderingDeviceDriver::BufferID buffer;

		// Alignment of the scratch buffer for building the structure
		uint32_t scratch_alignment;
		// Size of the scratch buffer for building the structure
		uint32_t scratch_size;

		// Required for building
		TightLocalVector<VkAccelerationStructureGeometryKHR> geometries;
		VkAccelerationStructureBuildGeometryInfoKHR build_info;
		TightLocalVector<VkAccelerationStructureBuildRangeInfoKHR> range_infos;
	};

	virtual AccelerationStructureID blas_create(VectorView<AccelerationStructureGeometry> in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg) override final;
	virtual AccelerationStructureID tlas_create(uint32_t in_max_instance_count, BitField<AccelerationStructureFlagBits> in_flags_arg) override final;
	virtual void acceleration_structure_instance_write(uint8_t *out_driver_instance, const AccelerationStructureInstance &in_instance) override final;
	virtual void acceleration_structure_free(AccelerationStructureID in_acceleration_structure) override final;
	virtual uint32_t acceleration_structure_get_scratch_size_bytes(AccelerationStructureID in_acceleration_structure) override final;

private:
	void _acceleration_structure_create(VkAccelerationStructureTypeKHR in_type_arg, VkAccelerationStructureBuildSizesInfoKHR in_size_info, AccelerationStructureInfo *out_accel_info);

private:
	VkStridedDeviceAddressRegionKHR _sbt_to_vk_strided_device_address_region(const ShaderBindingTable &in_sbt);

public:
	// ----- COMMANDS -----
	virtual void command_build_blas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer) override final;
	virtual void command_build_tlas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer, BufferID in_instance_buffer, uint32_t in_instance_offset, uint32_t in_instance_count) override final;
	virtual void command_bind_raytracing_pipeline(CommandBufferID in_cmd_buffer, RaytracingPipelineID in_pipeline) override final;
	virtual void command_bind_raytracing_uniform_set(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) override final;
	virtual void command_trace_rays(CommandBufferID in_cmd_buffer, const ShaderBindingTable &in_raygen_sbt, const ShaderBindingTable &in_miss_sbt, const ShaderBindingTable &in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth) override final;

public:
	// ----- PIPELINE -----
	virtual RaytracingPipelineID raytracing_pipeline_create(VectorView<PipelineShader> in_shaders, VectorView<uint32_t> in_raygen_shader_indices, VectorView<uint32_t> in_miss_shader_indices, VectorView<HitGroup> in_hit_groups, uint32_t in_max_trace_recursion_depth, ShaderID in_layout_defining_shader) override final;
	virtual void raytracing_pipeline_free(RaytracingPipelineID in_pipeline) override final;

	virtual bool raytracing_pipeline_get_shader_group_handles(RaytracingPipelineID in_pipeline, uint32_t in_group_index_offset, VectorView<uint32_t> in_group_indices, uint8_t *out_data_arg, uint32_t in_data_stride_bytes) override final;

	/*****************/
	/**** QUERIES ****/
	/*****************/

	// ----- TIMESTAMP -----

	// Basic.
	virtual QueryPoolID timestamp_query_pool_create(uint32_t in_query_count) override final;
	virtual void timestamp_query_pool_free(QueryPoolID in_pool_id) override final;
	virtual void timestamp_query_pool_get_results(QueryPoolID in_pool_id, uint32_t in_query_count, uint64_t *out_results) override final;
	virtual uint64_t timestamp_query_result_to_time(uint64_t in_result) override final;

	// Commands.
	virtual void command_timestamp_query_pool_reset(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_query_count) override final;
	virtual void command_timestamp_write(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_index) override final;

	/****************/
	/**** LABELS ****/
	/****************/

	virtual void command_begin_label(CommandBufferID in_cmd_buffer, const char *in_label_name, const Color &in_color) override final;
	virtual void command_end_label(CommandBufferID in_cmd_buffer) override final;

	/****************/
	/**** DEBUG *****/
	/****************/
	virtual void command_insert_breadcrumb(CommandBufferID in_cmd_buffer, uint32_t in_data_arg) override final;
	void print_lost_device_info();
	void on_device_lost() const;
	static String get_vulkan_result(VkResult err);

	/********************/
	/**** SUBMISSION ****/
	/********************/

	virtual void begin_segment(uint32_t in_frame_index, uint32_t in_frames_drawn) override final;
	virtual void end_segment() override final;

	/**************/
	/**** MISC ****/
	/**************/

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
	virtual String get_api_name() const override final;
	virtual String get_api_version() const override final;
	virtual String get_pipeline_cache_uuid() const override final;
	virtual const Capabilities &get_capabilities() const override final;
	virtual const RenderingShaderContainerFormat &get_shader_container_format() const override final;

	virtual bool is_composite_alpha_supported(CommandQueueID in_queue_arg) const override final;

	virtual DriverWorkarounds get_driver_workarounds() const override final;

private:
	/*********************/
	/**** BOOKKEEPING ****/
	/*********************/

	using VersatileResource = VersatileResourceTemplate<
			BufferInfo,
			TextureInfo,
			VertexFormatInfo,
			ShaderInfo,
			UniformSetInfo,
			RenderPassInfo,
			CommandBufferInfo>;
	PagedAllocator<VersatileResource, true> resources_allocator;

	/******************/

public:
	RenderingDeviceDriverVulkan(RenderingContextDriverVulkan *in_context_driver);
	virtual ~RenderingDeviceDriverVulkan();
};

using VKC = RenderingContextDriverVulkan;
