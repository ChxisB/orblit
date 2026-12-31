/**************************************************************************/
/*  editor_file_system.h                                                  */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/safe_refcount.h"
#include "core/io/dir_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader_constants.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h" // IWYU pragma: keep. The scans run on threads.
#include "core/os/thread_safe.h"
#include "editor/file_system/editor_file_system_cache.h"
#include "editor/file_system/editor_file_system_rules.h"
#include "scene/stage/entity.h"

class ConfigFile;
class FileAccess;
class ResourceFormatImporter;

struct EditorProgress;
struct EditorProgressBG;

class EditorFileSystemDirectory : public Object {
	ORBLIT_CLASS(EditorFileSystemDirectory, Object);

	String name;
	uint64_t modified_time;
	bool verified = false; // Set while a changes scan compares the folder with the disk.

	EditorFileSystemDirectory *parent = nullptr;
	Vector<EditorFileSystemDirectory *> subdirs;

	struct FileInfo {
		String file;
		bool verified = false; // Set while a changes scan compares the file with the disk.
		ResourceUID::ID uid = ResourceUID::INVALID_ID;
		uint64_t modified_time = 0;
		Vector<String> deps;
		StringName type;
		// A resource whose script has a global class name reports it here.
		StringName resource_script_class;

		// What the last import left behind. Plain files keep the defaults.
		bool import_valid = false;
		uint64_t import_modified_time = 0;
		String import_md5;
		String import_group_file;
		Vector<String> import_dest_paths;

		// Filled for scripts only.
		using ScriptClassInfo = EditorFileSystemScriptClass;
		ScriptClassInfo class_info;

		[[nodiscard]] EditorFileSystemCacheEntry cache_entry() const;
		// Takes what the cache knows. The times come from the disk, because they decide whether the cache is current.
		void restore_imported(const EditorFileSystemCacheEntry &entry, uint64_t source_time, uint64_t import_time);
		void restore_plain(const EditorFileSystemCacheEntry &entry, uint64_t source_time);
	};

	Vector<FileInfo *> files;

	static void register_members();

	friend class EditorFileSystem;

public:
	String get_name();
	String get_path() const;
	EditorFileSystemDirectory *get_parent();

	int get_subdir_count() const;
	EditorFileSystemDirectory *get_subdir(int index);
	int find_dir_index(const String &dir_name) const;

	int get_file_count() const;
	int find_file_index(const String &file_name) const;
	String get_file(int index) const;
	String get_file_path(int index) const;
	ResourceUID::ID get_file_uid(int index) const;
	StringName get_file_type(int index) const;
	StringName get_file_resource_script_class(int index) const;
	Vector<String> get_file_deps(int index) const;
	bool get_file_import_is_valid(int index) const;
	uint64_t get_file_modified_time(int index) const;
	uint64_t get_file_import_modified_time(int index) const;
	String get_file_script_class_name(int index) const; //used for scripts
	String get_file_script_class_extends(int index) const; //used for scripts
	String get_file_script_class_icon_path(int index) const; //used for scripts
	String get_file_icon_path(int index) const; //used for FileSystemDock

	void force_update();

	EditorFileSystemDirectory();
	~EditorFileSystemDirectory();
};

class EditorFileSystemImportFormatSupportQuery : public RefCounted {
	ORBLIT_CLASS(EditorFileSystemImportFormatSupportQuery, RefCounted);

protected:
	ORBLIT_VIRTUAL0RC_REQUIRED(bool, _is_active)
	ORBLIT_VIRTUAL0RC_REQUIRED(Vector<String>, _get_file_extensions)
	ORBLIT_VIRTUAL0RC_REQUIRED(bool, _query)
	static void register_members();

public:
	virtual bool is_active() const {
		bool ret = false;
		ORBLIT_VIRTUAL_CALL(_is_active, ret);
		return ret;
	}
	virtual Vector<String> get_file_extensions() const {
		Vector<String> ret;
		ORBLIT_VIRTUAL_CALL(_get_file_extensions, ret);
		return ret;
	}
	virtual bool query() {
		bool ret = false;
		ORBLIT_VIRTUAL_CALL(_query, ret);
		return ret;
	}
};

class EditorFileSystem : public Entity {
	ORBLIT_CLASS(EditorFileSystem, Entity);

	_THREAD_SAFE_CLASS_

	using FileInfo = EditorFileSystemDirectory::FileInfo;
	using FileCache = EditorFileSystemCacheEntry;
	using FileTimes = EditorFileSystemRules::FileTimes;
	using ScriptClassInfo = EditorFileSystemScriptClass;

