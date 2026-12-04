/**************************************************************************/
/*  rendering_device_driver_d3d12.h                                       */

#pragma once

#include "backends/d3d12/rendering_shader_container_d3d12.h"
#include "core/containers/a_hash_map.h"
#include "core/containers/hash_map.h"
#include "core/containers/paged_allocator.h"
#include "core/containers/rb_map.h"
#include "core/containers/self_list.h"
#include "systems/rendering/rendering_device_driver.h"

#include <backends/d3d12/d3dx12.h>
#include <wrl/client.h>

#ifdef DEV_ENABLED
#define CUSTOM_INFO_QUEUE_ENABLED 0
#endif

class RenderingContextDriverD3D12;

namespace D3D12MA {
class Allocation;
class Allocator;
class VirtualBlock;
class Pool;
}; // namespace D3D12MA

struct IDXGIAdapter;
struct IDXGISwapChain3;

// Design principles:
// - D3D12 structs are zero-initialized and fields not requiring a non-zero value are omitted (except in cases where expresivity reasons apply).
class RenderingDeviceDriverD3D12 : public RenderingDeviceDriver {
	/*****************/
	/**** GENERIC ****/
	/*****************/

	struct D3D12Format {
		DXGI_FORMAT family = DXGI_FORMAT_UNKNOWN;
		DXGI_FORMAT general_format = DXGI_FORMAT_UNKNOWN;
		UINT swizzle = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		DXGI_FORMAT dsv_format = DXGI_FORMAT_UNKNOWN;
	};

	static const D3D12Format RD_TO_D3D12_FORMAT[RenderingDeviceDriver::DATA_FORMAT_MAX];
	static const DXGI_COLOR_SPACE_TYPE RD_TO_DXGI_COLOR_SPACE_TYPE[RenderingDeviceDriver::COLOR_SPACE_MAX];

	struct DeviceLimits {
		uint64_t max_srvs_per_shader_stage = 0;
		uint64_t max_cbvs_per_shader_stage = 0;
		uint64_t max_samplers_across_all_stages = 0;
		uint64_t max_uavs_across_all_stages = 0;
		uint64_t timestamp_frequency = 0;
	};

	struct SubgroupCapabilities {
		uint32_t size = 0;
		bool wave_ops_supported = false;
		uint32_t supported_stages_flags_rd() const;
		uint32_t supported_operations_flags_rd() const;
	};

	struct ShaderCapabilities {
		D3D_SHADER_MODEL shader_model = (D3D_SHADER_MODEL)0;
		bool native_16bit_ops = false;

		_FORCE_INLINE_ bool buffer_device_address_supported() const {
			return shader_model >= D3D_SHADER_MODEL_6_6;
		}
	};

	struct FormatCapabilities {
		bool relaxed_casting_supported = false;
	};

	struct BarrierCapabilities {
		bool enhanced_barriers_supported = false;
	};

	struct MiscFeaturesSupport {
		bool depth_bounds_supported = false;
		bool uma_supported = false;
		bool gpu_upload_heap_supported = false;
	};

	struct SamplerCapabilities {
		bool aniso_filter_with_point_mip_supported = false;
	};

	RenderingContextDriverD3D12 *context_driver = nullptr;
	RenderingContextDriver::Device context_device;
	Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
	Microsoft::WRL::ComPtr<ID3D12Device> device;
	DeviceLimits device_limits;
	RenderingDeviceDriver::Capabilities device_capabilities;
	uint32_t feature_level = 0; // Major * 10 + minor.
	SubgroupCapabilities subgroup_capabilities;
	RenderingDeviceDriver::MultiviewCapabilities multiview_capabilities;
	FragmentShadingRateCapabilities fsr_capabilities;
	FragmentDensityMapCapabilities fdm_capabilities;
	ShaderCapabilities shader_capabilities;
	FormatCapabilities format_capabilities;
	BarrierCapabilities barrier_capabilities;
	MiscFeaturesSupport misc_features_support;
	SamplerCapabilities sampler_capabilities;
	RenderingShaderContainerFormatD3D12 shader_container_format;
	String pipeline_cache_id;
	D3D12_HEAP_TYPE dynamic_persistent_upload_heap = D3D12_HEAP_TYPE_UPLOAD;

