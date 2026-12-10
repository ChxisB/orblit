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

FutureState future_state(const Future &p_future) {
	return static_cast<FutureState>(orblit_js_gpu_future_state(p_future.get()));
}

int future_message(const Future &p_future, char *r_buf, int p_cap) {
	return orblit_js_gpu_future_message(p_future.get(), r_buf, p_cap);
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

int last_error(char *r_buf, int p_cap) {
	return orblit_js_gpu_last_error(r_buf, p_cap);
}

uint32_t device_limit(const char *p_name) {
	return static_cast<uint32_t>(orblit_js_gpu_device_limit(p_name));
}

bool device_has_feature(const char *p_feature) {
	return orblit_js_gpu_device_has_feature(p_feature) != 0;
}

Buffer buffer_create(uint32_t p_size, uint32_t p_usage, bool p_mapped_at_creation) {
	return Buffer(orblit_js_gpu_buffer_create(p_size, p_usage, p_mapped_at_creation ? 1 : 0));
}

void buffer_write(const Buffer &p_buffer, uint32_t p_offset, const void *p_src, uint32_t p_size) {
	orblit_js_gpu_buffer_write(p_buffer.get(), p_offset, p_src, p_size);
}

Future buffer_map_async(const Buffer &p_buffer, uint32_t p_mode, uint32_t p_offset, uint32_t p_size) {
	return Future(orblit_js_gpu_buffer_map_async(p_buffer.get(), p_mode, p_offset, p_size));
}

void buffer_mapped_read(const Buffer &p_buffer, uint32_t p_offset, uint32_t p_size, void *r_dst) {
	orblit_js_gpu_buffer_mapped_read(p_buffer.get(), p_offset, p_size, r_dst);
}

void buffer_unmap(const Buffer &p_buffer) {
	orblit_js_gpu_buffer_unmap(p_buffer.get());
}

Texture texture_create(const TextureDesc &p_desc) {
	return Texture(orblit_js_gpu_texture_create(&p_desc));
}

TextureView texture_view_create(const Texture &p_texture, const TextureViewDesc &p_desc) {
	return texture_view_create(p_texture.get(), p_desc);
}

TextureView texture_view_create(int p_texture, const TextureViewDesc &p_desc) {
	return TextureView(orblit_js_gpu_texture_view_create(p_texture, &p_desc));
}

Canvas canvas_create() {
	return Canvas(orblit_js_gpu_canvas_create());
}

Format canvas_preferred_format() {
	const int index = orblit_js_gpu_canvas_preferred_format();
	return index == static_cast<int>(Format::BGRA8_UNORM) ? Format::BGRA8_UNORM : Format::RGBA8_UNORM;
}

void canvas_configure(const Canvas &p_canvas, uint32_t p_width, uint32_t p_height, Format p_format) {
	orblit_js_gpu_canvas_configure(p_canvas.get(), p_width, p_height, static_cast<uint32_t>(p_format));
}

Texture canvas_acquire(const Canvas &p_canvas) {
	return Texture(orblit_js_gpu_canvas_acquire(p_canvas.get()));
}

Sampler sampler_create(const SamplerDesc &p_desc) {
	return Sampler(orblit_js_gpu_sampler_create(&p_desc));
}

ShaderModule shader_module_create(const char *p_wgsl) {
	return ShaderModule(orblit_js_gpu_shader_module_create(p_wgsl));
}

Future shader_module_check(const ShaderModule &p_module) {
	return Future(orblit_js_gpu_shader_module_check(p_module.get()));
}

BindGroupLayout bind_group_layout_create(const BindGroupLayoutEntry *p_entries, int p_count) {
	return BindGroupLayout(orblit_js_gpu_bind_group_layout_create(p_entries, p_count));
}

PipelineLayout pipeline_layout_create(const BindGroupLayout *const *p_layouts, int p_count) {
	if (p_count > MAX_BIND_GROUPS) {
		return PipelineLayout();
	}
	int ids[MAX_BIND_GROUPS];
	for (int i = 0; i < p_count; i++) {
		ids[i] = p_layouts[i]->get();
	}
	return PipelineLayout(orblit_js_gpu_pipeline_layout_create(ids, p_count));
}

BindGroup bind_group_create(const BindGroupLayout &p_layout, const BindGroupEntry *p_entries, int p_count) {
	return BindGroup(orblit_js_gpu_bind_group_create(p_layout.get(), p_entries, p_count));
}

ComputePipeline compute_pipeline_create(const PipelineLayout &p_layout, const ShaderModule &p_module, const char *p_entry, const uint32_t *p_constants) {
	return ComputePipeline(orblit_js_gpu_compute_pipeline_create(p_layout.get(), p_module.get(), p_entry, p_constants));
}

Future compute_pipeline_create_async(const PipelineLayout &p_layout, const ShaderModule &p_module, const char *p_entry, const uint32_t *p_constants) {
	return Future(orblit_js_gpu_compute_pipeline_create_async(p_layout.get(), p_module.get(), p_entry, p_constants));
}

CommandEncoder command_encoder_create() {
	return CommandEncoder(orblit_js_gpu_command_encoder_create());
}

ComputePass compute_pass_begin(const CommandEncoder &p_encoder) {
	return ComputePass(orblit_js_gpu_compute_pass_begin(p_encoder.get()));
}

void compute_pass_set_pipeline(const ComputePass &p_pass, const ComputePipeline &p_pipeline) {
	orblit_js_gpu_compute_pass_set_pipeline(p_pass.get(), p_pipeline.get());
}

void compute_pass_set_bind_group(const ComputePass &p_pass, uint32_t p_index, const BindGroup &p_group) {
	orblit_js_gpu_compute_pass_set_bind_group(p_pass.get(), p_index, p_group.get());
}

void compute_pass_dispatch(const ComputePass &p_pass, uint32_t p_x, uint32_t p_y, uint32_t p_z) {
	orblit_js_gpu_compute_pass_dispatch(p_pass.get(), p_x, p_y, p_z);
}

void compute_pass_end(ComputePass &&p_pass) {
	orblit_js_gpu_compute_pass_end(p_pass.get());
	p_pass.forget();
}

void copy_buffer_to_buffer(const CommandEncoder &p_encoder, const Buffer &p_src, const Buffer &p_dst, const BufferCopy &p_copy) {
	orblit_js_gpu_copy_buffer_to_buffer(p_encoder.get(), p_src.get(), p_dst.get(), &p_copy);
}

CommandBuffer command_encoder_finish(CommandEncoder &&p_encoder) {
	const int id = orblit_js_gpu_command_encoder_finish(p_encoder.get());
	p_encoder.forget();
	return CommandBuffer(id);
}

void queue_submit(CommandBuffer &&p_commands) {
	const int id = p_commands.get();
	orblit_js_gpu_queue_submit(&id, 1);
	p_commands.forget();
}

Future queue_on_done() {
	return Future(orblit_js_gpu_queue_on_done());
}

RenderPipeline render_pipeline_create(const uint32_t *p_words, int p_count) {
	return RenderPipeline(orblit_js_gpu_render_pipeline_create(p_words, p_count));
}

Future render_pipeline_create_async(const uint32_t *p_words, int p_count) {
	return Future(orblit_js_gpu_render_pipeline_create_async(p_words, p_count));
}

void encode(const CommandEncoder &p_encoder, const uint32_t *p_words, int p_count) {
	orblit_js_gpu_encode(p_encoder.get(), p_words, p_count);
}

RenderBundle bundle_record(const uint32_t *p_desc, int p_desc_count, const uint32_t *p_words, int p_count) {
	return RenderBundle(orblit_js_gpu_bundle_record(p_desc, p_desc_count, p_words, p_count));
}

} //namespace WebGPU
