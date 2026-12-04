/**************************************************************************/
/*  project_scan.cpp                                                      */

#include "editor/project_manager/project_scan.h"

#include "core/io/dir_access.h"
#include "core/string/print_string.h"

void ProjectScan::start(const PackedStringArray &in_roots) {
	stop();
	found.clear();
	roots = in_roots;
	running.set();
	pending = true;
	thread.start(_walk, this);
}

void ProjectScan::stop() {
	running.clear();
	if (thread.is_started()) {
		thread.wait_to_finish();
	}
	pending = false;
}

void ProjectScan::_walk(void *in_scan) {
	ProjectScan *scan = static_cast<ProjectScan *>(in_scan);

	for (const String &base_path : scan->roots) {
		print_verbose(vformat("Scanning for projects in \"%s\".", base_path));
		scan->_walk_folder(base_path);

		if (!scan->running.is_set()) {
			print_verbose("Scan aborted.");
			break;
		}
	}
	print_verbose(vformat("Found %d project(s).", scan->found.size()));
	scan->running.clear();
}

void ProjectScan::_walk_folder(const String &in_path) {
	if (!running.is_set()) {
		return;
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	Error error = da->change_dir(in_path);
	RETURN_IF_MSG(error != OK, vformat("Failed to open the path \"%s\" for scanning (code %d).", in_path, error));

	da->list_dir_begin();
	for (String entry = da->get_next(); !entry.is_empty(); entry = da->get_next()) {
		if (!running.is_set()) {
			return;
		}
		if (da->current_is_dir() && entry[0] != '.') {
			_walk_folder(da->get_current_dir().path_join(entry));
		} else if (entry == "project.orblit") {
			found.push_back(da->get_current_dir());
		}
	}
	da->list_dir_end();
}
