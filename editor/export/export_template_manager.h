/**************************************************************************/
/*  export_template_manager.h                                             */

#pragma once

#include "editor/export/export_template_downloader.h"
#include "scene/ui/dialogs.h"

class EditorExportPreset;
class EditorFileDialog;
class TemplateZipReader;
class DirAccess;
class Texture2D;

// The widgets the dialog keeps.
class Tree;
class TreeItem;
class ItemList;
class OptionButton;
class Label;
class VSplitContainer;
// The containers and buttons that only the builders and the members below use.
class HSplitContainer;
class VBoxContainer;
class HBoxContainer;
class Button;

// The dialog that lists the installed export templates and downloads or installs more of them.
// The widgets are built in export_template_manager_ui.cpp, the tree in export_template_manager_tree.cpp,
// the download queue in export_template_manager_queue.cpp, the template data in export_template_manager_data.cpp
// and the Android build files in export_template_manager_android.cpp.
class ExportTemplateManager : public AcceptDialog {
	ORBLIT_CLASS(ExportTemplateManager, AcceptDialog);

	const StringName PATH_META = "path"; // Meta of a tree item: its path in the tree.
	const StringName FILE_META = "file"; // Meta of a tree item that stands for a file.

	enum class TemplateID {
		WINDOWS_X86_32, // Each desktop template is one build per CPU.
		WINDOWS_X86_64, // This one also holds the Direct3D 12 libraries.
		WINDOWS_ARM64,

		LINUX_X86_32,
		LINUX_X86_64, // The two most used builds.
		LINUX_ARM32,
		LINUX_ARM64,

		MACOS,

		WEB,
		WEB_EXTENSIONS, // With NativeExtensions.
		WEB_NOTHREADS, // Without threads.
		WEB_EXTENSIONS_NOTHREADS, // Both extra features at once.

		ANDROID,

		IOS,
		VISIONOS,

		ICU_DATA,
	};

