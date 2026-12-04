/**************************************************************************/
/*  export_template_manager.h                                             */

#pragma once

#include "scene/stage/http_request.h"
#include "scene/ui/dialogs.h"

class Button;
class EditorExportPreset;
class EditorFileDialog;
class ItemList;
class HBoxContainer;
class Label;
class OptionButton;
class Texture2D;
class Tree;
class TreeItem;
class VSplitContainer;

class TemplateDownloader : public HTTPRequest {
	ORBLIT_CLASS(TemplateDownloader, HTTPRequest);

	struct FileInfo {
		int offset = 0;
		int compressed_size = 0;
		int uncompressed_size = 0;
		int method = 0;
		PackedByteArray raw_record;
		String name;
	};

	enum class Step {
		WAITING,
		QUERYING,
		SCANNING,
		DOWNLOADING,
	};

	String url;
	String filename;
	String target_directory;
	String partial_download_path;

	Step current_step = Step::WAITING;
	int file_size = 0;
	FileInfo file_info;
	int64_t fragment_start_byte = 0;
	int64_t fragment_end_byte = 0;
	int64_t request_start_partial_size = 0;
	int retry_count = 0;
	bool range_restart_attempted = false;

	int _find_sequence_backwards(const PackedByteArray &in_source, const PackedByteArray &in_target) const;
	String _get_download_error(int in_result, int in_response_code) const;

	void _request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body);
	void _download_failed(const String &in_reason);
	bool _is_retryable_result(int in_result, int in_response_code) const;
	int64_t _get_fragment_download_size() const;
	int64_t _get_partial_download_size() const;
	void _clear_partial_download();
	Error _request_file_fragment();
	bool _retry_file_fragment(const String &in_reason);
	void _download_completed();

	static constexpr int MAX_DOWNLOAD_RETRIES = 3;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	Error download_template(const String &in_file_name, const String &in_source);
	void cancel_download();

	bool is_downloading() const { return current_step != Step::WAITING; }
	float get_download_progress() const;

	TemplateDownloader(const String &in_template_directory) :
			target_directory(in_template_directory) {}
};

// Downloads the template files of one export platform, one file at a time,
// from the first mirror the website lists for this version.
class PlatformTemplateDownload final : public Entity {
	ORBLIT_CLASS(PlatformTemplateDownload, Entity);

	HTTPRequest *mirror_request = nullptr;
	TemplateDownloader *downloader = nullptr;
	PackedStringArray files;
	int next_file = 0;
	String mirror_url;

	void _mirror_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body);
	void _download_next();
	void _file_downloaded();
	void _file_failed(const String &in_file, const String &in_reason);
	void _fail(const String &in_reason);

protected:
	static void register_members();

public:
	static String find_first_mirror(const PackedByteArray &in_mirror_list);

	void start(const PackedStringArray &in_files_arg);
	void cancel();
	bool is_downloading() const { return !files.is_empty(); }
	float get_progress() const;

	PlatformTemplateDownload();
};

class ExportTemplateManager : public AcceptDialog {
	ORBLIT_CLASS(ExportTemplateManager, AcceptDialog);

	const StringName PATH_META = "path";
	const StringName FILE_META = "file";

	enum class TemplateID {
		WINDOWS_X86_32,
		WINDOWS_X86_64,
		WINDOWS_ARM64,

		LINUX_X86_32,
		LINUX_X86_64,
		LINUX_ARM32,
		LINUX_ARM64,

		MACOS,

		WEB,
		WEB_EXTENSIONS,
		WEB_NOTHREADS,
		WEB_EXTENSIONS_NOTHREADS,

		ANDROID,

		IOS,
		VISIONOS,

		ICU_DATA,
	};

	enum class PlatformID {
		WINDOWS,
		LINUX,
		MACOS,
		WEB,
		ANDROID,
		IOS,
		VISIONOS,
		COMMON,
	};

	enum class DownloadStatus {
		NONE,
		PENDING,
		IN_PROGRESS,
		COMPLETED,
		FAILED,
	};

	enum class ButtonID {
		DOWNLOAD,
		REPAIR,
		REMOVE,
		CANCEL,
		FAIL,
		NONE,
	};

	struct PlatformInfo {
		String name;
		Ref<Texture2D> icon;
		HashSet<TemplateID> templates;
		String group;
	};

	struct TemplateInfo {
		String name;
		String description;
		PackedStringArray file_list;
	};

	struct FileMetadata {
		DownloadStatus download_status = DownloadStatus::NONE;
		TemplateDownloader *downloader = nullptr;
		String fail_reason;
		float progress_cache = 0.0;
		bool is_missing = false;
	};

	bool mirrors_empty = true;

	HashMap<PlatformID, PlatformInfo> platform_map;
	HashMap<TemplateID, TemplateInfo> template_data;

	HTTPRequest *mirrors_requester = nullptr;
	LocalVector<TemplateDownloader *> downloaders;