	// Work found by a scan. It is applied in one go once the scan is over.
	struct ItemAction {
		enum Action {
			ACTION_NONE,
			ACTION_DIR_ADD,
			ACTION_DIR_REMOVE,
			ACTION_FILE_ADD,
			ACTION_FILE_REMOVE,
			ACTION_FILE_TEST_REIMPORT,
			ACTION_FILE_RELOAD
		};

		Action action = ACTION_NONE;
		EditorFileSystemDirectory *dir = nullptr;
		String file{};
		EditorFileSystemDirectory *new_dir = nullptr;
		FileInfo *new_file = nullptr;
	};

	struct ActionOutcome {
		Vector<String> reloads;
		Vector<String> reimports;
		bool fs_changed = false;
	};

	struct ScannedDirectory {
		String name;
		String full_path;
		List<String> files;
		Vector<ScannedDirectory *> subdirs;

		~ScannedDirectory();
	};

	struct ScanProgress {
		EditorProgressBG *progress = nullptr;
		int current = 0;
		float hi = 0;
		void increment();
	};

	struct DirectoryComparator {
		bool operator()(const EditorFileSystemDirectory *in_a_arg, const EditorFileSystemDirectory *in_b_arg) const {
			return in_a_arg->name.filenocasecmp_to(in_b_arg->name) < 0;
		}
	};

	// One file met while the cache and the disk are put together.
	struct ScannedFile {
		EditorFileSystemDirectory *directory = nullptr;
		FileInfo *info = nullptr;
		String path;
		const FileCache *cached = nullptr;
		uint64_t modified_time = 0;
	};

	// Where a changes scan stands inside one folder.
	struct ChangeScan {
		EditorFileSystemDirectory *directory = nullptr;
		String path;
		bool listing_changed = false;
		ScanProgress *progress = nullptr;
		int file_delta = 0;
	};

	struct FirstScanFindings {
		List<String> native_extension_extensions;
		HashSet<String> class_names;
		HashSet<String> extensions;
	};

	// The script that holds a global class name.
	struct ClassOwner {
		FileInfo *info = nullptr;
		String path;
	};

	struct FileUpdate {
		bool changed = false;
		bool icons_stale = false;
		Vector<FileInfo *> icon_files;
	};

	struct ScriptClassInfoUpdate : public ScriptClassInfo {
		StringName type;
		ScriptClassInfoUpdate() = default;
		explicit ScriptClassInfoUpdate(const ScriptClassInfo &in_info) :
				ScriptClassInfo(in_info) {}
		static ScriptClassInfoUpdate from_file_info(const FileInfo *in_fi) {
			ScriptClassInfoUpdate update;
			update.type = in_fi->type;
			update.name = in_fi->class_info.name;
			update.extends = in_fi->class_info.extends;
			update.icon_path = in_fi->class_info.icon_path;
			update.is_abstract = in_fi->class_info.is_abstract;
			update.is_tool = in_fi->class_info.is_tool;
			return update;
		}
	};

	// Import types.
	struct ImportFile {
		String path;
		int order = 0;
		String importer;
		bool threaded = false;
		bool operator<(const ImportFile &in_if) const {
			return order == in_if.order ? (importer < in_if.importer) : (order < in_if.order);
		}
	};

	struct ImportThreadData {
		Semaphore *imported_sem = nullptr;
		const ImportFile *reimport_files;
		int reimport_from;
	};

	struct ReimportPlan {
		Vector<ImportFile> files;
		HashSet<String> groups;
		Vector<String> reloads;
	};

	struct ReimportOptions {
		HashMap<StringName, Variant> custom_options;
		String custom_importer;
		Variant *generator_parameters = nullptr;
		bool update_file_system = true;
	};

	struct ImportSettings {
		HashMap<StringName, Variant> params;
		String importer_name;
		ResourceUID::ID uid = ResourceUID::INVALID_ID;
		Variant generator_parameters;
		String group_file;
	};

	struct ImportOutcome {
		Error err = OK;
		String base_path;
		List<String> variants;
		List<String> generated_files;
		Variant metadata;
	};

	struct ImportRun {
		String file;
		Ref<ResourceImporter> importer;
		ImportSettings settings;
		List<ResourceImporter::ImportOption> options;
		ImportOutcome outcome;
		Vector<String> dest_paths;
	};

	struct GroupInputs {
		String group_file;
		String importer_name;
		HashMap<String, HashMap<StringName, Variant>> options;
		HashMap<String, ResourceUID::ID> uids;
		HashMap<String, String> base_paths;
	};

	struct GroupResult {
		Ref<ResourceImporter> importer;
		Error err = OK;
		ResourceUID::ID uid = ResourceUID::INVALID_ID;
		Vector<String> dest_paths;
	};

