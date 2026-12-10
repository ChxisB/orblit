/**************************************************************************/
/*  format_test.cpp                                                       */
/**************************************************************************/

#include "engine/backends/webgpu/test/format_test.h"

#include "engine/backends/webgpu/webgpu_binding.h"

#include <emscripten.h>

#include <cstdio>
#include <vector>

using namespace WebGPU;

namespace {

// Frames to wait after the queue is done, because the browser reports an error a little later.
constexpr int SETTLE_FRAMES = 10;

int failures = 0;
int frames = 0;
Future queue_done;
std::vector<Texture> textures;
Texture stencil_texture;
TextureView depth_view;
BindGroupLayout depth_layout;
BindGroup depth_group;

// Formats before this one exist on every device. The ones after it need an optional device feature.
constexpr Format FIRST_OPTIONAL = Format::DEPTH32_FLOAT_STENCIL8;

void check(bool p_ok, const char *p_what) {
	if (!p_ok) {
		failures++;
		printf("FAIL %s\n", p_what);
	}
}

// The table in the JS library is indexed by the enum, so a missing or extra name shifts every later format.
void check_table_length() {
	const int names = EM_ASM_INT({ return OrblitWebGPU.formats.length; });
	check(names == static_cast<int>(Format::FORMAT_COUNT), "the JS format table has one name per format");
}

// A shader reads the depth of a depth and stencil texture through a depth only view. A view of both aspects is
// a validation error there, so the error count at the end shows the aspect word reached the browser.
void make_depth_group() {
	TextureDesc desc;
	desc.width = 4;
	desc.height = 4;
	desc.format = Format::DEPTH24_PLUS_STENCIL8;
	desc.usage = TextureUsage::TEXTURE_BINDING | TextureUsage::RENDER_ATTACHMENT;
	stencil_texture = texture_create(desc);
	TextureViewDesc view;
	view.format = desc.format;
	view.aspect = ViewAspect::DEPTH_ONLY;
	depth_view = texture_view_create(stencil_texture, view);
	const uint32_t depth_sample_type = 2;
	const uint32_t d2_view_dimension = static_cast<uint32_t>(ViewDimension::D2);
	const BindGroupLayoutEntry entry = { 0, ShaderStage::FRAGMENT, BindGroupLayoutEntry::Kind::TEXTURE, depth_sample_type, d2_view_dimension, 0 };
	depth_layout = bind_group_layout_create(&entry, 1);
	const BindGroupEntry bind = BindGroupEntry::view(0, depth_view);
	depth_group = bind_group_create(depth_layout, &bind, 1);
}

} //namespace

void format_test_start() {
	failures = 0;
	frames = 0;
	check_table_length();
	for (uint32_t i = 0; i < static_cast<uint32_t>(FIRST_OPTIONAL); i++) {
		TextureDesc desc;
		desc.format = static_cast<Format>(i);
		desc.width = 4;
		desc.height = 4;
		desc.usage = TextureUsage::TEXTURE_BINDING | TextureUsage::COPY_DST;
		textures.push_back(texture_create(desc));
	}
	make_depth_group();
	queue_submit(command_encoder_finish(command_encoder_create()));
	queue_done = queue_on_done();
}

bool format_test_step() {
	if (future_state(queue_done) == FutureState::PENDING || ++frames < SETTLE_FRAMES) {
		return true;
	}
	check(error_count() == 0, "every format a device always has makes a valid texture, and a depth only view of a stencil format binds");
	textures.clear();
	depth_group.reset();
	depth_layout.reset();
	depth_view.reset();
	stencil_texture.reset();
	queue_done.reset();
	return false;
}

int format_test_failures() {
	return failures;
}