	struct DescriptorHeap {
		struct Allocation {
			uint64_t virtual_alloc_handle = {}; // This is the handle value in "D3D12MA::VirtualAllocation".
			uint64_t offset = UINT64_MAX;
			D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle = {};
			D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle = {};
		};

		Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap;
		D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle = {};
		D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle = {};
		uint32_t increment_size = 0;

		Microsoft::WRL::ComPtr<D3D12MA::VirtualBlock> virtual_block;

		Error initialize(ID3D12Device *in_device_arg, D3D12_DESCRIPTOR_HEAP_TYPE in_type_arg, uint32_t in_num_descriptors, bool in_shader_visible);

		Error allocate(uint32_t in_descriptor_count, Allocation &out_allocation);
		void free(const Allocation &in_allocation);
	};

	// Some IHVs do not allow creating descriptor heaps beyond a certain limit, so they must be pooled.
	struct CPUDescriptorHeapPool {
		struct Allocation : DescriptorHeap::Allocation {
			uint32_t heap_index = UINT_MAX;
		};

		BinaryMutex mutex;
		LocalVector<DescriptorHeap> heaps;

		D3D12_DESCRIPTOR_HEAP_TYPE type = {};
		uint32_t increment_size = 0;

		void initialize(ID3D12Device *in_device_arg, D3D12_DESCRIPTOR_HEAP_TYPE in_type_arg);

		Error allocate(uint32_t in_descriptor_count, ID3D12Device *in_device_arg, Allocation &out_allocation);
		void free(const Allocation &in_allocation);
	};

	DescriptorHeap resource_descriptor_heap;
	BinaryMutex resource_descriptor_heap_mutex;

	DescriptorHeap sampler_descriptor_heap;
	BinaryMutex sampler_descriptor_heap_mutex;

	CPUDescriptorHeapPool resource_descriptor_heap_pool;
	CPUDescriptorHeapPool rtv_descriptor_heap_pool;
	CPUDescriptorHeapPool dsv_descriptor_heap_pool;

	CPUDescriptorHeapPool::Allocation null_rtv_alloc;

	struct {
		Microsoft::WRL::ComPtr<ID3D12CommandSignature> draw;
		Microsoft::WRL::ComPtr<ID3D12CommandSignature> draw_indexed;
		Microsoft::WRL::ComPtr<ID3D12CommandSignature> dispatch;
	} indirect_cmd_signatures;

	static void STDMETHODCALLTYPE _debug_message_func(D3D12_MESSAGE_CATEGORY in_category, D3D12_MESSAGE_SEVERITY in_severity, D3D12_MESSAGE_ID in_id_arg, LPCSTR in_description, void *in_context_arg);
	void _set_object_name(ID3D12Object *in_object, String in_object_name);
	Error _initialize_device();
	Error _check_capabilities();
	Error _get_device_limits();
	Error _initialize_allocator();
	Error _initialize_frames(uint32_t in_frame_count_arg);
	Error _initialize_command_signatures();

public:
	Error initialize(uint32_t in_device_index, uint32_t in_frame_count_arg) override final;

private:
	/****************/
	/**** MEMORY ****/
	/****************/

	Microsoft::WRL::ComPtr<D3D12MA::Allocator> allocator;

	// These pools allow UPLOAD and READBACK heap types to bypass runtime validation
	// for GPU features that are supported in practice, such as ALLOW_UNORDERED_ACCESS.
	Microsoft::WRL::ComPtr<D3D12MA::Pool> custom_upload_pool;
	Microsoft::WRL::ComPtr<D3D12MA::Pool> custom_readback_pool;

	/******************/
	/**** RESOURCE ****/
	/******************/

	struct ResourceInfo {
		struct States {
			// As many subresources as mipmaps * layers; planes (for depth-stencil) are tracked together.
			TightLocalVector<D3D12_RESOURCE_STATES> subresource_states; // Used only if not a view.
			uint32_t last_batch_with_uav_barrier = 0;
		};

		ID3D12Resource *resource = nullptr; // Non-null even if not owned.
		struct {
			Microsoft::WRL::ComPtr<ID3D12Resource> resource;
			Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
			States states;
		} owner_info; // All empty if the resource is not owned.
		States *states_ptr = nullptr; // Own or from another if it doesn't own the D3D12 resource.
	};

