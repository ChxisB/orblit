/**************************************************************************/
/*  export_template_manager.cpp                                           */

#include "export_template_manager.h"

#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/export_template_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "scene/resources/texture.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"

// Removing templates

String ExportTemplateManager::_get_selected_version() const {
	return version_list->get_item_text(version_list->get_current());
}

void ExportTemplateManager::_confirm_removal(TreeItem *in_item, const String &in_text) {
	item_to_delete = in_item;
	confirm_delete->set_text(in_text);
	confirm_delete->popup_centered();
}

void ExportTemplateManager::_delete_all() {
	_confirm_removal(installed_templates_tree->get_root(), TTRC("Remove all installed template files? (Cannot be undone.)\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
}

void ExportTemplateManager::_delete_confirmed() {
	_delete_file(item_to_delete);
	item_to_delete = nullptr;

	// Removing every file of an old version takes the version off the list.
	if (_get_selected_version() != ORBLIT_VERSION_FULL_CONFIG) {
		_update_version_list();
	}
	_update_template_tree();
}

void ExportTemplateManager::_delete_file(const TreeItem *in_item) {
	if (!_item_is_file(in_item)) {
		for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
			_delete_file(child);
		}
		return;
	}

	const String full_path = _get_template_folder_path(_get_selected_version()).path_join(in_item->get_text(0));
	if (FileAccess::exists(full_path)) {
		OS::get_singleton()->move_to_trash(full_path);
	}
	file_metadata.erase(in_item->get_text(0));
}

// The install button and the tree buttons

void ExportTemplateManager::_update_install_button() {
	if (is_downloading()) {
		install_button->set_disabled(true);
		install_button->set_tooltip_text(String());
		install_button->set_text(TTRC("Downloading templates..."));
		return;
	}

	// With no file checked the button installs everything.
	TreeItem *checked = available_templates_tree->get_root();
	while (checked && !checked->is_checked(0)) {
		checked = checked->get_next_in_tree();
	}
	download_all_enabled = checked == nullptr;
	install_button->set_text(download_all_enabled ? TTRC("Install All Templates") : TTRC("Install Selected Templates"));

	// A disabled button says why in its tooltip.
	const bool can_install = _can_download_templates();
	const char *reason = nullptr;
	if (!_is_online()) {
		reason = TTRC("Download not available in offline mode.");
	} else if (mirrors_empty) {
		reason = TTRC("No mirrors available for download.");
	} else {
		reason = TTRC("Downloads are only available for the current Orblit version.");
	}
	install_button->set_disabled(!can_install);
	install_button->set_tooltip_text(can_install ? String() : String(reason));
}

bool ExportTemplateManager::_can_download_templates() {
	return !mirrors_empty && _is_online() && _get_selected_version() == ORBLIT_VERSION_FULL_CONFIG;
}

void ExportTemplateManager::_version_selected() {
	// A new version starts without the state of the old one.
	file_metadata.clear();
	_update_template_tree();
	// The install button reads the new tree, so it follows the tree.
	_update_install_button();
}

void ExportTemplateManager::_tree_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	switch ((ButtonID)in_id_arg) {
		case ButtonID::DOWNLOAD: {
			_install_templates(in_item);
		} break;

		case ButtonID::REPAIR: {
			in_item->set_collapsed(false);
			_install_templates(in_item);
		} break;

		case ButtonID::REMOVE: {
			_confirm_removal(in_item, TTRC("Remove the selected template files? (Cannot be undone.)\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
		} break;

		case ButtonID::CANCEL: {
			_cancel_tree_item(in_item);
		} break;

		case ButtonID::FAIL: {
			EditorNode::get_singleton()->show_warning(_get_file_metadata(in_item)->fail_reason + ".", TTR("Download Failed"));
		} break;

		case ButtonID::NONE: {
		} break;
	}
}

void ExportTemplateManager::_cancel_tree_item(TreeItem *in_item) {
	if (!_item_is_file(in_item)) {
		// A template cancels the files that started.
		queued_templates.erase(in_item->get_text(0));
		for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
			if (_get_file_metadata(child)->download_status != DownloadStatus::NONE) {
				_cancel_item_download(child);
			}
		}
	} else {
		_cancel_item_download(in_item);
		TreeItem *template_item = in_item->get_parent();
		if (_is_template_download_finished(template_item)) {
			queued_templates.erase(template_item->get_text(0));
		}
	}

	// The queue moves on, so the freed downloader takes the next file.
	_process_download_queue();
	_update_template_tree();
}

void ExportTemplateManager::_open_template_directory() {
	OS::get_singleton()->shell_show_in_file_manager(_get_template_folder_path(_get_selected_version()), true);
}

void ExportTemplateManager::_tree_item_edited() {
	TreeItem *edited = available_templates_tree->get_edited();
	RETURN_IF_NULL(edited);

	edited->propagate_check(0, false);
	_update_install_button();
}

// Dialog

void ExportTemplateManager::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			EditorNode::get_bottom_panel()->get_progress_indicator()->connect("clicked", member_callable(this, &ExportTemplateManager::popup_manager));
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("interface/touchscreen")) {
				center_split->set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));
			}
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (template_data.is_empty()) {
				break;
			}
			// The names and groups were translated when the data was made, so they are made again.
			const PlatformID desktop[] = { PlatformID::WINDOWS, PlatformID::LINUX, PlatformID::MACOS };
			const PlatformID mobile[] = { PlatformID::ANDROID, PlatformID::IOS, PlatformID::VISIONOS };
			for (const PlatformID id : desktop) {
				platform_map[id].group = TTR("Desktop", "Platform Group");
			}
			platform_map[PlatformID::WEB].group = TTR("Web", "Platform Group");
			for (const PlatformID id : mobile) {
				platform_map[id].group = TTR("Mobile", "Platform Group");
			}
			platform_map[PlatformID::COMMON].name = TTR("Common");
			const std::pair<TemplateID, String> names[] = {
				{ TemplateID::WEB_EXTENSIONS, TTR("Web with Extensions") },
				{ TemplateID::WEB_NOTHREADS, TTR("Web Single-Threaded") },
				{ TemplateID::WEB_EXTENSIONS_NOTHREADS, TTR("Web with Extensions Single-Threaded") },
				{ TemplateID::ICU_DATA, TTR("ICU Data") },
			};
			for (const auto &entry : names) {
				template_data[entry.first].name = entry.second;
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_update_theme_cache();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			available_templates_tree->queue_redraw();
			installed_templates_tree->queue_redraw();

			Vector<float> started;
			for (const TreeItem *item : downloading_items) {
				started.push_back(_get_download_progress(item));
			}
			EditorNode::get_bottom_panel()->get_progress_indicator()->set_value(ExportTemplateRules::get_overall_progress(download_count, started));
		} break;
	}
}

