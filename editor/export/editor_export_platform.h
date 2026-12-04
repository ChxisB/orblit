/**************************************************************************/
/*  editor_export_platform.h                                              */

#pragma once

#include "core/os/process_id.h"
#include "editor/export/editor_export_preset.h"

class DirAccess;
class EditorExportPlugin;
class EditorFileSystemDirectory;
class FileAccess;
class Image;
class Entity;
class RichTextLabel;
class Texture2D;
struct EditorProgress;
struct SharedObject;

typedef void *zipFile;

const String ENV_SCRIPT_ENCRYPTION_KEY = "ORBLIT_SCRIPT_ENCRYPTION_KEY";

class EditorExportPlatform : public RefCounted {
	ORBLIT_CLASS(EditorExportPlatform, RefCounted);

protected:
	static void register_members();

public:
	struct SaveFileInfo {
		String path;
		String source_path;
		int file_index = 0;
		int file_count = 0;
		bool delta = false;
	};

	typedef Error (*SaveFileFunction)(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	typedef Error (*RemoveFileFunction)(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const String &in_path);
	typedef Error (*SaveSharedObjectFunction)(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so);

	enum DebugFlags {
		DEBUG_FLAG_DUMB_CLIENT = 1,
		DEBUG_FLAG_REMOTE_DEBUG = 2,
		DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST = 4,
		DEBUG_FLAG_VIEW_COLLISIONS = 8,
		DEBUG_FLAG_VIEW_NAVIGATION = 16,
	};

	enum ExportMessageType {
		EXPORT_MESSAGE_NONE,
		EXPORT_MESSAGE_INFO,
		EXPORT_MESSAGE_WARNING,
		EXPORT_MESSAGE_ERROR,
	};

	struct ExportMessage {
		ExportMessageType msg_type;
		String category;
		String text;
	};

	struct SavedData {
		uint64_t ofs = 0;
		uint64_t size = 0;
		bool encrypted = false;
		bool removal = false;
		bool delta = false;
		Vector<uint8_t> md5;
		CharString path_utf8;

		bool operator<(const SavedData &in_data_arg) const {
			return path_utf8 < in_data_arg.path_utf8;
		}
	};

	struct PackData {
		String path;
		String salt;
		Ref<FileAccess> f;
		Vector<SavedData> file_ofs;
		EditorProgress *ep = nullptr;
		Vector<SharedObject> *so_files = nullptr;
		bool use_sparse_pck = false;
	};

	static bool _store_header(Ref<FileAccess> in_fd, bool in_enc, bool in_sparse_arg, uint64_t &out_file_base_ofs, uint64_t &out_dir_base_ofs, const String &in_salt);
	static bool _encrypt_and_store_directory(Ref<FileAccess> in_fd, PackData &in_pack_data, const Vector<uint8_t> &in_key, uint64_t in_seed, uint64_t in_file_base);
	static Error _encrypt_and_store_data(Ref<FileAccess> in_fd, const Ref<EditorExportPreset> &in_preset, const String &in_path, const Vector<uint8_t> &in_data_arg, bool &out_encrypt);

private:
	struct ZipData {
		void *zip = nullptr;
		EditorProgress *ep = nullptr;
		Vector<SharedObject> *so_files = nullptr;
		int file_count = 0;
	};

	Vector<ExportMessage> messages;
	Vector<String> patch_temp_dirs;

	void _export_find_resources(EditorFileSystemDirectory *in_dir_arg, HashSet<String> &in_paths);
	void _export_find_customized_resources(const Ref<EditorExportPreset> &in_preset, EditorFileSystemDirectory *in_dir_arg, EditorExportPreset::FileExportMode in_mode, HashSet<String> &in_paths);
	void _export_find_dependencies(const String &in_path, HashSet<String> &in_paths);

	static Error _save_pack_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	static Error _save_pack_patch_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	static Error _pack_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so);

