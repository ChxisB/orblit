/**************************************************************************/
/*  test_audio_signal_map.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_signal_map)

#ifdef TOOLS_ENABLED

#include "editor/audio/editor_audio_signal_map.h"

namespace TestAudioSignalMap {

TEST_CASE("[Editor][AudioSignalMap] A bus sits one column out from the bus it plays into") {
	// Master, Music to Master, Drums to Music, SFX to Master.
	const Vector<int> depths = EditorAudioSignalMap::get_depths({ -1, 0, 1, 0 });

	CHECK(depths == Vector<int>({ 0, 1, 2, 1 }));
}

TEST_CASE("[Editor][AudioSignalMap] Cards stack in their column and Master sits halfway down") {
	const Vector<Size2> sizes = { Size2(100, 40), Size2(100, 40), Size2(100, 40), Size2(100, 40) };

	const Vector<Point2> positions = EditorAudioSignalMap::get_card_positions({ 0, 1, 2, 1 }, sizes, Size2(20, 10));

	CHECK(positions[2] == Point2(0, 0));
	CHECK(positions[1] == Point2(120, 0));
	CHECK(positions[3] == Point2(120, 50));
	CHECK(positions[0] == Point2(240, 25));
}

TEST_CASE("[Editor][AudioSignalMap] A line can only be dropped on an earlier bus it does not already reach") {
	CHECK(EditorAudioSignalMap::can_send(2, 1, 0));

	CHECK_FALSE(EditorAudioSignalMap::can_send(2, 0, 0));
	CHECK_FALSE(EditorAudioSignalMap::can_send(1, 2, 0));
	CHECK_FALSE(EditorAudioSignalMap::can_send(2, 2, 0));
	CHECK_FALSE(EditorAudioSignalMap::can_send(0, 0, -1));
}

} // namespace TestAudioSignalMap

#endif // TOOLS_ENABLED