	struct BarrierRequest {
		static const uint32_t MAX_GROUPS = 4;
		// Maybe this is too much data to have it locally. Benchmarking may reveal that
		// cache would be used better by having a maximum of local subresource masks and beyond
		// that have an allocated vector with the rest.
		static const uint32_t MAX_SUBRESOURCES = 4096;
		ID3D12Resource *dx_resource = nullptr;
		uint8_t subres_mask_qwords = 0;
		uint8_t planes = 0;
		struct Group {
			D3D12_RESOURCE_STATES states = {};
			static_assert(MAX_SUBRESOURCES % 64 == 0);
			uint64_t subres_mask[MAX_SUBRESOURCES / 64] = {};
		} groups[MAX_GROUPS];
		uint8_t groups_count = 0;
		static const D3D12_RESOURCE_STATES DELETED_GROUP = D3D12_RESOURCE_STATES(0xFFFFFFFFU);
	};

	struct CommandBufferInfo;

	void _resource_transition_batch(CommandBufferInfo *in_command_buffer, ResourceInfo *in_resource, uint32_t in_subresource, uint32_t in_num_planes, D3D12_RESOURCE_STATES in_new_state);
	void _resource_transitions_flush(CommandBufferInfo *in_command_buffer);

	/*****************/
	/**** BUFFERS ****/
	/*****************/

	struct BufferInfo : public ResourceInfo {
		D3D12_GPU_VIRTUAL_ADDRESS gpu_virtual_address = {};
		DataFormat texel_format = DATA_FORMAT_MAX;
		uint64_t size = 0;
		DescriptorHeap::Allocation device_address_uav_alloc = {};
		struct {
			bool is_dynamic : 1; // Only used for tracking (e.g. Vulkan needs these checks).
		} flags = {};

		bool is_dynamic() const { return flags.is_dynamic; }
	};

	struct BufferDynamicInfo : BufferInfo {
		uint32_t frame_idx = UINT32_MAX;
		uint8_t *persistent_ptr = nullptr;
#ifdef DEBUG_ENABLED
		// For tracking that a persistent buffer isn't mapped twice in the same frame.
		uint64_t last_frame_mapped = 0;
#endif
	};

public:
	virtual BufferID buffer_create(uint64_t in_size_arg, BitField<BufferUsageBits> in_usage, MemoryAllocationType in_allocation_type, uint64_t in_frames_drawn) override final;
	virtual bool buffer_set_texel_format(BufferID in_buffer_arg, DataFormat in_format_arg) override final;
	virtual void buffer_free(BufferID in_buffer_arg) override final;
	virtual uint64_t buffer_get_allocation_size(BufferID in_buffer_arg) override final;
	virtual uint8_t *buffer_map(BufferID in_buffer_arg) override final;
	virtual void buffer_unmap(BufferID in_buffer_arg) override final;
	virtual uint8_t *buffer_persistent_map_advance(BufferID in_buffer_arg, uint64_t in_frames_drawn) override final;
	virtual uint64_t buffer_get_dynamic_offsets(Span<BufferID> in_buffers) override final;
	virtual uint64_t buffer_get_device_address(BufferID in_buffer_arg) override final;

	/*****************/
	/**** TEXTURE ****/
	/*****************/
private:
	struct TextureInfo : public ResourceInfo {
		DataFormat format = DATA_FORMAT_MAX;
		CD3DX12_RESOURCE_DESC desc = {};
		uint32_t base_layer = 0;
		uint32_t layers = 0;
		uint32_t base_mip = 0;
		uint32_t mipmaps = 0;

		struct {
			D3D12_SHADER_RESOURCE_VIEW_DESC srv;
			D3D12_UNORDERED_ACCESS_VIEW_DESC uav;
		} view_descs = {};

		TextureInfo *main_texture = nullptr;

#ifdef DEBUG_ENABLED
		bool created_from_extension = false;
#endif
	};

	HashMap<DXGI_FORMAT, uint32_t> format_sample_counts_mask_cache;
	Mutex format_sample_counts_mask_cache_mutex;

	uint32_t _find_max_common_supported_sample_count(VectorView<DXGI_FORMAT> in_formats);
	UINT _compute_component_mapping(const TextureView &in_view);
	UINT _compute_plane_slice(DataFormat in_format_arg, BitField<TextureAspectBits> in_aspect_bits);
	UINT _compute_plane_slice(DataFormat in_format_arg, TextureAspect in_aspect);
	UINT _compute_subresource_from_layers(TextureInfo *in_texture, const TextureSubresourceLayers &in_layers, uint32_t in_layer_offset);

