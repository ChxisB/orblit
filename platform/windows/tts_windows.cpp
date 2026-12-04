/**************************************************************************/
/*  tts_windows.cpp                                                       */

#include "tts_windows.h"

#include "tts_driver_onecore.h"
#include "tts_driver_sapi.h"

TTS_Windows *TTS_Windows::singleton = nullptr;

TTS_Windows *TTS_Windows::get_singleton() {
	return singleton;
}

bool TTS_Windows::is_speaking() const {
	if (driver) {
		return driver->is_speaking();
	}
	return false;
}

bool TTS_Windows::is_paused() const {
	if (driver) {
		return driver->is_paused();
	}
	return false;
}

Array TTS_Windows::get_voices() const {
	if (driver) {
		return driver->get_voices();
	}
	return Array();
}

void TTS_Windows::speak(const String &in_text, const String &in_voice, int in_volume, float in_pitch, float in_rate, int64_t in_utterance_id, bool in_interrupt) {
	if (driver) {
		driver->speak(in_text, in_voice, in_volume, in_pitch, in_rate, in_utterance_id, in_interrupt);
	}
}

void TTS_Windows::pause() {
	if (driver) {
		driver->pause();
	}
}

void TTS_Windows::resume() {
	if (driver) {
		driver->resume();
	}
}

void TTS_Windows::stop() {
	if (driver) {
		driver->stop();
	}
}

void TTS_Windows::process_events() {
	if (driver) {
		driver->process_events();
	}
}

TTS_Windows::TTS_Windows() {
	// Try OneCore driver.
	if (!driver) {
		driver = heap_new(TTSDriverOneCore);
		if (!driver->init()) {
			heap_delete(driver);
			driver = nullptr;
		}
	}
	// Try SAPI driver.
	if (!driver) {
		driver = heap_new(TTSDriverSAPI);
		if (!driver->init()) {
			heap_delete(driver);
			driver = nullptr;
		}
	}
}

TTS_Windows::~TTS_Windows() {
	heap_delete(driver);
}
