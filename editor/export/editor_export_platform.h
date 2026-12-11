/**************************************************************************/
/*  editor_export_platform.h                                              */

#pragma once

#include "core/os/process_id.h"
#include "editor/export/editor_export_preset.h"

class DirAccess;
class EditorExportPlugin;
class FileAccess;
class Image;
class Entity;
class RichTextLabel;
class Texture2D;
struct EditorProgress;
struct SharedObject;

// The handle type of the zip library, so that subclasses can pass it on without its headers.
typedef void *zipFile;

const String ENV_SCRIPT_ENCRYPTION_KEY = "ORBLIT_SCRIPT_ENCRYPTION_KEY";

// One export target, such as a desktop system or the web. This class picks the files a preset
// selects, lets export plugins rewrite them and writes packs and zips. A subclass supplies the
// options and turns the result into something that runs.
class EditorExportPlatform : public RefCounted {
	ORBLIT_CLASS(EditorExportPlatform, RefCounted);

public:
	// Ordered by severity, so the worst message of an export is the largest value.
	enum ExportMessageType {
		EXPORT_MESSAGE_NONE, // Also the worst type when nothing was reported.
		EXPORT_MESSAGE_INFO,
		EXPORT_MESSAGE_WARNING,
		EXPORT_MESSAGE_ERROR, // An export with one of these has failed.
	};

	struct ExportMessage {
		ExportMessageType msg_type;
		// The step that reported it. Shown in brackets before the text.
		String category;
		String text;
	};

	// What a launched game is asked to do. The values are combined.
	enum DebugFlags {
		// Read project files over the network from the editor instead of from a pack.
		DEBUG_FLAG_DUMB_CLIENT = 1 << 0,
		DEBUG_FLAG_REMOTE_DEBUG = 1 << 1,
		// The device reaches the editor as localhost, through a forwarded port.
		DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST = 1 << 2,
		// Draw the debug shapes in the running game.
		DEBUG_FLAG_VIEW_COLLISIONS = 1 << 3,
		DEBUG_FLAG_VIEW_NAVIGATION = 1 << 4,
	};

	// A setting that every preset of a platform holds.
	struct ExportOption {
		PropertyInfo option;
		Variant default_value;
		// Changing this option shows or hides others.
		bool update_visibility = false;
		bool required = false;

		ExportOption() {}
		ExportOption(const PropertyInfo &in_info, const Variant &in_default, bool in_update_visibility = false, bool in_required = false) :
				option(in_info),
				default_value(in_default),
				update_visibility(in_update_visibility),
				required(in_required) {}
	};

	// Where one exported file sits in the run, which is all a writer needs besides its bytes.
	struct SaveFileInfo {
		// The name the file has inside the export.
		String path;
		// The project file it was made from. Differs from path for rewritten files.
		String source_path;
		// Position and total, for the progress bar.
		int file_index = 0;
		int file_count = 0;
		// The bytes are a delta against the same file in an earlier pack.
		bool delta = false;
	};

