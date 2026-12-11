/**************************************************************************/
/*  editor_file_system_batch.cpp                                          */

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "systems/display/display_system.h"

namespace {

// Every progress step may redraw the editor. With vertical sync on, or with the low processor
// mode, that makes a large import slow, most of all while the window is in the background.
// Both are switched off for the length of an import and put back afterwards.
class ImportSpeedGuard {
public:
	ImportSpeedGuard() :
			low_processor_mode(OS::get_singleton()->is_in_low_processor_usage_mode()),
			vsync_mode(DisplaySystem::get_singleton()->window_get_vsync_mode(DisplaySystemEnums::MAIN_WINDOW_ID)) {
		OS::get_singleton()->set_low_processor_usage_mode(false);
		DisplaySystem::get_singleton()->window_set_vsync_mode(DisplaySystemEnums::VSyncMode::VSYNC_DISABLED);
	}

	ImportSpeedGuard(const ImportSpeedGuard &) = delete;
	ImportSpeedGuard &operator=(const ImportSpeedGuard &) = delete;

	~ImportSpeedGuard() {
		OS::get_singleton()->set_low_processor_usage_mode(low_processor_mode);
		DisplaySystem::get_singleton()->window_set_vsync_mode(vsync_mode);
	}

private:
	const bool low_processor_mode;
	const DisplaySystemEnums::VSyncMode vsync_mode;
};

bool importers_can_use_threads() {
#ifdef WEB_ENABLED
	// Busy waiting on the main thread blocks the event loop of the browser and freezes the tab.
	return false;
#elif defined(THREADS_ENABLED)
	return GET_PROJECT_SETTING("editor/import/use_multiple_threads");
#else
	return false;
#endif
}

// Points the import file of a group member at the new group file, and every parameter that held the old one.
void retarget_group_in_import_file(const String &import_path, const String &old_group, const String &new_group) {
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(import_path) != OK) {
		return;
	}
	if (config->has_section_key("remap", "group_file")) {
		config->set_value("remap", "group_file", new_group);
	}
	for (const String &param : config->get_section_keys("params")) {
		const String value = config->get_value("params", param);
		if (value == old_group) {
			config->set_value("params", param, new_group);
		}
	}
	config->save(import_path);
}

} // namespace

Error EditorFileSystem::_resource_import(const String &path) {
	singleton->update_file(path);
	singleton->reimport_files({ path });
	return OK;
}

Ref<Resource> EditorFileSystem::_load_resource_on_startup(ResourceFormatImporter *importer, const String &path, Error *r_error, bool use_sub_threads, float *r_progress, ResourceLoaderConstants::CacheMode cache_mode) {
	RETURN_VALUE_IF_NULL(importer, Ref<Resource>());
	if (!FileAccess::exists(path)) {
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Resource>(), vformat("Failed loading resource: %s. The file doesn't seem to exist.", path));
	}

	// The first try is silent. The resource is most likely not imported yet.
	const Ref<Resource> loaded = importer->load_internal(path, r_error, use_sub_threads, r_progress, cache_mode, true);
	if (loaded.is_valid()) {
		return loaded;
	}

	ReimportOptions options;
	options.update_file_system = false;
	if (singleton->_reimport_file(path, options) != OK) {
		return Ref<Resource>();
	}
	return importer->load_internal(path, r_error, use_sub_threads, r_progress, cache_mode, false);
}

void EditorFileSystem::_reimport_thread(uint32_t index, ImportThreadData *thread_data) {
	ResourceLoader::set_is_import_thread(true);
	_reimport_file(thread_data->reimport_files[thread_data->reimport_from + int(index)].path);
	ResourceLoader::set_is_import_thread(false);

	thread_data->imported_sem->post();
}

