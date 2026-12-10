/**************************************************************************/
/*  render_test.cpp                                                       */

#include "render_test.h"

#include "backends/webgpu/webgpu_commands.h"
#include "backends/webgpu/webgpu_render_state.h"
#include "backends/webgpu/webgpu_state_cache.h"

#include <emscripten.h>

#include <cstdio>
#include <cstring>
#include <memory>

using namespace WebGPU;

namespace {

constexpr uint32_t SIZE = 64;
constexpr uint32_t DRAWS = 2000;
constexpr int FRAMES = 20;
// A dynamic offset must be a multiple of 256.
constexpr uint32_t SLOT = 256;

const char *WGSL = R"(
struct Tint { color : vec4<f32> };
// A read only storage buffer, as the translator writes the push constant block that the ring carries.
@group(0) @binding(0) var<storage, read> tint : Tint;

@vertex fn vs_full(@builtin(vertex_index) i : u32) -> @builtin(position) vec4<f32> {
	var p = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));
	return vec4<f32>(p[i], 0.0, 1.0);
}
@vertex fn vs_buffer(@location(0) pos : vec2<f32>) -> @builtin(position) vec4<f32> {
	return vec4<f32>(pos, 0.0, 1.0);
}
@fragment fn fs_tint() -> @location(0) vec4<f32> {
	return tint.color;
}
)";

// One override constant for each stage. The module's defaults draw nothing, so a pixel shows both constants arrived.
const char *CONSTANTS_WGSL = R"(
@id(1) override fragment_red : f32 = 0.0;
@id(2) override vertex_scale : f32 = 0.0;
@vertex fn vs_scaled(@builtin(vertex_index) i : u32) -> @builtin(position) vec4<f32> {
	var p = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));
	return vec4<f32>(p[i] * vertex_scale, 0.0, 1.0);
}
@fragment fn fs_constant() -> @location(0) vec4<f32> {
	return vec4<f32>(fragment_red, 0.0, 0.0, 1.0);
}
)";

enum class Stage {
	WAIT_PIPELINE,
	WAIT_PIXELS,
	WAIT_DIRECT,
	WAIT_BUNDLE,
	WAIT_FINAL,
	WAIT_RING,
	WAIT_CONSTANTS,
	DONE,
};

struct State {
	Stage stage = Stage::WAIT_PIPELINE;
	int failures = 0;
	Future future;
	ShaderModule module;
	BindGroupLayout layout;
	PipelineLayout pipeline_layout;
	Buffer uniforms;
	Buffer vertices;
	Buffer indices;
	Buffer readback;
	Texture target;
	TextureView view;
	BindGroup group;
	RenderPipeline full_pipeline;
	RenderPipeline buffer_pipeline;
	ShaderModule constants_module;
	PipelineLayout constants_layout;
	RenderPipeline constants_pipeline;
	RenderBundle bundle;
	std::unique_ptr<UniformRing> ring;
	BindGroup ring_group;
	double batch_start = 0;
	double direct_cpu = 0;
	double direct_total = 0;
	double bundle_record = 0;
	double bundle_cpu = 0;
	double bundle_total = 0;
};

State s;
uint8_t pixels[SIZE * SIZE * 4];

void check(bool in_ok_arg, const char *in_what) {
	if (!in_ok_arg) {
		s.failures++;
		printf("FAIL %s\n", in_what);
	}
}

bool pixel_is(uint32_t in_x_arg, uint32_t in_y_arg, const uint8_t (&in_rgba)[4]) {
	return memcmp(pixels + (in_y_arg * SIZE + in_x_arg) * 4, in_rgba, 4) == 0;
}

RenderPipelineDesc pipeline_desc(const char *in_vertex_entry) {
	RenderPipelineDesc d;
	d.layout = s.pipeline_layout.get();
	d.vertex_module = s.module.get();
	d.vertex_entry = in_vertex_entry;
	d.fragment_module = s.module.get();
	d.fragment_entry = "fs_tint";
	d.colors.push_back(ColorTarget());
	return d;
}

void create_pipelines() {
	const std::vector<uint32_t> full = render_pipeline_words(pipeline_desc("vs_full"));
	s.full_pipeline = render_pipeline_create(full.data(), static_cast<int>(full.size()));
	RenderPipelineDesc desc = pipeline_desc("vs_buffer");
	VertexBufferLayout layout;
	layout.stride = 8;
	layout.attributes.push_back(VertexAttribute());
	layout.attributes[0].format = VertexFormat::FLOAT32X2;
	desc.vertex_buffers.push_back(layout);
	const std::vector<uint32_t> words = render_pipeline_words(desc);
	s.future = render_pipeline_create_async(words.data(), static_cast<int>(words.size()));
}