	// The writer of an export is three callbacks and a pointer to its state.
	using SaveFileFunction = Error (*)(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	// Only patches remove files.
	using RemoveFileFunction = Error (*)(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const String &in_path);
	// Shared libraries are copied next to the export and are not packed.
	using SaveSharedObjectFunction = Error (*)(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so);

	// One line of a pack directory, kept until every file has been written.
	struct SavedData {
		// Where the bytes start in the pack file. Zero in a sparse pack.
		uint64_t ofs = 0;
		// The size of the file, not of what encryption made of it.
		uint64_t size = 0;
		bool encrypted = false;
		// A patch entry that hides a file of an earlier pack.
		bool removal = false;
		bool delta = false;
		// Sum of the bytes as they were before encryption.
		Vector<uint8_t> md5;
		CharString path_utf8;

		// Readers search the directory by path.
		bool operator<(const SavedData &in_data_arg) const {
			return path_utf8 < in_data_arg.path_utf8;
		}
	};

	// What the pack writer callbacks share.
	struct PackData {
		// The pack being written. A sparse pack stores its files beside it.
		String path;
		// Sparse packs hash their file names with this. Empty leaves the names readable.
		String salt;
		Ref<FileAccess> f;
		Vector<SavedData> file_ofs;
		EditorProgress *ep = nullptr;
		// Collects the shared libraries for the caller, when it wants them.
		Vector<SharedObject> *so_files = nullptr;
		// Only the directory goes into the pack. Each file is written on its own.
		bool use_sparse_pck = false;
	};

	// The three parts of the pack format. The Android exporter writes its own packs with them.
	static bool _store_header(Ref<FileAccess> in_fd, bool in_enc, bool in_sparse_arg, uint64_t &out_file_base_ofs, uint64_t &out_dir_base_ofs, const String &in_salt);
	static Error _encrypt_and_store_data(Ref<FileAccess> in_fd, const Ref<EditorExportPreset> &in_preset, const String &in_path, const Vector<uint8_t> &in_data_arg, bool &out_encrypt);
	static bool _encrypt_and_store_directory(Ref<FileAccess> in_fd, PackData &in_pack_data, const Vector<uint8_t> &in_key, uint64_t in_seed, uint64_t in_file_base);

	// The name and look of the platform.
	virtual String get_name() const = 0;
	virtual String get_os_name() const = 0;
	virtual Ref<Texture2D> get_logo() const = 0;

	// Presets and their options.
	virtual Ref<EditorExportPreset> create_preset();
	Array get_current_presets() const;
	virtual void get_export_options(List<ExportOption> *out_options) const = 0;
	// True makes the export window ask for the options again.
	virtual bool should_update_export_options() { return false; }
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const { return true; }
	// Text shown under an option that needs the user's attention.
	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const { return String(); }

	// Feature tags, which select platform specific settings and files.
	virtual void get_platform_features(List<String> *out_features) const = 0;
	virtual void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const = 0;
	virtual void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) {}

	// Messages collected while exporting.
	virtual void clear_messages();
	virtual void add_message(ExportMessageType in_type_arg, const String &in_category, const String &in_message);
	virtual int get_message_count() const;
	virtual ExportMessage get_message(int in_index) const;
	virtual ExportMessageType get_worst_message_type() const;
	// Scripts cannot hold the struct, so they read one field at a time.
	virtual ExportMessageType _get_message_type(int in_index) const;
	virtual String _get_message_category(int in_index) const;
	virtual String _get_message_text(int in_index) const;
	// Writes the result of an export to the log. True when the user should read it.
	virtual bool fill_log_messages(RichTextLabel *in_log, Error in_err);