	void _discard_texture_subresources(const TextureInfo *in_tex_info, const CommandBufferInfo *in_cmd_buf_info);

	bool _data_format_is_compressed(DataFormat in_format_arg);

protected:
	virtual bool _unordered_access_supported_by_format(DataFormat in_format_arg);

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

private:
	TextureID _texture_create_shared_from_slice(TextureID in_original_texture, const TextureView &in_view, TextureSliceType in_slice_type, uint32_t in_layer, uint32_t in_layers, uint32_t in_mipmap, uint32_t in_mipmaps);

public:
	/*****************/
	/**** SAMPLER ****/
	/*****************/
private:
	LocalVector<D3D12_SAMPLER_DESC> samplers;

	struct SamplerDescriptorHeapAllocation : DescriptorHeap::Allocation {
		uint32_t key = 0;
		uint32_t use_count = 1;
	};

	RBMap<uint32_t, SamplerDescriptorHeapAllocation> sampler_descriptor_heap_allocations;

public:
	virtual SamplerID sampler_create(const SamplerState &in_state_arg) final override;
	virtual void sampler_free(SamplerID in_sampler) final override;
	virtual bool sampler_is_format_supported_for_filter(DataFormat in_format_arg, SamplerFilter in_filter) override final;

	/**********************/
	/**** VERTEX ARRAY ****/
	/**********************/
private:
	struct VertexFormatInfo {
		TightLocalVector<D3D12_INPUT_ELEMENT_DESC> input_elem_descs;
		TightLocalVector<UINT> vertex_buffer_strides;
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
			VectorView<RenderingDeviceDriver::MemoryAccessBarrier> in_memory_barriers,
			VectorView<RenderingDeviceDriver::BufferBarrier> in_buffer_barriers,
			VectorView<RenderingDeviceDriver::TextureBarrier> in_texture_barriers,
			VectorView<AccelerationStructureBarrier> in_acceleration_structure_barriers) override final;

private:
	/****************/
	/**** FENCES ****/
	/****************/

	struct FenceInfo {
		Microsoft::WRL::ComPtr<ID3D12Fence> d3d_fence = nullptr;
		HANDLE event_handle = nullptr;
		UINT64 fence_value = 0;
	};

public:
	virtual FenceID fence_create() override;
	virtual Error fence_wait(FenceID in_fence) override;
	virtual void fence_free(FenceID in_fence) override;

private:
	/********************/
	/**** SEMAPHORES ****/
	/********************/

	struct SemaphoreInfo {
		Microsoft::WRL::ComPtr<ID3D12Fence> d3d_fence = nullptr;
		UINT64 fence_value = 0;
	};

	virtual SemaphoreID semaphore_create() override;
	virtual void semaphore_free(SemaphoreID in_semaphore) override;

	/******************/
	/**** COMMANDS ****/
	/******************/

	// ----- QUEUE FAMILY -----

	virtual CommandQueueFamilyID command_queue_family_get(BitField<CommandQueueFamilyBits> in_cmd_queue_family_bits, RenderingContextDriver::SurfaceID in_surface = 0) override;

private:
	// ----- QUEUE -----

	struct CommandQueueInfo {
		Microsoft::WRL::ComPtr<ID3D12CommandQueue> d3d_queue;
	};

public:
	virtual CommandQueueID command_queue_create(CommandQueueFamilyID in_cmd_queue_family, bool in_identify_as_main_queue = false) override;
	virtual Error command_queue_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) override;
	virtual void command_queue_free(CommandQueueID in_cmd_queue) override;

private:
	// ----- POOL -----
	struct CommandPoolInfo {
		CommandQueueFamilyID queue_family;
		CommandBufferType buffer_type = COMMAND_BUFFER_TYPE_PRIMARY;
		// Since there are no command pools in D3D12, we need to track the command buffers created by this pool
		// so that we can free them when the pool is freed.
		SelfList<CommandBufferInfo>::List command_buffers;
	};

public:
	virtual CommandPoolID command_pool_create(CommandQueueFamilyID in_cmd_queue_family, CommandBufferType in_cmd_buffer_type) override final;
	virtual bool command_pool_reset(CommandPoolID in_cmd_pool) override final;
	virtual void command_pool_free(CommandPoolID in_cmd_pool) override final;

	// ----- BUFFER -----

