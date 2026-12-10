/**************************************************************************/
/*  rendering_device_driver_webgpu.h                                      */
/**************************************************************************/

#pragma once

#include "backends/webgpu/webgpu_binding.h"
#include "backends/webgpu/webgpu_render_state.h"
#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "systems/rendering/rendering_device_driver.h"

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

	PagedAllocator<BufferInfo, true> buffers;
	PagedAllocator<TextureInfo, true> textures;
	PagedAllocator<SamplerInfo, true> samplers;
	PagedAllocator<VertexFormatInfo, true> vertex_formats;

	uint32_t frame_count = 1;
	uint64_t memory_used = 0;
	Capabilities capabilities;
	MultiviewCapabilities multiview_capabilities;
	FragmentShadingRateCapabilities fragment_shading_rate_capabilities;
	FragmentDensityMapCapabilities fragment_density_map_capabilities;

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
