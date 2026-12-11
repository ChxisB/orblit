/**************************************************************************/
/*  rendering_device_driver_webgpu.h                                      */
/**************************************************************************/

#pragma once

#include "backends/webgpu/rendering_context_driver_webgpu.h"
#include "backends/webgpu/rendering_shader_container_webgpu.h"
#include "backends/webgpu/webgpu_binding.h"
#include "backends/webgpu/webgpu_pass_bindings.h"
#include "backends/webgpu/webgpu_render_state.h"
#include "backends/webgpu/webgpu_uniform_ring.h"
#include "backends/webgpu/wgsl_bindings.h"
#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "systems/rendering/rendering_device_driver.h"

#include <algorithm>
#include <deque>
#include <optional>
#include <vector>

// The driver reaches the browser only through webgpu_binding.h. It records commands into a word stream and the
// queue submit runs the stream in one call. The canvas is the swap chain, and the browser presents it.
class RenderingDeviceDriverWebGPU final : public RenderingDeviceDriver {
	ORBLIT_SOFTCLASS(RenderingDeviceDriverWebGPU, RenderingDeviceDriver);

	// WebGPU has no mapped memory a render thread can keep. The shadow is the memory RenderingDevice writes.
	struct BufferInfo {
		WebGPU::Buffer gpu;
		LocalVector<uint8_t> shadow;
		// One slice. A dynamic buffer holds one per frame in flight.
		uint64_t size = 0;
		uint32_t slice = 0;
		bool dynamic = false;
		// A staging buffer. A copy out of it writes the copied range from the shadow, not the whole buffer.
		bool upload = false;
	};

	struct TextureInfo {
		// Only an original texture owns the browser texture. A shared one owns just a view.
		WebGPU::Texture texture;
		WebGPU::TextureView view;
		int native_texture = 0;
		WebGPU::Format format = WebGPU::Format::RGBA8_UNORM;
		// The one other format a view may read an original texture as.
		WebGPU::Format view_format = WebGPU::Format::FORMAT_COUNT;
		WebGPU::ViewDimension dimension = WebGPU::ViewDimension::D2;
		DataFormat rd_format = DATA_FORMAT_MAX;
		uint32_t width = 1;
		uint32_t height = 1;
		uint32_t depth = 1;
		uint32_t layers = 1;
		uint32_t mipmaps = 1;
		uint64_t allocation_size = 0;
		bool owns_texture = false;
	};

	struct SamplerInfo {
		WebGPU::Sampler gpu;
	};

	struct VertexFormatInfo {
		std::vector<WebGPU::VertexBufferLayout> layouts;
	};

	// The vertex, fragment and compute stage, in the order of SHADER_STAGES in the shader file.
	static constexpr uint32_t SHADER_STAGE_COUNT = 3;
	static constexpr uint32_t VERTEX_STAGE = 0;
	static constexpr uint32_t FRAGMENT_STAGE = 1;
	static constexpr uint32_t COMPUTE_STAGE = 2;
	// RenderingDevice packs the frame of each dynamic buffer of a bind into four bits of a 32 bit mask.
	static constexpr uint32_t MAX_DYNAMIC_BUFFERS = 8;
	// Room for the push constants of 8192 draws a frame.
	// The uniform ring hands each draw this many bytes of push constant data.
	static constexpr uint32_t PUSH_CONSTANT_SIZE = 128;
	static constexpr uint32_t RING_CAPACITY = 8192 * WebGPU::UniformRing::ALIGNMENT;

	struct ShaderStageInfo {
		WebGPU::ShaderModule module;
		// A pipeline may only set an override constant its own module declares.
		std::vector<uint32_t> override_ids;
	};

	struct ShaderSetInfo {
		WebGPU::BindGroupLayout layout;
		std::vector<WebGPU::BindGroupLayoutEntry> entries;
		// Sets with equal entries share an id. A uniform set keeps one bind group for each id it meets.
		uint32_t layout_id = 0;
		// WebGPU wants every group of a pipeline bound, so a set the shader leaves out gets an empty one.
		WebGPU::BindGroup empty_group;
	};

	struct ShaderInfo {
		ShaderStageInfo stages[SHADER_STAGE_COUNT];
		std::vector<ShaderSetInfo> sets;
		WebGPU::PipelineLayout pipeline_layout;
		// Push constants sit in a ring buffer at the last binding of group 0.
		bool has_ring = false;
		// Group 0 of a shader that has push constants and nothing else in set 0.
		WebGPU::BindGroup ring_group;
	};

