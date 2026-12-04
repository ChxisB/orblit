/**************************************************************************/
/*  codesign_layout.cpp                                                   */

#include "codesign_layout.h"

#include "core/io/file_access.h"

CodeSignBundle codesign_find_bundle(const String &in_folder) {
	// In the order they are tried. An empty folder means the bundle folder itself.
	static const struct {
		const char *info_plist;
		const char *executable_dir;
		const char *resource_root;
		bool is_flat;
	} LAYOUTS[] = {
		{ "Contents/Info.plist", "Contents/MacOS", "Contents", false }, // Application.
		{ "Versions/Current/Resources/Info.plist", "Versions/Current", "Versions/Current", false }, // Framework.
		{ "Resources/Info.plist", "", "", false }, // Framework without versions.
		{ "Info.plist", "", "", true },
	};

	CodeSignBundle bundle;
	for (const auto &layout : LAYOUTS) {
		const String info_plist = in_folder.path_join(layout.info_plist);
		if (!FileAccess::exists(info_plist)) {
			continue;
		}
		bundle.info_plist = info_plist;
		bundle.executable_dir = *layout.executable_dir ? in_folder.path_join(layout.executable_dir) : in_folder;
		bundle.resource_root = *layout.resource_root ? in_folder.path_join(layout.resource_root) : in_folder;
		bundle.is_flat = layout.is_flat;
		break;
	}
	return bundle;
}
