/**************************************************************************/
/*  steam.cpp                                                             */

#include "steam.h"

#include "core/object/class_registry.h"

Steam *Steam::singleton = nullptr;

Steam::Steam() {
	if (singleton == nullptr) {
		singleton = this;
	}
}

Steam::~Steam() {
	shutdown();
	if (singleton == this) {
		singleton = nullptr;
	}
}

bool Steam::initialize() {
	if (started) {
		return true;
	}
	if (!library.open()) {
		return false;
	}
	SteamCalls found = SteamCalls::resolve(library);
	if (!found.can_init() || !found.init()) {
		library.close();
		return false;
	}
	attach(found);
	return true;
}

void Steam::attach(const SteamCalls &in_calls) {
	calls = in_calls;
	calls.open_interfaces();
	started = true;
}

void Steam::shutdown() {
	if (started && calls.shutdown != nullptr) {
		calls.shutdown();
	}
	started = false;
	calls = SteamCalls();
	library.close();
}

String Steam::get_persona_name() const {
	const SteamFriendsCalls &friends = calls.friends;
	if (!started || friends.handle == nullptr) {
		return String();
	}
	const char *name = friends.get_persona_name(friends.handle);
	return name != nullptr ? String::utf8(name) : String();
}

int64_t Steam::get_steam_id() const {
	const SteamUserCalls &user = calls.user;
	return started && user.handle != nullptr ? int64_t(user.get_steam_id(user.handle)) : 0;
}

bool Steam::unlock_achievement(const String &in_name_arg) {
	const SteamStatsCalls &stats = calls.stats;
	return started && stats.handle != nullptr && stats.set_achievement(stats.handle, in_name_arg.utf8().get_data()) && stats.store_stats(stats.handle);
}

bool Steam::clear_achievement(const String &in_name_arg) {
	const SteamStatsCalls &stats = calls.stats;
	return started && stats.handle != nullptr && stats.clear_achievement(stats.handle, in_name_arg.utf8().get_data()) && stats.store_stats(stats.handle);
}

bool Steam::is_achievement_unlocked(const String &in_name_arg) const {
	const SteamStatsCalls &stats = calls.stats;
	bool unlocked = false;
	return started && stats.handle != nullptr && stats.get_achievement(stats.handle, in_name_arg.utf8().get_data(), &unlocked) && unlocked;
}

bool Steam::set_stat_int(const String &in_name_arg, int32_t in_value) {
	const SteamStatsCalls &stats = calls.stats;
	return started && stats.handle != nullptr && stats.set_stat_int(stats.handle, in_name_arg.utf8().get_data(), in_value);
}

int32_t Steam::get_stat_int(const String &in_name_arg, int32_t in_fallback) const {
	const SteamStatsCalls &stats = calls.stats;
	int32_t value = 0;
	return started && stats.handle != nullptr && stats.get_stat_int(stats.handle, in_name_arg.utf8().get_data(), &value) ? value : in_fallback;
}

bool Steam::set_stat_float(const String &in_name_arg, float in_value) {
	const SteamStatsCalls &stats = calls.stats;
	return started && stats.handle != nullptr && stats.set_stat_float(stats.handle, in_name_arg.utf8().get_data(), in_value);
}

float Steam::get_stat_float(const String &in_name_arg, float in_fallback) const {
	const SteamStatsCalls &stats = calls.stats;
	float value = 0.0f;
	return started && stats.handle != nullptr && stats.get_stat_float(stats.handle, in_name_arg.utf8().get_data(), &value) ? value : in_fallback;
}

bool Steam::save_stats() {
	const SteamStatsCalls &stats = calls.stats;
	return started && stats.handle != nullptr && stats.store_stats(stats.handle);
}

bool Steam::set_rich_presence(const String &in_key, const String &in_value) {
	const SteamFriendsCalls &friends = calls.friends;
	return started && friends.handle != nullptr && friends.set_rich_presence(friends.handle, in_key.utf8().get_data(), in_value.utf8().get_data());
}

void Steam::register_members() {
	ClassRegistry::bind_method(D_METHOD("initialize"), &Steam::initialize);
	ClassRegistry::bind_method(D_METHOD("shutdown"), &Steam::shutdown);
	ClassRegistry::bind_method(D_METHOD("is_available"), &Steam::is_available);

	ClassRegistry::bind_method(D_METHOD("get_persona_name"), &Steam::get_persona_name);
	ClassRegistry::bind_method(D_METHOD("get_steam_id"), &Steam::get_steam_id);

	ClassRegistry::bind_method(D_METHOD("unlock_achievement", "name"), &Steam::unlock_achievement);
	ClassRegistry::bind_method(D_METHOD("clear_achievement", "name"), &Steam::clear_achievement);
	ClassRegistry::bind_method(D_METHOD("is_achievement_unlocked", "name"), &Steam::is_achievement_unlocked);

	ClassRegistry::bind_method(D_METHOD("set_stat_int", "name", "value"), &Steam::set_stat_int);
	ClassRegistry::bind_method(D_METHOD("get_stat_int", "name", "fallback"), &Steam::get_stat_int, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("set_stat_float", "name", "value"), &Steam::set_stat_float);
	ClassRegistry::bind_method(D_METHOD("get_stat_float", "name", "fallback"), &Steam::get_stat_float, DEFVAL(0.0f));
	ClassRegistry::bind_method(D_METHOD("save_stats"), &Steam::save_stats);

	ClassRegistry::bind_method(D_METHOD("set_rich_presence", "key", "value"), &Steam::set_rich_presence);
}