	static Error _remove_pack_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const String &in_path);

	static Error _save_zip_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	static Error _save_zip_patch_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	static Error _zip_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so);

	struct ScriptCallbackData {
		Callable file_cb;
		Callable so_cb;
	};

	static Error _script_save_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	static Error _script_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so);

	void _edit_files_with_filter(Ref<DirAccess> &da, const Vector<String> &in_filters, HashSet<String> &out_list, bool exclude);
	void _edit_filter_list(HashSet<String> &out_list, const String &in_filter, bool exclude);

	struct FilteredCache {
		Vector<uint8_t> extension_list;
		Vector<uint8_t> global_class_list;
		Vector<uint8_t> uids;
	};

	static FilteredCache _get_filtered_cache(const HashSet<String> &in_paths);

	struct FileExportCache {
		uint64_t source_modified_time = 0;
		String source_md5;
		String saved_path;
		bool used = false;
	};

	bool _export_customize_dictionary(Dictionary &dict, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins);
	bool _export_customize_array(Array &array, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins);
	bool _export_customize_object(Object *in_object, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins);
	bool _export_customize_scene_resources(Entity *in_root, Entity *in_node_arg, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins);
	bool _is_editable_ancestor(Entity *in_root, Entity *in_node_arg);

	String _export_customize(const String &in_path, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins, LocalVector<Ref<EditorExportPlugin>> &customize_scenes_plugins, HashMap<String, FileExportCache> &export_cache, const String &export_base_path, bool in_force_save);

protected:
	struct ExportNotifier {
		bool enabled = true;

		ExportNotifier(EditorExportPlatform &in_platform, const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_enabled = true);
		~ExportNotifier();
	};

	HashSet<String> get_features(const Ref<EditorExportPreset> &in_preset, bool in_debug) const;

	Dictionary _find_export_template(const String &in_template_file_name) const {
		Dictionary ret;
		String err;

		String path = find_export_template(in_template_file_name, &err);
		ret["result"] = (err.is_empty() && !path.is_empty()) ? OK : FAILED;
		ret["path"] = path;
		ret["error_string"] = err;

		return ret;
	}

	bool exists_export_template(const String &in_template_file_name, String *out_err) const;
	String find_export_template(const String &in_template_file_name, String *out_err = nullptr) const;
	Vector<String> gen_export_flags(BitField<EditorExportPlatform::DebugFlags> in_flags_arg);

	virtual void zip_folder_recursive(zipFile &in_zip, const String &in_root_path, const String &in_folder, const String &in_pkg_name);

	Error _ssh_run_on_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, Array out_output = Array(), int in_port_fwd = -1) const {
		String pipe;
		Error err = ssh_run_on_remote(in_host, in_port_arg, in_ssh_args, in_cmd_args, &pipe, in_port_fwd);
		out_output.push_back(pipe);
		return err;
	}
	ProcessID _ssh_run_on_remote_no_wait(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, int in_port_fwd = -1) const {
		ProcessID pid = 0;
		Error err = ssh_run_on_remote_no_wait(in_host, in_port_arg, in_ssh_args, in_cmd_args, &pid, in_port_fwd);
		if (err != OK) {
			return -1;
		} else {
			return pid;
		}
	}

	Error ssh_run_on_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, String *out_out = nullptr, int in_port_fwd = -1) const;
	Error ssh_run_on_remote_no_wait(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, ProcessID *out_pid = nullptr, int in_port_fwd = -1) const;
	Error ssh_push_to_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_scp_args, const String &in_src_file, const String &in_dst_file) const;

	Error _extract_android_assets(const String &in_bundle_path, String &out_pck_path, String &out_temp_dir);
	Error _load_patches(const Ref<EditorExportPreset> &in_preset, const Vector<String> &in_patches);
	void _unload_patches();

	Ref<Image> _load_icon_or_splash_image(const String &in_path, Error *out_error_arg) const;

