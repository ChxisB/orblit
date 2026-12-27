/**************************************************************************/
/*  photon_library.h                                                      */

#pragma once

#include "photon_calls.h"

#include "core/error/error_list.h"

// The Photon library the project names. It stays loaded until the game exits, because a library that has started threads
// is not safe to unload.
class PhotonLibrary final {
	static PhotonCalls calls;

public:
	// Loads the library the first time, and answers OK from then on.
	[[nodiscard]] static Error load();
	[[nodiscard]] static const PhotonCalls &get_calls() { return calls; }
	// A test puts a Photon that lives in memory in place of the library.
	static void replace_calls(const PhotonCalls &in_calls) { calls = in_calls; }
};
