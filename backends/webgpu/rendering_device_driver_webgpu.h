/**************************************************************************/
/*  rendering_device_driver_webgpu.h                                      */
/**************************************************************************/

#pragma once

#include "backends/webgpu/rendering_shader_container_webgpu.h"
#include "backends/webgpu/webgpu_binding.h"
#include "backends/webgpu/webgpu_render_state.h"
#include "backends/webgpu/webgpu_state_cache.h"
#include "backends/webgpu/wgsl_bindings.h"
#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "systems/rendering/rendering_device_driver.h"

#include <optional>
#include <vector>

// The driver reaches the browser only through webgpu_binding.h. The resource half is here.
// The command half comes with the shader container, so the class is still abstract and cannot be created.
// Stubs for the rest would be overrides that fail.
class RenderingDeviceDriverWebGPU : public RenderingDeviceDriver {
	ORBLIT_SOFTCLASS(RenderingDeviceDriverWebGPU, RenderingDeviceDriver);

	// WebGPU has no mapped memory a render thread can keep. The shadow is the memory RenderingDevice writes.
	struct BufferInfo {
		WebGPU::Buffer gpu;
		LocalVector<uint8_t> shadow;
		// One slice. A dynamic buffer holds one per frame in flight.
		uint64_t size = 0;
		uint32_t slice = 0;
		bool dynamic = false;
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

	struct UniformSetInfo {
		WebGPU::BindGroup group;
		// In binding order, the order WebGPU takes dynamic offsets in.
		std::vector<const BufferInfo *> dynamic_buffers;
		// The ring is a dynamic entry too. It has the last binding, so its offset comes after the others.
		bool has_ring = false;
	};

	// One entry of a bind group, with the buffer when the entry is a dynamic one.
	struct SetEntry {
		WebGPU::BindGroupEntry entry;
		const BufferInfo *dynamic = nullptr;
	};

	struct RenderSubpassInfo {
		// The render pass attachment each color output draws to, or AttachmentReference::UNUSED.
		std::vector<uint32_t> colors;
		// The attachment each color output resolves to, or AttachmentReference::UNUSED.
		std::vector<uint32_t> resolves;
		uint32_t depth = AttachmentReference::UNUSED;
	};

	// WebGPU orders passes itself, so the dependencies of a render pass are not kept.
	struct RenderPassInfo {
		std::vector<Attachment> attachments;
		std::vector<WebGPU::Format> formats;
		std::vector<RenderSubpassInfo> subpasses;
	};

	struct FramebufferInfo {
		const RenderPassInfo *render_pass = nullptr;
		// RenderingDevice owns the textures. A swap chain texture changes under its pointer every frame.
		std::vector<const TextureInfo *> attachments;
		uint32_t width = 0;
		uint32_t height = 0;
	};

	struct PipelineInfo {
		WebGPU::RenderPipeline render;
		WebGPU::ComputePipeline compute;
		const ShaderInfo *shader = nullptr;
		// WebGPU sets these on the pass, not the pipeline. A bind replays the value a static pipeline was made with.
		bool bakes_blend_constant = false;
		float blend_constant[4] = {};
		bool bakes_stencil_reference = false;
		uint32_t stencil_reference = 0;
	};

	PagedAllocator<BufferInfo, true> buffers;
	PagedAllocator<TextureInfo, true> textures;
	PagedAllocator<SamplerInfo, true> samplers;
	PagedAllocator<VertexFormatInfo, true> vertex_formats;
	PagedAllocator<ShaderInfo, true> shaders;
	PagedAllocator<UniformSetInfo, true> uniform_sets;
	PagedAllocator<RenderPassInfo, true> render_passes;
	PagedAllocator<FramebufferInfo, true> framebuffers;
	PagedAllocator<PipelineInfo, true> pipelines;
	RenderingShaderContainerFormatWebGPU shader_container_format;
	std::optional<WebGPU::UniformRing> ring;

	uint32_t frame_count = 1;
	uint64_t memory_used = 0;
	Capabilities capabilities;
	MultiviewCapabilities multiview_capabilities;
	FragmentShadingRateCapabilities fragment_shading_rate_capabilities;
	FragmentDensityMapCapabilities fragment_density_map_capabilities;

	[[nodiscard]] bool _shader_stages_create(ShaderInfo &out_info_arg, const RenderingShaderContainerWebGPU &in_container_arg, std::vector<WebGPU::StageBinding> &out_merged);
	[[nodiscard]] bool _shader_layouts_create(ShaderInfo &out_info_arg, const ShaderReflection &in_reflection, const std::vector<WebGPU::StageBinding> &in_merged);
	[[nodiscard]] bool _uniform_entries(const BoundUniform &in_uniform, const ShaderSetInfo &in_set_arg, LocalVector<SetEntry> &out_entries) const;
	[[nodiscard]] bool _uniform_buffer_entry(const BoundUniform &in_uniform, bool in_dynamic, LocalVector<SetEntry> &out_entries) const;
	[[nodiscard]] std::optional<std::vector<WebGPU::ColorTarget>> _color_targets(const RenderPassInfo &in_pass, const RenderSubpassInfo &in_subpass, VectorView<int32_t> in_slots, const PipelineColorBlendState &in_blend) const;
	[[nodiscard]] bool _depth_stencil_state(const RenderPassInfo &in_pass, const RenderSubpassInfo &in_subpass, const PipelineRasterizationState &in_rasterization, const PipelineDepthStencilState &in_depth_stencil, WebGPU::DepthStencilState &out_state_arg) const;
	void _bake_pass_state(PipelineInfo &out_info_arg, const PipelineColorBlendState &in_blend, const PipelineDepthStencilState &in_depth_stencil, BitField<PipelineDynamicStateFlags> in_dynamic_state) const;
	[[nodiscard]] TextureID _texture_shared_create(const TextureInfo &in_original, const TextureView &in_view, const WebGPU::TextureViewDesc &in_desc_arg);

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
};