	// One entry of a bind group, with the buffer when the entry is a dynamic one.
	struct SetEntry {
		WebGPU::BindGroupEntry entry;
		const BufferInfo *dynamic = nullptr;
	};

	// The bind group of a uniform set for one layout.
	struct SetGroup {
		uint32_t layout_id = 0;
		WebGPU::BindGroup group;
		// In binding order, the order WebGPU takes dynamic offsets in.
		std::vector<const BufferInfo *> dynamic_buffers;
		// The ring is a dynamic entry too. It has the last binding, so its offset comes after the others.
		bool has_ring = false;
	};

	struct UniformSetInfo {
		// Every resource of the set in binding order. A shader that names only some of them takes a group made from those.
		LocalVector<SetEntry> entries;
		// A deque, because the command buffer keeps a pointer to a group while later binds add more.
		std::deque<SetGroup> groups;
	};

	struct RenderSubpassInfo {
		// The render pass attachment each color output draws to, or AttachmentReference::UNUSED.
		std::vector<uint32_t> colors;
		// The attachment each color output resolves to, or AttachmentReference::UNUSED.
		std::vector<uint32_t> resolves;
		// The attachments the subpass reads as input. A shader reads them as plain textures.
		std::vector<uint32_t> inputs;
		uint32_t depth = AttachmentReference::UNUSED;
		bool depth_read_only = false;

		[[nodiscard]] bool uses(uint32_t in_attachment) const {
			return depth == in_attachment || std::find(colors.begin(), colors.end(), in_attachment) != colors.end() || std::find(resolves.begin(), resolves.end(), in_attachment) != resolves.end() || std::find(inputs.begin(), inputs.end(), in_attachment) != inputs.end();
		}
	};

	// WebGPU orders passes itself, so the dependencies of a render pass are not kept.
	struct RenderPassInfo {
		std::vector<Attachment> attachments;
		std::vector<WebGPU::Format> formats;
		std::vector<RenderSubpassInfo> subpasses;

		// Whether a subpass from in_from up to in_to uses the attachment.
		[[nodiscard]] bool used_between(uint32_t in_from, uint32_t in_to, uint32_t in_attachment) const {
			for (uint32_t i = in_from; i < in_to && i < subpasses.size(); i++) {
				if (subpasses[i].uses(in_attachment)) {
					return true;
				}
			}
			return false;
		}
	};

	struct FramebufferInfo {
		const RenderPassInfo *render_pass = nullptr;
		// RenderingDevice owns the textures. A swap chain texture changes under its pointer every frame.
		std::vector<const TextureInfo *> attachments;
		uint32_t width = 0;
		uint32_t height = 0;
	};

	// The browser hands out a new canvas texture every frame, so the framebuffer keeps one backbuffer record and
	// swaps the texture under it. RenderingDevice never frees this framebuffer.
	struct SwapChainInfo {
		RenderingContextDriverWebGPU::Surface *surface = nullptr;
		WebGPU::Format gpu_format = WebGPU::Format::RGBA8_UNORM;
		RenderPassID render_pass;
		TextureInfo backbuffer;
		FramebufferInfo framebuffer;
	};

	struct PipelineInfo {
		WebGPU::RenderPipeline render;
		// A strip topology needs the index format in the pipeline. These are the two a draw can pick.
		WebGPU::RenderPipeline strip16;
		WebGPU::RenderPipeline strip32;
		WebGPU::ComputePipeline compute;
		const ShaderInfo *shader = nullptr;
		// WebGPU sets these on the pass, not the pipeline. A bind replays the value a static pipeline was made with.
		bool bakes_blend_constant = false;
		float blend_constant[4] = {};
		bool bakes_stencil_reference = false;
		uint32_t stencil_reference = 0;
	};

