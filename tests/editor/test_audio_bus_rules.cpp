/**************************************************************************/
/*  test_audio_bus_rules.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_bus_rules)

#ifdef TOOLS_ENABLED

#include "editor/audio/audio_bus_rules.h"

namespace TestAudioBusRules {

TEST_CASE("[Editor][AudioBusRules] The volume curve runs from silence to a small boost") {
	CHECK(audio_bus_rules::normalized_to_db(0.0f) == doctest::Approx(-80.0f));
	CHECK(audio_bus_rules::normalized_to_db(1.0f) == doctest::Approx(6.02f));
	CHECK(audio_bus_rules::normalized_to_db(0.5f) == doctest::Approx(-5.625f));
}

TEST_CASE("[Editor][AudioBusRules] A slider position survives the trip through dB") {
	for (float position = 0.0f; position <= 1.0f; position += 0.01f) {
		const float db = audio_bus_rules::normalized_to_db(position);
		CHECK(audio_bus_rules::db_to_normalized(db) == doctest::Approx(position).epsilon(0.01));
	}
}

TEST_CASE("[Editor][AudioBusRules] Volumes are shown with a sign") {
	CHECK(audio_bus_rules::volume_text(0.01f) == " 0.0 dB");
	CHECK(audio_bus_rules::volume_text(-0.01f) == " 0.0 dB");
	CHECK(audio_bus_rules::volume_text(-12.34f) == "-12.3 dB");
	CHECK(audio_bus_rules::volume_text(3.0f) == "+3.0 dB");
}

TEST_CASE("[Editor][AudioBusRules] The scale labels its top notches and two below") {
	CHECK(audio_bus_rules::is_labeled_notch(6.0f));
	CHECK(audio_bus_rules::is_labeled_notch(-6.0f));
	CHECK_FALSE(audio_bus_rules::is_labeled_notch(-12.0f));
	CHECK(audio_bus_rules::is_labeled_notch(-24.0f));
	CHECK(audio_bus_rules::is_labeled_notch(-72.0f));
	CHECK(audio_bus_rules::notch_text(0.0f) == "+0 dB");
	CHECK(audio_bus_rules::notch_text(-24.0f) == "-24 dB");
}

TEST_CASE("[Editor][AudioBusRules] A taken bus name gets the first free number") {
	const LocalVector<String> taken = { "Master", "Music", "Music 2" };
	CHECK(audio_bus_rules::unused_bus_name("Voice", taken) == "Voice");
	CHECK(audio_bus_rules::unused_bus_name("Music", taken) == "Music 3");
}

TEST_CASE("[Editor][AudioBusRules] A dropped effect allows for the slot it left") {
	CHECK(audio_bus_rules::effect_drop_position(2, false, -1) == 2);
	CHECK(audio_bus_rules::effect_drop_position(2, true, -1) == 3);
	CHECK(audio_bus_rules::effect_drop_position(2, true, 0) == 2);
	CHECK(audio_bus_rules::effect_drop_position(0, false, 2) == 0);
}

TEST_CASE("[Editor][AudioBusRules] Undoing a bus move puts the bus back") {
	// The bus went right, so it now sits one before the index it was sent to.
	audio_bus_rules::BusMove back = audio_bus_rules::reverse_of({ 1, 4 });
	CHECK(back.bus == 3);
	CHECK(back.to_index == 1);

	// The bus went left, so its old place is one further along.
	back = audio_bus_rules::reverse_of({ 3, 1 });
	CHECK(back.bus == 1);
	CHECK(back.to_index == 4);
}

} // namespace TestAudioBusRules

#endif // TOOLS_ENABLED