void create_resources() {
	s.module = shader_module_create(WGSL);
	const BindGroupLayoutEntry entry = BindGroupLayoutEntry::buffer(0, ShaderStage::FRAGMENT, BufferBindingType::READ_ONLY_STORAGE, true);
	s.layout = bind_group_layout_create(&entry, 1);
	const BindGroupLayout *layouts[] = { &s.layout };
	s.pipeline_layout = pipeline_layout_create(layouts, 1);

	const float red[4] = { 1, 0, 0, 1 };
	const float blue[4] = { 0, 0, 1, 1 };
	s.uniforms = buffer_create(2 * SLOT, BufferUsage::STORAGE | BufferUsage::COPY_DST);
	buffer_write(s.uniforms, 0, red, sizeof(red));
	buffer_write(s.uniforms, SLOT, blue, sizeof(blue));
	const BindGroupEntry bind = BindGroupEntry::buffer(0, s.uniforms, 0, 16);
	s.group = bind_group_create(s.layout, &bind, 1);

	const float triangle[6] = { -1, -1, 3, -1, -1, 3 };
	s.vertices = buffer_create(sizeof(triangle), BufferUsage::VERTEX | BufferUsage::COPY_DST);
	buffer_write(s.vertices, 0, triangle, sizeof(triangle));
	const uint16_t order[4] = { 0, 1, 2, 0 };
	s.indices = buffer_create(sizeof(order), BufferUsage::INDEX | BufferUsage::COPY_DST);
	buffer_write(s.indices, 0, order, sizeof(order));

	TextureDesc texture;
	texture.width = SIZE;
	texture.height = SIZE;
	texture.usage = TextureUsage::RENDER_ATTACHMENT | TextureUsage::COPY_SRC;
	s.target = texture_create(texture);
	s.view = texture_view_create(s.target, TextureViewDesc());
	s.readback = buffer_create(SIZE * SIZE * 4, BufferUsage::MAP_READ | BufferUsage::COPY_DST);
}

ColorAttachment green_clear() {
	ColorAttachment color;
	color.view = s.view.get();
	color.clear[0] = 0;
	color.clear[1] = 1;
	color.clear[2] = 0;
	return color;
}

void copy_target_out(CommandStream &out_stream_arg) {
	TexelCopy source;
	source.texture = s.target.get();
	BufferLayout layout;
	layout.bytes_per_row = SIZE * 4;
	layout.rows_per_image = SIZE;
	Extent extent;
	extent.width = SIZE;
	extent.height = SIZE;
	out_stream_arg.copy_texture_to_buffer(source, s.readback, layout, extent);
}

void submit(const CommandStream &in_stream) {
	CommandEncoder encoder = command_encoder_create();
	encode(encoder, in_stream);
	queue_submit(command_encoder_finish(static_cast<CommandEncoder &&>(encoder)));
}

void start_readback() {
	s.future = buffer_map_async(s.readback, MAP_MODE_READ, 0, sizeof(pixels));
}

void finish_readback() {
	buffer_mapped_read(s.readback, 0, sizeof(pixels), pixels);
	buffer_unmap(s.readback);
}

// A red corner from a pipeline with no vertex buffer, a blue half from one with a vertex and an index buffer.
void draw_two_pipelines() {
	const uint32_t red = 0;
	const uint32_t blue = SLOT;
	const ColorAttachment color = green_clear();
	CommandStream stream;
	stream.begin_render_pass(&color, 1, nullptr);
	stream.set_pipeline(s.full_pipeline);
	stream.set_bind_group(0, s.group, &red, 1);
	stream.set_scissor(0, 0, 32, 32);
	stream.draw(3);
	stream.set_pipeline(s.buffer_pipeline);
	stream.set_bind_group(0, s.group, &blue, 1);
	stream.set_vertex_buffer(0, s.vertices);
	stream.set_index_buffer(s.indices, IndexFormat::UINT16);
	stream.set_scissor(32, 0, 32, 64);
	stream.draw_indexed(3);
	stream.end_render_pass();
	copy_target_out(stream);
	submit(stream);
	start_readback();
}