private:
	// Belongs to RENDERING-SUBPASS, but needed here.
	struct FramebufferInfo;
	struct RenderPassInfo;
	struct RenderPassState {
		struct AttachmentLayout {
			struct AspectLayout {
				TextureLayout cur_layout = TEXTURE_LAYOUT_UNDEFINED;
				TextureLayout expected_layout = TEXTURE_LAYOUT_UNDEFINED;
			};

			AspectLayout aspect_layouts[TEXTURE_ASPECT_MAX];
		};

		uint32_t current_subpass = UINT32_MAX;
		const FramebufferInfo *fb_info = nullptr;
		const RenderPassInfo *pass_info = nullptr;
		CD3DX12_RECT region_rect = {};
		bool region_is_all = false;
		LocalVector<AttachmentLayout> attachment_layouts;

		const VertexFormatInfo *vf_info = nullptr;
		D3D12_VERTEX_BUFFER_VIEW vertex_buffer_views[D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT] = {};
		uint32_t vertex_buffer_count = 0;
	};

	struct DynParams {
		D3D12_PRIMITIVE_TOPOLOGY primitive_topology = {};
		Color blend_constant;
		float depth_bounds_min = 0.0f;
		float depth_bounds_max = 1.0f;
		uint32_t stencil_reference = 0;
	};

	// Leveraging knowledge of actual usage and D3D12 specifics (namely, command lists from the same allocator
	// can't be freely begun and ended), an allocator per list works better.
	struct CommandBufferInfo {
		// Store a self list reference to be used by the command pool.
		SelfList<CommandBufferInfo> command_buffer_info_elem{ this };

		D3D12_COMMAND_LIST_TYPE list_type = D3D12_COMMAND_LIST_TYPE_DIRECT;
		Microsoft::WRL::ComPtr<ID3D12CommandAllocator> cmd_allocator;
		Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> cmd_list;
		Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList1> cmd_list_1;
		Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList5> cmd_list_5;
		Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList7> cmd_list_7;

		ID3D12PipelineState *graphics_pso = nullptr;
		ID3D12PipelineState *compute_pso = nullptr;

		uint32_t nir_graphics_runtime_data_root_param_idx = UINT32_MAX;
		uint32_t nir_compute_runtime_data_root_param_idx = UINT32_MAX;

		DynParams dyn_params;
		bool pending_dyn_params = true;

		uint32_t graphics_root_signature_crc = 0;
		uint32_t compute_root_signature_crc = 0;

		RenderPassState render_pass_state;
		bool descriptor_heaps_set = false;

		HashMap<ResourceInfo::States *, BarrierRequest> res_barriers_requests;
		LocalVector<D3D12_RESOURCE_BARRIER> res_barriers;
		uint32_t res_barriers_count = 0;
		uint32_t res_barriers_batch = 0;

		CPUDescriptorHeapPool::Allocation uav_alloc;
		CPUDescriptorHeapPool::Allocation rtv_alloc;
		CPUDescriptorHeapPool::Allocation dsv_alloc;
	};

public:
	virtual CommandBufferID command_buffer_create(CommandPoolID in_cmd_pool) override final;
	virtual bool command_buffer_begin(CommandBufferID in_cmd_buffer) override final;
	virtual bool command_buffer_begin_secondary(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, uint32_t in_subpass, FramebufferID in_framebuffer) override final;
	virtual void command_buffer_end(CommandBufferID in_cmd_buffer) override final;
	virtual void command_buffer_execute_secondary(CommandBufferID in_cmd_buffer, VectorView<CommandBufferID> in_secondary_cmd_buffers) override final;

private:
	/********************/
	/**** SWAP CHAIN ****/
	/********************/

	struct SwapChain {
		Microsoft::WRL::ComPtr<IDXGISwapChain3> d3d_swap_chain;
		RenderingContextDriver::SurfaceID surface = RenderingContextDriver::SurfaceID();
		UINT present_flags = 0;
		UINT sync_interval = 1;
		UINT creation_flags = 0;
		RenderPassID render_pass;
		TightLocalVector<ID3D12Resource *> render_targets;
		TightLocalVector<TextureInfo> render_targets_info;
		TightLocalVector<FramebufferID> framebuffers;
		RenderingDeviceDriver::DataFormat data_format = DATA_FORMAT_MAX;
		RenderingDeviceDriver::ColorSpace color_space = COLOR_SPACE_MAX;
	};

	void _swap_chain_release(SwapChain *in_swap_chain);
	void _swap_chain_release_buffers(SwapChain *in_swap_chain);
	RenderPassID _swap_chain_create_render_pass(RenderingDeviceDriver::DataFormat in_format_arg);
	void _determine_swap_chain_format(SwapChain *in_swap_chain, DataFormat &out_format, ColorSpace &out_color_space_arg);

