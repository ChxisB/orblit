/**************************************************************************/
/*  sound_probe.h                                                         */

#pragma once

#include "core/containers/local_vector.h"
#include "core/os/os.h"
#include "scene/audio/audio_stream_player.h"
#include "scene/resources/audio/audio_stream_wav.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/audio/audio_driver.h"
#include "systems/audio/audio_system.h"
#include "tests/test_macros.h"

// Tells a test which theme sound a control just played. The probe owns a few
// silent streams. The test installs them on the control, acts on the control,
// and asks take() which stream started. Declare the probe before the control
// so the control goes first.
class ThemeSoundProbe {
	static constexpr int SAMPLE_COUNT = 2000;
	static constexpr int MIX_RATE = 44100;
	static constexpr int MAX_DRAIN_MS = 2000;

	LocalVector<Ref<AudioStreamWAV>> streams;

	int _index_of(const Ref<AudioStream> &in_stream) const {
		for (uint32_t i = 0; i < streams.size(); i++) {
			if (streams[i] == in_stream) {
				return i;
			}
		}
		return -1;
	}

	bool _playback_is_live() const {
		// Only a playback holds a stream besides the probe, once the control has let go of it.
		for (const Ref<AudioStreamWAV> &stream : streams) {
			if (stream->get_reference_count() > 1) {
				return true;
			}
		}
		return false;
	}

public:
	explicit ThemeSoundProbe(int in_count) {
		// The runner starts audio only for tests tagged Audio. The last driver is the dummy one.
		if (AudioSystem::get_singleton() == nullptr) {
			AudioDriverManager::initialize(AudioDriverManager::get_driver_count() - 1);
			heap_new(AudioSystem)->init();
		}

		Vector<uint8_t> silence;
		silence.resize(SAMPLE_COUNT);
		memset(silence.ptrw(), 0, silence.size());
		for (int i = 0; i < in_count; i++) {
			Ref<AudioStreamWAV> stream;
			stream.instantiate();
			stream->set_format(AudioStreamWAV::FORMAT_8_BITS);
			stream->set_mix_rate(MIX_RATE);
			stream->set_data(silence);
			streams.push_back(stream);
		}
	}

	~ThemeSoundProbe() {
		// A deleted player leaves its playback to the mixer thread, which frees it a moment later.
		// Leaving before that would report the playbacks as leaked objects.
		for (int waited_ms = 0; waited_ms < MAX_DRAIN_MS && _playback_is_live(); waited_ms++) {
			OS::get_singleton()->delay_usec(1000);
		}
	}

	Ref<AudioStreamWAV> stream(int in_index) const {
		return streams[in_index];
	}

	// Returns the index of the probe stream that started since the last call, or -1 for none.
	// It also removes the players, so the next call sees only newer sounds.
	int take() {
		Window *root = Stage::get_singleton()->get_root();
		int started = -1;
		for (int i = root->get_child_count() - 1; i >= 0; i--) {
			AudioStreamPlayer *player = Object::cast_to<AudioStreamPlayer>(root->get_child(i));
			if (player == nullptr) {
				continue;
			}
			const int index = _index_of(player->get_stream());
			if (index >= 0) {
				started = index;
			}
			root->remove_child(player);
			heap_delete(player);
		}
		return started;
	}
};