	static EditorFileSystem *singleton;
	static ScannedDirectory *first_scan_root_dir;
	static int nb_files_total;
	// Files edited in this session, scanned again on the next start. See _save_late_updated_files.
	static inline String LATE_UPDATE_FILE_NAME = "filesystem_update4";

	EditorFileSystemDirectory *filesystem = nullptr;
	EditorFileSystemDirectory *new_filesystem = nullptr;

	// Scan state.
	bool is_case_sensitive = true;
	bool use_threads = false;
	bool using_fat32_or_exfat; // Workaround for projects in FAT32 or exFAT filesystem (pendrives, most of the time)
	bool scanning = false;
	bool scanning_changes = false;
	bool first_scan = true;
	bool importing = false;
	bool scan_changes_pending = false;
	bool updating_scan_actions = false;
	bool revalidate_import_files = false;
	bool reimport_on_missing_imported_files;
	float scan_total = 0;
	String filesystem_settings_version_for_import;
	Thread thread;
	Thread thread_sources;
	SafeFlag scanning_changes_done;
	SafeFlag filesystem_changed_queued;

	List<ItemAction> scan_actions;
	List<String> sources_changed;
	HashMap<String, FileCache> file_cache;
	HashSet<String> dep_update_list;
	HashSet<String> late_update_files;

	// File extensions the scan accepts. Loaders, import and the two project setting lists feed them.
	HashSet<String> valid_extensions;
	HashSet<String> import_extensions;
	HashSet<String> textfile_extensions;
	HashSet<String> other_file_extensions;

	HashMap<String, String> file_icon_cache;
	HashSet<String> group_file_cache;
	bool refresh_queued = false;
	HashSet<ObjectID> folders_to_sort;

	Vector<Ref<EditorFileSystemImportFormatSupportQuery>> import_support_queries;

	Mutex update_script_mutex;
	HashMap<String, ScriptClassInfoUpdate> update_script_paths;
	HashSet<String> update_script_paths_documentation;
	Mutex update_scene_mutex;
	HashSet<String> update_scene_paths;

	// Scanning folders and the first scan.
	static String _settings_file(const String &file_name);
	static int _scan_new_subdir(ScannedDirectory *parent, Ref<DirAccess> &access, const String &enclosing, const String &name);
	static int _scan_new_dir(ScannedDirectory *scanned, Ref<DirAccess> &access);
	static void _collect_paths(const ScannedDirectory &in_scanned, const String &in_extension, Vector<String> &out_paths);
	static void _load_first_scan_root_dir();
	static void _scan_for_uid_directory(const ScannedDirectory *scanned, const HashSet<String> &importable_extensions);
	void _first_scan_filesystem();
	void _first_scan_process_scripts(const ScannedDirectory *scanned, FirstScanFindings &findings);

	static void _thread_func(void *userdata);
	void _scan_filesystem();
	void _scan_first_run(ScanProgress &progress);
	void _scan_later_run(ScanProgress &progress);
	void _load_filesystem_cache();
	void _load_late_update_list();
	void _forget_scan_caches();
	void _adopt_scanned_filesystem();
	void _finish_full_scan();

	// Cache file.
	void _save_filesystem_cache();
	void _write_cache_directory(const EditorFileSystemDirectory *directory, const Ref<FileAccess> &file);
	void _save_late_updated_files();

	// Putting the cache and the disk together.
	void _process_file_system(const ScannedDirectory *scanned, EditorFileSystemDirectory *directory, ScanProgress &progress, HashSet<String> *processed_files);
	void _process_scanned_file(EditorFileSystemDirectory *directory, const String &path, HashSet<String> *processed_files);
	void _describe_cached_import(const ScannedFile &file);
	void _describe_new_import(const ScannedFile &file);
	void _describe_plain_file(const ScannedFile &file);
	void _read_plain_file(FileInfo *info, const String &path, uint64_t modified_time);
	void _refresh_cached_script_class(FileInfo *info, const String &path);
	void _ensure_uid_file(FileInfo *info, const String &path);
	void _register_scanned_uid(ResourceUID::ID uid, const String &path);
	void _process_removed_files(const HashSet<String> &processed_files);
	static Vector<String> _get_dependencies(const String &path);