// Alternates two uniform slots, so every draw binds a group with a dynamic offset.
void add_draws(CommandStream &out_stream_arg) {
	out_stream_arg.set_pipeline(s.full_pipeline);
	for (uint32_t i = 0; i < DRAWS; i++) {
		const uint32_t offset = (i % 2) * SLOT;
		out_stream_arg.set_bind_group(0, s.group, &offset, 1);
		out_stream_arg.draw(3);
	}
}

void record_bundle() {
	CommandStream stream;
	add_draws(stream);
	BundleDesc desc;
	desc.colors.push_back(ColorTarget());
	const std::vector<uint32_t> words = bundle_words(desc);
	const double start = emscripten_get_now();
	s.bundle = bundle_record(words.data(), static_cast<int>(words.size()), stream.data(), stream.size());
	s.bundle_record = emscripten_get_now() - start;
}

void frame_commands(CommandStream &out_stream_arg, bool in_bundle) {
	const ColorAttachment color = green_clear();
	out_stream_arg.clear();
	out_stream_arg.begin_render_pass(&color, 1, nullptr);
	if (in_bundle) {
		const RenderBundle *bundles[] = { &s.bundle };
		out_stream_arg.execute_bundles(bundles, 1);
	} else {
		add_draws(out_stream_arg);
	}
	out_stream_arg.end_render_pass();
}

// Returns the CPU milliseconds a frame takes to build, encode and submit.
double run_frames(bool in_bundle) {
	CommandStream stream;
	s.batch_start = emscripten_get_now();
	for (int f = 0; f < FRAMES; f++) {
		frame_commands(stream, in_bundle);
		submit(stream);
	}
	return (emscripten_get_now() - s.batch_start) / FRAMES;
}

void on_pipeline() {
	if (future_state(s.future) == FutureState::PENDING) {
		return;
	}
	check(future_state(s.future) == FutureState::READY, "the async render pipeline compiles");
	s.buffer_pipeline = take_result<Kind::RENDER_PIPELINE>(s.future);
	draw_two_pipelines();
	s.stage = Stage::WAIT_PIXELS;
}

void on_pixels() {
	if (future_state(s.future) == FutureState::PENDING) {
		return;
	}
	finish_readback();
	const uint8_t red[4] = { 255, 0, 0, 255 };
	const uint8_t green[4] = { 0, 255, 0, 255 };
	const uint8_t blue[4] = { 0, 0, 255, 255 };
	check(pixel_is(8, 8, red), "the scissored draw painted the top left red");
	check(pixel_is(8, 56, green), "the clear colour stayed where no draw reached");
	check(pixel_is(56, 8, blue), "the indexed draw with a dynamic offset painted the right half blue");
	check(pixel_is(56, 56, blue), "the indexed draw reached the bottom right");
	s.direct_cpu = run_frames(false);
	s.future = queue_on_done();
	s.stage = Stage::WAIT_DIRECT;
}

void on_direct() {
	if (future_state(s.future) == FutureState::PENDING) {
		return;
	}
	s.direct_total = emscripten_get_now() - s.batch_start;
	record_bundle();
	s.bundle_cpu = run_frames(true);
	s.future = queue_on_done();
	s.stage = Stage::WAIT_BUNDLE;
}

void on_bundle() {
	if (future_state(s.future) == FutureState::PENDING) {
		return;
	}
	s.bundle_total = emscripten_get_now() - s.batch_start;
	CommandStream stream;
	frame_commands(stream, true);
	copy_target_out(stream);
	submit(stream);
	start_readback();
	s.stage = Stage::WAIT_FINAL;
}

// Two draws take their colour from slots of one ring. One flush sends both.
void start_ring() {
	s.ring = std::make_unique<UniformRing>(1024);
	const float red[4] = { 1, 0, 0, 1 };
	const float blue[4] = { 0, 0, 1, 1 };
	const uint32_t first = s.ring->push(red, sizeof(red));
	const uint32_t second = s.ring->push(blue, sizeof(blue));
	check(first == 0 && second == UniformRing::ALIGNMENT, "the ring hands out slots one alignment apart");
	s.ring->flush();
	const BindGroupEntry bind = BindGroupEntry::buffer(0, s.ring->get_buffer(), 0, 16);
	s.ring_group = bind_group_create(s.layout, &bind, 1);

	const ColorAttachment color = green_clear();
	CommandStream stream;
	stream.begin_render_pass(&color, 1, nullptr);
	stream.set_pipeline(s.full_pipeline);
	stream.set_bind_group(0, s.ring_group, &first, 1);
	stream.set_scissor(0, 0, 32, 64);
	stream.draw(3);
	stream.set_bind_group(0, s.ring_group, &second, 1);
	stream.set_scissor(32, 0, 32, 64);
	stream.draw(3);
	stream.end_render_pass();
	copy_target_out(stream);
	submit(stream);
	start_readback();
	s.stage = Stage::WAIT_RING;
}

