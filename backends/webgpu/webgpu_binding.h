/**************************************************************************/
/*  webgpu_binding.h                                                      */

#pragma once

#include <cstdint>

// The JavaScript side keeps the objects. C++ holds integer handles into its table.
extern "C" {
extern int orblit_js_gpu_request_device(const char *const *in_names, const uint32_t *in_mins, int in_count);
extern int orblit_js_gpu_future_state(int in_future);
extern int orblit_js_gpu_future_result(int in_future);
extern int orblit_js_gpu_future_message(int in_future, char *out_buf_arg, int in_cap);
extern void orblit_js_gpu_release(int in_id_arg);
extern int orblit_js_gpu_live_count();
extern int orblit_js_gpu_error_count();
extern int orblit_js_gpu_last_error(char *out_buf_arg, int in_cap);
extern int orblit_js_gpu_device_limit(const char *in_name_arg);
extern int orblit_js_gpu_device_has_feature(const char *in_name_arg);
extern int orblit_js_gpu_buffer_create(uint32_t in_size_arg, uint32_t in_usage, int in_mapped);
extern void orblit_js_gpu_buffer_write(int in_buffer_arg, uint32_t in_offset_arg, const void *in_src, uint32_t in_size_arg);
extern int orblit_js_gpu_buffer_map_async(int in_buffer_arg, uint32_t in_mode, uint32_t in_offset_arg, uint32_t in_size_arg);
extern void orblit_js_gpu_buffer_mapped_read(int in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg, void *out_dst);
extern void orblit_js_gpu_buffer_unmap(int in_buffer_arg);
extern int orblit_js_gpu_texture_create(const void *in_desc_arg);
extern int orblit_js_gpu_texture_view_create(int in_texture, const void *in_desc_arg);
extern int orblit_js_gpu_canvas_create();
extern int orblit_js_gpu_canvas_preferred_format();
extern void orblit_js_gpu_canvas_configure(int in_canvas, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_format_arg);
extern int orblit_js_gpu_canvas_acquire(int in_canvas);
extern int orblit_js_gpu_sampler_create(const void *in_desc_arg);
extern int orblit_js_gpu_shader_module_create(const char *in_wgsl);
extern int orblit_js_gpu_shader_module_check(int in_module);
extern int orblit_js_gpu_bind_group_layout_create(const void *in_entries, int in_count);
extern int orblit_js_gpu_pipeline_layout_create(const int *in_layouts, int in_count);
extern int orblit_js_gpu_bind_group_create(int in_layout, const void *in_entries, int in_count);
extern int orblit_js_gpu_compute_pipeline_create(int in_layout, int in_module, const char *in_entry, const uint32_t *in_constants);
extern int orblit_js_gpu_compute_pipeline_create_async(int in_layout, int in_module, const char *in_entry, const uint32_t *in_constants);
extern int orblit_js_gpu_command_encoder_create();
extern int orblit_js_gpu_compute_pass_begin(int in_encoder);
extern void orblit_js_gpu_compute_pass_set_pipeline(int in_pass, int in_pipeline);
extern void orblit_js_gpu_compute_pass_set_bind_group(int in_pass, int in_index, int in_group_arg);
extern void orblit_js_gpu_compute_pass_dispatch(int in_pass, uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_z);
extern void orblit_js_gpu_compute_pass_end(int in_pass);
extern void orblit_js_gpu_copy_buffer_to_buffer(int in_encoder, int in_src, int in_dst, const void *in_copy);
extern int orblit_js_gpu_command_encoder_finish(int in_encoder);
extern void orblit_js_gpu_queue_submit(const int *in_commands, int in_count);
extern int orblit_js_gpu_queue_on_done();
extern int orblit_js_gpu_render_pipeline_create(const uint32_t *in_desc_arg, int in_count);
extern int orblit_js_gpu_render_pipeline_create_async(const uint32_t *in_desc_arg, int in_count);
extern void orblit_js_gpu_encode(int in_encoder, const uint32_t *in_words, int in_count);
extern int orblit_js_gpu_bundle_record(const uint32_t *in_desc_arg, int in_desc_count, const uint32_t *in_words, int in_count);
}

