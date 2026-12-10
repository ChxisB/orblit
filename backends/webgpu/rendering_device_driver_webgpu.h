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

		[[nodiscard]] bool uses(uint32_t p_attachment) const {
			return depth == p_attachment || std::find(colors.begin(), colors.end(), p_attachment) != colors.end() || std::find(resolves.begin(), resolves.end(), p_attachment) != resolves.end() || std::find(inputs.begin(), inputs.end(), p_attachment) != inputs.end();
		}
	};

	// WebGPU orders passes itself, so the dependencies of a render pass are not kept.
	struct RenderPassInfo {
		std::vector<Attachment> attachments;
		std::vector<WebGPU::Format> formats;
		std::vector<RenderSubpassInfo> subpasses;

		// Whether a subpass from p_from up to p_to uses the attachment.
		[[nodiscard]] bool used_between(uint32_t p_from, uint32_t p_to, uint32_t p_attachment) const {
			for (uint32_t i = p_from; i < p_to && i < subpasses.size(); i++) {
				if (subpasses[i].uses(p_attachment)) {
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

	[[nodiscard]] bool _shader_stages_create(ShaderInfo &r_info, const RenderingShaderContainerWebGPU &p_container, std::vector<WebGPU::StageBinding> &r_merged);
	[[nodiscard]] bool _shader_layouts_create(ShaderInfo &r_info, const ShaderReflection &p_reflection, const std::vector<WebGPU::StageBinding> &p_merged);
	[[nodiscard]] bool _uniform_entries(const BoundUniform &p_uniform, LocalVector<SetEntry> &r_entries) const;
	[[nodiscard]] bool _uniform_buffer_entry(const BoundUniform &p_uniform, bool p_dynamic, LocalVector<SetEntry> &r_entries) const;
	[[nodiscard]] std::optional<std::vector<WebGPU::ColorTarget>> _color_targets(const RenderPassInfo &p_pass, const RenderSubpassInfo &p_subpass, VectorView<int32_t> p_slots, const PipelineColorBlendState &p_blend) const;
	[[nodiscard]] bool _depth_stencil_state(const RenderPassInfo &p_pass, const RenderSubpassInfo &p_subpass, const PipelineRasterizationState &p_rasterization, const PipelineDepthStencilState &p_depth_stencil, WebGPU::DepthStencilState &r_state) const;
	void _bake_pass_state(PipelineInfo &r_info, const PipelineColorBlendState &p_blend, const PipelineDepthStencilState &p_depth_stencil, BitField<PipelineDynamicStateFlags> p_dynamic_state) const;
	[[nodiscard]] TextureID _texture_shared_create(const TextureInfo &p_original, const TextureView &p_view, const WebGPU::TextureViewDesc &p_desc);

	void _pass_begin(CommandBufferInfo &r_cb);
	void _pass_color_attachments(CommandBufferInfo &r_cb, std::vector<WebGPU::ColorAttachment> &r_colors);
	[[nodiscard]] bool _pass_depth_attachment(CommandBufferInfo &r_cb, WebGPU::DepthStencilAttachment &r_depth);
	void _prepare_draw(CommandBufferInfo &r_cb, bool p_indexed);
	void _prepare_dispatch(CommandBufferInfo &r_cb);
	// Writes the latest push constants to the ring when they changed, and rebinds group 0 with their offset.
	void _sync_ring(CommandBufferInfo &r_cb, const ShaderInfo &p_shader);
	void _bind_ring_set(CommandBufferInfo &r_cb);
	void _bind_sets(CommandBufferInfo &r_cb, VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_dynamic_offsets);
	[[nodiscard]] uint32_t _set_layout_id(const std::vector<WebGPU::BindGroupLayoutEntry> &p_entries);
	// The group of a set for the layout a shader has at the set index. It is made on the first bind.
	[[nodiscard]] const SetGroup *_set_group(UniformSetInfo &r_set, const ShaderInfo &p_shader, uint32_t p_set_index) const;
	// A render attachment view takes one mip and one layer, so a texture with more gets a view of its first.
	[[nodiscard]] int _attachment_view(CommandBufferInfo &r_cb, const TextureInfo &p_texture);
	[[nodiscard]] int _transient_view(CommandBufferInfo &r_cb, const TextureInfo &p_texture, uint32_t p_mip, uint32_t p_layer);
	void _empty_pass(CommandBufferInfo &r_cb, const WebGPU::ColorAttachment *p_color, const WebGPU::DepthStencilAttachment *p_depth);
	void _upload_range(const BufferInfo &p_buffer, uint64_t p_offset, uint64_t p_size) const;
	[[nodiscard]] BufferTextureRegion _buffer_texture_region(const TextureInfo &p_texture, const BufferTextureCopyRegion &p_region) const;

public:
	Error initialize(uint32_t p_device_index, uint32_t p_frame_count) override;

	BufferID buffer_create(uint64_t p_size, BitField<BufferUsageBits> p_usage, MemoryAllocationType p_allocation_type, uint64_t p_frames_drawn) override;
	bool buffer_set_texel_format(BufferID p_buffer, DataFormat p_format) override;
	void buffer_free(BufferID p_buffer) override;
	uint64_t buffer_get_allocation_size(BufferID p_buffer) override;
	uint8_t *buffer_map(BufferID p_buffer) override;
	void buffer_unmap(BufferID p_buffer) override;
	uint8_t *buffer_persistent_map_advance(BufferID p_buffer, uint64_t p_frames_drawn) override;
	uint64_t buffer_get_dynamic_offsets(Span<BufferID> p_buffers) override;
	void buffer_flush(BufferID p_buffer) override;
	uint64_t buffer_get_device_address(BufferID p_buffer) override;

	TextureID texture_create(const TextureFormat &p_format, const TextureView &p_view) override;
	TextureID texture_create_from_extension(uint64_t p_native_texture, TextureType p_type, DataFormat p_format, uint32_t p_array_layers, bool p_depth_stencil, uint32_t p_mipmaps) override;
	TextureID texture_create_shared(TextureID p_original_texture, const TextureView &p_view) override;
	TextureID texture_create_shared_from_slice(TextureID p_original_texture, const TextureView &p_view, TextureSliceType p_slice_type, uint32_t p_layer, uint32_t p_layers, uint32_t p_mipmap, uint32_t p_mipmaps) override;
	void texture_free(TextureID p_texture) override;
	uint64_t texture_get_allocation_size(TextureID p_texture) override;
	void texture_get_copyable_layout(TextureID p_texture, const TextureSubresource &p_subresource, TextureCopyableLayout *r_layout) override;
	Vector<uint8_t> texture_get_data(TextureID p_texture, uint32_t p_layer) override;
	BitField<TextureUsageBits> texture_get_usages_supported_by_format(DataFormat p_format, bool p_cpu_readable) override;
	bool texture_can_make_shared_with_format(TextureID p_texture, DataFormat p_format, bool &r_raw_reinterpretation) override;

	SamplerID sampler_create(const SamplerState &p_state) override;
	void sampler_free(SamplerID p_sampler) override;
	bool sampler_is_format_supported_for_filter(DataFormat p_format, SamplerFilter p_filter) override;

	VertexFormatID vertex_format_create(Span<VertexAttribute> p_vertex_attribs, const VertexAttributeBindingsMap &p_vertex_bindings) override;
	void vertex_format_free(VertexFormatID p_vertex_format) override;

	ShaderID shader_create_from_container(const Ref<RenderingShaderContainer> &p_shader_container, const Vector<ImmutableSampler> &p_immutable_samplers) override;
	void shader_free(ShaderID p_shader) override;
	void shader_destroy_modules(ShaderID p_shader) override;

	UniformSetID uniform_set_create(VectorView<BoundUniform> p_uniforms, ShaderID p_shader, uint32_t p_set_index, int p_linear_pool_index) override;
	void uniform_set_free(UniformSetID p_uniform_set) override;
	uint32_t uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count) const override;
	void command_uniform_set_prepare_for_use(CommandBufferID p_cmd_buffer, UniformSetID p_uniform_set, ShaderID p_shader, uint32_t p_set_index) override;

	const RenderingShaderContainerFormat &get_shader_container_format() const override;

	RenderPassID render_pass_create(VectorView<Attachment> p_attachments, VectorView<Subpass> p_subpasses, VectorView<SubpassDependency> p_subpass_dependencies, uint32_t p_view_count, AttachmentReference p_fragment_density_map_attachment) override;
	void render_pass_free(RenderPassID p_render_pass) override;
	FramebufferID framebuffer_create(RenderPassID p_render_pass, VectorView<TextureID> p_attachments, uint32_t p_width, uint32_t p_height) override;
	void framebuffer_free(FramebufferID p_framebuffer) override;

	PipelineID render_pipeline_create(ShaderID p_shader, VertexFormatID p_vertex_format, RenderPrimitive p_render_primitive, PipelineRasterizationState p_rasterization_state, PipelineMultisampleState p_multisample_state, PipelineDepthStencilState p_depth_stencil_state, PipelineColorBlendState p_blend_state, VectorView<int32_t> p_color_attachments, BitField<PipelineDynamicStateFlags> p_dynamic_state, RenderPassID p_render_pass, uint32_t p_render_subpass, VectorView<PipelineSpecializationConstant> p_specialization_constants) override;
	PipelineID compute_pipeline_create(ShaderID p_shader, VectorView<PipelineSpecializationConstant> p_specialization_constants) override;
	void pipeline_free(PipelineID p_pipeline) override;

	void set_object_name(ObjectType p_type, ID p_driver_id, const String &p_name) override;
	uint64_t get_resource_native_handle(DriverResource p_type, ID p_driver_id) override;
	uint64_t get_total_memory_used() override;
	uint64_t get_lazily_memory_used() override;
	uint64_t limit_get(Limit p_limit) override;
	uint64_t api_trait_get(ApiTrait p_trait) override;
	bool has_feature(Features p_feature) override;
	const MultiviewCapabilities &get_multiview_capabilities() override;
	const FragmentShadingRateCapabilities &get_fragment_shading_rate_capabilities() override;
	const FragmentDensityMapCapabilities &get_fragment_density_map_capabilities() override;
	String get_api_name() const override;
	String get_api_version() const override;
	String get_pipeline_cache_uuid() const override;
	const Capabilities &get_capabilities() const override;

	void command_pipeline_barrier(CommandBufferID p_cmd_buffer, BitField<PipelineStageBits> p_src_stages, BitField<PipelineStageBits> p_dst_stages, VectorView<MemoryAccessBarrier> p_memory_barriers, VectorView<BufferBarrier> p_buffer_barriers, VectorView<TextureBarrier> p_texture_barriers, VectorView<AccelerationStructureBarrier> p_acceleration_structure_barriers) override;

	FenceID fence_create() override;
	Error fence_wait(FenceID p_fence) override;
	void fence_free(FenceID p_fence) override;
	SemaphoreID semaphore_create() override;
	void semaphore_free(SemaphoreID p_semaphore) override;

	CommandQueueFamilyID command_queue_family_get(BitField<CommandQueueFamilyBits> p_cmd_queue_family_bits, RenderingContextDriver::SurfaceID p_surface) override;
	CommandQueueID command_queue_create(CommandQueueFamilyID p_cmd_queue_family, bool p_identify_as_main_queue) override;
	Error command_queue_execute_and_present(CommandQueueID p_cmd_queue, VectorView<SemaphoreID> p_wait_semaphores, VectorView<CommandBufferID> p_cmd_buffers, VectorView<SemaphoreID> p_cmd_semaphores, FenceID p_cmd_fence, VectorView<SwapChainID> p_swap_chains) override;
	void command_queue_free(CommandQueueID p_cmd_queue) override;

	CommandPoolID command_pool_create(CommandQueueFamilyID p_cmd_queue_family, CommandBufferType p_cmd_buffer_type) override;
	bool command_pool_reset(CommandPoolID p_cmd_pool) override;
	void command_pool_free(CommandPoolID p_cmd_pool) override;
	CommandBufferID command_buffer_create(CommandPoolID p_cmd_pool) override;
	bool command_buffer_begin(CommandBufferID p_cmd_buffer) override;
	bool command_buffer_begin_secondary(CommandBufferID p_cmd_buffer, RenderPassID p_render_pass, uint32_t p_subpass, FramebufferID p_framebuffer) override;
	void command_buffer_end(CommandBufferID p_cmd_buffer) override;
	void command_buffer_execute_secondary(CommandBufferID p_cmd_buffer, VectorView<CommandBufferID> p_secondary_cmd_buffers) override;

	SwapChainID swap_chain_create(RenderingContextDriver::SurfaceID p_surface) override;
	Error swap_chain_resize(CommandQueueID p_cmd_queue, SwapChainID p_swap_chain, uint32_t p_desired_framebuffer_count) override;
	FramebufferID swap_chain_acquire_framebuffer(CommandQueueID p_cmd_queue, SwapChainID p_swap_chain, bool &r_resize_required) override;
	RenderPassID swap_chain_get_render_pass(SwapChainID p_swap_chain) override;
	DataFormat swap_chain_get_format(SwapChainID p_swap_chain) override;
	ColorSpace swap_chain_get_color_space(SwapChainID p_swap_chain) override;
	bool swap_chain_get_hdr_output_supported(SwapChainID p_swap_chain) override;
	void swap_chain_free(SwapChainID p_swap_chain) override;

	bool pipeline_cache_create(const Vector<uint8_t> &p_data) override;
	void pipeline_cache_free() override;
	size_t pipeline_cache_query_size() override;
	Vector<uint8_t> pipeline_cache_serialize() override;

	void command_clear_buffer(CommandBufferID p_cmd_buffer, BufferID p_buffer, uint64_t p_offset, uint64_t p_size) override;
	void command_copy_buffer(CommandBufferID p_cmd_buffer, BufferID p_src_buffer, BufferID p_dst_buffer, VectorView<BufferCopyRegion> p_regions) override;
	void command_copy_texture(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, VectorView<TextureCopyRegion> p_regions) override;
	void command_resolve_texture(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, uint32_t p_src_layer, uint32_t p_src_mipmap, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, uint32_t p_dst_layer, uint32_t p_dst_mipmap) override;
	void command_clear_color_texture(CommandBufferID p_cmd_buffer, TextureID p_texture, TextureLayout p_texture_layout, const Color &p_color, const TextureSubresourceRange &p_subresources) override;
	void command_clear_depth_stencil_texture(CommandBufferID p_cmd_buffer, TextureID p_texture, TextureLayout p_texture_layout, float p_depth, uint8_t p_stencil, const TextureSubresourceRange &p_subresources) override;
	void command_copy_buffer_to_texture(CommandBufferID p_cmd_buffer, BufferID p_src_buffer, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, VectorView<BufferTextureCopyRegion> p_regions) override;
	void command_copy_texture_to_buffer(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, BufferID p_dst_buffer, VectorView<BufferTextureCopyRegion> p_regions) override;

	void command_bind_push_constants(CommandBufferID p_cmd_buffer, ShaderID p_shader, uint32_t p_first_index, VectorView<uint32_t> p_data) override;

	void command_begin_render_pass(CommandBufferID p_cmd_buffer, RenderPassID p_render_pass, FramebufferID p_framebuffer, CommandBufferType p_cmd_buffer_type, const Rect2i &p_rect, VectorView<RenderPassClearValue> p_clear_values) override;
	void command_end_render_pass(CommandBufferID p_cmd_buffer) override;
	void command_next_render_subpass(CommandBufferID p_cmd_buffer, CommandBufferType p_cmd_buffer_type) override;
	void command_render_set_viewport(CommandBufferID p_cmd_buffer, VectorView<Rect2i> p_viewports) override;
	void command_render_set_scissor(CommandBufferID p_cmd_buffer, VectorView<Rect2i> p_scissors) override;
	void command_render_clear_attachments(CommandBufferID p_cmd_buffer, VectorView<AttachmentClear> p_attachment_clears, VectorView<Rect2i> p_rects) override;
	void command_bind_render_pipeline(CommandBufferID p_cmd_buffer, PipelineID p_pipeline) override;
	void command_bind_render_uniform_sets(CommandBufferID p_cmd_buffer, VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count, uint32_t p_dynamic_offsets) override;
	void command_render_draw(CommandBufferID p_cmd_buffer, uint32_t p_vertex_count, uint32_t p_instance_count, uint32_t p_base_vertex, uint32_t p_first_instance) override;
	void command_render_draw_indexed(CommandBufferID p_cmd_buffer, uint32_t p_index_count, uint32_t p_instance_count, uint32_t p_first_index, int32_t p_vertex_offset, uint32_t p_first_instance) override;
	void command_render_draw_indexed_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, uint32_t p_draw_count, uint32_t p_stride) override;
	void command_render_draw_indexed_indirect_count(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, BufferID p_count_buffer, uint64_t p_count_buffer_offset, uint32_t p_max_draw_count, uint32_t p_stride) override;
	void command_render_draw_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, uint32_t p_draw_count, uint32_t p_stride) override;
	void command_render_draw_indirect_count(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, BufferID p_count_buffer, uint64_t p_count_buffer_offset, uint32_t p_max_draw_count, uint32_t p_stride) override;
	void command_render_bind_vertex_buffers(CommandBufferID p_cmd_buffer, uint32_t p_binding_count, const BufferID *p_buffers, const uint64_t *p_offsets, uint64_t p_dynamic_offsets) override;
	void command_render_bind_index_buffer(CommandBufferID p_cmd_buffer, BufferID p_buffer, IndexBufferFormat p_format, uint64_t p_offset) override;
	void command_render_set_blend_constants(CommandBufferID p_cmd_buffer, const Color &p_constants) override;
	void command_render_set_line_width(CommandBufferID p_cmd_buffer, float p_width) override;

	void command_begin_compute_pass(CommandBufferID p_cmd_buffer) override;
	void command_end_compute_pass(CommandBufferID p_cmd_buffer) override;
	void command_bind_compute_pipeline(CommandBufferID p_cmd_buffer, PipelineID p_pipeline) override;
	void command_bind_compute_uniform_sets(CommandBufferID p_cmd_buffer, VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count, uint32_t p_dynamic_offsets) override;
	void command_compute_dispatch(CommandBufferID p_cmd_buffer, uint32_t p_x_groups, uint32_t p_y_groups, uint32_t p_z_groups) override;
	void command_compute_dispatch_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset) override;

	QueryPoolID timestamp_query_pool_create(uint32_t p_query_count) override;
	void timestamp_query_pool_free(QueryPoolID p_pool_id) override;
	void timestamp_query_pool_get_results(QueryPoolID p_pool_id, uint32_t p_query_count, uint64_t *r_results) override;
	uint64_t timestamp_query_result_to_time(uint64_t p_result) override;
	void command_timestamp_query_pool_reset(CommandBufferID p_cmd_buffer, QueryPoolID p_pool_id, uint32_t p_query_count) override;
	void command_timestamp_write(CommandBufferID p_cmd_buffer, QueryPoolID p_pool_id, uint32_t p_index) override;

	void command_begin_label(CommandBufferID p_cmd_buffer, const char *p_label_name, const Color &p_color) override;
	void command_end_label(CommandBufferID p_cmd_buffer) override;
	void command_insert_breadcrumb(CommandBufferID p_cmd_buffer, uint32_t p_data) override;

	void begin_segment(uint32_t p_frame_index, uint32_t p_frames_drawn) override;
	void end_segment() override;

	AccelerationStructureID blas_create(VectorView<AccelerationStructureGeometry> p_geometries, BitField<AccelerationStructureFlagBits> p_flags) override;
	AccelerationStructureID tlas_create(uint32_t p_max_instance_count, BitField<AccelerationStructureFlagBits> p_flags) override;
	void acceleration_structure_instance_write(uint8_t *r_driver_instance, const AccelerationStructureInstance &p_instance) override;
	void acceleration_structure_free(AccelerationStructureID p_acceleration_structure) override;
	uint32_t acceleration_structure_get_scratch_size_bytes(AccelerationStructureID p_acceleration_structure) override;
	RaytracingPipelineID raytracing_pipeline_create(VectorView<PipelineShader> p_shaders, VectorView<uint32_t> p_raygen_shader_indices, VectorView<uint32_t> p_miss_shader_indices, VectorView<HitGroup> p_hit_groups, uint32_t p_max_trace_recursion_depth, ShaderID p_layout_defining_shader) override;
	void raytracing_pipeline_free(RaytracingPipelineID p_pipeline) override;
	bool raytracing_pipeline_get_shader_group_handles(RaytracingPipelineID p_pipeline, uint32_t p_group_index_offset, VectorView<uint32_t> p_group_indices, uint8_t *r_data, uint32_t p_data_stride_bytes) override;
	void command_build_blas(CommandBufferID p_cmd_buffer, AccelerationStructureID p_acceleration_structure, BufferID p_scratch_buffer) override;
	void command_build_tlas(CommandBufferID p_cmd_buffer, AccelerationStructureID p_acceleration_structure, BufferID p_scratch_buffer, BufferID p_instance_buffer, uint32_t p_instance_offset, uint32_t p_instance_count) override;
	void command_bind_raytracing_pipeline(CommandBufferID p_cmd_buffer, RaytracingPipelineID p_pipeline) override;
	void command_bind_raytracing_uniform_set(CommandBufferID p_cmd_buffer, UniformSetID p_uniform_set, ShaderID p_shader, uint32_t p_set_index) override;
	void command_trace_rays(CommandBufferID p_cmd_buffer, const ShaderBindingTable &p_raygen_sbt, const ShaderBindingTable &p_miss_sbt, const ShaderBindingTable &p_hit_sbt, uint32_t p_width, uint32_t p_height, uint32_t p_depth) override;
};
