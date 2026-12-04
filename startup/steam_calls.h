/**************************************************************************/
/*  steam_calls.h                                                         */

#pragma once

#include "core/typedefs.h"

// The Steam library calls the service makes. They are declared here and found by name at run time, so building the
// engine needs no SDK. Steam hands out opaque interface pointers, which are kept as handles.
using SteamHandle = void *;

enum SteamAPIInitResult {
	SteamAPIInitResult_OK = 0,
	SteamAPIInitResult_FailedGeneric = 1,
	SteamAPIInitResult_NoSteamClient = 2,
	SteamAPIInitResult_VersionMismatch = 3,
};

class SteamSymbolSource {
public:
	virtual ~SteamSymbolSource() = default;
	// A null result means the library does not export the name.
	[[nodiscard]] virtual void *find(const char *in_name_arg) const = 0;
};

// Each group is all or nothing. A library that lacks one call of a group leaves the whole group empty, so a caller
// checks one handle instead of every pointer.
struct SteamStatsCalls {
	SteamHandle (*accessor)() = nullptr;
	SteamHandle handle = nullptr;
	bool (*get_achievement)(SteamHandle, const char *, bool *) = nullptr;
	bool (*set_achievement)(SteamHandle, const char *) = nullptr;
	bool (*clear_achievement)(SteamHandle, const char *) = nullptr;
	bool (*store_stats)(SteamHandle) = nullptr;
	bool (*get_stat_int)(SteamHandle, const char *, int32_t *) = nullptr;
	bool (*set_stat_int)(SteamHandle, const char *, int32_t) = nullptr;
	bool (*get_stat_float)(SteamHandle, const char *, float *) = nullptr;
	bool (*set_stat_float)(SteamHandle, const char *, float) = nullptr;
};

struct SteamFriendsCalls {
	SteamHandle (*accessor)() = nullptr;
	SteamHandle handle = nullptr;
	const char *(*get_persona_name)(SteamHandle) = nullptr;
	bool (*set_rich_presence)(SteamHandle, const char *, const char *) = nullptr;
};

struct SteamUserCalls {
	SteamHandle (*accessor)() = nullptr;
	SteamHandle handle = nullptr;
	uint64_t (*get_steam_id)(SteamHandle) = nullptr;
};

struct SteamCalls {
	// Steam 1.59 and later export the flat init. Older libraries export the plain one.
	SteamAPIInitResult (*init_flat)(char *) = nullptr;
	bool (*init_plain)() = nullptr;
	void (*shutdown)() = nullptr;
	SteamStatsCalls stats;
	SteamFriendsCalls friends;
	SteamUserCalls user;

	[[nodiscard]] static SteamCalls resolve(const SteamSymbolSource &in_source);

	[[nodiscard]] bool can_init() const { return shutdown != nullptr && (init_flat != nullptr || init_plain != nullptr); }
	// Starts Steam. False when neither init call was found or Steam refused to start.
	[[nodiscard]] bool init() const;
	// Interface pointers exist only once Steam has started, so they are taken after init.
	void open_interfaces();
};