namespace WebGPU {

enum class Kind : uint8_t {
	BUFFER,
	TEXTURE,
	TEXTURE_VIEW,
	SAMPLER,
	SHADER_MODULE,
	BIND_GROUP_LAYOUT,
	PIPELINE_LAYOUT,
	BIND_GROUP,
	COMPUTE_PIPELINE,
	COMMAND_ENCODER,
	COMPUTE_PASS,
	COMMAND_BUFFER,
	FUTURE,
	RENDER_PIPELINE,
	RENDER_BUNDLE,
	CANVAS,
};

// Owns one entry of the JavaScript table and releases it in the destructor.
template <Kind K>
class Owner final {
	int id = 0;

public:
	Owner() = default;
	explicit Owner(int in_id_arg) :
			id(in_id_arg) {}
	Owner(const Owner &) = delete;
	Owner &operator=(const Owner &) = delete;
	Owner(Owner &&in_other) noexcept :
			id(in_other.id) {
		in_other.id = 0;
	}
	Owner &operator=(Owner &&in_other) noexcept {
		if (this != &in_other) {
			reset();
			id = in_other.id;
			in_other.id = 0;
		}
		return *this;
	}
	~Owner() { reset(); }

	void reset() {
		if (id != 0) {
			orblit_js_gpu_release(id);
			id = 0;
		}
	}
	// For a call that released the entry itself, such as ending a pass.
	void forget() { id = 0; }
	[[nodiscard]] int get() const { return id; }
	[[nodiscard]] bool is_valid() const { return id != 0; }
};

using Buffer = Owner<Kind::BUFFER>;
using Texture = Owner<Kind::TEXTURE>;
using TextureView = Owner<Kind::TEXTURE_VIEW>;
using Sampler = Owner<Kind::SAMPLER>;
using ShaderModule = Owner<Kind::SHADER_MODULE>;
using BindGroupLayout = Owner<Kind::BIND_GROUP_LAYOUT>;
using PipelineLayout = Owner<Kind::PIPELINE_LAYOUT>;
using BindGroup = Owner<Kind::BIND_GROUP>;
using ComputePipeline = Owner<Kind::COMPUTE_PIPELINE>;
using CommandEncoder = Owner<Kind::COMMAND_ENCODER>;
using ComputePass = Owner<Kind::COMPUTE_PASS>;
using CommandBuffer = Owner<Kind::COMMAND_BUFFER>;
using Future = Owner<Kind::FUTURE>;
using RenderPipeline = Owner<Kind::RENDER_PIPELINE>;
using RenderBundle = Owner<Kind::RENDER_BUNDLE>;
using Canvas = Owner<Kind::CANVAS>;

enum class FutureState : uint8_t {
	PENDING,
	READY,
	FAILED,
};

// The numbers are the WebGPU flag values.
namespace BufferUsage {
constexpr uint32_t MAP_READ = 1;
constexpr uint32_t MAP_WRITE = 2;
constexpr uint32_t COPY_SRC = 4;
constexpr uint32_t COPY_DST = 8;
constexpr uint32_t INDEX = 16;
constexpr uint32_t VERTEX = 32;
constexpr uint32_t UNIFORM = 64;
constexpr uint32_t STORAGE = 128;
constexpr uint32_t INDIRECT = 256;
constexpr uint32_t QUERY_RESOLVE = 512;
} //namespace BufferUsage

namespace TextureUsage {
constexpr uint32_t COPY_SRC = 1;
constexpr uint32_t COPY_DST = 2;
constexpr uint32_t TEXTURE_BINDING = 4;
constexpr uint32_t STORAGE_BINDING = 8;
constexpr uint32_t RENDER_ATTACHMENT = 16;
} //namespace TextureUsage

namespace ShaderStage {
constexpr uint32_t VERTEX = 1;
constexpr uint32_t FRAGMENT = 2;
constexpr uint32_t COMPUTE = 4;
} //namespace ShaderStage

constexpr uint32_t MAP_MODE_READ = 1;
constexpr uint32_t MAP_MODE_WRITE = 2;

// The order matches the format table in library_webgpu.js.
enum class Format : uint32_t {
	RGBA8_UNORM,
	RGBA8_UNORM_SRGB,
	BGRA8_UNORM,
	BGRA8_UNORM_SRGB,
	R8_UNORM,
	RG8_UNORM,
	R16_FLOAT,
	RG16_FLOAT,
	RGBA16_FLOAT,
	R32_FLOAT,
	RG32_FLOAT,
	RGBA32_FLOAT,
	R32_UINT,
	RGBA32_UINT,
	DEPTH16_UNORM,
	DEPTH24_PLUS,
	DEPTH24_PLUS_STENCIL8,
	DEPTH32_FLOAT,
	RGB10A2_UNORM,
	RG11B10_UFLOAT,
	R8_SNORM,
	R8_UINT,
	R8_SINT,
	RG8_SNORM,
	RG8_UINT,
	RG8_SINT,
	RGBA8_SNORM,
	RGBA8_UINT,
	RGBA8_SINT,
	R16_UINT,
	R16_SINT,
	RG16_UINT,
	RG16_SINT,
	RGBA16_UINT,
	RGBA16_SINT,
	R32_SINT,
	RG32_UINT,
	RG32_SINT,
	RGBA32_SINT,
	RGB10A2_UINT,
	RGB9E5_UFLOAT,
	STENCIL8,
	DEPTH32_FLOAT_STENCIL8,
	R16_UNORM,
	R16_SNORM,
	RG16_UNORM,
	RG16_SNORM,
	RGBA16_UNORM,
	RGBA16_SNORM,
	BC1_RGBA_UNORM,
	BC1_RGBA_UNORM_SRGB,
	BC2_RGBA_UNORM,
	BC2_RGBA_UNORM_SRGB,
	BC3_RGBA_UNORM,
	BC3_RGBA_UNORM_SRGB,
	BC4_R_UNORM,
	BC4_R_SNORM,
	BC5_RG_UNORM,
	BC5_RG_SNORM,
	BC6H_RGB_UFLOAT,
	BC6H_RGB_FLOAT,
	BC7_RGBA_UNORM,
	BC7_RGBA_UNORM_SRGB,
	ETC2_RGB8_UNORM,
	ETC2_RGB8_UNORM_SRGB,
	ETC2_RGB8A1_UNORM,
	ETC2_RGB8A1_UNORM_SRGB,
	ETC2_RGBA8_UNORM,
	ETC2_RGBA8_UNORM_SRGB,
	EAC_R11_UNORM,
	EAC_R11_SNORM,
	EAC_RG11_UNORM,
	EAC_RG11_SNORM,
	ASTC_4X4_UNORM,
	ASTC_4X4_UNORM_SRGB,
	ASTC_5X4_UNORM,
	ASTC_5X4_UNORM_SRGB,
	ASTC_5X5_UNORM,
	ASTC_5X5_UNORM_SRGB,
	ASTC_6X5_UNORM,
	ASTC_6X5_UNORM_SRGB,
	ASTC_6X6_UNORM,
	ASTC_6X6_UNORM_SRGB,
	ASTC_8X5_UNORM,
	ASTC_8X5_UNORM_SRGB,
	ASTC_8X6_UNORM,
	ASTC_8X6_UNORM_SRGB,
	ASTC_8X8_UNORM,
	ASTC_8X8_UNORM_SRGB,
	ASTC_10X5_UNORM,
	ASTC_10X5_UNORM_SRGB,
	ASTC_10X6_UNORM,
	ASTC_10X6_UNORM_SRGB,
	ASTC_10X8_UNORM,
	ASTC_10X8_UNORM_SRGB,
	ASTC_10X10_UNORM,
	ASTC_10X10_UNORM_SRGB,
	ASTC_12X10_UNORM,
	ASTC_12X10_UNORM_SRGB,
	ASTC_12X12_UNORM,
	ASTC_12X12_UNORM_SRGB,
	FORMAT_COUNT,
};

enum class Dimension : uint32_t {
	D1,
	D2,
	D3,
};

enum class ViewDimension : uint32_t {
	D1,
	D2,
	D2_ARRAY,
	CUBE,
	CUBE_ARRAY,
	D3,
};

// These structs are read from the wasm heap as plain 32 bit values.
struct TextureDesc {
	uint32_t width = 1;
	uint32_t height = 1;
	uint32_t depth_or_layers = 1;
	uint32_t mips = 1;
	uint32_t samples = 1;
	Dimension dimension = Dimension::D2;
	Format format = Format::RGBA8_UNORM;
	uint32_t usage = 0;
	// The one other format a view may read the texture as. WebGPU allows the sRGB twin of the format.
	Format view_format = Format::FORMAT_COUNT;
};

struct TextureViewDesc {
	Format format = Format::RGBA8_UNORM;
	ViewDimension dimension = ViewDimension::D2;
	uint32_t base_mip = 0;
	uint32_t mip_count = 1;
	uint32_t base_layer = 0;
	uint32_t layer_count = 1;
};

enum class Filter : uint32_t {
	NEAREST,
	LINEAR,
};

enum class AddressMode : uint32_t {
	CLAMP_TO_EDGE,
	REPEAT,
	MIRROR_REPEAT,
};

struct SamplerDesc {
	Filter min_filter = Filter::NEAREST;
	Filter mag_filter = Filter::NEAREST;
	Filter mip_filter = Filter::NEAREST;
	AddressMode address_u = AddressMode::CLAMP_TO_EDGE;
	AddressMode address_v = AddressMode::CLAMP_TO_EDGE;
	AddressMode address_w = AddressMode::CLAMP_TO_EDGE;
	// Zero is no comparison. Otherwise one plus the function, never to always.
	uint32_t compare = 0;
	// Above one the filters must all be linear.
	uint32_t anisotropy = 1;
	float lod_min = 0.0f;
	float lod_max = 32.0f;
};

enum class BufferBindingType : uint32_t {
	UNIFORM,
	STORAGE,
	READ_ONLY_STORAGE,
};

// Three values follow the binding and the stages. Their meaning depends on the kind.
struct BindGroupLayoutEntry {
	enum class Kind : uint32_t {
		BUFFER,
		SAMPLER,
		TEXTURE,
		STORAGE_TEXTURE,
	};

