/**************************************************************************/
/*  steam.h                                                               */

#pragma once

#include "startup/steam_calls.h"
#include "startup/steam_library.h"

#include "core/object/object.h"

// Steam for games: the player's name and id, achievements, stats and rich presence. Every call is safe without Steam
// running. It answers with false, zero or an empty string, so a game plays the same on and off the store.
class Steam : public Object {
	ORBLIT_CLASS(Steam, Object);

	static Steam *singleton;
	static void register_members();

	SteamLibrary library;
	SteamCalls calls;
	bool started = false;

public:
	static Steam *get_singleton() { return singleton; }

	// Loads the Steam library and starts it. Calling it again after success does nothing and reports success.
	bool initialize();
	// Takes calls from somewhere other than the Steam library. Tests use it to give the service fakes.
	void attach(const SteamCalls &in_calls);
	void shutdown();
	[[nodiscard]] bool is_available() const { return started; }

	[[nodiscard]] String get_persona_name() const;
	[[nodiscard]] int64_t get_steam_id() const;

	bool unlock_achievement(const String &in_name_arg);
	bool clear_achievement(const String &in_name_arg);
	[[nodiscard]] bool is_achievement_unlocked(const String &in_name_arg) const;

	bool set_stat_int(const String &in_name_arg, int32_t in_value);
	[[nodiscard]] int32_t get_stat_int(const String &in_name_arg, int32_t in_fallback = 0) const;
	bool set_stat_float(const String &in_name_arg, float in_value);
	[[nodiscard]] float get_stat_float(const String &in_name_arg, float in_fallback = 0.0f) const;
	// Steam keeps stats and achievements on the player's machine until this sends them to the server.
	bool save_stats();

	bool set_rich_presence(const String &in_key, const String &in_value);

	Steam();
	~Steam();
};
