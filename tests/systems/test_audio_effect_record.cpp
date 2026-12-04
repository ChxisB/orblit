/**************************************************************************/
/*  test_audio_effect_record.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_effect_record)

#include "core/io/marshalls.h"
#include "core/os/os.h"
#include "systems/audio/audio_system.h"
#include "systems/audio/effects/audio_effect_record.h"

namespace TestAudioEffectRecord {

constexpr int BLOCK_FRAMES = 1024;

// Left rises in steps of 1/128 and right mirrors it, so a swapped or skipped frame shows up in the bytes.
int ramp_step(int in_frame) {
	return in_frame % 64;
}

AudioFrame ramp_frame(int in_frame) {
	const float value = ramp_step(in_frame) / 128.0f;
	return AudioFrame(value, -value);
}

struct Recorder {
	Ref<AudioEffectRecord> effect;
	Ref<AudioEffectRecordInstance> instance;
	int frames_fed = 0;

	Recorder() {
		effect.instantiate();
		instance = effect->instantiate();
	}

	// Pushes frames through the effect the way the mixer does, one block at a time.
	void feed(int in_frames) {
		Vector<AudioFrame> source;
		Vector<AudioFrame> target;
		source.resize(BLOCK_FRAMES);
		target.resize(BLOCK_FRAMES);

		int remaining = in_frames;
		while (remaining > 0) {
			const int count = MIN(remaining, BLOCK_FRAMES);
			for (int i = 0; i < count; i++) {
				source.write[i] = ramp_frame(frames_fed + i);
			}
			instance->process(source.ptr(), target.ptrw(), count);
			frames_fed += count;
			remaining -= count;
		}
	}

	Ref<AudioStreamWAV> record(int in_frames) {
		effect->set_recording_active(true);
		feed(in_frames);
		effect->set_recording_active(false);
		return effect->get_recording();
	}
};

TEST_CASE("[Audio][AudioEffectRecord] Nothing is recorded before a recording starts") {
	Ref<AudioEffectRecord> effect;
	effect.instantiate();
	CHECK_FALSE(effect->is_recording_active());

	// Without an instance there is no bus to record, so the request is refused and there is no data.
	MUTE_ERROR_PRINTING;
	CHECK(effect->get_recording().is_null());
	effect->set_recording_active(true);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(effect->is_recording_active());

	Recorder recorder;
	CHECK_FALSE(recorder.effect->is_recording_active());
	recorder.effect->set_recording_active(true);
	CHECK(recorder.effect->is_recording_active());
	recorder.effect->set_recording_active(false);
	CHECK_FALSE(recorder.effect->is_recording_active());

	// Starting and stopping without a single frame leaves nothing to return.
	MUTE_ERROR_PRINTING;
	CHECK(recorder.effect->get_recording().is_null());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Audio][AudioEffectRecord] Format defaults to 16 bits and can be changed") {
	Ref<AudioEffectRecord> effect;
	effect.instantiate();
	CHECK(effect->get_format() == AudioStreamWAV::FORMAT_16_BITS);
	effect->set_format(AudioStreamWAV::FORMAT_QOA);
	CHECK(effect->get_format() == AudioStreamWAV::FORMAT_QOA);
}

TEST_CASE("[Audio][AudioEffectRecord] Frames pass through whether or not a recording runs") {
	Recorder recorder;
	const AudioFrame source[2] = { AudioFrame(0.25f, -0.5f), AudioFrame(1.0f, 0.125f) };
	AudioFrame target[2];

	SUBCASE("Idle") {
		recorder.instance->process(source, target, 2);
	}
	SUBCASE("Recording") {
		recorder.effect->set_recording_active(true);
		recorder.instance->process(source, target, 2);
		recorder.effect->set_recording_active(false);
	}

	for (int i = 0; i < 2; i++) {
		CHECK(target[i].left == source[i].left);
		CHECK(target[i].right == source[i].right);
	}
	CHECK(recorder.instance->process_silence());
}

TEST_CASE("[Audio][AudioEffectRecord] A 16-bit recording keeps every frame in order") {
	Recorder recorder;
	Ref<AudioStreamWAV> sample = recorder.record(3000);

	REQUIRE(sample.is_valid());
	CHECK(sample->get_format() == AudioStreamWAV::FORMAT_16_BITS);
	CHECK(sample->is_stereo());
	CHECK(sample->get_loop_mode() == AudioStreamWAV::LOOP_DISABLED);
	CHECK(sample->get_mix_rate() == (int)AudioSystem::get_singleton()->get_mix_rate());

	const Vector<uint8_t> data = sample->get_data();
	REQUIRE(data.size() == 3000 * 2 * 2);
	for (int frame = 0; frame < 3000; frame++) {
		const int16_t left = decode_uint16(&data[frame * 4]);
		const int16_t right = decode_uint16(&data[frame * 4 + 2]);
		REQUIRE(left == ramp_step(frame) * 256);
		REQUIRE(right == -ramp_step(frame) * 256);
	}
}

TEST_CASE("[Audio][AudioEffectRecord] An 8-bit recording uses one byte per sample") {
	Recorder recorder;
	recorder.effect->set_format(AudioStreamWAV::FORMAT_8_BITS);
	Ref<AudioStreamWAV> sample = recorder.record(500);

	REQUIRE(sample.is_valid());
	CHECK(sample->get_format() == AudioStreamWAV::FORMAT_8_BITS);
	const Vector<uint8_t> data = sample->get_data();
	REQUIRE(data.size() == 500 * 2);
	for (int frame = 0; frame < 500; frame++) {
		CHECK((int8_t)data[frame * 2] == ramp_step(frame));
		CHECK((int8_t)data[frame * 2 + 1] == -ramp_step(frame));
	}
}

TEST_CASE("[Audio][AudioEffectRecord] Compressed formats give a sample with data") {
	Recorder recorder;

	SUBCASE("IMA ADPCM") {
		recorder.effect->set_format(AudioStreamWAV::FORMAT_IMA_ADPCM);
	}
	SUBCASE("QOA") {
		recorder.effect->set_format(AudioStreamWAV::FORMAT_QOA);
	}

	Ref<AudioStreamWAV> sample = recorder.record(5000);
	REQUIRE(sample.is_valid());
	CHECK(sample->get_format() == recorder.effect->get_format());
	CHECK(sample->is_stereo());
	CHECK(sample->get_data().size() > 0);
	CHECK(sample->get_data().size() < 5000 * 2 * 2);
}

TEST_CASE("[Audio][AudioEffectRecord] A format outside the known ones gives an empty sample") {
	Recorder recorder;
	recorder.effect->set_format((AudioStreamWAV::Format)42);

	MUTE_ERROR_PRINTING;
	Ref<AudioStreamWAV> sample = recorder.record(100);
	UNMUTE_ERROR_PRINTING;

	REQUIRE(sample.is_valid());
	CHECK(sample->get_data().is_empty());
}

TEST_CASE("[Audio][AudioEffectRecord] A new recording replaces the old one") {
	Recorder recorder;
	recorder.record(2000);
	const int second_start = recorder.frames_fed;
	Ref<AudioStreamWAV> sample = recorder.record(700);

	REQUIRE(sample.is_valid());
	const Vector<uint8_t> data = sample->get_data();
	REQUIRE(data.size() == 700 * 4);
	CHECK((int16_t)decode_uint16(&data[0]) == ramp_step(second_start) * 256);
}

TEST_CASE("[Audio][AudioEffectRecord] A recording longer than the ring buffer is still complete") {
	Recorder recorder;
	// The ring holds 1.5 seconds rounded up to a power of two. This writes more frames than that.
	const int total_frames = 200000;

	recorder.effect->set_recording_active(true);
	// The worker has to empty the ring while the mixer keeps writing, so give it time between blocks.
	for (int fed = 0; fed < total_frames; fed += BLOCK_FRAMES) {
		recorder.feed(MIN(BLOCK_FRAMES, total_frames - fed));
		OS::get_singleton()->delay_usec(200);
	}
	recorder.effect->set_recording_active(false);

	Ref<AudioStreamWAV> sample = recorder.effect->get_recording();
	REQUIRE(sample.is_valid());
	const Vector<uint8_t> data = sample->get_data();
	REQUIRE(data.size() == total_frames * 4);
	for (int frame = 0; frame < total_frames; frame++) {
		REQUIRE((int16_t)decode_uint16(&data[frame * 4]) == ramp_step(frame) * 256);
	}
}

TEST_CASE("[Audio][AudioEffectRecord] A new instance stops the recording of the old one") {
	Recorder recorder;
	recorder.effect->set_recording_active(true);
	recorder.feed(100);
	CHECK(recorder.effect->is_recording_active());

	Ref<AudioEffectInstance> replacement = recorder.effect->instantiate();
	CHECK_FALSE(recorder.effect->is_recording_active());
	MUTE_ERROR_PRINTING;
	CHECK(recorder.effect->get_recording().is_null());
	UNMUTE_ERROR_PRINTING;
}

} // namespace TestAudioEffectRecord