	bool download_all_enabled = true;
	HashSet<String> queued_templates;
	HashSet<String> queued_files;
	int download_count = 0;
	mutable HashMap<String, FileMetadata> file_metadata;
	LocalVector<TreeItem *> downloading_items;
	bool queue_update_pending = false;
	TreeItem *item_to_delete = nullptr;

	HashMap<String, int> checked_cache;
	HashMap<String, bool> folding_cache;

	VSplitContainer *center_split = nullptr;
	OptionButton *mirrors_list = nullptr;
	Button *open_mirror = nullptr;
	ItemList *version_list = nullptr;
	Tree *installed_templates_tree = nullptr;
	Tree *available_templates_tree = nullptr;
	Button *open_folder_button = nullptr;
	Button *install_button = nullptr;
	Button *delete_all_button = nullptr;
	Button *tpz_button = nullptr;
	HBoxContainer *offline_container = nullptr;
	Label *offline_mode_label = nullptr;
	ConfirmationDialog *confirm_delete = nullptr;
	EditorFileDialog *tpz_selection_dialog = nullptr;

	void _request_mirrors();
	void _mirrors_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body);
	void _set_empty_mirror_list();
	String _get_current_mirror_url() const;
	void _update_online_mode();
	bool _is_online() const;
	void _force_online_mode();
	void _open_mirror();
	void _delete_all();
	void _delete_confirmed();
	void _delete_file(const TreeItem *in_item);
	void _tpz_file_selected(const String &in_file);

	static HashMap<TemplateID, TemplateInfo> _make_template_data();
	void _initialize_template_data();
	void _update_version_list();
	void _update_template_tree();
	void _fill_template_tree(Tree *in_tree_arg, const HashMap<TemplateID, LocalVector<String>> &in_installed_template_files, bool in_is_current_version);
	void _update_install_button();
	bool _can_download_templates();

	void _update_folding_cache(TreeItem *in_item);

	String _get_template_folder_path(const String &in_version_arg) const;
	Ref<Texture2D> _get_platform_icon(const String &in_platform_name);

	void _version_selected();
	void _tree_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _tree_item_edited();
	void _install_templates(TreeItem *in_files_arg = nullptr);
	void _open_template_directory();

	void _queue_download_tree_item(TreeItem *in_item);
	void _process_download_queue();
	void _queue_process_download_queue();
	TemplateDownloader *_get_available_downloader(int *out_from_index);
	void _download_request_completed(const String &in_filename);
	void _download_request_failed(const String &in_filename, const String &in_reason);
	bool _is_template_download_finished(TreeItem *in_template);

	void _set_item_type(TreeItem *in_item, int in_type_arg);
	void _setup_item_text(TreeItem *in_item, const String &in_text);
	FileMetadata *_get_file_metadata(const String &in_text) const;
	FileMetadata *_get_file_metadata(const TreeItem *in_item) const;
	void _apply_item_folding(TreeItem *in_item, bool in_default = false);
	void _cancel_item_download(TreeItem *in_item);
	void _item_download_failed(TreeItem *in_item, const String &in_reason);
	void _add_fail_reason_button(TreeItem *in_item, const String &in_filename = String());

	String _get_item_path(TreeItem *in_item) const;
	bool _item_is_file(const TreeItem *in_item) const;
	bool _status_is_finished(DownloadStatus in_status) { return in_status == DownloadStatus::COMPLETED || in_status == DownloadStatus::FAILED; }
	float _get_download_progress(const TreeItem *in_item) const;
	void _draw_item_progress(TreeItem *in_item, const Rect2 &in_rect_arg);

	struct ThemeCache {
		Ref<Texture2D> install_icon;
		Ref<Texture2D> remove_icon;
		Ref<Texture2D> repair_icon;
		Ref<Texture2D> failure_icon;
		Ref<Texture2D> cancel_icon;
		Ref<Texture2D> progress_icons[8];

		Color current_version_color;
		Color incomplete_template_color;
		Color missing_file_color;
		Color download_progress_color;
		Color download_failed_color;

		int icon_width = 0;
	} theme_cache;

protected:
	void _notification(int in_what);

public:
	static String get_android_build_directory(const Ref<EditorExportPreset> &in_preset);
	static String get_android_source_zip(const Ref<EditorExportPreset> &in_preset);
	static String get_android_template_identifier(const Ref<EditorExportPreset> &in_preset);

	static bool is_android_template_installed(const Ref<EditorExportPreset> &in_preset);
	static bool is_android_build_version_valid(const Ref<EditorExportPreset> &in_preset);
	static bool can_install_android_template(const Ref<EditorExportPreset> &in_preset);
	static Error delete_android_build_directory(const Ref<EditorExportPreset> &in_preset);
	static Error install_android_template(const Ref<EditorExportPreset> &in_preset);
	static Error install_android_template_from_file(const String &in_file, const Ref<EditorExportPreset> &in_preset);

	/// Returns the template files an export platform needs, or none when the release archive has none for it.
	static PackedStringArray get_template_files(const String &in_platform_name, const String &in_architecture);

	void popup_manager();
	bool is_downloading() const;
	void stop_download();

	ExportTemplateManager();
};
