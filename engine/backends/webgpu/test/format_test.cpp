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
	queue_submit(command_encoder_finish(command_encoder_create()));
	queue_done = queue_on_done();
}

bool format_test_step() {
	if (future_state(queue_done) == FutureState::PENDING || ++frames < SETTLE_FRAMES) {
		return true;
	}
	check(error_count() == 0, "every format a device always has makes a valid texture");
	textures.clear();
	queue_done.reset();
	return false;
}

int format_test_failures() {
	return failures;
}
