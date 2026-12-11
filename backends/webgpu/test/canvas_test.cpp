/**************************************************************************/
/*  canvas_test.cpp                                                       */
/**************************************************************************/

#include "canvas_test.h"

#include "backends/webgpu/webgpu_binding.h"
#include "backends/webgpu/webgpu_commands.h"

#include <emscripten.h>

#include <cstdio>
#include <utility>

using namespace WebGPU;

namespace {

constexpr uint32_t WIDTH = 64;
constexpr uint32_t HEIGHT = 32;

int failures = 0;

void check(bool in_ok_arg, const char *in_what) {
	if (!in_ok_arg) {
		failures++;
		printf("FAIL %s\n", in_what);
	}
}

// The engine finds its canvas in Module, so the test puts one there.
EM_JS(void, make_canvas, (), {
	const canvas = document.createElement('canvas');
	document.body.appendChild(canvas);
	Module['canvas'] = canvas;
});

// Copies the canvas into a 2D canvas and packs one pixel as r, g, b, a from the low byte up.
// The copy has to happen in the task that submitted the frame.
EM_JS(int, canvas_pixel, (int in_x_arg, int in_y_arg), {
	const source = Module['canvas'];
	const copy = document.createElement('canvas');
	copy.width = source.width;
	copy.height = source.height;
	const context = copy.getContext('2d');
	context.drawImage(source, 0, 0);
	const d = context.getImageData(in_x_arg, in_y_arg, 1, 1).data;
	return d[0] | (d[1] << 8) | (d[2] << 16) | (d[3] << 24);
});

EM_JS(int, canvas_width, (), { return Module['canvas'].width; });

int clear_and_read(const Canvas &in_canvas, Format in_format_arg, const float (&in_color)[4]) {
	Texture frame = canvas_acquire(in_canvas);
	TextureView view = texture_view_create(frame, { in_format_arg, ViewDimension::D2, 0, 1, 0, 1 });
	ColorAttachment attachment;
	attachment.view = view.get();
	for (int i = 0; i < 4; i++) {
		attachment.clear[i] = in_color[i];
	}
	CommandStream stream;
	stream.begin_render_pass(&attachment, 1, nullptr);
	stream.end_render_pass();
	CommandEncoder encoder = command_encoder_create();
	encode(encoder, stream);
	queue_submit(command_encoder_finish(std::move(encoder)));
	return canvas_pixel(4, 4);
}

} //namespace

int canvas_test_run() {
	failures = 0;
	make_canvas();
	const Canvas canvas = canvas_create();
	check(canvas.is_valid(), "the page canvas gives a WebGPU context");
	if (!canvas.is_valid()) {
		return failures;
	}
	const Format format = canvas_preferred_format();
	check(format == Format::BGRA8_UNORM || format == Format::RGBA8_UNORM, "the preferred canvas format is an eight bit one");
	canvas_configure(canvas, WIDTH, HEIGHT, format);
	check(canvas_width() == static_cast<int>(WIDTH), "configure sizes the canvas");

	const float green[4] = { 0, 1, 0, 1 };
	const float red[4] = { 1, 0, 0, 1 };
	check(clear_and_read(canvas, format, green) == static_cast<int>(0xff00ff00u), "the first frame shows green");
	check(clear_and_read(canvas, format, red) == static_cast<int>(0xff0000ffu), "the second frame shows red");

	canvas_configure(canvas, WIDTH / 2, HEIGHT / 2, format);
	check(canvas_width() == static_cast<int>(WIDTH / 2), "a second configure resizes the canvas");
	check(clear_and_read(canvas, format, green) == static_cast<int>(0xff00ff00u), "a frame after a resize shows green");
	check(error_count() == 0, "the canvas frames raised no validation error");
	return failures;
}
