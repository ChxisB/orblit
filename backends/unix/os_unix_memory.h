/**************************************************************************/
/*  os_unix_memory.h                                                      */

#pragma once

#ifdef UNIX_ENABLED

#include "core/variant/dictionary.h"

// A value of -1 means the platform could not report it.
struct UnixMemoryFigures {
	int64_t physical = -1;
	int64_t free = -1;
	int64_t available = -1;
};

// Collects the lines of /proc/meminfo that the figures need, one line at a time.
class UnixProcMeminfo final {
	uint64_t total_bytes = 0;
	uint64_t free_bytes = 0;
	uint64_t swap_free_bytes = 0;

	static bool read_kilobytes(const String &in_line, const String &in_key, uint64_t &out_bytes);

public:
	void read_line(const String &in_line);
	UnixMemoryFigures figures() const;
};

// The keys are "physical", "free", "available" and "stack", in bytes.
Dictionary unix_memory_info();

#endif // UNIX_ENABLED