public:
	virtual SwapChainID swap_chain_create(RenderingContextDriver::SurfaceID in_surface) override;
	virtual Error swap_chain_resize(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, uint32_t in_desired_framebuffer_count) override;
	virtual FramebufferID swap_chain_acquire_framebuffer(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, bool &out_resize_required) override;
	virtual RenderPassID swap_chain_get_render_pass(SwapChainID in_swap_chain) override;
	virtual DataFormat swap_chain_get_format(SwapChainID in_swap_chain) override;
	virtual ColorSpace swap_chain_get_color_space(SwapChainID in_swap_chain) override;
	virtual bool swap_chain_get_hdr_output_supported(SwapChainID in_swap_chain) override;
	virtual void swap_chain_free(SwapChainID in_swap_chain) override;

	/*********************/
	/**** FRAMEBUFFER ****/
	/*********************/
private:
	struct FramebufferInfo {
		bool is_screen = false;
		Size2i size;

		TightLocalVector<uint32_t> attachments_handle_inds; // RTV heap index for color; DSV heap index for DSV.
		CPUDescriptorHeapPool::Allocation rtv_alloc;
		CPUDescriptorHeapPool::Allocation dsv_alloc; // Used only for depth-stencil attachments.

		TightLocalVector<TextureID> attachments; // Color and depth-stencil. Used if not screen.
		TextureID vrs_attachment;
	};

	D3D12_RENDER_TARGET_VIEW_DESC _make_rtv_for_texture(const TextureInfo *in_texture_info, uint32_t in_mipmap_offset, uint32_t in_layer_offset, uint32_t in_layers, bool in_add_bases = true);
	D3D12_UNORDERED_ACCESS_VIEW_DESC _make_ranged_uav_for_texture(const TextureInfo *in_texture_info, uint32_t in_mipmap_offset, uint32_t in_layer_offset, uint32_t in_layers, bool in_add_bases = true);
	D3D12_DEPTH_STENCIL_VIEW_DESC _make_dsv_for_texture(const TextureInfo *in_texture_info, uint32_t in_mipmap_offset, uint32_t in_layer_offset, uint32_t in_layers, bool in_add_bases = true);

	FramebufferID _framebuffer_create(RenderPassID in_render_pass, VectorView<TextureID> in_attachments, uint32_t in_width_arg, uint32_t in_height_arg, bool in_is_screen);

public:
	virtual FramebufferID framebuffer_create(RenderPassID in_render_pass, VectorView<TextureID> in_attachments, uint32_t in_width_arg, uint32_t in_height_arg) override final;
	virtual void framebuffer_free(FramebufferID in_framebuffer) override final;

	/****************/
	/**** SHADER ****/
	/****************/

