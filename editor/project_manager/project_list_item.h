/**************************************************************************/
/*  project_list_item.h                                                   */

#pragma once

#include "core/string/ustring.h"
#include "core/variant/variant.h"

class ProjectListItemControl;

// One project in the list, as last read from its folder. Can often be passed by copy.
struct ProjectListItem {
	String path;
	bool favorite = false;
	ProjectListItemControl *control = nullptr;

	// From the project file.
	String project_name;
	String description;
	String project_version;
	String main_scene;
	PackedStringArray tags;
	String tag_sort_string;
	PackedStringArray unsupported_features;
	int version = 0;
	uint64_t last_edited = 0;

	bool grayed = false;
	bool missing = false;
	bool recovery_mode = false;

	// A folder with no readable project file gives a missing item. Its tags become known to the project manager.
	[[nodiscard]] static ProjectListItem load(const String &in_path, bool in_favorite);

	void set_tags(const PackedStringArray &in_tags);
	[[nodiscard]] String get_last_edited_string() const;
};