	// The platforms of the tree. The common one holds files that every platform can use.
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
		NONE, // Not asked for.
		PENDING, // Waits for a free downloader.
		IN_PROGRESS, // A downloader works on it.
		COMPLETED,
		FAILED, // Includes a download the user cancelled.
	};

	// The button ids of the tree items.
	enum class ButtonID {
		DOWNLOAD,
		REPAIR,
		REMOVE,
		CANCEL,
		FAIL,
		NONE,
	};

	// A platform of the tree: its templates, in the order the tree shows them.
	struct PlatformInfo {
		String name;
		String group; // The tree puts platforms of one group together. Empty for none.
		Ref<Texture2D> icon;
		HashSet<TemplateID> templates;
	};

	struct TemplateInfo {
		String name;
		String description;
		PackedStringArray file_list; // The files the release archive holds for it.
	};

	// What the dialog knows about one file, by file name.
	struct FileMetadata {
		DownloadStatus download_status = DownloadStatus::NONE;
		TemplateDownloader *downloader = nullptr; // Set while the file downloads.
		String fail_reason;
		float progress_cache = 0.0; // The last progress shown, kept for a failed download.
		bool is_missing = false; // Set by the tree when an installed template lacks the file.
	};

	// What one fill of a tree needs to know.
	struct TreeFill {
		Tree *tree = nullptr;
		bool is_installed_tree = false;
		bool is_current_version = false;
		const HashMap<TemplateID, LocalVector<String>> *installed_files = nullptr;

		bool is_available_tree() const { return !is_installed_tree; }
	};

	HashMap<TemplateID, TemplateInfo> template_data;
	HashMap<PlatformID, PlatformInfo> platform_map;

	bool mirrors_empty = true; // No mirror was found, so nothing can be downloaded.
	HTTPRequest *mirrors_requester = nullptr;
	LocalVector<TemplateDownloader *> downloaders; // Five of them, so five files load at once.

	bool download_all_enabled = true; // No file is checked, so the install button takes all of them.
	HashSet<String> queued_templates; // Names of the templates that have files in the queue.
	HashSet<String> queued_files; // Names of the files that are not done yet.
	int download_count = 0; // The files of the last install, for the overall progress.
	mutable HashMap<String, FileMetadata> file_metadata; // Filled on demand, so lookups can add.
	LocalVector<TreeItem *> downloading_items; // The file items that show a progress bar.
	bool queue_update_pending = false;
	TreeItem *item_to_delete = nullptr; // The item the confirmation dialog is about.

	HashMap<String, int> checked_cache; // By tree path: 0 off, 1 mixed, 2 on.
	HashMap<String, bool> folding_cache; // By tree path: true when folded.

	// The widgets of the dialog.
	OptionButton *mirrors_list = nullptr;
	Button *open_mirror = nullptr;
	Button *install_button = nullptr;
	Button *tpz_button = nullptr; // Installs from a TPZ file.
	EditorFileDialog *tpz_selection_dialog = nullptr;
	ItemList *version_list = nullptr;
	VSplitContainer *center_split = nullptr;
	Tree *available_templates_tree = nullptr;
	Tree *installed_templates_tree = nullptr;
	Button *open_folder_button = nullptr;
	Button *delete_all_button = nullptr;
	HBoxContainer *offline_container = nullptr; // Visible in offline mode, with the link that goes online.
	Label *offline_mode_label = nullptr;
	ConfirmationDialog *confirm_delete = nullptr; // Asks before files are removed.

	// Mirrors and the online state. They are in export_template_manager_network.cpp.
	void _request_mirrors();
	void _mirrors_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body);
	void _set_empty_mirror_list();
	void _update_online_mode();
	void _force_online_mode();
	void _open_mirror();
	String _get_current_mirror_url() const;
	bool _is_online() const;

	// Removing and installing from a file.
	String _get_selected_version() const;
	void _confirm_removal(TreeItem *in_item, const String &in_text);
	void _delete_all();
	void _delete_confirmed();
	void _delete_file(const TreeItem *in_item);
	void _tpz_file_selected(const String &in_file);
	bool _scan_template_zip(TemplateZipReader &in_zip, String &out_version, String &out_contents_dir, int &out_file_count);
	void _extract_template_zip(TemplateZipReader &in_zip, const String &in_template_path, const String &in_contents_dir, int in_file_count);

	// The data of the templates and the versions.
	static HashMap<TemplateID, TemplateInfo> _make_template_data();
	void _initialize_template_data();
	void _update_version_list();
	bool _is_template_folder(const String &in_folder) const;
	void _update_install_button();
	bool _can_download_templates();
	String _get_template_folder_path(const String &in_version_arg) const;
	Ref<Texture2D> _get_platform_icon(const String &in_platform_name);

	// The trees.
	void _update_template_tree();
	void _fill_template_tree(Tree *in_tree_arg, const HashMap<TemplateID, LocalVector<String>> &in_installed_template_files, bool in_is_current_version);
	bool _is_platform_listed(const TreeFill &in_fill, const PlatformInfo &in_platform) const;
	TreeItem *_get_group_parent(const TreeFill &in_fill, const PlatformInfo &in_platform, TreeItem *in_parent, String &io_group);
	TreeItem *_add_platform_item(const TreeFill &in_fill, TreeItem *in_parent, const PlatformInfo &in_platform);
	void _add_template_item(const TreeFill &in_fill, TreeItem *in_platform_item, const PlatformInfo &in_platform, TemplateID in_id);
	void _add_file_items(const TreeFill &in_fill, TreeItem *in_template_item, const TemplateInfo &in_template, const LocalVector<String> &in_installed_files, bool &out_any_missing, bool &out_any_failed);
	void _mark_incomplete_template(const TreeFill &in_fill, TreeItem *in_template_item, bool in_any_failed, bool in_any_missing);
	void _update_folding_cache(TreeItem *in_item);
	void _apply_item_folding(TreeItem *in_item, bool in_default = false);
	void _set_item_type(TreeItem *in_item, int in_type_arg);
	void _setup_item_text(TreeItem *in_item, const String &in_text);
	String _get_item_path(TreeItem *in_item) const;
	bool _item_is_file(const TreeItem *in_item) const;
	FileMetadata *_get_file_metadata(const String &in_text) const;
	FileMetadata *_get_file_metadata(const TreeItem *in_item) const;
	float _get_download_progress(const TreeItem *in_item) const;
	void _draw_item_progress(TreeItem *in_item, const Rect2 &in_rect_arg);
	void _version_selected();
	void _tree_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _tree_item_edited();
	void _cancel_tree_item(TreeItem *in_item);
	void _update_theme_cache();
	HashMap<TemplateID, LocalVector<String>> _get_installed_files(const Ref<DirAccess> &in_directory);
	void _set_available_template_mode(TreeItem *in_template_item, bool in_queued);
	void _add_file_download_state(TreeItem *in_file_item, FileMetadata *in_meta, const String &in_file);
	void _add_file_install_state(const TreeFill &in_fill, TreeItem *in_file_item, FileMetadata *in_meta, bool in_is_installed, bool &out_any_missing);

	// The download queue.
	void _set_version_list_locked(bool in_locked);
	void _continue_downloads(bool in_template_finished);
	void _show_progress_indicator();
	void _start_file_download(TreeItem *in_item, FileMetadata *in_meta, TemplateDownloader *in_downloader);
	void _install_templates(TreeItem *in_files_arg = nullptr);
	void _open_template_directory();
	void _queue_download_tree_item(TreeItem *in_item);
	void _process_download_queue();
	void _queue_process_download_queue();
	TemplateDownloader *_get_available_downloader(int *out_from_index);
	TreeItem *_find_downloading_item(const String &in_filename) const;
	bool _finish_template_of(TreeItem *in_file_item);
	void _download_request_completed(const String &in_filename);
	void _download_request_failed(const String &in_filename, const String &in_reason);
	bool _is_template_download_finished(TreeItem *in_template);
	bool _status_is_finished(DownloadStatus in_status) { return in_status == DownloadStatus::COMPLETED || in_status == DownloadStatus::FAILED; }
	void _cancel_item_download(TreeItem *in_item);
	void _item_download_failed(TreeItem *in_item, const String &in_reason);
	void _add_fail_reason_button(TreeItem *in_item, const String &in_filename = String());

	// Building the dialog.
	void _build_download_header(VBoxContainer *in_main);
	void _build_version_list(HSplitContainer *in_split);
	void _build_available_tree();
	void _build_installed_tree();
	void _build_offline_bar(VBoxContainer *in_main);
	void _build_downloaders();

	// The icons and colors of the tree, looked up again when the theme changes.
	struct ThemeCache {
		Ref<Texture2D> install_icon; // Download a missing file.
		Ref<Texture2D> remove_icon;
		Ref<Texture2D> repair_icon; // Download all missing files of a template.
		Ref<Texture2D> failure_icon;
		Ref<Texture2D> cancel_icon;
		Ref<Texture2D> progress_icons[8]; // The turning icon of a file that waits.

		Color current_version_color; // The version of this editor in the version list.
		Color incomplete_template_color; // A template with a missing or failed file.
		Color missing_file_color;
		Color download_progress_color;
		Color download_failed_color;

		int icon_width = 0; // The size of the platform icons.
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

	bool is_downloading() const;
	void stop_download();
	// Opens the dialog. The data of the templates is made at the first call.
	void popup_manager();

	ExportTemplateManager();
};