void EditorFileSystem::_plan_reimport(const String &requested, ReimportPlan &r_plan) {
	String file = requested;
	const ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(file);
	if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
		file = ResourceUID::get_singleton()->get_id_path(uid);
	}

	String group_file = ResourceFormatImporter::get_singleton()->get_import_group_file(file);
	if (group_file_cache.has(file)) {
		// The file is a group itself. Groups never belong to another group.
		r_plan.groups.insert(file);
		group_file = String();
	} else if (r_plan.groups.has(file)) {
		group_file = String();
	} else if (!group_file.is_empty()) {
		// The group is imported as a whole, so the member itself is not queued.
		r_plan.groups.insert(group_file);
	} else {
		ImportFile entry;
		entry.path = file;
		ResourceFormatImporter::get_singleton()->get_import_order_threads_and_importer(file, entry.order, entry.threaded, entry.importer);
		r_plan.reloads.push_back(file);
		r_plan.files.push_back(entry);
	}

	// The group of the file may have changed, so the listing follows.
	EditorFileSystemDirectory *directory = nullptr;
	int index = -1;
	if (_find_file(file, &directory, index)) {
		directory->files.write[index]->import_group_file = group_file;
	}
}

bool EditorFileSystem::_ends_import_run(const ReimportPlan &plan, int index, int run_start) {
	// A run of threaded files with the same importer goes to the worker threads in one batch.
	if (index + 1 == plan.files.size()) {
		return true;
	}
	return plan.files[index + 1].importer != plan.files[run_start].importer || plan.groups.has(plan.files[index + 1].path);
}

void EditorFileSystem::_wait_for_imports(Semaphore &finished, const ReimportPlan &plan, int run_start, int count, EditorProgress &progress) {
	for (int done = 0; done < count; done++) {
		// Stepping keeps the dialog alive while the workers run. The file named is the one at
		// the same position from the start of the whole list.
		do {
			progress.step(plan.files[done].path.get_file(), run_start + done, false);
		} while (!finished.try_wait());
	}
}

void EditorFileSystem::_import_thread_run(const ReimportPlan &plan, int run_start, int run_end, EditorProgress &progress) {
	const String &importer_name = plan.files[run_start].importer;
	const Ref<ResourceImporter> importer = ResourceFormatImporter::get_singleton()->get_importer_by_name(importer_name);
	if (importer.is_null()) {
		PRINT_ERROR(vformat("Invalid importer for \"%s\".", importer_name));
		return;
	}

	importer->import_threaded_begin();
	Semaphore finished;
	ImportThreadData thread_data;
	thread_data.reimport_from = run_start;
	thread_data.reimport_files = plan.files.ptr();
	thread_data.imported_sem = &finished;

	const int count = run_end - run_start + 1;
	const WorkerThreadPool::GroupID task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &EditorFileSystem::_reimport_thread, &thread_data, count, -1, false, vformat(TTR("Import resources of type: %s"), importer_name));
	_wait_for_imports(finished, plan, run_start, count, progress);
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(task);
	ASSERT_IN_DEV_BUILD(!finished.try_wait());
	importer->import_threaded_end();
}

void EditorFileSystem::_import_planned_files(const ReimportPlan &plan, EditorProgress &progress) {
	const bool use_threads_for_import = importers_can_use_threads();
	int run_start = 0;
	for (int i = 0; i < plan.files.size(); i++) {
		const ImportFile &entry = plan.files[i];
		if (plan.groups.has(entry.path)) {
			run_start = i + 1;
			continue;
		}
		if (use_threads_for_import && entry.threaded && !_ends_import_run(plan, i, run_start)) {
			continue;
		}

		if (use_threads_for_import && entry.threaded && run_start != i) {
			_import_thread_run(plan, run_start, i, progress);
		} else {
			progress.step(entry.path.get_file(), i, false);
			_reimport_file(entry.path);
		}
		// The next file may be threaded with another importer, so the run starts over.
		run_start = i + 1;
	}
}

void EditorFileSystem::_import_planned_groups(ReimportPlan &plan, int step_start, EditorProgress &progress) {
	if (plan.groups.is_empty()) {
		return;
	}
	HashMap<String, Vector<String>> members;
	_find_group_files(filesystem, members, plan.groups);

	int step = step_start;
	for (const KeyValue<String, Vector<String>> &group : members) {
		progress.step(group.key.get_file(), step++, false);
		const Error err = _reimport_group(group.key, group.value);
		plan.reloads.push_back(group.key);
		plan.reloads.append_array(group.value);
		if (err == OK) {
			_reimport_file(group.key);
		}
	}
}

