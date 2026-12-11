/**************************************************************************/
/*  test_editor_system_info.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_system_info)

#ifdef TOOLS_ENABLED

#include "editor/editor_system_info.h"

namespace TestEditorSystemInfo {

TEST_CASE("[Editor] Official builds show the version alone") {
	CHECK(EditorSystemInfo::engine_label("2.1.stable", "official", "abcdef123456") == "Orblit v2.1.stable");
}

TEST_CASE("[Editor] Custom builds show a short hash or unknown") {
	CHECK(EditorSystemInfo::engine_label("2.1.dev", "custom_build", "abcdef1234567890") == "Orblit v2.1.dev (abcdef123)");
	CHECK(EditorSystemInfo::engine_label("2.1.dev", "custom_build", "") == "Orblit v2.1.dev unknown");
}

TEST_CASE("[Editor] The platform line adds the version and session type when they exist") {
	CHECK(EditorSystemInfo::platform_label("Ubuntu", "24.04", "Wayland") == "Ubuntu 24.04 on Wayland");
	CHECK(EditorSystemInfo::platform_label("macOS", "", "") == "macOS");
	CHECK(EditorSystemInfo::platform_label("Windows", "11", "") == "Windows 11");
}

TEST_CASE("[Editor] The display line lists every monitor") {
	Vector<EditorSystemInfo::ScreenFacts> screens;
	EditorSystemInfo::ScreenFacts first;
	first.size = Size2i(1920, 1080);
	first.refresh_rate = 60.0f;
	screens.push_back(first);
	CHECK(EditorSystemInfo::display_label("", true, screens) == "Single-window, 1 monitor (1920x1080 @ 60.00 Hz)");

	EditorSystemInfo::ScreenFacts second;
	second.size = Size2i(2560, 1440);
	second.refresh_rate = 143.97f;
	screens.push_back(second);
	CHECK(EditorSystemInfo::display_label("X11 display driver", false, screens) == "X11 display driver, Multi-window, 2 monitors (1920x1080 @ 60.00 Hz, 2560x1440 @ 143.97 Hz)");
}

TEST_CASE("[Editor] Rendering names are made readable") {
	CHECK(EditorSystemInfo::rendering_label("vulkan", "forward_plus", false) == "Vulkan (Forward+)");
	CHECK(EditorSystemInfo::rendering_label("d3d12", "mobile", false) == "Direct3D 12 (Mobile)");
	CHECK(EditorSystemInfo::rendering_label("opengl3_angle", "gl_compatibility", false) == "OpenGL ES 3/ANGLE (Compatibility)");
	CHECK(EditorSystemInfo::rendering_label("Metal", "Mobile", false) == "Metal (Mobile)");
	CHECK(EditorSystemInfo::rendering_label("mystery", "other", false) == "mystery (other)");
}

TEST_CASE("[Editor] The plain OpenGL driver depends on GLES over GL") {
	CHECK(EditorSystemInfo::rendering_label("opengl3", "gl_compatibility", true) == "OpenGL 3 (Compatibility)");
	CHECK(EditorSystemInfo::rendering_label("opengl3", "gl_compatibility", false) == "OpenGL ES 3 (Compatibility)");
}

TEST_CASE("[Editor] The graphics line adds the driver name and version") {
	Vector<String> info;
	CHECK(EditorSystemInfo::graphics_label("dedicated", "Some GPU", info) == "dedicated Some GPU");
	CHECK(EditorSystemInfo::graphics_label("", "Some GPU", info) == "Some GPU");

	info.push_back("mesa");
	info.push_back("24.1");
	CHECK(EditorSystemInfo::graphics_label("integrated", "Some GPU", info) == "integrated Some GPU (mesa; 24.1)");

	info.write[1] = "";
	CHECK(EditorSystemInfo::graphics_label("", "Some GPU", info) == "Some GPU (mesa)");
	info.write[0] = "";
	CHECK(EditorSystemInfo::graphics_label("", "Some GPU", info) == "Some GPU");
}

TEST_CASE("[Editor] Processor, memory and audio lines") {
	CHECK(EditorSystemInfo::processor_label("Fast CPU", 16) == "Fast CPU (16 threads)");
	CHECK(EditorSystemInfo::memory_label(0).is_empty());
	CHECK(EditorSystemInfo::memory_label(-1).is_empty());
	const int64_t eight_gib = 8LL * 1024 * 1024 * 1024;
	CHECK(EditorSystemInfo::memory_label(eight_gib) == String::humanize_size(eight_gib) + " memory");
	CHECK(EditorSystemInfo::audio_label("CoreAudio", 44100, "Stereo/mono") == "CoreAudio (44100 Hz, Stereo/mono)");
}

TEST_CASE("[Editor] Parts are joined with dashes") {
	Vector<String> parts;
	parts.push_back("a");
	parts.push_back("b");
	CHECK(EditorSystemInfo::join_parts(parts) == "a - b");
}

} // namespace TestEditorSystemInfo

#endif // TOOLS_ENABLED