public:
	static String simplify_path(const String &in_path);
	static Variant get_project_setting(const Ref<EditorExportPreset> &in_preset, const StringName &in_name_arg);
	virtual void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const = 0;

	struct ExportOption {
		PropertyInfo option;
		Variant default_value;
		bool update_visibility = false;
		bool required = false;

		ExportOption(const PropertyInfo &in_info, const Variant &in_default, bool in_update_visibility = false, bool in_required = false) :
				option(in_info),
				default_value(in_default),
				update_visibility(in_update_visibility),
				required(in_required) {
		}
		ExportOption() {}
	};

	virtual Ref<EditorExportPreset> create_preset();
	virtual bool is_executable(const String &in_path) const { return false; }

	virtual void clear_messages() { messages.clear(); }
	virtual void add_message(ExportMessageType in_type_arg, const String &in_category, const String &in_message) {
		ExportMessage msg;
		msg.category = in_category;
		msg.text = in_message;
		msg.msg_type = in_type_arg;
		messages.push_back(msg);
		switch (in_type_arg) {
			case EXPORT_MESSAGE_INFO: {
				print_line(vformat("%s: %s", msg.category, msg.text));
			} break;
			case EXPORT_MESSAGE_WARNING: {
				PRINT_WARNING(vformat("%s: %s", msg.category, msg.text));
			} break;
			case EXPORT_MESSAGE_ERROR: {
				PRINT_ERROR(vformat("%s: %s", msg.category, msg.text));
			} break;
			default:
				break;
		}
	}

	virtual int get_message_count() const {
		return messages.size();
	}

	virtual ExportMessage get_message(int in_index) const {
		RETURN_VALUE_IF_BAD_INDEX(in_index, messages.size(), ExportMessage());
		return messages[in_index];
	}

	virtual ExportMessageType _get_message_type(int in_index) const {
		RETURN_VALUE_IF_BAD_INDEX(in_index, messages.size(), EXPORT_MESSAGE_NONE);
		return messages[in_index].msg_type;
	}

	virtual String _get_message_category(int in_index) const {
		RETURN_VALUE_IF_BAD_INDEX(in_index, messages.size(), String());
		return messages[in_index].category;
	}

	virtual String _get_message_text(int in_index) const {
		RETURN_VALUE_IF_BAD_INDEX(in_index, messages.size(), String());
		return messages[in_index].text;
	}

	virtual ExportMessageType get_worst_message_type() const {
		ExportMessageType worst_type = EXPORT_MESSAGE_NONE;
		for (int i = 0; i < messages.size(); i++) {
			worst_type = MAX(worst_type, messages[i].msg_type);
		}
		return worst_type;
	}

	Dictionary get_internal_export_files(const Ref<EditorExportPreset> &in_preset, bool in_debug);

	static Vector<String> get_forced_export_files(const Ref<EditorExportPreset> &in_preset);

	virtual bool fill_log_messages(RichTextLabel *in_log, Error in_err);

	virtual void get_export_options(List<ExportOption> *out_options) const = 0;
	virtual bool should_update_export_options() { return false; }
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const { return true; }
	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const { return String(); }

	virtual String get_os_name() const = 0;
	virtual String get_name() const = 0;
	virtual Ref<Texture2D> get_logo() const = 0;

	Array get_current_presets() const;

	Error _export_project_files(const Ref<EditorExportPreset> &in_preset, bool in_debug, const Callable &in_save_func, const Callable &in_so_func);
	Error export_project_files(const Ref<EditorExportPreset> &in_preset, bool in_debug, SaveFileFunction in_save_func, RemoveFileFunction in_remove_func, void *in_udata, SaveSharedObjectFunction in_so_func = nullptr);

	Dictionary _save_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, bool in_embed = false);
	Dictionary _save_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path);

	Dictionary _save_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path);
	Dictionary _save_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path);

	Error save_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files = nullptr, SaveFileFunction in_save_func = nullptr, RemoveFileFunction in_remove_func = nullptr, bool in_embed = false, int64_t *out_embedded_start = nullptr, int64_t *out_embedded_size = nullptr);
	Error save_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files = nullptr, SaveFileFunction in_save_func = nullptr);

	Error save_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files = nullptr, bool in_embed = false, int64_t *out_embedded_start = nullptr, int64_t *out_embedded_size = nullptr);
	Error save_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files = nullptr);

	virtual bool poll_export() { return false; }
	virtual int get_options_count() const { return 0; }
	virtual bool is_option_runnable(int in_index) const { return true; }
	virtual String get_options_tooltip() const { return ""; }
	virtual Ref<Texture2D> get_option_icon(int in_index) const;
	virtual String get_option_label(int in_device_arg) const { return ""; }
	virtual String get_option_tooltip(int in_device_arg) const { return ""; }
	virtual String get_device_architecture(int in_device_arg) const { return ""; }

	virtual void cleanup() {}
	virtual Error run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) { return OK; }
	virtual Ref<Texture2D> get_run_icon() const { return get_logo(); }

	virtual bool can_export(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const;
	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const = 0;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const = 0;

	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const = 0;
	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) = 0;
	virtual Error export_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0);
	virtual Error export_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0);
	virtual Error export_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches = Vector<String>(), BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0);
	virtual Error export_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches = Vector<String>(), BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0);
	virtual void get_platform_features(List<String> *out_features) const = 0;
	virtual void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) {}
	virtual String get_debug_protocol() const { return "tcp://"; }
	virtual HashMap<String, Variant> get_custom_project_settings(const Ref<EditorExportPreset> &in_preset) const { return HashMap<String, Variant>(); }

	virtual void initialize() {}
};

DECLARE_VARIANT_ENUM(EditorExportPlatform::ExportMessageType)
DECLARE_VARIANT_BITFIELD(EditorExportPlatform::DebugFlags);
