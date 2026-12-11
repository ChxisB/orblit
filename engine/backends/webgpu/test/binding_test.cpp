/**************************************************************************/
/*  binding_test.cpp                                                      */

// A page test for the WebGPU binding. It runs on its own, with no engine around it.
// dist/scripts/webgpu_binding_test.mjs builds it with Emscripten and runs it in Chrome.

#include "engine/backends/webgpu/test/canvas_test.h"
#include "engine/backends/webgpu/test/format_test.h"
#include "engine/backends/webgpu/test/render_test.h"
#include "engine/backends/webgpu/test/ring_test.h"
#include "engine/backends/webgpu/test/wgsl_bindings_test.h"
#include "engine/backends/webgpu/webgpu_binding.h"

#include <emscripten.h>

#include <cstdio>
#include <cstring>

using namespace WebGPU;

static const char *WGSL = R"(
@group(0) @binding(0) var<storage, read_write> data : array<u32>;
@compute @workgroup_size(4)
fn main(@builtin(global_invocation_id) id : vec3<u32>) {
	data[id.x] = data[id.x] * 10u + 1u;
}
)";

static int failures = 0;

static void check(bool p_ok, const char *p_what) {
	if (!p_ok) {
		failures++;
		printf("FAIL %s\n", p_what);
	}
}

static void report_failure(const Future &p_future, const char *p_what) {
	char message[256];
	future_message(p_future, message, sizeof(message));
	printf("FAIL %s: %s\n", p_what, message);
	failures++;
}

// One pass of resource creation. Every owner frees its handle when it leaves scope.
static void create_and_free_everything() {
	Buffer buffer = buffer_create(256, BufferUsage::STORAGE | BufferUsage::COPY_DST);
	TextureDesc texture_desc;
	texture_desc.width = 4;
	texture_desc.height = 4;
	texture_desc.usage = TextureUsage::TEXTURE_BINDING | TextureUsage::COPY_DST;
	Texture texture = texture_create(texture_desc);
	TextureView view = texture_view_create(texture, TextureViewDesc());
	Sampler sampler = sampler_create(SamplerDesc());
	const BindGroupLayoutEntry entry = BindGroupLayoutEntry::buffer(0, ShaderStage::COMPUTE, BufferBindingType::STORAGE);
	BindGroupLayout layout = bind_group_layout_create(&entry, 1);
	const BindGroupLayout *layouts[] = { &layout };
	PipelineLayout pipeline_layout = pipeline_layout_create(layouts, 1);
	const BindGroupEntry bind = BindGroupEntry::buffer(0, buffer, 0, 0);
	BindGroup group = bind_group_create(layout, &bind, 1);
	CommandEncoder encoder = command_encoder_create();
	ComputePass pass = compute_pass_begin(encoder);
	compute_pass_end(static_cast<ComputePass &&>(pass));
	CommandBuffer commands = command_encoder_finish(static_cast<CommandEncoder &&>(encoder));
	queue_submit(static_cast<CommandBuffer &&>(commands));
}

enum class Step {
	REQUEST_TOO_MUCH,
	WAIT_TOO_MUCH,
	WAIT_DEVICE,
	WAIT_PIPELINE,
	WAIT_MAP,
	WAIT_FORMATS,
	WAIT_RENDER,
	WAIT_WGSL,
	WAIT_ERROR,
	DONE,
};

struct Run {
	Step step = Step::REQUEST_TOO_MUCH;
	Future future;
	Future shader_check;
	Buffer storage;
	Buffer readback;
	ShaderModule module;
	BindGroupLayout layout;
	PipelineLayout pipeline_layout;
	BindGroup group;
	int frames = 0;
};

static Run run;

static void finish() {
	run.future.reset();
	check(live_count() == 0, "no handle is left at the end");
	printf("live handles %d, validation errors %d\n", live_count(), error_count());
	printf(failures == 0 ? "RESULT PASS\n" : "RESULT FAIL %d\n", failures);
	run.step = Step::DONE;
	emscripten_cancel_main_loop();
}

static void request_too_much() {
	const char *name = "maxBindGroups";
	const uint32_t minimum = 1000;
	run.future = Future(orblit_js_gpu_request_device(&name, &minimum, 1));
	run.step = Step::WAIT_TOO_MUCH;
}

static void on_too_much() {
	if (future_state(run.future) == FutureState::PENDING) {
		return;
	}
	char message[256];
	future_message(run.future, message, sizeof(message));
	printf("limit message: %s\n", message);
	check(future_state(run.future) == FutureState::FAILED && strstr(message, "maxBindGroups") != nullptr, "an adapter below the limit is refused by name");
	run.future = request_device();
	run.step = Step::WAIT_DEVICE;
}

static void setup() {
	const uint32_t input[4] = { 1, 2, 3, 4 };
	run.storage = buffer_create(16, BufferUsage::STORAGE | BufferUsage::COPY_SRC | BufferUsage::COPY_DST);
	run.readback = buffer_create(16, BufferUsage::MAP_READ | BufferUsage::COPY_DST);
	buffer_write(run.storage, 0, input, sizeof(input));
	run.module = shader_module_create(WGSL);
	// A module is built when a pipeline or a check first takes it, so an unused one costs the page nothing.
	check(EM_ASM_INT({ return typeof OrblitWebGPU.get($0) == 'string'; }, run.module.get()) == 1, "a new shader module is not built until it is used");
	run.shader_check = shader_module_check(run.module);
	check(EM_ASM_INT({ return typeof OrblitWebGPU.get($0) == 'object'; }, run.module.get()) == 1, "a check builds the shader module once");
	const BindGroupLayoutEntry entry = BindGroupLayoutEntry::buffer(0, ShaderStage::COMPUTE, BufferBindingType::STORAGE);
	run.layout = bind_group_layout_create(&entry, 1);
	const BindGroupLayout *layouts[] = { &run.layout };
	run.pipeline_layout = pipeline_layout_create(layouts, 1);
	const BindGroupEntry bind = BindGroupEntry::buffer(0, run.storage, 0, 0);
	run.group = bind_group_create(run.layout, &bind, 1);
	run.future = compute_pipeline_create_async(run.pipeline_layout, run.module, "main");
	run.step = Step::WAIT_PIPELINE;
}

