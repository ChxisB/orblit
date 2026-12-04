/**************************************************************************/
/*  test_steam.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_steam)

#include "core/containers/hash_map.h"
#include "startup/steam.h"

namespace TestSteam {

// What a Steam in memory holds and was told.
struct SteamState {
	HashMap<String, bool> achievements;
	HashMap<String, int32_t> ints;
	HashMap<String, float> floats;
	String presence_key;
	String presence_value;
	int stored = 0;
	int shut_down = 0;
};

// The calls of a Steam that lives in memory. The calls are plain functions, so they reach the state through one pointer.
struct FakeSteam {
	static inline SteamState *state = nullptr;
	static inline int dummy = 0;

	static SteamHandle handle() { return &dummy; }
	static SteamAPIInitResult init_flat(char *) { return SteamAPIInitResult_OK; }
	static void shutdown() { state->shut_down++; }
	static bool get_achievement(SteamHandle, const char *in_name_arg, bool *out_value_arg) {
		*out_value_arg = state->achievements.has(in_name_arg) && state->achievements[in_name_arg];
		return state->achievements.has(in_name_arg);
	}
	static bool set_achievement(SteamHandle, const char *in_name_arg) {
		state->achievements[in_name_arg] = true;
		return true;
	}
	static bool clear_achievement(SteamHandle, const char *in_name_arg) {
		state->achievements[in_name_arg] = false;
		return true;
	}
	static bool store_stats(SteamHandle) {
		state->stored++;
		return true;
	}
	static bool get_stat_int(SteamHandle, const char *in_name_arg, int32_t *out_value_arg) {
		*out_value_arg = state->ints.has(in_name_arg) ? state->ints[in_name_arg] : 0;
		return state->ints.has(in_name_arg);
	}
	static bool set_stat_int(SteamHandle, const char *in_name_arg, int32_t in_value) {
		state->ints[in_name_arg] = in_value;
		return true;
	}
	static bool get_stat_float(SteamHandle, const char *in_name_arg, float *out_value_arg) {
		*out_value_arg = state->floats.has(in_name_arg) ? state->floats[in_name_arg] : 0.0f;
		return state->floats.has(in_name_arg);
	}
	static bool set_stat_float(SteamHandle, const char *in_name_arg, float in_value) {
		state->floats[in_name_arg] = in_value;
		return true;
	}
	static const char *persona_name(SteamHandle) { return "Wren"; }
	static bool set_rich_presence(SteamHandle, const char *in_key, const char *in_value) {
		state->presence_key = in_key;
		state->presence_value = in_value;
		return true;
	}
	static uint64_t steam_id(SteamHandle) { return 76561198000000001ULL; }

	static SteamCalls calls() {
		SteamCalls c;
		c.init_flat = init_flat;
		c.shutdown = shutdown;
		c.stats = { handle, nullptr, get_achievement, set_achievement, clear_achievement, store_stats, get_stat_int, set_stat_int, get_stat_float, set_stat_float };
		c.friends = { handle, nullptr, persona_name, set_rich_presence };
		c.user = { handle, nullptr, steam_id };
		return c;
	}
};

// A service wired to the fake Steam, with its state kept where the test can read it.
struct Rig {
	SteamState state;
	Steam *steam = heap_new(Steam);

	explicit Rig(const SteamCalls &in_calls = FakeSteam::calls()) {
		FakeSteam::state = &state;
		steam->attach(in_calls);
	}

	~Rig() {
		heap_delete(steam);
		FakeSteam::state = nullptr;
	}
};

// Names a library exports, each with a marker where a pointer would be.
class FakeSource final : public SteamSymbolSource {
	HashMap<String, void *> exported;

public:
	void add(const String &in_name_arg) { exported[in_name_arg] = &FakeSteam::dummy; }
	void add_all(const char *const *in_names, int in_count) {
		for (int i = 0; i < in_count; i++) {
			add(in_names[i]);
		}
	}
	void *find(const char *in_name_arg) const override { return exported.has(in_name_arg) ? exported[in_name_arg] : nullptr; }
};

constexpr const char *STATS_NAMES[] = {
	"SteamAPI_SteamUserStats_v012",
	"SteamAPI_ISteamUserStats_GetAchievement",
	"SteamAPI_ISteamUserStats_SetAchievement",
	"SteamAPI_ISteamUserStats_ClearAchievement",
	"SteamAPI_ISteamUserStats_StoreStats",
	"SteamAPI_ISteamUserStats_GetStatInt32",
	"SteamAPI_ISteamUserStats_SetStatInt32",
	"SteamAPI_ISteamUserStats_GetStatFloat",
	"SteamAPI_ISteamUserStats_SetStatFloat",
};
constexpr int STATS_COUNT = sizeof(STATS_NAMES) / sizeof(STATS_NAMES[0]);

TEST_CASE("[Steam] The library is looked for in the places each system ships it") {
	CHECK(steam_library_paths("/game", "linuxbsd", true) == Vector<String>({ "/game/libsteam_api.so", "/game/../lib/libsteam_api.so" }));
	CHECK(steam_library_paths("/game", "macos", true) == Vector<String>({ "/game/libsteam_api.dylib", "/game/../Frameworks/libsteam_api.dylib" }));
	CHECK(steam_library_paths("/game", "windows", true) == Vector<String>({ "/game/steam_api64.dll" }));
	CHECK(steam_library_paths("/game", "windows", false) == Vector<String>({ "/game/steam_api.dll" }));
	CHECK(steam_library_paths("/game", "web", true).is_empty());
}

TEST_CASE("[Steam] A library with every call resolves all of them") {
	FakeSource source;
	source.add("SteamAPI_InitFlat");
	source.add("SteamAPI_Shutdown");
	source.add_all(STATS_NAMES, STATS_COUNT);
	const SteamCalls calls = SteamCalls::resolve(source);
	CHECK(calls.can_init());
	CHECK(calls.init_flat != nullptr);
	CHECK(calls.init_plain == nullptr);
	CHECK(calls.stats.accessor != nullptr);
	CHECK(calls.stats.set_stat_float != nullptr);
}

TEST_CASE("[Steam] An older library falls back to the plain init") {
	FakeSource source;
	source.add("SteamAPI_Init");
	source.add("SteamAPI_Shutdown");
	const SteamCalls calls = SteamCalls::resolve(source);
	CHECK(calls.can_init());
	CHECK(calls.init_flat == nullptr);
	CHECK(calls.init_plain != nullptr);
}

TEST_CASE("[Steam] A library with no init cannot start") {
	FakeSource source;
	source.add("SteamAPI_Shutdown");
	CHECK_FALSE(SteamCalls::resolve(source).can_init());
	CHECK_FALSE(SteamCalls::resolve(FakeSource()).can_init());
	CHECK_FALSE(SteamCalls().init());
}

TEST_CASE("[Steam] A group missing one call is left empty") {
	FakeSource source;
	source.add_all(STATS_NAMES, STATS_COUNT - 1);
	CHECK(SteamCalls::resolve(source).stats.accessor == nullptr);
	source.add(STATS_NAMES[STATS_COUNT - 1]);
	CHECK(SteamCalls::resolve(source).stats.accessor != nullptr);
}

TEST_CASE("[Steam] Without Steam every call answers with an empty result") {
	Steam *steam = heap_new(Steam);
	CHECK_FALSE(steam->is_available());
	CHECK(steam->get_persona_name().is_empty());
	CHECK(steam->get_steam_id() == 0);
	CHECK_FALSE(steam->unlock_achievement("ACH"));
	CHECK_FALSE(steam->is_achievement_unlocked("ACH"));
	CHECK_FALSE(steam->set_stat_int("kills", 3));
	CHECK(steam->get_stat_int("kills", 7) == 7);
	CHECK(steam->get_stat_float("time", 1.5f) == doctest::Approx(1.5f));
	CHECK_FALSE(steam->save_stats());
	CHECK_FALSE(steam->set_rich_presence("status", "Menu"));
	heap_delete(steam);
}

TEST_CASE("[Steam] Achievements are unlocked, stored and cleared") {
	Rig rig;
	Steam &steam = *rig.steam;

	CHECK_FALSE(steam.is_achievement_unlocked("FIRST_WIN"));
	CHECK(steam.unlock_achievement("FIRST_WIN"));
	CHECK(steam.is_achievement_unlocked("FIRST_WIN"));
	CHECK(rig.state.stored == 1);
	CHECK(steam.clear_achievement("FIRST_WIN"));
	CHECK_FALSE(steam.is_achievement_unlocked("FIRST_WIN"));
	CHECK(rig.state.stored == 2);
}

TEST_CASE("[Steam] Stats are set, read with a fallback and saved") {
	Rig rig;
	Steam &steam = *rig.steam;

	CHECK(steam.get_stat_int("kills", -1) == -1);
	CHECK(steam.set_stat_int("kills", 12));
	CHECK(steam.get_stat_int("kills", -1) == 12);
	CHECK(steam.set_stat_float("hours", 2.5f));
	CHECK(steam.get_stat_float("hours") == doctest::Approx(2.5f));
	CHECK(rig.state.stored == 0);
	CHECK(steam.save_stats());
	CHECK(rig.state.stored == 1);
}

TEST_CASE("[Steam] The player, their id and rich presence come from Steam") {
	Rig rig;
	Steam &steam = *rig.steam;

	CHECK(steam.get_persona_name() == "Wren");
	CHECK(steam.get_steam_id() == 76561198000000001LL);
	CHECK(steam.set_rich_presence("status", "In the cave"));
	CHECK(rig.state.presence_key == "status");
	CHECK(rig.state.presence_value == "In the cave");
}

TEST_CASE("[Steam] Shutting down tells Steam once and turns every call off") {
	Rig rig;
	rig.steam->shutdown();
	CHECK(rig.state.shut_down == 1);
	CHECK_FALSE(rig.steam->is_available());
	CHECK_FALSE(rig.steam->unlock_achievement("ACH"));
	rig.steam->shutdown();
	CHECK(rig.state.shut_down == 1);
}

TEST_CASE("[Steam] A group the library lacks leaves its calls off and the rest on") {
	SteamCalls calls = FakeSteam::calls();
	calls.stats = SteamStatsCalls();
	Rig rig(calls);

	CHECK_FALSE(rig.steam->unlock_achievement("ACH"));
	CHECK(rig.steam->get_persona_name() == "Wren");
}

} // namespace TestSteam