private:
	static const uint32_t ROOT_SIGNATURE_SIZE = 256;
	static const uint32_t PUSH_CONSTANT_SIZE = 128; // Mimicking Vulkan.

	enum {
		// We can only aim to set a maximum here, since depending on the shader
		// there may be more or less root signature free for descriptor tables.
		// Therefore, we'll have to rely on the final check at runtime, when building
		// the root signature structure for a given shader.
		// To be precise, these may be present or not, and their size vary statically:
		// - Push constant (we'll assume this is always present to avoid reserving much
		//   more space for descriptor sets than needed for almost any imaginable case,
		//   given that most shader templates feature push constants).
		// - NIR-DXIL runtime data.
		MAX_UNIFORM_SETS = (ROOT_SIGNATURE_SIZE - PUSH_CONSTANT_SIZE) / sizeof(uint32_t),
	};

	struct ShaderInfo {
		uint32_t dxil_push_constant_size = 0;
		uint32_t nir_runtime_data_root_param_idx = UINT32_MAX;
		PipelineType pipeline_type = PIPELINE_TYPE_RASTERIZATION;

		struct UniformBindingInfo {
			uint32_t stages = 0; // Actual shader stages using the uniform (0 if totally optimized out).
			ResourceClass res_class = RES_CLASS_INVALID;
			UniformType type = UNIFORM_TYPE_MAX;
			uint32_t length = UINT32_MAX;
			bool writable = false;
			uint32_t resource_descriptor_offset = UINT32_MAX;
			uint32_t sampler_descriptor_offset = UINT32_MAX;
			uint32_t root_param_idx = UINT32_MAX;
		};

		struct UniformSet {
			TightLocalVector<UniformBindingInfo> bindings;
			uint32_t resource_root_param_idx = UINT32_MAX;
			uint32_t resource_descriptor_count = 0;
			uint32_t sampler_root_param_idx = UINT32_MAX;
			uint32_t sampler_descriptor_count = 0;
		};

		TightLocalVector<UniformSet> sets;

		struct SpecializationConstant {
			uint32_t constant_id = UINT32_MAX;
			uint32_t int_value = UINT32_MAX;
			uint64_t stages_bit_offsets[D3D12_BITCODE_OFFSETS_NUM_STAGES] = {};
		};

		TightLocalVector<SpecializationConstant> specialization_constants;
		uint32_t spirv_specialization_constants_ids_mask = 0;

		HashMap<ShaderStage, Vector<uint8_t>> stages_bytecode;

		Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
		Microsoft::WRL::ComPtr<ID3D12RootSignatureDeserializer> root_signature_deserializer;
		const D3D12_ROOT_SIGNATURE_DESC *root_signature_desc = nullptr; // Owned by the deserializer.
		uint32_t root_signature_crc = 0;
	};

	bool _shader_apply_specialization_constants(
			const ShaderInfo *in_shader_info,
			VectorView<PipelineSpecializationConstant> in_specialization_constants,
			HashMap<ShaderStage, Vector<uint8_t>> &out_final_stages_bytecode);

public:
	virtual ShaderID shader_create_from_container(const Ref<RenderingShaderContainer> &in_shader_container, const Vector<ImmutableSampler> &in_immutable_samplers) override final;
	virtual uint32_t shader_get_layout_hash(ShaderID in_shader) override final;
	virtual void shader_free(ShaderID in_shader) override final;
	virtual void shader_destroy_modules(ShaderID in_shader) override final;

	/*********************/
	/**** UNIFORM SET ****/
	/*********************/

private:
	struct UniformSetInfo {
		DescriptorHeap::Allocation resource_descriptor_heap_alloc;
		SamplerDescriptorHeapAllocation *sampler_descriptor_heap_alloc = nullptr;

		struct DynamicBuffer {
			const BufferDynamicInfo *info = nullptr;
			uint32_t binding = UINT_MAX;
		};

		TightLocalVector<DynamicBuffer> dynamic_buffers;

		struct StateRequirement {
			ResourceInfo *resource = nullptr;
			bool is_buffer = false;
			D3D12_RESOURCE_STATES states = {};
			uint64_t shader_uniform_idx_mask = 0;
		};

		TightLocalVector<StateRequirement> resource_states;
	};

public:
	virtual UniformSetID uniform_set_create(VectorView<BoundUniform> in_uniforms, ShaderID in_shader, uint32_t in_set_index, int in_linear_pool_index) override final;
	virtual void uniform_set_free(UniformSetID in_uniform_set) override final;
	virtual uint32_t uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count) const override final;

	// ----- COMMANDS -----

	virtual void command_uniform_set_prepare_for_use(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) override final;

private:
	void _command_check_descriptor_sets(CommandBufferID in_cmd_buffer);
	DescriptorHeap::Allocation _command_allocate_per_frame_descriptor();

public:
	/******************/
	/**** TRANSFER ****/
	/******************/

	virtual void command_clear_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) override final;
	virtual void command_copy_buffer(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, BufferID in_dst_buffer, VectorView<BufferCopyRegion> in_regions) override final;

	virtual void command_copy_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<TextureCopyRegion> in_regions) override final;
	virtual void command_resolve_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) override final;
	virtual void command_clear_color_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, const Color &in_color, const TextureSubresourceRange &in_subresources) override final;
	virtual void command_clear_depth_stencil_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const TextureSubresourceRange &in_subresources) override final;

