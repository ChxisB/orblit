/**************************************************************************/
/*  photon_calls.h                                                        */

#pragma once

#include "core/typedefs.h"

// The calls of the Photon Realtime Core C API the engine makes. They are declared here and found by name at run time, so
// building the engine needs no SDK and no Photon file ships with it.
using PhotonHandle = void *;

enum PhotonEventType : int32_t {
	PHOTON_CONNECT_RESULT = 0,
	PHOTON_CREATE_ROOM_RESULT = 2,
	PHOTON_JOIN_ROOM_RESULT = 3,
	PHOTON_DISCONNECTED = 100,
	PHOTON_ERROR = 101,
	PHOTON_PLAYER_JOINED = 105,
	PHOTON_PLAYER_LEFT = 106,
	PHOTON_EVENT = 108,
	PHOTON_WARNING = 113,
	PHOTON_ROOM_JOINED = 119,
};

// An event as the library writes it. The offset is negative when Photon had no room for the data.
struct PhotonRawEvent {
	int32_t type = 0;
	uint32_t origin = 0;
	uint32_t counter = 0;
	int32_t mode = 0;
	int32_t blob_offset = 0;
	int32_t blob_length = 0;
	int32_t reserved = 0;
};
static_assert(sizeof(PhotonRawEvent) == 28);

class PhotonSymbolSource {
public:
	virtual ~PhotonSymbolSource() = default;
	// A null result means the library does not export the name.
	[[nodiscard]] virtual void *find(const char *in_name_arg) const = 0;
};

struct PhotonCalls {
	PhotonHandle (*queue_create)() = nullptr;
	int32_t (*queue_poll)(PhotonHandle, PhotonRawEvent *, int32_t) = nullptr;
	const uint8_t *(*queue_blob)(PhotonHandle, int32_t *) = nullptr;
	void (*queue_flush)(PhotonHandle) = nullptr;
	void (*queue_destroy)(PhotonHandle) = nullptr;
	PhotonHandle (*create)(const char *, const char *, PhotonHandle) = nullptr;
	void (*destroy)(PhotonHandle) = nullptr;
	void (*service)(PhotonHandle) = nullptr;
	void (*connect)(PhotonHandle, const char *, const char *, int32_t, const char *, const char *) = nullptr;
	void (*disconnect)(PhotonHandle) = nullptr;
	void (*create_room)(PhotonHandle, const char *, uint8_t, int32_t, int32_t, int32_t, int32_t, const char *, const uint8_t *, int32_t) = nullptr;
	void (*join_room)(PhotonHandle, const char *, int32_t) = nullptr;
	void (*leave_room)(PhotonHandle, int32_t) = nullptr;
	int32_t (*local_player_number)(PhotonHandle) = nullptr;
	int32_t (*room_master_number)(PhotonHandle) = nullptr;
	int32_t (*room_set_open)(PhotonHandle, int32_t) = nullptr;
	int32_t (*send_event)(PhotonHandle, uint8_t, const uint8_t *, int32_t, int32_t, uint8_t, int32_t, const int32_t *, int32_t, uint8_t, int32_t, int32_t) = nullptr;

	// All or nothing. A library that lacks one call gives no calls, so a caller checks once.
	[[nodiscard]] static PhotonCalls resolve(const PhotonSymbolSource &in_source);

	[[nodiscard]] bool is_complete() const { return send_event != nullptr; }
};
