/**************************************************************************/
/*  steam_calls.cpp                                                       */

#include "steam_calls.h"

#include <initializer_list>

namespace {
template <typename F>
F symbol(const SteamSymbolSource &in_source, const char *in_name_arg) {
	return reinterpret_cast<F>(in_source.find(in_name_arg));
}

// The flat accessors carry the interface version in their name, and a library exports only the one it was built with.
// The newest version comes first.
template <typename F>
F first_symbol(const SteamSymbolSource &in_source, std::initializer_list<const char *> in_names) {
	for (const char *name : in_names) {
		if (F found = symbol<F>(in_source, name)) {
			return found;
		}
	}
	return nullptr;
}

SteamStatsCalls resolve_stats(const SteamSymbolSource &in_source) {
	SteamStatsCalls calls;
	calls.accessor = first_symbol<SteamHandle (*)()>(in_source, { "SteamAPI_SteamUserStats_v013", "SteamAPI_SteamUserStats_v012", "SteamAPI_SteamUserStats_v011" });
	calls.get_achievement = symbol<bool (*)(SteamHandle, const char *, bool *)>(in_source, "SteamAPI_ISteamUserStats_GetAchievement");
	calls.set_achievement = symbol<bool (*)(SteamHandle, const char *)>(in_source, "SteamAPI_ISteamUserStats_SetAchievement");
	calls.clear_achievement = symbol<bool (*)(SteamHandle, const char *)>(in_source, "SteamAPI_ISteamUserStats_ClearAchievement");
	calls.store_stats = symbol<bool (*)(SteamHandle)>(in_source, "SteamAPI_ISteamUserStats_StoreStats");
	calls.get_stat_int = symbol<bool (*)(SteamHandle, const char *, int32_t *)>(in_source, "SteamAPI_ISteamUserStats_GetStatInt32");
	calls.set_stat_int = symbol<bool (*)(SteamHandle, const char *, int32_t)>(in_source, "SteamAPI_ISteamUserStats_SetStatInt32");
	calls.get_stat_float = symbol<bool (*)(SteamHandle, const char *, float *)>(in_source, "SteamAPI_ISteamUserStats_GetStatFloat");
	calls.set_stat_float = symbol<bool (*)(SteamHandle, const char *, float)>(in_source, "SteamAPI_ISteamUserStats_SetStatFloat");
	const bool complete = calls.accessor && calls.get_achievement && calls.set_achievement && calls.clear_achievement && calls.store_stats && calls.get_stat_int && calls.set_stat_int && calls.get_stat_float && calls.set_stat_float;
	return complete ? calls : SteamStatsCalls();
}

SteamFriendsCalls resolve_friends(const SteamSymbolSource &in_source) {
	SteamFriendsCalls calls;
	calls.accessor = first_symbol<SteamHandle (*)()>(in_source, { "SteamAPI_SteamFriends_v018", "SteamAPI_SteamFriends_v017", "SteamAPI_SteamFriends_v015" });
	calls.get_persona_name = symbol<const char *(*)(SteamHandle)>(in_source, "SteamAPI_ISteamFriends_GetPersonaName");
	calls.set_rich_presence = symbol<bool (*)(SteamHandle, const char *, const char *)>(in_source, "SteamAPI_ISteamFriends_SetRichPresence");
	const bool complete = calls.accessor && calls.get_persona_name && calls.set_rich_presence;
	return complete ? calls : SteamFriendsCalls();
}

SteamUserCalls resolve_user(const SteamSymbolSource &in_source) {
	SteamUserCalls calls;
	calls.accessor = first_symbol<SteamHandle (*)()>(in_source, { "SteamAPI_SteamUser_v023", "SteamAPI_SteamUser_v022", "SteamAPI_SteamUser_v021" });
	calls.get_steam_id = symbol<uint64_t (*)(SteamHandle)>(in_source, "SteamAPI_ISteamUser_GetSteamID");
	const bool complete = calls.accessor && calls.get_steam_id;
	return complete ? calls : SteamUserCalls();
}
} // namespace

SteamCalls SteamCalls::resolve(const SteamSymbolSource &in_source) {
	SteamCalls calls;
	calls.init_flat = symbol<SteamAPIInitResult (*)(char *)>(in_source, "SteamAPI_InitFlat");
	if (calls.init_flat == nullptr) {
		calls.init_plain = symbol<bool (*)()>(in_source, "SteamAPI_Init");
	}
	calls.shutdown = symbol<void (*)()>(in_source, "SteamAPI_Shutdown");
	calls.stats = resolve_stats(in_source);
	calls.friends = resolve_friends(in_source);
	calls.user = resolve_user(in_source);
	return calls;
}

bool SteamCalls::init() const {
	if (init_flat != nullptr) {
		char error[1024] = {};
		return init_flat(error) == SteamAPIInitResult_OK;
	}
	return init_plain != nullptr && init_plain();
}

void SteamCalls::open_interfaces() {
	stats.handle = stats.accessor ? stats.accessor() : nullptr;
	friends.handle = friends.accessor ? friends.accessor() : nullptr;
	user.handle = user.accessor ? user.accessor() : nullptr;
}
