/**************************************************************************/
/*  audio_stream_preview.h                                                */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/object/worker_thread_pool.h"
#include "scene/resources/audio/audio_stream.h"
#include "scene/stage/entity.h"

class AudioStreamPreview : public RefCounted {
	ORBLIT_CLASS(AudioStreamPreview, RefCounted);
	friend class AudioStream;
	LocalVector<uint8_t> preview;
	float length;

	friend class AudioStreamPreviewGenerator;
	uint64_t version = 1;

public:
	uint64_t get_version() const { return version; }
	float get_length() const;
	float get_max(float in_time, float in_time_next) const;
	float get_min(float in_time, float in_time_next) const;

	AudioStreamPreview();
};

class AudioStreamPreviewGenerator : public Entity {
	ORBLIT_CLASS(AudioStreamPreviewGenerator, Entity);

	static AudioStreamPreviewGenerator *singleton;

	struct Preview {
		Ref<AudioStreamPreview> preview;
		Ref<AudioStream> base_stream;
		Ref<AudioStreamPlayback> playback;
		SafeFlag generating;
		ObjectID id;
		WorkerThreadPool::TaskID task_id = WorkerThreadPool::INVALID_TASK_ID;

		// Needed for the bookkeeping of the Map
		void operator=(const Preview &in_rhs) {
			preview = in_rhs.preview;
			base_stream = in_rhs.base_stream;
			playback = in_rhs.playback;
			generating.set_to(generating.is_set());
			id = in_rhs.id;
			task_id = in_rhs.task_id;
		}
		Preview(const Preview &in_rhs) {
			preview = in_rhs.preview;
			base_stream = in_rhs.base_stream;
			playback = in_rhs.playback;
			generating.set_to(generating.is_set());
			id = in_rhs.id;
			task_id = in_rhs.task_id;
		}
		Preview() {}
	};

	HashMap<ObjectID, Preview> previews;

	static void _preview_thread(void *in_preview);

	void _update_emit(ObjectID in_id_arg);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static AudioStreamPreviewGenerator *get_singleton() { return singleton; }

	Ref<AudioStreamPreview> generate_preview(const Ref<AudioStream> &in_stream);

	AudioStreamPreviewGenerator();
	~AudioStreamPreviewGenerator();
};