	// Scanning for changes.
	void _scan_fs_changes(EditorFileSystemDirectory *directory, ScanProgress &progress, bool recursive = true);
	bool _diff_listing(ChangeScan &scan);
	void _note_listed_dir(ChangeScan &scan, const String &name);
	void _note_listed_file(ChangeScan &scan, const String &name);
	void _queue_file_checks(ChangeScan &scan);
	void _queue_subdir_checks(ChangeScan &scan, bool recursive);
	int _insert_actions_delete_files_directory(EditorFileSystemDirectory *directory);
	void _collect_source_changes();
	static void _thread_func_sources(void *userdata);
	void _finish_changes_scan();
	void _poll_scan_threads();
	void _stop_scan_threads();

	// Applying scan actions.
	bool _update_scan_actions();
	void _apply_scan_actions(ActionOutcome &outcome);
	bool _apply_scan_action(const ItemAction &action, ActionOutcome &outcome);
	void _apply_dir_add(const ItemAction &action);
	void _apply_dir_remove(const ItemAction &action);
	void _apply_file_add(const ItemAction &action);
	void _apply_file_remove(EditorFileSystemDirectory *directory, int index);
	void _apply_reimport_test(EditorFileSystemDirectory *directory, int index, ActionOutcome &outcome);
	void _assign_added_file_uid(FileInfo *info, const String &path);
	void _claim_existing_uid(FileInfo *info, const String &path, ResourceUID::ID existing);
	bool _restart_for_extensions();
	void _delete_internal_files(const String &file);

	// Looking files up.
	bool _find_file(const String &file, EditorFileSystemDirectory **r_directory, int &r_index) const;
	bool _enter_subdir(EditorFileSystemDirectory *&r_directory, const String &name) const;
	static ClassOwner _find_class_owner(EditorFileSystemDirectory *directory, const String &class_name);
	static void _collect_scenes(EditorFileSystemDirectory *directory, HashSet<String> &r_scenes);
	bool _scan_extensions();

	// Extensions and import support.
	void _update_extensions();
	void _add_listed_extensions(const String &comma_separated, HashSet<String> &r_target);
	[[nodiscard]] bool _can_import_file(const String &file_name) const;
	[[nodiscard]] bool _needs_reimport_test(const FileTimes &cached, const FileTimes &current, const Vector<String> &dest_paths) const;
	static bool _test_for_reimport(const String &path, const String &expected_import_md5);
	static Vector<String> _get_import_dest_paths(const String &path);
	bool _scan_import_support(const Vector<String> &reimports);

	// Script classes, documentation and scene groups.
	ScriptClassInfo _get_global_script_class(const String &type, const String &path) const;
	void _register_global_class_script(const String &search_path, const String &target_path, const ScriptClassInfoUpdate &update);
	bool _remove_invalid_global_class_names(const HashSet<String> &existing_class_names);
	void _queue_update_script_class(const String &path, const ScriptClassInfoUpdate &update);
	void _queue_type_updates(const String &path, const FileInfo *info);
	void _restore_class_owner(const String &class_name);
	void _register_queued_script_classes();
	void _update_script_classes();
	void _update_script_documentation();
	void _add_prefab_documentation(const String &path);
	void _add_script_documentation(const String &path, const StringName &type);
	bool _should_reload_script(const String &path);
	void _process_update_pending();
	void _queue_update_scene_groups(const String &path);
	void _update_scene_groups();
	void _update_pending_scene_groups();
	String _script_icon_of_dependency(const String &dependency);
	void _update_file_icon_path(FileInfo *info);
	void _update_files_icon_path(EditorFileSystemDirectory *directory = nullptr);

	// Updating single files.
	void _notify_filesystem_changed();
	void _queue_filesystem_changed();
	int _insert_new_file_info(EditorFileSystemDirectory *directory, const String &path);
	void _forget_removed_file(EditorFileSystemDirectory *directory, int index, const String &path, FileUpdate &r_update);
	void _refresh_updated_file(EditorFileSystemDirectory *directory, int index, const String &path, FileUpdate &r_update);
	void _refresh_file_uid(FileInfo *info, const String &path, ResourceUID::ID uid);

	// Importing one file or one group.
	Error _reimport_file(const String &file);
	Error _reimport_file(const String &file, const ReimportOptions &options);
	Error _reimport_announced(const String &file, const ReimportOptions &options);
	ImportSettings _read_import_settings(const String &file, const ReimportOptions &options);
	void _mark_import_kept(FileInfo *info, const String &file);
	Ref<ResourceImporter> _resolve_importer(const String &file, const ImportSettings &settings, bool &r_use_defaults);
	List<ResourceImporter::ImportOption> _prepare_import_params(const String &file, const Ref<ResourceImporter> &importer, ImportSettings &r_settings, bool use_defaults);
	Error _write_import_file(ImportRun &run);
	void _write_import_outputs(const Ref<FileAccess> &file, ImportRun &run);
	void _record_import_in_filesystem(const ImportRun &run);
	void _refresh_after_import(const ImportRun &run);
	Error _reimport_group(const String &group_file, const Vector<String> &files);
	Error _add_group_member(const String &file, const String &member_importer, const Ref<ConfigFile> &config, GroupInputs &r_inputs);
	Error _write_group_import_file(const String &file, const GroupInputs &inputs, const GroupResult &result);
	Error _record_group_member(const String &file, const GroupResult &result);
	Error _store_group_results(const GroupInputs &inputs, GroupResult &r_result);

