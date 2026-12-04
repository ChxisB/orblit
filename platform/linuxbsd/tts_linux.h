/**************************************************************************/
/*  tts_linux.h                                                           */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/list.h"
#include "core/object/object.h"
#include "core/os/thread.h"
#include "core/os/thread_safe.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"

#ifdef SOWRAP_ENABLED
#include "speechd-so_wrap.h"
#else
#include <libspeechd.h>
#endif

struct TTSUtterance;

class TTS_Linux : public Object {
	ORBLIT_SOFTCLASS(TTS_Linux, Object);
	_THREAD_SAFE_CLASS_

	List<TTSUtterance> queue;
	SPDConnection *synth = nullptr;
	bool speaking = false;
	bool paused = false;
	int last_msg_id = -1;
	HashMap<int, int64_t> ids;

	struct VoiceInfo {
		String language;
		String variant;
	};
	mutable bool voices_loaded = false;
	mutable HashMap<String, VoiceInfo> voices;

	Thread init_thread;

	static void speech_init_thread_func(void *in_userdata);
	static void speech_event_callback(size_t in_msg_id, size_t in_client_id, SPDNotificationType in_type_arg);
	static void speech_event_index_mark(size_t in_msg_id, size_t in_client_id, SPDNotificationType in_type_arg, char *in_index_mark);

	static TTS_Linux *singleton;

protected:
	void _load_voices() const;
	void _speech_event(int in_msg_id, int in_type_arg);
	void _speech_index_mark(int in_msg_id, int in_type_arg, const String &in_index_mark);

public:
	static TTS_Linux *get_singleton();

	bool is_speaking() const;
	bool is_paused() const;
	Array get_voices() const;

	void speak(const String &in_text, const String &in_voice, int in_volume = 50, float in_pitch = 1.f, float in_rate = 1.f, int64_t in_utterance_id = 0, bool in_interrupt = false);
	void pause();
	void resume();
	void stop();

	TTS_Linux();
	~TTS_Linux();
};