public:
	virtual void command_copy_buffer_to_texture(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<BufferTextureCopyRegion> in_regions) override final;
	virtual void command_copy_texture_to_buffer(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, BufferID in_dst_buffer, VectorView<BufferTextureCopyRegion> in_regions) override final;

	/******************/
	/**** PIPELINE ****/
	/******************/

	struct RenderPipelineInfo {
		const VertexFormatInfo *vf_info = nullptr;
		DynParams dyn_params;
	};

	struct PipelineInfo {
		Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
		const ShaderInfo *shader_info = nullptr;
		RenderPipelineInfo render_info;
	};

	virtual void pipeline_free(PipelineID in_pipeline) override final;

public:
	// ----- BINDING -----

	virtual void command_bind_push_constants(CommandBufferID in_cmd_buffer, ShaderID in_shader, uint32_t in_dst_first_index, VectorView<uint32_t> in_data_arg) override final;

	// ----- CACHE -----

	virtual bool pipeline_cache_create(const Vector<uint8_t> &in_data_arg) override final;
	virtual void pipeline_cache_free() override final;
	virtual size_t pipeline_cache_query_size() override final;
	virtual Vector<uint8_t> pipeline_cache_serialize() override final;

	/*******************/
	/**** RENDERING ****/
	/*******************/

	// ----- SUBPASS -----

private:
	struct RenderPassInfo {
		TightLocalVector<Attachment> attachments;
		TightLocalVector<Subpass> subpasses;
		uint32_t view_count = 0;
		uint32_t max_supported_sample_count = 0;
	};

public:
	virtual RenderPassID render_pass_create(VectorView<Attachment> in_attachments, VectorView<Subpass> in_subpasses, VectorView<SubpassDependency> in_subpass_dependencies, uint32_t in_view_count, AttachmentReference in_fragment_density_map_attachment) override final;
	virtual void render_pass_free(RenderPassID in_render_pass) override final;

	// ----- COMMANDS -----

	virtual void command_begin_render_pass(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, FramebufferID in_framebuffer, CommandBufferType in_cmd_buffer_type, const Rect2i &in_rect_arg, VectorView<RenderPassClearValue> in_clear_values) override final;

private:
	void _render_pass_enhanced_barriers_flush(CommandBufferID in_cmd_buffer);
	void _end_render_pass(CommandBufferID in_cmd_buffer);

public:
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

private:
	void _bind_vertex_buffers(CommandBufferInfo *in_cmd_buf_info);

public:
	// Dynamic state.
	virtual void command_render_set_blend_constants(CommandBufferID in_cmd_buffer, const Color &in_constants) override final;
	virtual void command_render_set_line_width(CommandBufferID in_cmd_buffer, float in_width_arg) override final;

	// ----- PIPELINE -----

public:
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

	// ---- ACCELERATION STRUCTURES ----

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

	/*****************/
	/**** QUERIES ****/
	/*****************/

	// ----- TIMESTAMP -----

private:
	struct TimestampQueryPoolInfo {
		Microsoft::WRL::ComPtr<ID3D12QueryHeap> query_heap;
		uint32_t query_count = 0;
		Microsoft::WRL::ComPtr<D3D12MA::Allocation> results_buffer_allocation;
	};

public:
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

	/********************/
	/**** SUBMISSION ****/
	/********************/
private:
	struct FrameInfo {
		LocalVector<DescriptorHeap::Allocation> descriptor_allocations;
		uint32_t descriptor_allocation_count = 0;
	};
	TightLocalVector<FrameInfo> frames;
	uint32_t frame_idx = 0;
	uint32_t frames_drawn = 0;
	bool segment_begun = false;
	HashMap<uint64_t, bool> has_comp_alpha;

public:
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

	static bool is_in_developer_mode();

private:
	/*********************/
	/**** BOOKKEEPING ****/
	/*********************/

	using VersatileResource = VersatileResourceTemplate<
			BufferInfo,
			TextureInfo,
			TextureInfo,
			TextureInfo,
			VertexFormatInfo,
			CommandBufferInfo,
			FramebufferInfo,
			ShaderInfo,
			UniformSetInfo,
			RenderPassInfo,
			TimestampQueryPoolInfo>;
	PagedAllocator<VersatileResource, true> resources_allocator;

	/******************/

public:
	RenderingDeviceDriverD3D12(RenderingContextDriverD3D12 *in_context_driver);
	virtual ~RenderingDeviceDriverD3D12();
};
