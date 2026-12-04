/**************************************************************************/
/*  editor_file_system.h                                                  */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/safe_refcount.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader_constants.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/os/thread_safe.h"
#include "scene/stage/entity.h"

class ResourceFormatImporter;
class FileAccess;

struct EditorProgressBG;
class EditorFileSystemDirectory : public Object {
	ORBLIT_CLASS(EditorFileSystemDirectory, Object);

	String name;
	uint64_t modified_time;
	bool verified = false; //used for checking changes

	EditorFileSystemDirectory *parent = nullptr;
	Vector<EditorFileSystemDirectory *> subdirs;

	struct FileInfo {
		String file;
		StringName type;
		StringName resource_script_class; // If any resource has script with a global class name, its found here.
		ResourceUID::ID uid = ResourceUID::INVALID_ID;
		uint64_t modified_time = 0;
		uint64_t import_modified_time = 0;
		String import_md5;
		Vector<String> import_dest_paths;
		bool import_valid = false;
		String import_group_file;
		Vector<String> deps;
		bool verified = false; //used for checking changes
		// This is for script resources only.
		struct ScriptClassInfo {
			String name;
			String extends;
			String icon_path;
			bool is_abstract = false;
			bool is_tool = false;
		};
		ScriptClassInfo class_info;
	};

	Vector<FileInfo *> files;

	static void register_members();

	friend class EditorFileSystem;

public:
	String get_name();
	String get_path() const;

	int get_subdir_count() const;
	EditorFileSystemDirectory *get_subdir(int in_idx_arg);
	int get_file_count() const;
	String get_file(int in_idx_arg) const;
	String get_file_path(int in_idx_arg) const;
	ResourceUID::ID get_file_uid(int in_idx_arg) const;
	StringName get_file_type(int in_idx_arg) const;
	StringName get_file_resource_script_class(int in_idx_arg) const;
	Vector<String> get_file_deps(int in_idx_arg) const;
	bool get_file_import_is_valid(int in_idx_arg) const;
	uint64_t get_file_modified_time(int in_idx_arg) const;
	uint64_t get_file_import_modified_time(int in_idx_arg) const;
	String get_file_script_class_name(int in_idx_arg) const; //used for scripts
	String get_file_script_class_extends(int in_idx_arg) const; //used for scripts
	String get_file_script_class_icon_path(int in_idx_arg) const; //used for scripts
	String get_file_icon_path(int in_idx_arg) const; //used for FileSystemDock

	EditorFileSystemDirectory *get_parent();

