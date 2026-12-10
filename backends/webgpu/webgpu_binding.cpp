/**************************************************************************/
/*  webgpu_binding.cpp                                                    */

#include "webgpu_binding.h"

namespace WebGPU {

static_assert(sizeof(TextureDesc) == 9 * sizeof(uint32_t), "The JavaScript side reads nine values.");
static_assert(sizeof(TextureViewDesc) == 6 * sizeof(uint32_t), "The JavaScript side reads six values.");
static_assert(sizeof(SamplerDesc) == 10 * sizeof(uint32_t), "The JavaScript side reads ten values.");
static_assert(sizeof(BindGroupLayoutEntry) == 6 * sizeof(uint32_t), "The JavaScript side reads six values an entry.");
static_assert(sizeof(BindGroupEntry) == 6 * sizeof(uint32_t), "The JavaScript side reads six values an entry.");
static_assert(sizeof(BufferCopy) == 3 * sizeof(uint32_t), "The JavaScript side reads three values.");

FutureState future_state(const Future &in_future) {
	return static_cast<FutureState>(orblit_js_gpu_future_state(in_future.get()));
}

int future_message(const Future &in_future, char *out_buf_arg, int in_cap) {
	return orblit_js_gpu_future_message(in_future.get(), out_buf_arg, in_cap);
}

Future request_device() {
	constexpr int COUNT = sizeof(REQUIRED_LIMITS) / sizeof(REQUIRED_LIMITS[0]);
	const char *names[COUNT];
	uint32_t minimums[COUNT];
	for (int i = 0; i < COUNT; i++) {
		names[i] = REQUIRED_LIMITS[i].name;
		minimums[i] = REQUIRED_LIMITS[i].minimum;
	}
	return Future(orblit_js_gpu_request_device(names, minimums, COUNT));
}

int live_count() {
	return orblit_js_gpu_live_count();
}

int error_count() {
	return orblit_js_gpu_error_count();
}

int last_error(char *out_buf_arg, int in_cap) {
	return orblit_js_gpu_last_error(out_buf_arg, in_cap);
}

uint32_t device_limit(const char *in_name_arg) {
	return static_cast<uint32_t>(orblit_js_gpu_device_limit(in_name_arg));
}

bool device_has_feature(const char *in_feature) {
	return orblit_js_gpu_device_has_feature(in_feature) != 0;
}

Buffer buffer_create(uint32_t in_size_arg, uint32_t in_usage, bool in_mapped_at_creation) {
	return Buffer(orblit_js_gpu_buffer_create(in_size_arg, in_usage, in_mapped_at_creation ? 1 : 0));
}

void buffer_write(const Buffer &in_buffer_arg, uint32_t in_offset_arg, const void *in_src, uint32_t in_size_arg) {
	orblit_js_gpu_buffer_write(in_buffer_arg.get(), in_offset_arg, in_src, in_size_arg);
}

Future buffer_map_async(const Buffer &in_buffer_arg, uint32_t in_mode, uint32_t in_offset_arg, uint32_t in_size_arg) {
	return Future(orblit_js_gpu_buffer_map_async(in_buffer_arg.get(), in_mode, in_offset_arg, in_size_arg));
}

void buffer_mapped_read(const Buffer &in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg, void *out_dst) {
	orblit_js_gpu_buffer_mapped_read(in_buffer_arg.get(), in_offset_arg, in_size_arg, out_dst);
}

void buffer_unmap(const Buffer &in_buffer_arg) {
	orblit_js_gpu_buffer_unmap(in_buffer_arg.get());
}

Texture texture_create(const TextureDesc &in_desc_arg) {
	return Texture(orblit_js_gpu_texture_create(&in_desc_arg));
}

TextureView texture_view_create(const Texture &in_texture, const TextureViewDesc &in_desc_arg) {
	return texture_view_create(in_texture.get(), in_desc_arg);
}

TextureView texture_view_create(int in_texture, const TextureViewDesc &in_desc_arg) {
	return TextureView(orblit_js_gpu_texture_view_create(in_texture, &in_desc_arg));
}

Canvas canvas_create() {
	return Canvas(orblit_js_gpu_canvas_create());
}

Format canvas_preferred_format() {
	const int index = orblit_js_gpu_canvas_preferred_format();
	return index == static_cast<int>(Format::BGRA8_UNORM) ? Format::BGRA8_UNORM : Format::RGBA8_UNORM;
}

void canvas_configure(const Canvas &in_canvas, uint32_t in_width_arg, uint32_t in_height_arg, Format in_format_arg) {
	orblit_js_gpu_canvas_configure(in_canvas.get(), in_width_arg, in_height_arg, static_cast<uint32_t>(in_format_arg));
}

Texture canvas_acquire(const Canvas &in_canvas) {
	return Texture(orblit_js_gpu_canvas_acquire(in_canvas.get()));
}

Sampler sampler_create(const SamplerDesc &in_desc_arg) {
	return Sampler(orblit_js_gpu_sampler_create(&in_desc_arg));
}

ShaderModule shader_module_create(const char *in_wgsl) {
	return ShaderModule(orblit_js_gpu_shader_module_create(in_wgsl));
}

Future shader_module_check(const ShaderModule &in_module) {
	return Future(orblit_js_gpu_shader_module_check(in_module.get()));
}

BindGroupLayout bind_group_layout_create(const BindGroupLayoutEntry *in_entries, int in_count) {
	return BindGroupLayout(orblit_js_gpu_bind_group_layout_create(in_entries, in_count));
}

PipelineLayout pipeline_layout_create(const BindGroupLayout *const *in_layouts, int in_count) {
	if (in_count > MAX_BIND_GROUPS) {
		return PipelineLayout();
	}
	int ids[MAX_BIND_GROUPS];
	for (int i = 0; i < in_count; i++) {
		ids[i] = in_layouts[i]->get();
	}
	return PipelineLayout(orblit_js_gpu_pipeline_layout_create(ids, in_count));
}

BindGroup bind_group_create(const BindGroupLayout &in_layout, const BindGroupEntry *in_entries, int in_count) {
	return BindGroup(orblit_js_gpu_bind_group_create(in_layout.get(), in_entries, in_count));
}

ComputePipeline compute_pipeline_create(const PipelineLayout &in_layout, const ShaderModule &in_module, const char *in_entry, const uint32_t *in_constants) {
	return ComputePipeline(orblit_js_gpu_compute_pipeline_create(in_layout.get(), in_module.get(), in_entry, in_constants));
}

Future compute_pipeline_create_async(const PipelineLayout &in_layout, const ShaderModule &in_module, const char *in_entry, const uint32_t *in_constants) {
	return Future(orblit_js_gpu_compute_pipeline_create_async(in_layout.get(), in_module.get(), in_entry, in_constants));
}

CommandEncoder command_encoder_create() {
	return CommandEncoder(orblit_js_gpu_command_encoder_create());
}

ComputePass compute_pass_begin(const CommandEncoder &in_encoder) {
	return ComputePass(orblit_js_gpu_compute_pass_begin(in_encoder.get()));
}

void compute_pass_set_pipeline(const ComputePass &in_pass, const ComputePipeline &in_pipeline) {
	orblit_js_gpu_compute_pass_set_pipeline(in_pass.get(), in_pipeline.get());
}

void compute_pass_set_bind_group(const ComputePass &in_pass, uint32_t in_index, const BindGroup &in_group_arg) {
	orblit_js_gpu_compute_pass_set_bind_group(in_pass.get(), in_index, in_group_arg.get());
}

void compute_pass_dispatch(const ComputePass &in_pass, uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_z) {
	orblit_js_gpu_compute_pass_dispatch(in_pass.get(), in_x_arg, in_y_arg, in_z);
}

void compute_pass_end(ComputePass &&in_pass) {
	orblit_js_gpu_compute_pass_end(in_pass.get());
	in_pass.forget();
}

void copy_buffer_to_buffer(const CommandEncoder &in_encoder, const Buffer &in_src, const Buffer &in_dst, const BufferCopy &in_copy) {
	orblit_js_gpu_copy_buffer_to_buffer(in_encoder.get(), in_src.get(), in_dst.get(), &in_copy);
}

CommandBuffer command_encoder_finish(CommandEncoder &&in_encoder) {
	const int id = orblit_js_gpu_command_encoder_finish(in_encoder.get());
	in_encoder.forget();
	return CommandBuffer(id);
}

void queue_submit(CommandBuffer &&in_commands) {
	const int id = in_commands.get();
	orblit_js_gpu_queue_submit(&id, 1);
	in_commands.forget();
}

Future queue_on_done() {
	return Future(orblit_js_gpu_queue_on_done());
}

RenderPipeline render_pipeline_create(const uint32_t *in_words, int in_count) {
	return RenderPipeline(orblit_js_gpu_render_pipeline_create(in_words, in_count));
}

Future render_pipeline_create_async(const uint32_t *in_words, int in_count) {
	return Future(orblit_js_gpu_render_pipeline_create_async(in_words, in_count));
}

void encode(const CommandEncoder &in_encoder, const uint32_t *in_words, int in_count) {
	orblit_js_gpu_encode(in_encoder.get(), in_words, in_count);
}

RenderBundle bundle_record(const uint32_t *in_desc_arg, int in_desc_count, const uint32_t *in_words, int in_count) {
	return RenderBundle(orblit_js_gpu_bundle_record(in_desc_arg, in_desc_count, in_words, in_count));
}

} //namespace WebGPU
