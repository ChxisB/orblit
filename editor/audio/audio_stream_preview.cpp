/**************************************************************************/
/*  audio_stream_preview.cpp                                              */

#include "audio_stream_preview.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "systems/audio/audio_system.h"

float AudioStreamPreview::get_length() const {
	return length;
}

float AudioStreamPreview::get_max(float in_time, float in_time_next) const {
	if (length == 0) {
		return 0;
	}

	int max = preview.size() / 2;
	if (max == 0) {
		return 0;
	}

	int time_from = in_time / length * max;
	int time_to = in_time_next / length * max;
	time_from = CLAMP(time_from, 0, max - 1);
	time_to = CLAMP(time_to, 0, max - 1);

	if (time_to <= time_from) {
		time_to = time_from + 1;
	}

	uint8_t vmax = 0;

	for (int i = time_from; i < time_to; i++) {
		uint8_t v = preview[i * 2 + 1];
		if (i == 0 || v > vmax) {
			vmax = v;
		}
	}

	return (vmax / 255.0) * 2.0 - 1.0;
}

float AudioStreamPreview::get_min(float in_time, float in_time_next) const {
	if (length == 0) {
		return 0;
	}

	int max = preview.size() / 2;
	if (max == 0) {
		return 0;
	}

	int time_from = in_time / length * max;
	int time_to = in_time_next / length * max;
	time_from = CLAMP(time_from, 0, max - 1);
	time_to = CLAMP(time_to, 0, max - 1);

	if (time_to <= time_from) {
		time_to = time_from + 1;
	}

	uint8_t vmin = 255;

	for (int i = time_from; i < time_to; i++) {
		uint8_t v = preview[i * 2];
		if (i == 0 || v < vmin) {
			vmin = v;
		}
	}

	return (vmin / 255.0) * 2.0 - 1.0;
}

AudioStreamPreview::AudioStreamPreview() {
	length = 0;
}

////

void AudioStreamPreviewGenerator::_update_emit(ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("preview_updated"), in_id_arg);
}

void AudioStreamPreviewGenerator::_preview_thread(void *in_preview) {
	Thread::set_name("AudioStreamPreviewGenerator");

	Preview *preview = static_cast<Preview *>(in_preview);

	float muxbuff_chunk_s = 0.25;

	int mixbuff_chunk_frames = AudioSystem::get_singleton()->get_mix_rate() * muxbuff_chunk_s;

	LocalVector<AudioFrame> mix_chunk;
	mix_chunk.resize(mixbuff_chunk_frames);

	int frames_total = AudioSystem::get_singleton()->get_mix_rate() * preview->preview->length;
	int frames_todo = frames_total;

	const uint64_t update_interval_usec = 16000; // Roughly 60 Hz.
	uint64_t time_accum_usec = 0;
	uint64_t last_time_usec = OS::get_singleton()->get_ticks_usec();

	preview->playback->start();

	while (frames_todo) {
		int ofs_write = uint64_t(frames_total - frames_todo) * uint64_t(preview->preview->preview.size() / 2) / uint64_t(frames_total);
		int to_read = MIN(frames_todo, mixbuff_chunk_frames);
		int to_write = uint64_t(to_read) * uint64_t(preview->preview->preview.size() / 2) / uint64_t(frames_total);
		to_write = MIN(to_write, int(preview->preview->preview.size() / 2) - ofs_write);

		preview->playback->mix(mix_chunk.ptr(), 1.0, to_read);

		for (int i = 0; i < to_write; i++) {
			float max = -1000;
			float min = 1000;
			int from = uint64_t(i) * to_read / to_write;
			int to = (uint64_t(i) + 1) * to_read / to_write;
			to = MIN(to, to_read);
			from = MIN(from, to_read - 1);
			if (to == from) {
				to = from + 1;
			}

			for (int j = from; j < to; j++) {
				max = MAX(max, mix_chunk[j].left);
				max = MAX(max, mix_chunk[j].right);

				min = MIN(min, mix_chunk[j].left);
				min = MIN(min, mix_chunk[j].right);
			}

			uint8_t pfrom = CLAMP((min * 0.5 + 0.5) * 255, 0, 255);
			uint8_t pto = CLAMP((max * 0.5 + 0.5) * 255, 0, 255);

			preview->preview->preview[(ofs_write + i) * 2 + 0] = pfrom;
			preview->preview->preview[(ofs_write + i) * 2 + 1] = pto;
		}

		frames_todo -= to_read;

		uint64_t new_time_usec = OS::get_singleton()->get_ticks_usec();
		time_accum_usec += new_time_usec - last_time_usec;
		last_time_usec = new_time_usec;
		if (time_accum_usec >= update_interval_usec) {
			time_accum_usec = 0;
			member_callable(singleton, &AudioStreamPreviewGenerator::_update_emit).call_deferred(preview->id);
		}
	}

	member_callable(singleton, &AudioStreamPreviewGenerator::_update_emit).call_deferred(preview->id);

	preview->preview->version++;

	preview->playback->stop();

	preview->generating.clear();
}