	struct CommandBufferInfo {
		WebGPU::CommandStream stream;
		WebGPU::PassBindings bindings;
		const RenderPassInfo *render_pass = nullptr;
		const FramebufferInfo *framebuffer = nullptr;
		uint32_t subpass = 0;
		LocalVector<RenderPassClearValue> clear_values;
		const PipelineInfo *pipeline = nullptr;
		WebGPU::IndexFormat index_format = WebGPU::IndexFormat::UINT16;
		// The latest push constants and where the ring holds them.
		uint32_t push_data[PUSH_CONSTANT_SIZE / sizeof(uint32_t)] = {};
		uint32_t ring_offset = 0;
		bool ring_dirty = false;
		// Set 0 as RenderingDevice bound it, when it holds the ring. A new offset rebinds it.
		const SetGroup *ring_set = nullptr;
		uint32_t ring_set_offsets[WebGPU::PassBindings::MAX_OFFSETS] = {};
		uint32_t ring_set_offset_count = 0;
		// Views a clear or a resolve makes. The stream names them, so they live until the next begin.
		std::vector<WebGPU::TextureView> transient_views;

		void reset() {
			stream.clear();
			bindings.reset();
			render_pass = nullptr;
			framebuffer = nullptr;
			subpass = 0;
			clear_values.clear();
			pipeline = nullptr;
			index_format = WebGPU::IndexFormat::UINT16;
			ring_offset = 0;
			ring_dirty = false;
			ring_set = nullptr;
			ring_set_offset_count = 0;
			transient_views.clear();
		}
	};

	// A buffer and texture copy region as WebGPU takes it.
	struct BufferTextureRegion {
		WebGPU::TexelCopy texel;
		WebGPU::BufferLayout layout;
		WebGPU::Extent extent;
	};

	struct CommandPoolInfo {
		std::vector<CommandBufferInfo *> buffers;
	};

	PagedAllocator<BufferInfo, true> buffers;
	PagedAllocator<TextureInfo, true> textures;
	PagedAllocator<SamplerInfo, true> samplers;
	PagedAllocator<VertexFormatInfo, true> vertex_formats;
	PagedAllocator<ShaderInfo, true> shaders;
	PagedAllocator<UniformSetInfo, true> uniform_sets;
	PagedAllocator<RenderPassInfo, true> render_passes;
	PagedAllocator<FramebufferInfo, true> framebuffers;
	PagedAllocator<SwapChainInfo, true> swap_chains;
	PagedAllocator<PipelineInfo, true> pipelines;
	PagedAllocator<CommandBufferInfo, true> command_buffers;
	PagedAllocator<CommandPoolInfo, true> command_pools;
	RenderingShaderContainerFormatWebGPU shader_container_format;
	std::optional<WebGPU::UniformRing> ring;
	// The distinct set layouts the shaders made, by ShaderSetInfo::layout_id.
	std::vector<std::vector<WebGPU::BindGroupLayoutEntry>> set_layouts;

	uint32_t frame_count = 1;
	uint64_t memory_used = 0;
	Capabilities capabilities;
	MultiviewCapabilities multiview_capabilities;
	FragmentShadingRateCapabilities fragment_shading_rate_capabilities;
	FragmentDensityMapCapabilities fragment_density_map_capabilities;

	[[nodiscard]] bool _shader_stages_create(ShaderInfo &out_info_arg, const RenderingShaderContainerWebGPU &in_container_arg, std::vector<WebGPU::StageBinding> &out_merged);
	[[nodiscard]] bool _shader_layouts_create(ShaderInfo &out_info_arg, const ShaderReflection &in_reflection, const std::vector<WebGPU::StageBinding> &in_merged);
	[[nodiscard]] bool _uniform_entries(const BoundUniform &in_uniform, LocalVector<SetEntry> &out_entries) const;
	[[nodiscard]] bool _uniform_buffer_entry(const BoundUniform &in_uniform, bool in_dynamic, LocalVector<SetEntry> &out_entries) const;
	[[nodiscard]] std::optional<std::vector<WebGPU::ColorTarget>> _color_targets(const RenderPassInfo &in_pass, const RenderSubpassInfo &in_subpass, VectorView<int32_t> in_slots, const PipelineColorBlendState &in_blend) const;
	[[nodiscard]] bool _depth_stencil_state(const RenderPassInfo &in_pass, const RenderSubpassInfo &in_subpass, const PipelineRasterizationState &in_rasterization, const PipelineDepthStencilState &in_depth_stencil, WebGPU::DepthStencilState &out_state_arg) const;
	void _bake_pass_state(PipelineInfo &out_info_arg, const PipelineColorBlendState &in_blend, const PipelineDepthStencilState &in_depth_stencil, BitField<PipelineDynamicStateFlags> in_dynamic_state) const;
	[[nodiscard]] TextureID _texture_shared_create(const TextureInfo &in_original, const TextureView &in_view, const WebGPU::TextureViewDesc &in_desc_arg);

