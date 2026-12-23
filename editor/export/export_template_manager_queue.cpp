/**************************************************************************/
/*  export_template_manager_queue.cpp                                     */

#include "core/error/error_list.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/export_template_rules.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "scene/ui/item_list.h"
#include "scene/ui/tree.h"

void ExportTemplateManager::_install_templates(TreeItem *in_files_arg) {
	_queue_download_tree_item(in_files_arg ? in_files_arg : available_templates_tree->get_root());
	download_count = queued_files.size();

	// The old state is dropped, and the tree is made again so that its files show bars.
	file_metadata.clear();
	_update_template_tree();
	// The first files start at once.
	_process_download_queue();
	// The button now says that downloads run.
	_update_install_button();

	_set_version_list_locked(true);
	_show_progress_indicator();
}

// The version cannot change while files download.
void ExportTemplateManager::_set_version_list_locked(bool in_locked) {
	for (int i = 0; i < version_list->get_item_count(); i++) {
		version_list->set_item_disabled(i, in_locked);
	}
}

void ExportTemplateManager::_show_progress_indicator() {
	ProgressIndicator *indicator = EditorNode::get_bottom_panel()->get_progress_indicator();
	indicator->set_value(0);
	indicator->set_tooltip_text(TTRC("Downloading export templates..."));
	indicator->show();
}

void ExportTemplateManager::_queue_download_tree_item(TreeItem *in_item) {
	if (!_item_is_file(in_item)) {
		for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
			_queue_download_tree_item(child);
		}
		return;
	}

	// A file in the installed tree is queued when it is missing. In the available tree it is queued
	// when it is checked, or when everything is to be installed.
	const bool in_installed_tree = in_item->get_tree() == installed_templates_tree;
	const bool wanted = in_installed_tree ? _get_file_metadata(in_item)->is_missing : (download_all_enabled || in_item->is_checked(0));
	if (!wanted) {
		return;
	}
	queued_files.insert(in_item->get_text(0));
	if (!in_installed_tree) {
		queued_templates.insert(in_item->get_parent()->get_text(0));
	}
}

void ExportTemplateManager::_process_download_queue() {
	queue_update_pending = false;

	// Start pending files while a downloader is free. Meanwhile find out whether all files are done.
	int search_from = 0;
	bool all_finished = true;
	for (TreeItem *item : downloading_items) {
		FileMetadata *meta = _get_file_metadata(item);
		all_finished = all_finished && _status_is_finished(meta->download_status);
		if (meta->download_status == DownloadStatus::PENDING) {
			TemplateDownloader *free_downloader = _get_available_downloader(&search_from);
			if (free_downloader == nullptr) {
				break;
			}
			search_from++;
			_start_file_download(item, meta, free_downloader);
		}
	}

	// The dialog needs a frame callback only while a download runs.
	set_internal_frame_enabled(!all_finished);
	if (!all_finished) {
		return;
	}

	queued_templates.clear();
	downloading_items.clear();
	_update_install_button();
	EditorNode::get_bottom_panel()->get_progress_indicator()->hide();
	_set_version_list_locked(false);
}

void ExportTemplateManager::_start_file_download(TreeItem *in_item, FileMetadata *in_meta, TemplateDownloader *in_downloader) {
	const Error err = in_downloader->download_template(in_item->get_text(0), _get_current_mirror_url());
	if (err != OK) {
		_item_download_failed(in_item, vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
		return;
	}
	in_meta->download_status = DownloadStatus::IN_PROGRESS;
	in_meta->downloader = in_downloader;
}

void ExportTemplateManager::_queue_process_download_queue() {
	if (queue_update_pending) {
		return;
	}
	queue_update_pending = true;
	member_callable(this, &ExportTemplateManager::_process_download_queue).call_deferred();
}

TemplateDownloader *ExportTemplateManager::_get_available_downloader(int *out_from_index) {
	for (int i = *out_from_index; i < (int)downloaders.size(); i++) {
		if (!downloaders[i]->is_downloading()) {
			*out_from_index = i;
			return downloaders[i];
		}
	}
	return nullptr;
}

TreeItem *ExportTemplateManager::_find_downloading_item(const String &in_filename) const {
	for (TreeItem *item : downloading_items) {
		if (item->get_text(0) == in_filename) {
			return item;
		}
	}
	return nullptr;
}

bool ExportTemplateManager::_finish_template_of(TreeItem *in_file_item) {
	TreeItem *template_item = in_file_item->get_parent();
	const bool is_finished = _is_template_download_finished(template_item);
	if (is_finished) {
		queued_templates.erase(template_item->get_text(0));
	}
	return is_finished;
}

void ExportTemplateManager::_download_request_completed(const String &in_filename) {
	queued_files.erase(in_filename);
	TreeItem *item = _find_downloading_item(in_filename);
	const bool found = item != nullptr;
	if (!found) {
		RETURN_IF(!found);
	}

	item->clear_buttons();
	FileMetadata *meta = _get_file_metadata(in_filename);
	meta->download_status = DownloadStatus::COMPLETED;
	meta->downloader = nullptr;
	meta->is_missing = false;

	_continue_downloads(_finish_template_of(item));
}

void ExportTemplateManager::_continue_downloads(bool in_template_finished) {
	// The freed downloader takes the next file. A finished template changes the trees.
	_queue_process_download_queue();
	if (in_template_finished) {
		_update_template_tree();
	}
}

void ExportTemplateManager::_download_request_failed(const String &in_filename, const String &in_reason) {
	queued_files.erase(in_filename);
	TreeItem *item = _find_downloading_item(in_filename);
	const bool found = item != nullptr;
	if (!found) {
		RETURN_IF(!found);
	}

	_get_file_metadata(in_filename)->downloader = nullptr;
	_item_download_failed(item, in_reason);

	_continue_downloads(_finish_template_of(item));
}

bool ExportTemplateManager::_is_template_download_finished(TreeItem *in_template) {
	for (TreeItem *child = in_template->get_first_child(); child; child = child->get_next()) {
		// A file that is not in the download list does not hold up the template.
		if (downloading_items.has(child) && !_status_is_finished(_get_file_metadata(child)->download_status)) {
			return false;
		}
	}
	return true;
}

void ExportTemplateManager::_cancel_item_download(TreeItem *in_item) {
	_item_download_failed(in_item, TTR("Canceled by the user"));
	queued_files.erase(in_item->get_text(0));

	// A file that is running tells its downloader to stop.
	FileMetadata *meta = _get_file_metadata(in_item);
	if (TemplateDownloader *running = meta->downloader) {
		meta->downloader = nullptr;
		running->cancel_download();
	}
}

void ExportTemplateManager::_item_download_failed(TreeItem *in_item, const String &in_reason) {
	FileMetadata *meta = _get_file_metadata(in_item);
	meta->fail_reason = in_reason;
	meta->download_status = DownloadStatus::FAILED;

	in_item->clear_buttons();
	_add_fail_reason_button(in_item);
}
