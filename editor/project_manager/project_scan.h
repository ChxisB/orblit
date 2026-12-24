/**************************************************************************/
/*  project_scan.h                                                        */

#pragma once

#include "core/containers/list.h"
#include "core/containers/safe_refcount.h"
#include "core/os/thread.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

// Looks for project folders under some root folders, on a thread so the window keeps drawing.
class ProjectScan {
	Thread thread;
	SafeFlag running;
	PackedStringArray roots;
	List<String> found;
	bool pending = false;

	static void _walk(void *in_scan);
	void _walk_folder(const String &in_path);

public:
	void start(const PackedStringArray &in_roots);
	void stop();

	// True from start() until stop(), so that a finished scan is collected once.
	[[nodiscard]] bool is_pending() const { return pending; }
	[[nodiscard]] bool is_running() const { return running.is_set(); }
	// Safe to read once stop() has returned.
	[[nodiscard]] const List<String> &get_found() const { return found; }

	ProjectScan() = default;
	// The walking thread holds a pointer to this object, so it cannot be copied or moved.
	ProjectScan(const ProjectScan &) = delete;
	ProjectScan &operator=(const ProjectScan &) = delete;
	~ProjectScan() { stop(); }
};