	// Importing a batch.
	void _reimport_batch(const Vector<String> &files, ReimportPlan &r_plan);
	void _plan_reimport(const String &requested, ReimportPlan &r_plan);
	void _import_planned_files(const ReimportPlan &plan, EditorProgress &progress);
	void _import_planned_groups(ReimportPlan &plan, int step_start, EditorProgress &progress);
	void _import_thread_run(const ReimportPlan &plan, int run_start, int run_end, EditorProgress &progress);
	static bool _ends_import_run(const ReimportPlan &plan, int index, int run_start);
	static void _wait_for_imports(Semaphore &finished, const ReimportPlan &plan, int run_start, int count, EditorProgress &progress);
	void _reimport_thread(uint32_t index, ImportThreadData *data);
	void _find_group_files(EditorFileSystemDirectory *directory, HashMap<String, Vector<String>> &r_members, const HashSet<String> &groups);
	void _move_group_files(EditorFileSystemDirectory *directory, const String &old_group, const String &new_group);

	// Copying and creating folders.
	Error _copy_file(const String &from, const String &to);
	bool _copy_directory(const String &from, const String &to, HashMap<String, String> &r_files);
	bool _copy_listed_files(const HashMap<String, String> &files);
	bool _remap_copied_dependencies(const HashMap<String, String> &files);
	void _add_listed_folders(EditorFileSystemDirectory *parent, const PackedStringArray &folders);
	void _queue_refresh_filesystem();
	void _refresh_filesystem();

	static Error _resource_import(const String &path);
	static Ref<Resource> _load_resource_on_startup(ResourceFormatImporter *importer, const String &path, Error *r_error, bool use_sub_threads, float *r_progress, ResourceLoaderConstants::CacheMode cache_mode);
	static ResourceUID::ID _resource_saver_get_resource_id_for_path(const String &path, bool generate);

protected:
	void _notification(int what);
	static void register_members();

public:
	// The name is the version, to keep compatibility with different versions of Orblit.
	static inline String CACHE_FILE_NAME = "filesystem_cache10";

	static EditorFileSystem *get_singleton() { return singleton; }

	EditorFileSystemDirectory *get_filesystem();
	bool is_scanning() const;
	bool is_importing() const { return importing; }
	bool doing_first_scan() const { return first_scan; }
	float get_scanning_progress() const;
	void scan();
	void scan_changes();
	void update_file(const String &in_file);
	void update_files(const Vector<String> &in_script_paths);
	HashSet<String> get_valid_extensions() const;
	void register_global_class_script(const String &in_search_path, const String &in_target_path);

	void filesystem_changed();

	EditorFileSystemDirectory *get_filesystem_path(const String &in_path);
	String get_file_type(const String &in_file) const;
	EditorFileSystemDirectory *find_file(const String &in_file, int *out_index_arg) const;
	ResourceUID::ID get_file_uid(const String &in_path) const;

	void reimport_files(const Vector<String> &in_files_arg);
	Error reimport_append(const String &in_file, const HashMap<StringName, Variant> &in_custom_options, const String &in_custom_importer, Variant in_generator_parameters);

	void reimport_file_with_custom_parameters(const String &in_file, const String &in_importer, const HashMap<StringName, Variant> &in_custom_params);

	bool is_group_file(const String &in_path) const;
	void move_group_file(const String &in_path, const String &in_new_path);

	Error make_dir_recursive(const String &in_path, const String &in_base_path = String());
	Error copy_file(const String &in_from, const String &in_to);
	Error copy_directory(const String &in_from, const String &in_to);

	static bool _should_skip_directory(const String &in_path);

	// Every project file with this extension, without the dot. It reads the disk, so it is complete before the first scan is.
	static Vector<String> find_files_on_disk(const String &in_extension);

	static void scan_for_uid();

	void add_import_format_support_query(Ref<EditorFileSystemImportFormatSupportQuery> in_query);
	void remove_import_format_support_query(Ref<EditorFileSystemImportFormatSupportQuery> in_query);
	EditorFileSystem();
	~EditorFileSystem();
};
