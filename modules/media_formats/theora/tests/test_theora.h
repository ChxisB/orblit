/**************************************************************************/
/*  test_theora.h                                                         */

#pragma once

#include "core/object/class_registry.h"
#include "scene/resources/video_stream.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestTheora {

#ifdef TOOLS_ENABLED

// Writes a 64 by 48 clip and drops every page after the codec headers.
// Lives in the module, which can see the codec headers.
void write_headers_only_clip(const String &in_path);

TEST_CASE("[Stage][Theora] A clip cut off after its headers still opens") {
	const String path = TestUtils::get_temp_path("headers_only.ogv");
	write_headers_only_clip(path);

	const Ref<VideoStream> stream = Object::cast_to<VideoStream>(ClassRegistry::instantiate("VideoStreamTheora"));
	REQUIRE(stream.is_valid());
	stream->set_file(path);
	const Ref<VideoStreamPlayback> playback = stream->instantiate_playback();
	REQUIRE(playback.is_valid());
	CHECK(playback->get_length() == 0);
	CHECK(playback->get_texture()->get_width() == 64);
	CHECK(playback->get_texture()->get_height() == 48);
}

#endif // TOOLS_ENABLED

} // namespace TestTheora