	void _pass_begin(CommandBufferInfo &out_cb);
	void _pass_color_attachments(CommandBufferInfo &out_cb, std::vector<WebGPU::ColorAttachment> &out_colors);
	[[nodiscard]] bool _pass_depth_attachment(CommandBufferInfo &out_cb, WebGPU::DepthStencilAttachment &out_depth);
	void _prepare_draw(CommandBufferInfo &out_cb, bool in_indexed);
	void _prepare_dispatch(CommandBufferInfo &out_cb);
	// Writes the latest push constants to the ring when they changed, and rebinds group 0 with their offset.
	void _sync_ring(CommandBufferInfo &out_cb, const ShaderInfo &in_shader);
	void _bind_ring_set(CommandBufferInfo &out_cb);
	void _bind_sets(CommandBufferInfo &out_cb, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_dynamic_offsets);
	[[nodiscard]] uint32_t _set_layout_id(const std::vector<WebGPU::BindGroupLayoutEntry> &in_entries);
	// The group of a set for the layout a shader has at the set index. It is made on the first bind.
	[[nodiscard]] const SetGroup *_set_group(UniformSetInfo &out_set, const ShaderInfo &in_shader, uint32_t in_set_index) const;
	// A render attachment view takes one mip and one layer, so a texture with more gets a view of its first.
	[[nodiscard]] int _attachment_view(CommandBufferInfo &out_cb, const TextureInfo &in_texture);
	[[nodiscard]] int _transient_view(CommandBufferInfo &out_cb, const TextureInfo &in_texture, uint32_t in_mip, uint32_t in_layer);
	void _empty_pass(CommandBufferInfo &out_cb, const WebGPU::ColorAttachment *in_color, const WebGPU::DepthStencilAttachment *in_depth);
	void _upload_range(const BufferInfo &in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) const;
	[[nodiscard]] BufferTextureRegion _buffer_texture_region(const TextureInfo &in_texture, const BufferTextureCopyRegion &in_region_arg) const;

public:
	Error initialize(uint32_t in_device_index, uint32_t in_frame_count_arg) override;

	BufferID buffer_create(uint64_t in_size_arg, BitField<BufferUsageBits> in_usage, MemoryAllocationType in_allocation_type, uint64_t in_frames_drawn) override;
	bool buffer_set_texel_format(BufferID in_buffer_arg, DataFormat in_format_arg) override;
	void buffer_free(BufferID in_buffer_arg) override;
	uint64_t buffer_get_allocation_size(BufferID in_buffer_arg) override;
	uint8_t *buffer_map(BufferID in_buffer_arg) override;
	void buffer_unmap(BufferID in_buffer_arg) override;
	uint8_t *buffer_persistent_map_advance(BufferID in_buffer_arg, uint64_t in_frames_drawn) override;
	uint64_t buffer_get_dynamic_offsets(Span<BufferID> in_buffers) override;
	void buffer_flush(BufferID in_buffer_arg) override;
	uint64_t buffer_get_device_address(BufferID in_buffer_arg) override;

	TextureID texture_create(const TextureFormat &in_format_arg, const TextureView &in_view) override;
	TextureID texture_create_from_extension(uint64_t in_native_texture, TextureType in_type_arg, DataFormat in_format_arg, uint32_t in_array_layers, bool in_depth_stencil, uint32_t in_mipmaps) override;
	TextureID texture_create_shared(TextureID in_original_texture, const TextureView &in_view) override;
	TextureID texture_create_shared_from_slice(TextureID in_original_texture, const TextureView &in_view, TextureSliceType in_slice_type, uint32_t in_layer, uint32_t in_layers, uint32_t in_mipmap, uint32_t in_mipmaps) override;
	void texture_free(TextureID in_texture) override;
	uint64_t texture_get_allocation_size(TextureID in_texture) override;
	void texture_get_copyable_layout(TextureID in_texture, const TextureSubresource &in_subresource, TextureCopyableLayout *out_layout) override;
	Vector<uint8_t> texture_get_data(TextureID in_texture, uint32_t in_layer) override;
	BitField<TextureUsageBits> texture_get_usages_supported_by_format(DataFormat in_format_arg, bool in_cpu_readable) override;
	bool texture_can_make_shared_with_format(TextureID in_texture, DataFormat in_format_arg, bool &out_raw_reinterpretation) override;