void ExportTemplateManager::_update_theme_cache() {
	const StringName editor_type = EditorStringName(Editor);

	// The buttons of the dialog and the tree items share icons.
	struct ButtonIcon {
		Button *button;
		const char *icon;
	};
	const ButtonIcon button_icons[] = {
		{ open_folder_button, "Folder" },
		{ install_button, "AssetStore" },
		{ open_mirror, "ExternalLink" },
		{ delete_all_button, "Remove" },
		{ tpz_button, "FileBrowse" },
	};
	for (const ButtonIcon &entry : button_icons) {
		entry.button->set_button_icon(get_editor_theme_icon(entry.icon));
	}

	struct ItemIcon {
		Ref<Texture2D> *slot;
		const char *icon;
	};
	const ItemIcon item_icons[] = {
		{ &theme_cache.install_icon, "AssetStore" },
		{ &theme_cache.remove_icon, "Remove" },
		{ &theme_cache.repair_icon, "Tools" },
		{ &theme_cache.failure_icon, "NodeWarning" },
		{ &theme_cache.cancel_icon, "Close" },
	};
	for (const ItemIcon &entry : item_icons) {
		*entry.slot = get_editor_theme_icon(entry.icon);
	}
	for (int frame = 0; frame < 8; frame++) {
		theme_cache.progress_icons[frame] = get_editor_theme_icon("Progress" + itos(frame + 1));
	}

	offline_mode_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), editor_type));
	theme_cache.current_version_color = get_theme_color("accent_color", editor_type);
	theme_cache.incomplete_template_color = get_theme_color("warning_color", editor_type);
	theme_cache.missing_file_color = get_theme_color("error_color", editor_type);
	theme_cache.download_progress_color = Color(get_theme_color("success_color", editor_type), 0.5);
	theme_cache.download_failed_color = Color(theme_cache.missing_file_color, 0.5);
	theme_cache.icon_width = get_theme_constant("class_icon_size", editor_type);
}

void ExportTemplateManager::popup_manager() {
	const bool is_first_open = template_data.is_empty();
	if (is_first_open) {
		_initialize_template_data();
	}
	_update_online_mode();

	// While files download, the trees and the mirror list stay as they are.
	const bool can_refresh = !is_downloading();
	if (can_refresh) {
		_update_template_tree();
		_request_mirrors();
	}
	popup_centered_clamped(Vector2(640, 700) * EDSCALE);
}

bool ExportTemplateManager::is_downloading() const {
	return queued_files.size() > 0;
}

void ExportTemplateManager::stop_download() {
	// Only files that are still running or waiting are cancelled.
	LocalVector<TreeItem *> unfinished;
	for (TreeItem *item : downloading_items) {
		if (!_status_is_finished(_get_file_metadata(item)->download_status)) {
			unfinished.push_back(item);
		}
	}
	for (TreeItem *item : unfinished) {
		_cancel_item_download(item);
	}
}