Ref<AudioStreamPreview> AudioStreamPreviewGenerator::generate_preview(const Ref<AudioStream> &in_stream) {
	RETURN_VALUE_IF(in_stream.is_null(), Ref<AudioStreamPreview>());

	if (previews.has(in_stream->get_instance_id())) {
		return previews[in_stream->get_instance_id()].preview;
	}

	//no preview exists

	previews[in_stream->get_instance_id()] = Preview();

	Preview *preview = &previews[in_stream->get_instance_id()];
	preview->base_stream = in_stream;
	preview->playback = preview->base_stream->instantiate_playback();
	preview->generating.set();
	preview->id = in_stream->get_instance_id();

	float len_s = preview->base_stream->get_length();
	if (len_s == 0) {
		len_s = 60 * 5; //five minutes
	}

	int frames = AudioSystem::get_singleton()->get_mix_rate() * len_s;

	LocalVector<uint8_t> maxmin;
	int pw = frames / 20;
	maxmin.resize(pw * 2);
	for (int i = 0; i < pw * 2; i++) {
		maxmin[i] = 127;
	}

	preview->preview.instantiate();
	preview->preview->preview = maxmin;
	preview->preview->length = len_s;

	if (preview->playback.is_valid()) {
		preview->task_id = WorkerThreadPool::get_singleton()->add_native_task(&AudioStreamPreviewGenerator::_preview_thread, preview, true, "AudioStreamPreviewGenerator");
	}

	return preview->preview;
}

void AudioStreamPreviewGenerator::register_members() {
	ClassRegistry::bind_method(D_METHOD("generate_preview", "stream"), &AudioStreamPreviewGenerator::generate_preview);

	ADD_SIGNAL(MethodInfo("preview_updated", PropertyInfo(Variant::INT, "obj_id")));
}

AudioStreamPreviewGenerator *AudioStreamPreviewGenerator::singleton = nullptr;

void AudioStreamPreviewGenerator::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_FRAME: {
			List<ObjectID> to_erase;
			for (KeyValue<ObjectID, Preview> &E : previews) {
				if (!E.value.generating.is_set()) {
					if (E.value.task_id != WorkerThreadPool::INVALID_TASK_ID) {
						if (WorkerThreadPool::get_singleton()->is_task_completed(E.value.task_id)) {
							WorkerThreadPool::get_singleton()->wait_for_task_completion(E.value.task_id);
							E.value.task_id = WorkerThreadPool::INVALID_TASK_ID;
						}
					} else if (!ObjectRegistry::get_instance(E.key)) { //no longer in use, get rid of preview
						to_erase.push_back(E.key);
					}
				}
			}

			while (to_erase.front()) {
				previews.erase(to_erase.front()->get());
				to_erase.pop_front();
			}
		} break;
	}
}

AudioStreamPreviewGenerator::AudioStreamPreviewGenerator() {
	singleton = this;
	set_frame_enabled(true);
}

AudioStreamPreviewGenerator::~AudioStreamPreviewGenerator() {
	for (KeyValue<ObjectID, Preview> &E : previews) {
		if (E.value.task_id != WorkerThreadPool::INVALID_TASK_ID) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(E.value.task_id);
		}
	}
	previews.clear();
}