	int find_file_index(const String &in_file) const;
	int find_dir_index(const String &in_dir_arg) const;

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
		String file;
		EditorFileSystemDirectory *new_dir = nullptr;
		EditorFileSystemDirectory::FileInfo *new_file = nullptr;
	};

	struct ScannedDirectory {
		String name;
		String full_path;
		Vector<ScannedDirectory *> subdirs;
		List<String> files;

		~ScannedDirectory();
	};

	bool is_case_sensitive = true;
	bool use_threads = false;
	Thread thread;
	static void _thread_func(void *_userdata);

	EditorFileSystemDirectory *new_filesystem = nullptr;
	static ScannedDirectory *first_scan_root_dir;

	SafeFlag filesystem_changed_queued;
	bool scanning = false;
	bool importing = false;
	bool first_scan = true;
	bool scan_changes_pending = false;
	float scan_total;
	String filesystem_settings_version_for_import;
	bool revalidate_import_files = false;
	static int nb_files_total;

	void _notify_filesystem_changed();
	void _scan_filesystem();
	void _first_scan_filesystem();
	void _first_scan_process_scripts(const ScannedDirectory *in_scan_dir, List<String> &in_native_extension_extensions, HashSet<String> &in_existing_class_names, HashSet<String> &in_extensions);

	static void _scan_for_uid_directory(const ScannedDirectory *in_scan_dir, const HashSet<String> &in_import_extensions);

	static void _load_first_scan_root_dir();

	HashSet<String> late_update_files;

	void _save_late_updated_files();

	EditorFileSystemDirectory *filesystem = nullptr;

	static EditorFileSystem *singleton;

	using ScriptClassInfo = EditorFileSystemDirectory::FileInfo::ScriptClassInfo;

	/* Used for reading the filesystem cache file */
	struct FileCache {
		StringName type;
		String resource_script_class;
		ResourceUID::ID uid = ResourceUID::INVALID_ID;
		uint64_t modification_time = 0;
		uint64_t import_modification_time = 0;
		String import_md5;
		Vector<String> import_dest_paths;
		Vector<String> deps;
		bool import_valid = false;
		String import_group_file;
		ScriptClassInfo class_info;
	};

	HashMap<String, FileCache> file_cache;
	HashSet<String> dep_update_list;

	struct ScanProgress {
		float hi = 0;
		int current = 0;
		EditorProgressBG *progress = nullptr;
		void increment();
	};

	struct DirectoryComparator {
		bool operator()(const EditorFileSystemDirectory *in_a_arg, const EditorFileSystemDirectory *in_b_arg) const {
			return in_a_arg->name.filenocasecmp_to(in_b_arg->name) < 0;
		}
	};

	void _save_filesystem_cache();
	void _save_filesystem_cache(EditorFileSystemDirectory *in_dir_arg, Ref<FileAccess> in_file);

	bool _find_file(const String &in_file, EditorFileSystemDirectory **out_d, int &out_file_pos) const;

	void _scan_fs_changes(EditorFileSystemDirectory *in_dir_arg, ScanProgress &in_progress_arg, bool in_recursive = true);

	void _delete_internal_files(const String &in_file);
	int _insert_actions_delete_files_directory(EditorFileSystemDirectory *in_dir_arg);

	HashSet<String> textfile_extensions;
	HashSet<String> other_file_extensions;
	HashSet<String> valid_extensions;
	HashSet<String> import_extensions;

	static int _scan_new_dir(ScannedDirectory *in_dir_arg, Ref<DirAccess> &da);
	void _process_file_system(const ScannedDirectory *in_scan_dir, EditorFileSystemDirectory *in_dir_arg, ScanProgress &in_progress_arg, HashSet<String> *in_processed_files);

	Thread thread_sources;
	bool scanning_changes = false;
	SafeFlag scanning_changes_done;

	static void _thread_func_sources(void *_userdata);

	List<String> sources_changed;
	List<ItemAction> scan_actions;
	bool updating_scan_actions = false;

	bool _update_scan_actions();

	void _update_extensions();

	Error _reimport_file(const String &in_file, const HashMap<StringName, Variant> &in_custom_options = HashMap<StringName, Variant>(), const String &in_custom_importer = String(), Variant *generator_parameters = nullptr, bool in_update_file_system = true);
	Error _reimport_group(const String &in_group_file, const Vector<String> &in_files_arg);

	bool _test_for_reimport(const String &in_path, const String &in_expected_import_md5);
	bool _is_test_for_reimport_needed(const String &in_path, uint64_t in_last_modification_time, uint64_t in_modification_time, uint64_t in_last_import_modification_time, uint64_t in_import_modification_time, const Vector<String> &in_import_dest_paths);
	bool _can_import_file(const String &in_path);
	Vector<String> _get_import_dest_paths(const String &in_path);

	bool reimport_on_missing_imported_files;

	Vector<String> _get_dependencies(const String &in_path);

	struct ImportFile {
		String path;
		String importer;
		bool threaded = false;
		int order = 0;
		bool operator<(const ImportFile &in_if) const {
			return order == in_if.order ? (importer < in_if.importer) : (order < in_if.order);
		}
	};

	struct ScriptClassInfoUpdate : public ScriptClassInfo {
		StringName type;
		ScriptClassInfoUpdate() = default;
		explicit ScriptClassInfoUpdate(const ScriptClassInfo &in_info) :
				ScriptClassInfo(in_info) {}
		static ScriptClassInfoUpdate from_file_info(const EditorFileSystemDirectory::FileInfo *in_fi) {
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

	Mutex update_script_mutex;
	HashMap<String, ScriptClassInfoUpdate> update_script_paths;
	HashSet<String> update_script_paths_documentation;
	void _queue_update_script_class(const String &in_path, const ScriptClassInfoUpdate &in_script_update);
	void _update_script_classes();
	void _update_script_documentation();
	void _process_update_pending();
	void _process_removed_files(const HashSet<String> &in_processed_files);
	bool _should_reload_script(const String &in_path);

	Mutex update_scene_mutex;
	HashSet<String> update_scene_paths;
	void _queue_update_scene_groups(const String &in_path);
	void _update_scene_groups();
	void _update_pending_scene_groups();
	void _get_all_scenes(EditorFileSystemDirectory *in_dir_arg, HashSet<String> &out_list);

	ScriptClassInfo _get_global_script_class(const String &in_type_arg, const String &in_path) const;

	static Error _resource_import(const String &in_path);
	static Ref<Resource> _load_resource_on_startup(ResourceFormatImporter *in_importer, const String &in_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, ResourceLoaderConstants::CacheMode in_cache_mode);

	bool using_fat32_or_exfat; // Workaround for projects in FAT32 or exFAT filesystem (pendrives, most of the time)

	void _find_group_files(EditorFileSystemDirectory *efd, HashMap<String, Vector<String>> &group_files, HashSet<String> &groups_to_reimport);

	void _move_group_files(EditorFileSystemDirectory *efd, const String &in_group_file, const String &in_new_location);

	HashSet<String> group_file_cache;
	HashMap<String, String> file_icon_cache;

	bool refresh_queued = false;
	HashSet<ObjectID> folders_to_sort;

	Error _copy_file(const String &in_from, const String &in_to);
	bool _copy_directory(const String &in_from, const String &in_to, HashMap<String, String> *in_files_arg);
	void _queue_refresh_filesystem();
	void _refresh_filesystem();

	struct ImportThreadData {
		const ImportFile *reimport_files;
		int reimport_from;
		Semaphore *imported_sem = nullptr;
	};

	void _reimport_thread(uint32_t in_index, ImportThreadData *in_import_data);

	static ResourceUID::ID _resource_saver_get_resource_id_for_path(const String &in_path, bool in_generate);

	bool _scan_extensions();
	bool _scan_import_support(const Vector<String> &reimports);

	Vector<Ref<EditorFileSystemImportFormatSupportQuery>> import_support_queries;

	void _update_file_icon_path(EditorFileSystemDirectory::FileInfo *file_info);
	void _update_files_icon_path(EditorFileSystemDirectory *edp = nullptr);
	bool _remove_invalid_global_class_names(const HashSet<String> &in_existing_class_names);
	String _get_file_by_class_name(EditorFileSystemDirectory *in_dir_arg, const String &in_class_name, EditorFileSystemDirectory::FileInfo *&out_file_info);

	void _register_global_class_script(const String &in_search_path, const String &in_target_path, const ScriptClassInfoUpdate &in_script_update);

protected:
	void _notification(int in_what);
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

	static void scan_for_uid();

	void add_import_format_support_query(Ref<EditorFileSystemImportFormatSupportQuery> in_query);
	void remove_import_format_support_query(Ref<EditorFileSystemImportFormatSupportQuery> in_query);
	EditorFileSystem();
	~EditorFileSystem();
};