	uint32_t binding = 0;
	uint32_t stages = 0;
	Kind kind = Kind::BUFFER;
	uint32_t a = 0;
	uint32_t b = 0;
	uint32_t c = 0;

	// A dynamic buffer takes its offset when the group is bound, so one group serves a ring of slots.
	[[nodiscard]] static BindGroupLayoutEntry buffer(uint32_t in_binding, uint32_t in_stages, BufferBindingType in_type_arg, bool in_dynamic = false) {
		return { in_binding, in_stages, Kind::BUFFER, static_cast<uint32_t>(in_type_arg), in_dynamic ? 1u : 0u, 0 };
	}
};

struct BindGroupEntry {
	uint32_t binding = 0;
	uint32_t kind = 0;
	int handle = 0;
	uint32_t offset = 0;
	// Zero binds the rest of the buffer.
	uint32_t size = 0;
	uint32_t unused = 0;

	[[nodiscard]] static BindGroupEntry buffer(uint32_t in_binding, const Buffer &in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg) {
		return { in_binding, 0, in_buffer_arg.get(), in_offset_arg, in_size_arg, 0 };
	}
	[[nodiscard]] static BindGroupEntry sampler(uint32_t in_binding, const Sampler &in_sampler) {
		return { in_binding, 1, in_sampler.get(), 0, 0, 0 };
	}
	[[nodiscard]] static BindGroupEntry view(uint32_t in_binding, const TextureView &in_view) {
		return { in_binding, 2, in_view.get(), 0, 0, 0 };
	}
};

struct BufferCopy {
	uint32_t src_offset = 0;
	uint32_t dst_offset = 0;
	uint32_t size = 0;
};

constexpr int MAX_BIND_GROUPS = 8;

// A limit the renderer needs. A device below it is refused with a message naming it.
struct Limit {
	const char *name;
	uint32_t minimum;
};

// The floor every adapter must meet. Raise an entry when the renderer needs more.
constexpr Limit REQUIRED_LIMITS[] = {
	{ "maxTextureDimension2D", 8192 },
	{ "maxBindGroups", 4 },
	{ "maxUniformBuffersPerShaderStage", 12 },
	{ "maxStorageBuffersPerShaderStage", 8 },
	{ "maxSampledTexturesPerShaderStage", 16 },
	{ "maxSamplersPerShaderStage", 16 },
	{ "maxUniformBufferBindingSize", 65536 },
	{ "maxStorageBufferBindingSize", 134217728 },
	{ "maxBufferSize", 268435456 },
	{ "maxVertexBuffers", 8 },
	{ "maxVertexAttributes", 16 },
	{ "maxColorAttachments", 8 },
	{ "maxComputeInvocationsPerWorkgroup", 256 },
};

// Futures. Poll the state once a frame.
[[nodiscard]] FutureState future_state(const Future &in_future);
// Copies the failure message, cut to in_cap, and returns the bytes written.
int future_message(const Future &in_future, char *out_buf_arg, int in_cap);
// The result has one owner, so this call also clears the slot in the table.
template <Kind K>
[[nodiscard]] Owner<K> take_result(const Future &in_future) {
	return Owner<K>(orblit_js_gpu_future_result(in_future.get()));
}

// Asks for an adapter and a device that meet REQUIRED_LIMITS. The result is the device itself.
[[nodiscard]] Future request_device();

[[nodiscard]] int live_count();
[[nodiscard]] int error_count();
int last_error(char *out_buf_arg, int in_cap);

// The value the device was created with, cut to 32 bits. Zero for a name the device does not have.
[[nodiscard]] uint32_t device_limit(const char *in_name_arg);
[[nodiscard]] bool device_has_feature(const char *in_feature);

[[nodiscard]] Buffer buffer_create(uint32_t in_size_arg, uint32_t in_usage, bool in_mapped_at_creation = false);
void buffer_write(const Buffer &in_buffer_arg, uint32_t in_offset_arg, const void *in_src, uint32_t in_size_arg);
[[nodiscard]] Future buffer_map_async(const Buffer &in_buffer_arg, uint32_t in_mode, uint32_t in_offset_arg, uint32_t in_size_arg);
void buffer_mapped_read(const Buffer &in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg, void *out_dst);
void buffer_unmap(const Buffer &in_buffer_arg);

[[nodiscard]] Texture texture_create(const TextureDesc &in_desc_arg);
[[nodiscard]] TextureView texture_view_create(const Texture &in_texture, const TextureViewDesc &in_desc_arg);
// For a texture a shared one only names.
[[nodiscard]] TextureView texture_view_create(int in_texture, const TextureViewDesc &in_desc_arg);
[[nodiscard]] Sampler sampler_create(const SamplerDesc &in_desc_arg);

// The page's canvas as a WebGPU context. The handle is invalid when the page has no canvas or no WebGPU.
[[nodiscard]] Canvas canvas_create();
// The format the browser presents fastest, one of the two eight bit formats.
[[nodiscard]] Format canvas_preferred_format();
// Sizes the canvas and configures the context. Call it again after every resize.
void canvas_configure(const Canvas &in_canvas, uint32_t in_width_arg, uint32_t in_height_arg, Format in_format_arg);
// The texture to draw this frame. It is valid until the frame is presented, so a new one comes every frame.
[[nodiscard]] Texture canvas_acquire(const Canvas &in_canvas);

[[nodiscard]] ShaderModule shader_module_create(const char *in_wgsl);
// Ready when the browser reports no error. Failed carries the first message.
[[nodiscard]] Future shader_module_check(const ShaderModule &in_module);

[[nodiscard]] BindGroupLayout bind_group_layout_create(const BindGroupLayoutEntry *in_entries, int in_count);
// An invalid handle when in_count is above MAX_BIND_GROUPS. This file takes no engine headers, so it cannot print why.
[[nodiscard]] PipelineLayout pipeline_layout_create(const BindGroupLayout *const *in_layouts, int in_count);
[[nodiscard]] BindGroup bind_group_create(const BindGroupLayout &in_layout, const BindGroupEntry *in_entries, int in_count);
// in_constants is the output of constant_words, or null for none.
[[nodiscard]] ComputePipeline compute_pipeline_create(const PipelineLayout &in_layout, const ShaderModule &in_module, const char *in_entry, const uint32_t *in_constants = nullptr);
// The result is a ComputePipeline, taken with take_result.
[[nodiscard]] Future compute_pipeline_create_async(const PipelineLayout &in_layout, const ShaderModule &in_module, const char *in_entry, const uint32_t *in_constants = nullptr);

[[nodiscard]] CommandEncoder command_encoder_create();
[[nodiscard]] ComputePass compute_pass_begin(const CommandEncoder &in_encoder);
void compute_pass_set_pipeline(const ComputePass &in_pass, const ComputePipeline &in_pipeline);
void compute_pass_set_bind_group(const ComputePass &in_pass, uint32_t in_index, const BindGroup &in_group_arg);
void compute_pass_dispatch(const ComputePass &in_pass, uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_z);
void compute_pass_end(ComputePass &&in_pass);
void copy_buffer_to_buffer(const CommandEncoder &in_encoder, const Buffer &in_src, const Buffer &in_dst, const BufferCopy &in_copy);
[[nodiscard]] CommandBuffer command_encoder_finish(CommandEncoder &&in_encoder);
void queue_submit(CommandBuffer &&in_commands);
[[nodiscard]] Future queue_on_done();

// The words come from render_pipeline_words in webgpu_render_state.h.
[[nodiscard]] RenderPipeline render_pipeline_create(const uint32_t *in_words, int in_count);
// The result is a RenderPipeline, taken with take_result.
[[nodiscard]] Future render_pipeline_create_async(const uint32_t *in_words, int in_count);
// Runs the ops of a CommandStream on the encoder in one call into JavaScript.
void encode(const CommandEncoder &in_encoder, const uint32_t *in_words, int in_count);
// Records draw ops once. The browser validates them once and replays them with an execute bundles op.
[[nodiscard]] RenderBundle bundle_record(const uint32_t *in_desc_arg, int in_desc_count, const uint32_t *in_words, int in_count);

} //namespace WebGPU
