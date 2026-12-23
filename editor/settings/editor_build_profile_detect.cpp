/**************************************************************************/
/*  editor_build_profile_detect.cpp                                       */

// Fills a build profile with everything the project has no use for.
#include "core/config/project_settings.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/settings/editor_build_profile.h"

namespace {

using BuildOption = EditorBuildProfile::BuildOption;

constexpr const char *DETECT_TASK = "detect_classes_from_project";
// path::timestamp::md5::classes::build dependencies
constexpr int CACHE_FIELD_COUNT = 5;

bool is_node_or_resource_class(const StringName &in_class) {
	return in_class == "Resource" || in_class == "Entity" || ClassRegistry::is_parent_class(in_class, "Resource") || ClassRegistry::is_parent_class(in_class, "Entity");
}

// An option without any of these could be in use unseen, so it stays on.
bool has_detectable_use(BuildOption in_option) {
	return !EditorBuildProfile::get_build_option_classes(in_option).is_empty() || !EditorBuildProfile::get_build_option_settings(in_option).is_empty() || EditorBuildProfile::get_build_option_explicit_use(in_option);
}

bool is_asked_for_by_project_settings(BuildOption in_option) {
	for (const KeyValue<String, LocalVector<Variant>> &rule : EditorBuildProfile::get_build_option_settings(in_option)) {
		const Variant value = GET_PROJECT_SETTING(rule.key);
		for (const Variant &wanted : rule.value) {
			if (value == wanted) {
				return true;
			}
		}
	}
	return false;
}

} // namespace

EditorBuildProfileManager::DetectedFiles EditorBuildProfileManager::_load_class_cache(const String &in_path) {
	DetectedFiles files;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	if (f.is_null()) {
		return files;
	}
	while (!f->eof_reached()) {
		const Vector<String> fields = f->get_line().split("::");
		if (fields.size() != CACHE_FIELD_COUNT) {
			continue;
		}
		DetectedFile file;
		file.timestamp = fields[1].to_int();
		file.md5 = fields[2];
		file.classes = fields[3].split(",", false);
		file.build_deps = fields[4].split(",", false);
		files.insert(fields[0], file);
	}
	return files;
}

bool EditorBuildProfileManager::_save_class_cache(const String &in_path, const DetectedFiles &in_files) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE);
	if (f.is_null()) {
		return false;
	}
	for (const KeyValue<String, DetectedFile> &entry : in_files) {
		const DetectedFile &file = entry.value;
		f->store_line(String("::").join({ entry.key, itos(file.timestamp), file.md5, String(",").join(file.classes), String(",").join(file.build_deps) }));
	}
	return true;
}

EditorBuildProfileManager::DetectedFile EditorBuildProfileManager::_inspect_file(const String &in_path, const DetectedFile *in_cached) {
	// An imported file changes through its import settings, so those are watched when present.
	const String watched = ResourceFormatImporter::get_singleton()->exists(in_path) ? in_path + ".import" : in_path;

	uint64_t timestamp = 0;
	String md5;
	if (in_cached) {
		timestamp = FileAccess::get_modified_time(watched);
		if (in_cached->timestamp == timestamp) {
			return *in_cached;
		}
		// Hashing is slower than asking for the time, so it only happens when the time differs.
		md5 = FileAccess::get_md5(watched);
		if (md5 == in_cached->md5) {
			return *in_cached;
		}
	}

	DetectedFile file;

	HashSet<StringName> classes;
	ResourceLoader::get_classes_used(in_path, &classes);
	for (const StringName &name : classes) {
		file.classes.push_back(name);
	}

	HashSet<String> build_deps;
	ResourceFormatImporter::get_singleton()->get_build_dependencies(in_path, &build_deps);
	for (const String &dependency : build_deps) {
		file.build_deps.push_back(dependency);
	}

	if (md5.is_empty()) {
		timestamp = FileAccess::get_modified_time(watched);
		md5 = FileAccess::get_md5(watched);
	}
	file.timestamp = timestamp;
	file.md5 = md5;
	return file;
}

void EditorBuildProfileManager::_find_files(EditorFileSystemDirectory *in_dir_arg, const DetectedFiles &in_cache, DetectedFiles &out_detected) {
	if (in_dir_arg == nullptr || in_dir_arg->get_path().get_file().begins_with(".")) {
		return;
	}

	for (int i = 0; i < in_dir_arg->get_file_count(); i++) {
		const String path = in_dir_arg->get_file_path(i);
		if (EditorNode::get_singleton()->progress_task_step(DETECT_TASK, path, 1)) {
			project_scan_canceled = true;
			return;
		}
		out_detected.insert(path, _inspect_file(path, in_cache.getptr(path)));
	}

	for (int i = 0; i < in_dir_arg->get_subdir_count(); i++) {
		_find_files(in_dir_arg->get_subdir(i), in_cache, out_detected);
	}
}

EditorBuildProfileManager::ProjectUsage EditorBuildProfileManager::_collect_usage(const DetectedFiles &in_files) {
	ProjectUsage usage;
	for (const KeyValue<String, DetectedFile> &entry : in_files) {
		for (const String &name : entry.value.classes) {
			usage.classes.insert(name);
		}
		for (const String &dependency : entry.value.build_deps) {
			usage.build_deps.insert(dependency);
		}
	}
	return usage;
}

