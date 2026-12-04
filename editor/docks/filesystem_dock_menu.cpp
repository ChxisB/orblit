/**************************************************************************/
/*  filesystem_dock_menu.cpp                                              */

#include "filesystem_dock_menu.h"

namespace FileSystemDockMenu {

bool share_one_recognized_extension(const Vector<String> &in_paths, const HashSet<String> &in_recognized) {
	String shared_extension;
	for (const String &path : in_paths) {
		const String extension = path.get_extension();
		if (!in_recognized.has(extension)) {
			return false;
		}
		if (shared_extension.is_empty()) {
			shared_extension = extension;
		} else if (extension != shared_extension) {
			return false;
		}
	}
	return true;
}

} // namespace FileSystemDockMenu