static void dispatch(const ComputePipeline &p_pipeline) {
	CommandEncoder encoder = command_encoder_create();
	ComputePass pass = compute_pass_begin(encoder);
	compute_pass_set_pipeline(pass, p_pipeline);
	compute_pass_set_bind_group(pass, 0, run.group);
	compute_pass_dispatch(pass, 1, 1, 1);
	compute_pass_end(static_cast<ComputePass &&>(pass));
	BufferCopy copy;
	copy.size = 16;
	copy_buffer_to_buffer(encoder, run.storage, run.readback, copy);
	queue_submit(command_encoder_finish(static_cast<CommandEncoder &&>(encoder)));
	run.future = buffer_map_async(run.readback, MAP_MODE_READ, 0, 16);
	run.step = Step::WAIT_MAP;
}

static void on_pipeline() {
	if (future_state(run.future) == FutureState::PENDING || future_state(run.shader_check) == FutureState::PENDING) {
		return;
	}
	check(future_state(run.shader_check) == FutureState::READY, "the shader module has no compile error");
	if (future_state(run.future) == FutureState::FAILED) {
		report_failure(run.future, "compute pipeline");
		finish();
		return;
	}
	const ComputePipeline pipeline = take_result<Kind::COMPUTE_PIPELINE>(run.future);
	dispatch(pipeline);
}

static void on_map() {
	if (future_state(run.future) == FutureState::PENDING) {
		return;
	}
	uint32_t output[4] = {};
	buffer_mapped_read(run.readback, 0, sizeof(output), output);
	buffer_unmap(run.readback);
	printf("compute result %u %u %u %u\n", output[0], output[1], output[2], output[3]);
	check(output[0] == 11 && output[1] == 21 && output[2] == 31 && output[3] == 41, "the compute pass wrote 11 21 31 41");

	run.future.reset();
	run.shader_check.reset();
	run.storage.reset();
	run.readback.reset();
	run.module.reset();
	run.layout.reset();
	run.pipeline_layout.reset();
	run.group.reset();
	check(live_count() == 0, "no handle is left after the compute test");

	for (int i = 0; i < 1000; i++) {
		create_and_free_everything();
	}
	check(live_count() == 0, "no handle is left after 1000 create and free cycles");

	check(error_count() == 0, "no validation error so far");
	failures += ring_test_run();
	check(live_count() == 0, "no handle is left after the ring test");
	format_test_start();
	run.step = Step::WAIT_FORMATS;
}

static void on_formats() {
	if (format_test_step()) {
		return;
	}
	failures += format_test_failures();
	render_test_start();
	run.step = Step::WAIT_RENDER;
}

static void on_render() {
	if (render_test_step()) {
		return;
	}
	failures += render_test_failures();
	failures += canvas_test_run();
	check(live_count() == 0, "no handle is left after the canvas test");
	wgsl_bindings_test_start();
	run.step = Step::WAIT_WGSL;
}

static void on_wgsl() {
	if (wgsl_bindings_test_step()) {
		return;
	}
	failures += wgsl_bindings_test_failures();
	static_cast<void>(buffer_create(16, 0));
	// The browser reports the error once the queue has been flushed, as a frame's submit does.
	queue_submit(command_encoder_finish(command_encoder_create()));
	run.future = queue_on_done();
	run.frames = 0;
	run.step = Step::WAIT_ERROR;
}

static void on_error() {
	if (future_state(run.future) == FutureState::PENDING || (error_count() == 0 && ++run.frames < 30)) {
		return;
	}
	char message[256];
	last_error(message, sizeof(message));
	printf("validation message: %s\n", message);
	check(error_count() > 0, "a buffer with no usage reports a validation error");
	finish();
}

static void loop() {
	switch (run.step) {
		case Step::REQUEST_TOO_MUCH:
			request_too_much();
			break;
		case Step::WAIT_TOO_MUCH:
			on_too_much();
			break;
		case Step::WAIT_DEVICE:
			if (future_state(run.future) == FutureState::PENDING) {
				break;
			}
			if (future_state(run.future) == FutureState::FAILED) {
				report_failure(run.future, "device request");
				finish();
				break;
			}
			run.future.reset();
			setup();
			break;
		case Step::WAIT_PIPELINE:
			on_pipeline();
			break;
		case Step::WAIT_MAP:
			on_map();
			break;
		case Step::WAIT_FORMATS:
			on_formats();
			break;
		case Step::WAIT_RENDER:
			on_render();
			break;
		case Step::WAIT_WGSL:
			on_wgsl();
			break;
		case Step::WAIT_ERROR:
			on_error();
			break;
		case Step::DONE:
			break;
	}
}

int main() {
	emscripten_set_main_loop(loop, 0, 0);
	return 0;
}