PipelineConstant float_constant(uint32_t in_id_arg, float in_value) {
	PipelineConstant constant;
	constant.id = in_id_arg;
	constant.is_float = true;
	memcpy(&constant.bits, &in_value, sizeof(float));
	return constant;
}

// A pipeline whose stages each take one constant draws a red screen. With the module's defaults it draws nothing.
void start_constants() {
	s.constants_module = shader_module_create(CONSTANTS_WGSL);
	s.constants_layout = pipeline_layout_create(nullptr, 0);
	RenderPipelineDesc desc = pipeline_desc("vs_scaled");
	desc.layout = s.constants_layout.get();
	desc.vertex_module = s.constants_module.get();
	desc.fragment_module = s.constants_module.get();
	desc.fragment_entry = "fs_constant";
	desc.vertex_constants.push_back(float_constant(2, 1.0f));
	desc.fragment_constants.push_back(float_constant(1, 1.0f));
	const std::vector<uint32_t> words = render_pipeline_words(desc);
	s.constants_pipeline = render_pipeline_create(words.data(), static_cast<int>(words.size()));

	const ColorAttachment color = green_clear();
	CommandStream stream;
	stream.begin_render_pass(&color, 1, nullptr);
	stream.set_pipeline(s.constants_pipeline);
	stream.draw(3);
	stream.end_render_pass();
	copy_target_out(stream);
	submit(stream);
	start_readback();
	s.stage = Stage::WAIT_CONSTANTS;
}

void on_ring() {
	if (future_state(s.future) == FutureState::PENDING) {
		return;
	}
	finish_readback();
	const uint8_t red[4] = { 255, 0, 0, 255 };
	const uint8_t blue[4] = { 0, 0, 255, 255 };
	check(pixel_is(8, 32, red) && pixel_is(56, 32, blue), "the shader read both colors from the ring");
	check(error_count() == 0, "the ring raised no validation error");
	start_constants();
}

void on_constants() {
	if (future_state(s.future) == FutureState::PENDING) {
		return;
	}
	finish_readback();
	const uint8_t red[4] = { 255, 0, 0, 255 };
	check(pixel_is(32, 32, red), "a vertex and a fragment constant both reached their stage");
	check(error_count() == 0, "the constants raised no validation error");
	const int failures = s.failures;
	s = State();
	s.failures = failures;
	check(live_count() == 0, "no handle is left after the render test");
	s.stage = Stage::DONE;
}

void on_final() {
	if (future_state(s.future) == FutureState::PENDING) {
		return;
	}
	finish_readback();
	const uint8_t blue[4] = { 0, 0, 255, 255 };
	check(pixel_is(0, 0, blue) && pixel_is(32, 32, blue) && pixel_is(63, 63, blue), "the replayed bundle ended on the blue slot");
	printf("%u draws a frame, %d frames\n", DRAWS, FRAMES);
	printf("direct: %.3f ms a frame to encode, %.1f ms until the queue is done\n", s.direct_cpu, s.direct_total);
	printf("bundle: %.3f ms a frame to encode, %.1f ms until the queue is done, %.3f ms to record once\n", s.bundle_cpu, s.bundle_total, s.bundle_record);
	check(error_count() == 0, "the render path raised no validation error");
	start_ring();
}

} //namespace

void render_test_start() {
	create_resources();
	create_pipelines();
}

bool render_test_step() {
	switch (s.stage) {
		case Stage::WAIT_PIPELINE:
			on_pipeline();
			break;
		case Stage::WAIT_PIXELS:
			on_pixels();
			break;
		case Stage::WAIT_DIRECT:
			on_direct();
			break;
		case Stage::WAIT_BUNDLE:
			on_bundle();
			break;
		case Stage::WAIT_FINAL:
			on_final();
			break;
		case Stage::WAIT_RING:
			on_ring();
			break;
		case Stage::WAIT_CONSTANTS:
			on_constants();
			break;
		case Stage::DONE:
			break;
	}
	return s.stage != Stage::DONE;
}

int render_test_failures() {
	return s.failures;
}