	// Checks made before an export starts.
	virtual bool can_export(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const = 0;
	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const = 0;

	// What the export window and the command line can ask for.
	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const = 0;
	virtual bool is_executable(const String &in_path) const { return false; }
	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) = 0;
	virtual Error export_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0);
	virtual Error export_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0);
	// A patch holds only what differs from the packs it is built on.
	virtual Error export_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches = Vector<String>(), BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0);
	virtual Error export_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches = Vector<String>(), BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0);

	// Feeds every exported file to the writer.
	Error export_project_files(const Ref<EditorExportPreset> &in_preset, bool in_debug, SaveFileFunction in_save_func, RemoveFileFunction in_remove_func, void *in_udata, SaveSharedObjectFunction in_so_func = nullptr);
	Error _export_project_files(const Ref<EditorExportPreset> &in_preset, bool in_debug, const Callable &in_save_func, const Callable &in_so_func);

	// Pack writers. A null save function means the normal one.
	Error save_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files = nullptr, SaveFileFunction in_save_func = nullptr, RemoveFileFunction in_remove_func = nullptr, bool in_embed = false, int64_t *out_embedded_start = nullptr, int64_t *out_embedded_size = nullptr);
	Error save_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files = nullptr, bool in_embed = false, int64_t *out_embedded_start = nullptr, int64_t *out_embedded_size = nullptr);
	Dictionary _save_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, bool in_embed = false);
	Dictionary _save_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path);

	// Zip writers.
	Error save_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files = nullptr, SaveFileFunction in_save_func = nullptr);
	Error save_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files = nullptr);
	Dictionary _save_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path);
	Dictionary _save_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path);
	virtual void zip_folder_recursive(zipFile &in_zip, const String &in_root_path, const String &in_folder, const String &in_pkg_name);

	// The files every export carries whatever the preset selects.
	static Vector<String> get_forced_export_files(const Ref<EditorExportPreset> &in_preset);
	// The files the engine generates for the export, keyed by their path.
	Dictionary get_internal_export_files(const Ref<EditorExportPreset> &in_preset, bool in_debug);

	static String simplify_path(const String &in_path);
	static Variant get_project_setting(const Ref<EditorExportPreset> &in_preset, const StringName &in_name_arg);

	// Devices offered by the run button.
	virtual int get_options_count() const { return 0; }
	virtual String get_options_tooltip() const { return ""; }
	virtual Ref<Texture2D> get_option_icon(int in_index) const;
	virtual String get_option_label(int in_device_arg) const { return ""; }
	virtual String get_option_tooltip(int in_device_arg) const { return ""; }
	virtual bool is_option_runnable(int in_index) const { return true; }
	virtual String get_device_architecture(int in_device_arg) const { return ""; }
	// Asks for a new device list. True when it changed.
	virtual bool poll_export() { return false; }

	// Running the export.
	virtual Error run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) { return OK; }
	virtual Ref<Texture2D> get_run_icon() const { return get_logo(); }
	virtual String get_debug_protocol() const { return "tcp://"; }
	virtual void cleanup() {}

	virtual HashMap<String, Variant> get_custom_project_settings(const Ref<EditorExportPreset> &in_preset) const { return HashMap<String, Variant>(); }
	virtual void initialize() {}

protected:
	static void register_members();

	// Tells the export plugins that an export starts, and on destruction that it ended.
	struct ExportNotifier {
		bool enabled = true;

		ExportNotifier(EditorExportPlatform &in_platform, const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_enabled = true);
		~ExportNotifier();
	};

	HashSet<String> get_features(const Ref<EditorExportPreset> &in_preset, bool in_debug) const;

	// Export templates installed for this engine version.
	String find_export_template(const String &in_template_file_name, String *out_err = nullptr) const;
	bool exists_export_template(const String &in_template_file_name, String *out_err) const;
	Dictionary _find_export_template(const String &in_template_file_name) const;

	// The command line arguments that give a launched game these flags.
	Vector<String> gen_export_flags(BitField<EditorExportPlatform::DebugFlags> in_flags_arg);

	// Devices reached over SSH.
	Error ssh_run_on_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, String *out_out = nullptr, int in_port_fwd = -1) const;
	Error ssh_run_on_remote_no_wait(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, ProcessID *out_pid = nullptr, int in_port_fwd = -1) const;
	Error ssh_push_to_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_scp_args, const String &in_src_file, const String &in_dst_file) const;
	Error _ssh_run_on_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, Array out_output = Array(), int in_port_fwd = -1) const;
	ProcessID _ssh_run_on_remote_no_wait(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, int in_port_fwd = -1) const;

	// Mounts the packs a patch is built on, so their files can be read and compared.
	Error _load_patches(const Ref<EditorExportPreset> &in_preset, const Vector<String> &in_patches);
	void _unload_patches();
	Error _extract_android_assets(const String &in_bundle_path, String &out_pck_path, String &out_temp_dir);

	Ref<Image> _load_icon_or_splash_image(const String &in_path, Error *out_error_arg) const;

private:
	// Rewrites resources and scenes through the export plugins.
	class Customizer;
	// The state of one export_project_files() call.
	class ProjectRun;

	Vector<ExportMessage> messages;
	// Folders that hold assets unpacked from Android bundles.
	Vector<String> patch_temp_dirs;
};

DECLARE_VARIANT_ENUM(EditorExportPlatform::ExportMessageType)
DECLARE_VARIANT_BITFIELD(EditorExportPlatform::DebugFlags);
