/**************************************************************************/
/*  os_macos_version.cpp                                                  */

#include "os_macos_version.h"

namespace {

struct Release {
	int64_t major;
	// Negative matches every minor version.
	int64_t minor;
	const char *name;
};

// Big Sur was 10.16 during its beta and became 11 for the stable version.
constexpr Release releases[] = {
	{ 26, -1, "Tahoe" },
	{ 15, -1, "Sequoia" },
	{ 14, -1, "Sonoma" },
	{ 13, -1, "Ventura" },
	{ 12, -1, "Monterey" },
	{ 11, -1, "Big Sur" },
	{ 10, 16, "Big Sur" },
	{ 10, 15, "Catalina" },
	{ 10, 14, "Mojave" },
	{ 10, 13, "High Sierra" },
};

} // namespace

String macos_release_name(int64_t in_major, int64_t in_minor) {
	for (const Release &release : releases) {
		if (release.major == in_major && (release.minor < 0 || release.minor == in_minor)) {
			return release.name;
		}
	}
	// Versions older than 10.13 cannot run the engine.
	return "Unknown";
}
