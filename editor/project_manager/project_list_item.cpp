/**************************************************************************/
/*  project_list_item.cpp                                                 */

#include "editor/project_manager/project_list_item.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_list_rules.h"
#include "editor/project_manager/project_manager.h"

// The version a project names, and what it needs that this build does not have.
static void read_listed_project_features(const Ref<ConfigFile> &in_file, ProjectListItem &r_item) {
	const PackedStringArray features = in_file->get_value("application", "config/features", PackedStringArray());
	r_item.unsupported_features = ProjectSettings::get_unsupported_features(features);
	r_item.project_version = "?";
	for (const String &feature : features) {
		if (ProjectList::project_feature_looks_like_version(feature)) {
			r_item.project_version = feature;
			break;
		}
	}

	// A file in an older format may not say what it needs, so the list says it for the file.
	if (r_item.version >= ProjectSettings::CONFIG_VERSION) {
		return;
	}
	if (r_item.version == 4) {
		r_item.unsupported_features.push_back("3.x");
		r_item.project_version = "3.x";
	} else {
		r_item.unsupported_features.push_back("u-ver");
	}
}

// The time is read once for each path. The manager writes to project files itself, and that must not reorder the list.
static uint64_t get_project_modified_time(const String &in_path, const String &in_project_file) {
	static HashMap<String, uint64_t> cache;
	const uint64_t *cached = cache.getptr(in_path);
	if (cached) {
		return *cached;
	}
	// The editor writes the project file when it saves, and running the game does not.
	const uint64_t modified = FileAccess::get_modified_time(in_project_file);
	cache[in_path] = modified;
	return modified;
}

ProjectListItem ProjectListItem::load(const String &in_path, bool in_favorite) {
	const String project_file = in_path.path_join("project.orblit");
	const Ref<ConfigFile> file = heap_new(ConfigFile);
	const bool readable = file->load(project_file) == OK;

	ProjectListItem item;
	item.path = in_path;
	item.favorite = in_favorite;
	item.missing = !readable;

	String raw_name;
	if (readable) {
		raw_name = file->get_value("application", "config/name", "");
		item.version = int(file->get_value("", "config_version", 0));
		item.last_edited = get_project_modified_time(in_path, project_file);
	}
	item.project_name = raw_name.is_empty() ? TTR("Unnamed Project") : raw_name.xml_unescape();
	// Grayed out when there is no file, or when a newer engine wrote it.
	item.grayed = item.missing || item.version > ProjectSettings::CONFIG_VERSION;

	item.description = file->get_value("application", "config/description", "");
	item.set_tags(file->get_value("application", "config/tags", PackedStringArray()));
	item.main_scene = file->get_value("application", "run/main_scene", "");
	read_listed_project_features(file, item);

	for (const String &tag : item.tags) {
		ProjectManager::get_singleton()->add_new_tag(tag);
	}

	const String user_dir = ProjectListRules::get_user_dir(file, raw_name);
	item.recovery_mode = FileAccess::exists(OS::get_singleton()->get_user_data_dir(user_dir).path_join(".recovery_mode_lock"));
	return item;
}

void ProjectListItem::set_tags(const PackedStringArray &in_tags) {
	tags = in_tags;
	// Sorting by tags compares this, so the order the tags were added in does not matter.
	PackedStringArray sorted = in_tags;
	sorted.sort();
	tag_sort_string = String().join(sorted);
}

String ProjectListItem::get_last_edited_string() const {
	if (missing) {
		return TTR("Missing Date");
	}

	const Time *time = Time::get_singleton();
	const String age = ProjectList::describe_age(int64_t(time->get_unix_time_from_system()) - int64_t(last_edited));
	if (!age.is_empty()) {
		return age;
	}
	const int64_t local_time = int64_t(last_edited) + OS::get_singleton()->get_time_zone_info().bias * 60;
	return time->get_datetime_string_from_unix_time(local_time, true).get_slicec(' ', 0);
}