	SamplerID sampler_create(const SamplerState &in_state_arg) override;
	void sampler_free(SamplerID in_sampler) override;
	bool sampler_is_format_supported_for_filter(DataFormat in_format_arg, SamplerFilter in_filter) override;

	VertexFormatID vertex_format_create(Span<VertexAttribute> in_vertex_attribs, const VertexAttributeBindingsMap &in_vertex_bindings) override;
	void vertex_format_free(VertexFormatID in_vertex_format) override;

	ShaderID shader_create_from_container(const Ref<RenderingShaderContainer> &in_shader_container, const Vector<ImmutableSampler> &in_immutable_samplers) override;
	void shader_free(ShaderID in_shader) override;
	void shader_destroy_modules(ShaderID in_shader) override;

	UniformSetID uniform_set_create(VectorView<BoundUniform> in_uniforms, ShaderID in_shader, uint32_t in_set_index, int in_linear_pool_index) override;
	void uniform_set_free(UniformSetID in_uniform_set) override;
	uint32_t uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count) const override;
	void command_uniform_set_prepare_for_use(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) override;

	const RenderingShaderContainerFormat &get_shader_container_format() const override;

	RenderPassID render_pass_create(VectorView<Attachment> in_attachments, VectorView<Subpass> in_subpasses, VectorView<SubpassDependency> in_subpass_dependencies, uint32_t in_view_count, AttachmentReference in_fragment_density_map_attachment) override;
	void render_pass_free(RenderPassID in_render_pass) override;
	FramebufferID framebuffer_create(RenderPassID in_render_pass, VectorView<TextureID> in_attachments, uint32_t in_width_arg, uint32_t in_height_arg) override;
	void framebuffer_free(FramebufferID in_framebuffer) override;

	PipelineID render_pipeline_create(ShaderID in_shader, VertexFormatID in_vertex_format, RenderPrimitive in_render_primitive, PipelineRasterizationState in_rasterization_state, PipelineMultisampleState in_multisample_state, PipelineDepthStencilState in_depth_stencil_state, PipelineColorBlendState in_blend_state, VectorView<int32_t> in_color_attachments, BitField<PipelineDynamicStateFlags> in_dynamic_state, RenderPassID in_render_pass, uint32_t in_render_subpass, VectorView<PipelineSpecializationConstant> in_specialization_constants) override;
	PipelineID compute_pipeline_create(ShaderID in_shader, VectorView<PipelineSpecializationConstant> in_specialization_constants) override;
	void pipeline_free(PipelineID in_pipeline) override;

	void set_object_name(ObjectType in_type_arg, ID in_driver_id, const String &in_name_arg) override;
	uint64_t get_resource_native_handle(DriverResource in_type_arg, ID in_driver_id) override;
	uint64_t get_total_memory_used() override;
	uint64_t get_lazily_memory_used() override;
	uint64_t limit_get(Limit in_limit) override;
	uint64_t api_trait_get(ApiTrait in_trait) override;
	bool has_feature(Features in_feature) override;
	const MultiviewCapabilities &get_multiview_capabilities() override;
	const FragmentShadingRateCapabilities &get_fragment_shading_rate_capabilities() override;
	const FragmentDensityMapCapabilities &get_fragment_density_map_capabilities() override;
	String get_api_name() const override;
	String get_api_version() const override;
	String get_pipeline_cache_uuid() const override;
	const Capabilities &get_capabilities() const override;

	void command_pipeline_barrier(CommandBufferID in_cmd_buffer, BitField<PipelineStageBits> in_src_stages, BitField<PipelineStageBits> in_dst_stages, VectorView<MemoryAccessBarrier> in_memory_barriers, VectorView<BufferBarrier> in_buffer_barriers, VectorView<TextureBarrier> in_texture_barriers, VectorView<AccelerationStructureBarrier> in_acceleration_structure_barriers) override;

	FenceID fence_create() override;
	Error fence_wait(FenceID in_fence) override;
	void fence_free(FenceID in_fence) override;
	SemaphoreID semaphore_create() override;
	void semaphore_free(SemaphoreID in_semaphore) override;

	CommandQueueFamilyID command_queue_family_get(BitField<CommandQueueFamilyBits> in_cmd_queue_family_bits, RenderingContextDriver::SurfaceID in_surface) override;
	CommandQueueID command_queue_create(CommandQueueFamilyID in_cmd_queue_family, bool in_identify_as_main_queue) override;
	Error command_queue_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) override;
	void command_queue_free(CommandQueueID in_cmd_queue) override;

	CommandPoolID command_pool_create(CommandQueueFamilyID in_cmd_queue_family, CommandBufferType in_cmd_buffer_type) override;
	bool command_pool_reset(CommandPoolID in_cmd_pool) override;
	void command_pool_free(CommandPoolID in_cmd_pool) override;
	CommandBufferID command_buffer_create(CommandPoolID in_cmd_pool) override;
	bool command_buffer_begin(CommandBufferID in_cmd_buffer) override;
	bool command_buffer_begin_secondary(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, uint32_t in_subpass, FramebufferID in_framebuffer) override;
	void command_buffer_end(CommandBufferID in_cmd_buffer) override;
	void command_buffer_execute_secondary(CommandBufferID in_cmd_buffer, VectorView<CommandBufferID> in_secondary_cmd_buffers) override;

	SwapChainID swap_chain_create(RenderingContextDriver::SurfaceID in_surface) override;
	Error swap_chain_resize(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, uint32_t in_desired_framebuffer_count) override;
	FramebufferID swap_chain_acquire_framebuffer(CommandQueueID in_cmd_queue, SwapChainID in_swap_chain, bool &out_resize_required) override;
	RenderPassID swap_chain_get_render_pass(SwapChainID in_swap_chain) override;
	DataFormat swap_chain_get_format(SwapChainID in_swap_chain) override;
	ColorSpace swap_chain_get_color_space(SwapChainID in_swap_chain) override;
	bool swap_chain_get_hdr_output_supported(SwapChainID in_swap_chain) override;
	void swap_chain_free(SwapChainID in_swap_chain) override;

	bool pipeline_cache_create(const Vector<uint8_t> &in_data_arg) override;
	void pipeline_cache_free() override;
	size_t pipeline_cache_query_size() override;
	Vector<uint8_t> pipeline_cache_serialize() override;

	void command_clear_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) override;
	void command_copy_buffer(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, BufferID in_dst_buffer, VectorView<BufferCopyRegion> in_regions) override;
	void command_copy_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<TextureCopyRegion> in_regions) override;
	void command_resolve_texture(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) override;
	void command_clear_color_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, const Color &in_color, const TextureSubresourceRange &in_subresources) override;
	void command_clear_depth_stencil_texture(CommandBufferID in_cmd_buffer, TextureID in_texture, TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const TextureSubresourceRange &in_subresources) override;
	void command_copy_buffer_to_texture(CommandBufferID in_cmd_buffer, BufferID in_src_buffer, TextureID in_dst_texture, TextureLayout in_dst_texture_layout, VectorView<BufferTextureCopyRegion> in_regions) override;
	void command_copy_texture_to_buffer(CommandBufferID in_cmd_buffer, TextureID in_src_texture, TextureLayout in_src_texture_layout, BufferID in_dst_buffer, VectorView<BufferTextureCopyRegion> in_regions) override;

	void command_bind_push_constants(CommandBufferID in_cmd_buffer, ShaderID in_shader, uint32_t in_first_index, VectorView<uint32_t> in_data_arg) override;

	void command_begin_render_pass(CommandBufferID in_cmd_buffer, RenderPassID in_render_pass, FramebufferID in_framebuffer, CommandBufferType in_cmd_buffer_type, const Rect2i &in_rect_arg, VectorView<RenderPassClearValue> in_clear_values) override;
	void command_end_render_pass(CommandBufferID in_cmd_buffer) override;
	void command_next_render_subpass(CommandBufferID in_cmd_buffer, CommandBufferType in_cmd_buffer_type) override;
	void command_render_set_viewport(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_viewports) override;
	void command_render_set_scissor(CommandBufferID in_cmd_buffer, VectorView<Rect2i> in_scissors) override;
	void command_render_clear_attachments(CommandBufferID in_cmd_buffer, VectorView<AttachmentClear> in_attachment_clears, VectorView<Rect2i> in_rects) override;
	void command_bind_render_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) override;
	void command_bind_render_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) override;
	void command_render_draw(CommandBufferID in_cmd_buffer, uint32_t in_vertex_count, uint32_t in_instance_count, uint32_t in_base_vertex, uint32_t in_first_instance) override;
	void command_render_draw_indexed(CommandBufferID in_cmd_buffer, uint32_t in_index_count, uint32_t in_instance_count, uint32_t in_first_index, int32_t in_vertex_offset, uint32_t in_first_instance) override;
	void command_render_draw_indexed_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) override;
	void command_render_draw_indexed_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) override;
	void command_render_draw_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) override;
	void command_render_draw_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) override;
	void command_render_bind_vertex_buffers(CommandBufferID in_cmd_buffer, uint32_t in_binding_count, const BufferID *in_buffers, const uint64_t *in_offsets, uint64_t in_dynamic_offsets) override;
	void command_render_bind_index_buffer(CommandBufferID in_cmd_buffer, BufferID in_buffer_arg, IndexBufferFormat in_format_arg, uint64_t in_offset_arg) override;
	void command_render_set_blend_constants(CommandBufferID in_cmd_buffer, const Color &in_constants) override;
	void command_render_set_line_width(CommandBufferID in_cmd_buffer, float in_width_arg) override;

	void command_begin_compute_pass(CommandBufferID in_cmd_buffer) override;
	void command_end_compute_pass(CommandBufferID in_cmd_buffer) override;
	void command_bind_compute_pipeline(CommandBufferID in_cmd_buffer, PipelineID in_pipeline) override;
	void command_bind_compute_uniform_sets(CommandBufferID in_cmd_buffer, VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) override;
	void command_compute_dispatch(CommandBufferID in_cmd_buffer, uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) override;
	void command_compute_dispatch_indirect(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg) override;

	QueryPoolID timestamp_query_pool_create(uint32_t in_query_count) override;
	void timestamp_query_pool_free(QueryPoolID in_pool_id) override;
	void timestamp_query_pool_get_results(QueryPoolID in_pool_id, uint32_t in_query_count, uint64_t *out_results) override;
	uint64_t timestamp_query_result_to_time(uint64_t in_result) override;
	void command_timestamp_query_pool_reset(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_query_count) override;
	void command_timestamp_write(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_index) override;

	void command_begin_label(CommandBufferID in_cmd_buffer, const char *in_label_name, const Color &in_color) override;
	void command_end_label(CommandBufferID in_cmd_buffer) override;
	void command_insert_breadcrumb(CommandBufferID in_cmd_buffer, uint32_t in_data_arg) override;

	void begin_segment(uint32_t in_frame_index, uint32_t in_frames_drawn) override;
	void end_segment() override;

	AccelerationStructureID blas_create(VectorView<AccelerationStructureGeometry> in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg) override;
	AccelerationStructureID tlas_create(uint32_t in_max_instance_count, BitField<AccelerationStructureFlagBits> in_flags_arg) override;
	void acceleration_structure_instance_write(uint8_t *out_driver_instance, const AccelerationStructureInstance &in_instance) override;
	void acceleration_structure_free(AccelerationStructureID in_acceleration_structure) override;
	uint32_t acceleration_structure_get_scratch_size_bytes(AccelerationStructureID in_acceleration_structure) override;
	RaytracingPipelineID raytracing_pipeline_create(VectorView<PipelineShader> in_shaders, VectorView<uint32_t> in_raygen_shader_indices, VectorView<uint32_t> in_miss_shader_indices, VectorView<HitGroup> in_hit_groups, uint32_t in_max_trace_recursion_depth, ShaderID in_layout_defining_shader) override;
	void raytracing_pipeline_free(RaytracingPipelineID in_pipeline) override;
	bool raytracing_pipeline_get_shader_group_handles(RaytracingPipelineID in_pipeline, uint32_t in_group_index_offset, VectorView<uint32_t> in_group_indices, uint8_t *out_data_arg, uint32_t in_data_stride_bytes) override;
	void command_build_blas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer) override;
	void command_build_tlas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer, BufferID in_instance_buffer, uint32_t in_instance_offset, uint32_t in_instance_count) override;
	void command_bind_raytracing_pipeline(CommandBufferID in_cmd_buffer, RaytracingPipelineID in_pipeline) override;
	void command_bind_raytracing_uniform_set(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) override;
	void command_trace_rays(CommandBufferID in_cmd_buffer, const ShaderBindingTable &in_raygen_sbt, const ShaderBindingTable &in_miss_sbt, const ShaderBindingTable &in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth) override;
};