void EditorBuildProfileManager::_add_required_classes(HashSet<StringName> &io_classes) {
	// Turning one of these off breaks unrelated things, so they stay on whether or not the project names them.
	for (const char *name : { "Font", "InputEvent", "ShaderInclude", "StyleBox", "Window" }) {
		io_classes.insert(name);

		LocalVector<StringName> inheriters;
		ClassRegistry::get_inheriters_from_class(name, inheriters);
		for (const StringName &inheriter : inheriters) {
			io_classes.insert(inheriter);
		}
	}
}

void EditorBuildProfileManager::_add_forced_classes(HashSet<StringName> &io_classes) const {
	for (const String &entry : edited->get_force_detect_classes().split(",")) {
		const String name = entry.strip_edges();
		if (!name.is_empty()) {
			io_classes.insert(name);
		}
	}
}

HashSet<StringName> EditorBuildProfileManager::_expand_used_classes(const HashSet<StringName> &in_classes) {
	HashSet<StringName> expanded;
	for (const StringName &name : in_classes) {
		if (!ClassRegistry::class_exists(name)) {
			continue;
		}

		List<StringName> dependencies;
		ClassRegistry::get_class_dependencies(name, &dependencies);
		for (const StringName &dependency : dependencies) {
			expanded.insert(dependency);
		}

		for (StringName ancestor = name; ancestor; ancestor = ClassRegistry::get_parent_class(ancestor)) {
			expanded.insert(ancestor);
		}
	}
	return expanded;
}

void EditorBuildProfileManager::_disable_unused_classes(const HashSet<StringName> &in_used) {
	LocalVector<StringName> class_names;
	ClassRegistry::get_class_list(class_names);

	for (const StringName &name : class_names) {
		// Editor classes and extension classes are not part of the build.
		if (ClassRegistry::get_api_type(name) != ClassRegistry::API_CORE || !is_node_or_resource_class(name) || in_used.has(name)) {
			continue;
		}
		// A disabled class takes its subclasses with it, so only the topmost one is listed.
		const StringName parent_class = ClassRegistry::get_parent_class(name);
		if (!parent_class || in_used.has(parent_class)) {
			edited->set_disable_class(name, true);
		}
	}
}

bool EditorBuildProfileManager::_are_dependencies_disabled(BuildOption in_option) const {
	const LocalVector<BuildOption> dependencies = EditorBuildProfile::get_build_option_dependencies(in_option);
	if (dependencies.is_empty()) {
		return false;
	}
	for (const BuildOption dependency : dependencies) {
		if (!edited->is_build_option_disabled(dependency)) {
			return false;
		}
	}
	return true;
}

bool EditorBuildProfileManager::_is_option_used(BuildOption in_option, const ProjectUsage &in_usage) const {
	for (const String &name : EditorBuildProfile::get_build_option_classes(in_option)) {
		if (in_usage.classes.has(name) && !edited->is_class_disabled(name)) {
			return true;
		}
	}
	return is_asked_for_by_project_settings(in_option) || in_usage.build_deps.has(EditorBuildProfile::get_build_option_identifier(in_option));
}

void EditorBuildProfileManager::_disable_unused_options(const ProjectUsage &in_usage) {
	// In enum order, so that an option is decided after the ones it depends on.
	for (int index = 0; index < EditorBuildProfile::BUILD_OPTION_MAX; index++) {
		const BuildOption option = BuildOption(index);
		if (_are_dependencies_disabled(option) || (has_detectable_use(option) && !_is_option_used(option, in_usage))) {
			edited->set_disable_build_option(option, true);
		}
	}

	// One text system has to stay.
	if (edited->is_build_option_disabled(EditorBuildProfile::BUILD_OPTION_TEXT_SYSTEM_ADVANCED)) {
		edited->set_disable_build_option(EditorBuildProfile::BUILD_OPTION_TEXT_SYSTEM_FALLBACK, false);
	}
}

void EditorBuildProfileManager::_detect_from_project() {
	EditorNode *editor = EditorNode::get_singleton();
	editor->progress_add_task(DETECT_TASK, TTRC("Scanning Project for Used Classes"), 3, true);

	const String cache_path = _get_class_cache_path();
	DetectedFiles files;
	_find_files(EditorFileSystem::get_singleton()->get_filesystem(), _load_class_cache(cache_path), files);
	if (project_scan_canceled) {
		project_scan_canceled = false;
		editor->progress_end_task(DETECT_TASK);
		return;
	}

	editor->progress_task_step(DETECT_TASK, TTRC("Processing Classes Found"), 2);

	// The scan only counts once it is on disk.
	ProjectUsage usage;
	if (_save_class_cache(cache_path, files)) {
		usage = _collect_usage(files);
		profile_actions[ACTION_CLEAR_CACHE]->set_disabled(false);
	}
	_add_required_classes(usage.classes);
	_add_forced_classes(usage.classes);
	usage.classes = _expand_used_classes(usage.classes);

	edited->clear_disabled_classes();
	_disable_unused_classes(usage.classes);
	edited->reset_build_options();
	_disable_unused_options(usage);

	editor->progress_end_task(DETECT_TASK);
}
