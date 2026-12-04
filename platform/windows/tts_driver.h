/**************************************************************************/
/*  tts_driver.h                                                          */

#pragma once

#include "core/object/object.h"

class TTSDriver : public Object {
	ORBLIT_SOFTCLASS(TTSDriver, Object);

public:
	virtual bool is_speaking() const = 0;
	virtual bool is_paused() const = 0;
	virtual Array get_voices() const = 0;

	virtual void speak(const String &in_text, const String &in_voice, int in_volume = 50, float in_pitch = 1.f, float in_rate = 1.f, int64_t in_utterance_id = 0, bool in_interrupt = false) = 0;
	virtual void pause() = 0;
	virtual void resume() = 0;
	virtual void stop() = 0;

	virtual void process_events() = 0;

	virtual bool init() = 0;

	virtual ~TTSDriver() {}
};