void EditorFileSystem::_reimport_batch(const Vector<String> &files, ReimportPlan &r_plan) {
	EditorProgress progress("reimport", TTR("(Re)Importing Assets"), files.size());
	for (int i = 0; i < files.size(); i++) {
		progress.step(TTR("Preparing files to reimport..."), i, false);
		_plan_reimport(files[i], r_plan);
	}
	r_plan.files.sort();

	progress.step(TTR("Executing pre-reimport operations..."), 0, true);
	emit_signal(CACHED_NAME("resources_reimporting"), r_plan.reloads);

	_import_planned_files(r_plan, progress);
	_import_planned_groups(r_plan, r_plan.files.size(), progress);

	progress.step(TTR("Finalizing Asset Import..."), files.size());
	ResourceUID::get_singleton()->update_cache();
	_save_filesystem_cache();
}

void EditorFileSystem::reimport_files(const Vector<String> &files) {
	RETURN_IF_MSG(importing, "Attempted to call reimport_files() recursively, this is not allowed.");
	importing = true;

	ReimportPlan plan;
	{
		const ImportSpeedGuard speed_guard;
		_reimport_batch(files, plan);
		_process_update_pending();
	}
	importing = false;

	EditorProgress closing("reimport", TTR("(Re)Importing Assets"), files.size());
	closing.step(TTR("Executing post-reimport operations..."), 0, true);
	if (!is_scanning()) {
		emit_signal(CACHED_NAME("filesystem_changed"));
	}
	emit_signal(CACHED_NAME("resources_reimported"), plan.reloads);
}

Error EditorFileSystem::_reimport_announced(const String &file, const ReimportOptions &options) {
	const Vector<String> announced = { file };
	emit_signal(CACHED_NAME("resources_reimporting"), announced);
	const Error err = _reimport_file(file, options);
	emit_signal(CACHED_NAME("resources_reimported"), announced);
	return err;
}

Error EditorFileSystem::reimport_append(const String &file, const HashMap<StringName, Variant> &custom_options, const String &custom_importer, Variant generator_parameters) {
	ReimportOptions options;
	options.custom_options = custom_options;
	options.custom_importer = custom_importer;
	options.generator_parameters = &generator_parameters;
	return _reimport_announced(file, options);
}

void EditorFileSystem::reimport_file_with_custom_parameters(const String &file, const String &importer, const HashMap<StringName, Variant> &custom_params) {
	ReimportOptions options;
	options.custom_options = custom_params;
	options.custom_importer = importer;
	_reimport_announced(file, options);
}

bool EditorFileSystem::is_group_file(const String &path) const {
	return group_file_cache.has(path);
}

void EditorFileSystem::_find_group_files(EditorFileSystemDirectory *directory, HashMap<String, Vector<String>> &r_members, const HashSet<String> &groups) {
	for (int i = 0; i < directory->files.size(); i++) {
		const String &group = directory->files[i]->import_group_file;
		if (groups.has(group)) {
			r_members[group].push_back(directory->get_file_path(i));
		}
	}
	for (EditorFileSystemDirectory *subdir : directory->subdirs) {
		_find_group_files(subdir, r_members, groups);
	}
}

void EditorFileSystem::_move_group_files(EditorFileSystemDirectory *directory, const String &old_group, const String &new_group) {
	for (int i = 0; i < directory->files.size(); i++) {
		EditorFileSystemDirectory::FileInfo *info = directory->files[i];
		if (info->import_group_file == old_group) {
			info->import_group_file = new_group;
			retarget_group_in_import_file(directory->get_file_path(i) + ".import", old_group, new_group);
		}
	}
	for (EditorFileSystemDirectory *subdir : directory->subdirs) {
		_move_group_files(subdir, old_group, new_group);
	}
}

void EditorFileSystem::move_group_file(const String &path, const String &new_path) {
	if (!get_filesystem()) {
		return;
	}
	_move_group_files(get_filesystem(), path, new_path);
	if (group_file_cache.has(path)) {
		group_file_cache.erase(path);
		group_file_cache.insert(new_path);
	}
}
