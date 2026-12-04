/**************************************************************************/
/*  resource_importer.h                                                   */

#pragma once

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"

class ResourceImporter;
class ResourceFormatImporter;

typedef Ref<Resource> (*ResourceFormatImporterLoadOnStartup)(ResourceFormatImporter *in_importer, const String &in_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, ResourceFormatLoader::CacheMode in_cache_mode);

class ResourceFormatImporter : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatImporter, ResourceFormatLoader);

	struct PathAndType {
		String path;
		String type;
		String importer;
		String group_file;
		Variant metadata;
		ResourceUID::ID uid = ResourceUID::INVALID_ID;
	};

	Error _get_path_and_type(const String &in_path, PathAndType &out_path_and_type, bool in_load, bool *out_valid = nullptr) const;

	static inline ResourceFormatImporter *singleton = nullptr;

	//need them to stay in order to compute the settings hash
	struct SortImporterByName {
		bool operator()(const Ref<ResourceImporter> &in_a_arg, const Ref<ResourceImporter> &in_b_arg) const;
	};

	Vector<Ref<ResourceImporter>> importers;

public:
	static ResourceFormatImporter *get_singleton() { return singleton; }
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	Ref<Resource> load_internal(const String &in_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode, bool in_silence_errors);
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual void get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const override;
	virtual bool recognize_path(const String &in_path, const String &in_for_type = String()) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;
	virtual String get_resource_script_class(const String &in_path) const override;
	virtual ResourceUID::ID get_resource_uid(const String &in_path) const override;
	virtual bool has_custom_uid_support() const override;
	virtual Variant get_resource_metadata(const String &in_path) const;
	virtual bool is_import_valid(const String &in_path) const override;
	virtual void get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types = false) override;
	virtual bool is_imported(const String &in_path) const override { return recognize_path(in_path); }
	virtual String get_import_group_file(const String &in_path) const override;
	virtual void get_classes_used(const String &in_path, HashSet<StringName> *out_classes) override;
	virtual bool exists(const String &in_path) const override;

	void get_build_dependencies(const String &in_path, HashSet<String> *out_dependencies);

	virtual int get_import_order(const String &in_path) const override;

	Error get_import_order_threads_and_importer(const String &in_path, int &out_order, bool &out_can_threads, String &out_importer) const;

	String get_internal_resource_path(const String &in_path) const;
	void get_internal_resource_path_list(const String &in_path, List<String> *out_paths);

	void add_importer(const Ref<ResourceImporter> &in_importer, bool in_first_priority = false);

	void remove_importer(const Ref<ResourceImporter> &in_importer) { importers.erase(in_importer); }
	Ref<ResourceImporter> get_importer_by_name(const String &in_name_arg) const;
	Ref<ResourceImporter> get_importer_by_file(const String &in_file) const;
	void get_importers_for_file(const String &in_file, List<Ref<ResourceImporter>> *out_importers);
	void get_importers(List<Ref<ResourceImporter>> *out_importers);

	bool are_import_settings_valid(const String &in_path) const;
	String get_import_settings_hash() const;

	String get_import_base_path(const String &in_for_file) const;
	Error get_resource_import_info(const String &in_path, StringName &out_type_arg, ResourceUID::ID &out_uid, String &out_import_group_file) const;

	ResourceFormatImporter();
};

class ResourceImporter : public RefCounted {
	ORBLIT_CLASS(ResourceImporter, RefCounted);

protected:
	ORBLIT_VIRTUAL1RC(Vector<String>, _get_build_dependencies, String)

	static void register_members();

public:
	static inline ResourceFormatImporterLoadOnStartup load_on_startup = nullptr;

	virtual String get_importer_name() const = 0;
	virtual String get_visible_name() const = 0;
	virtual void get_recognized_extensions(List<String> *in_extensions) const = 0;
	virtual String get_save_extension() const = 0;
	virtual String get_resource_type() const = 0;
	virtual float get_priority() const { return 1.0; }
	virtual int get_import_order() const { return IMPORT_ORDER_DEFAULT; }
	virtual int get_format_version() const { return 0; }

	struct ImportOption {
		PropertyInfo option;
		Variant default_value;

		ImportOption(const PropertyInfo &in_info, const Variant &in_default) :
				option(in_info),
				default_value(in_default) {
		}
		ImportOption() {}
	};

	enum ImportOrder {
		IMPORT_ORDER_DEFAULT = 0,
		IMPORT_ORDER_SCENE = 100,
	};

	virtual bool has_advanced_options() const { return false; }
	virtual void show_advanced_options(const String &in_path) {}

	virtual int get_preset_count() const { return 0; }
	virtual String get_preset_name(int in_idx_arg) const { return String(); }

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const = 0;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const = 0;
	virtual void handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const {}
	virtual String get_option_group_file() const { return String(); }

	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) = 0;
	virtual bool can_import_threaded() const { return false; }
	virtual void import_threaded_begin() {}
	virtual void import_threaded_end() {}

	virtual Error import_group_file(const String &in_group_file, const HashMap<String, HashMap<StringName, Variant>> &in_source_file_options, const HashMap<String, String> &in_base_paths) { return ERR_UNAVAILABLE; }
	virtual bool are_import_settings_valid(const String &in_path, const Dictionary &in_meta) const { return true; }
	virtual String get_import_settings_string() const { return String(); }

	virtual void get_build_dependencies(const String &in_path, HashSet<String> *out_build_dependencies);
};

DECLARE_VARIANT_ENUM(ResourceImporter::ImportOrder);

class ResourceFormatImporterSaver : public ResourceFormatSaver {
	ORBLIT_CLASS(ResourceFormatImporterSaver, ResourceFormatSaver)

public:
	virtual Error set_uid(const String &in_path, ResourceUID::ID in_uid) override;
};
