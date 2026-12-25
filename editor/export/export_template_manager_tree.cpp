/**************************************************************************/
/*  export_template_manager_tree.cpp                                      */

#include "core/config/engine.h"
#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "core/version.h"
#include "editor/editor_string_names.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/export_template_rules.h"
#include "scene/resources/texture.h"
#include "scene/ui/item_list.h"
#include "scene/ui/tree.h"
#include "systems/rendering/rendering_system.h"

HashMap<ExportTemplateManager::TemplateID, LocalVector<String>> ExportTemplateManager::_get_installed_files(const Ref<DirAccess> &in_directory) {
	// For every template, the files that are on disk.
	HashMap<TemplateID, LocalVector<String>> installed;
	for (const KeyValue<PlatformID, PlatformInfo> &platform : platform_map) {
		for (const TemplateID id : platform.value.templates) {
			for (const String &file : template_data[id].file_list) {
				if (in_directory->file_exists(file)) {
					installed[id].push_back(file);
				}
			}
		}
	}
	return installed;
}

void ExportTemplateManager::_update_template_tree() {
	downloading_items.clear();

	const String version = _get_selected_version();
	Ref<DirAccess> template_directory = DirAccess::open(_get_template_folder_path(version));
	RETURN_IF(template_directory.is_null());

	const HashMap<TemplateID, LocalVector<String>> installed = _get_installed_files(template_directory);
	const bool is_current_version = version == ORBLIT_VERSION_FULL_CONFIG;
	_fill_template_tree(available_templates_tree, installed, is_current_version);
	_fill_template_tree(installed_templates_tree, installed, is_current_version);
}

bool ExportTemplateManager::_is_platform_listed(const TreeFill &in_fill, const PlatformInfo &in_platform) const {
	// A template that waits in the download queue counts as not installed yet.
	bool all_installed = true;
	bool any_installed = false;
	for (const TemplateID id : in_platform.templates) {
		const bool is_installed = in_fill.installed_files->has(id) && !queued_templates.has(template_data[id].name);
		any_installed = any_installed || is_installed;
		all_installed = all_installed && is_installed;
	}
	// The available tree lists what is missing, and the installed tree what is there.
	return in_fill.is_installed_tree ? any_installed : !all_installed;
}

TreeItem *ExportTemplateManager::_get_group_parent(const TreeFill &in_fill, const PlatformInfo &in_platform, TreeItem *in_parent, String &io_group) {
	// Only the available templates are grouped.
	if (in_fill.is_installed_tree || in_platform.group == io_group) {
		return in_parent;
	}
	_apply_item_folding(in_parent);
	io_group = in_platform.group;

	if (io_group.is_empty()) {
		return in_fill.tree->get_root();
	}
	TreeItem *group_item = in_fill.tree->create_item();
	if (!is_downloading()) {
		_set_item_type(group_item, TreeItem::CELL_MODE_CHECK);
	}
	_setup_item_text(group_item, io_group);
	return group_item;
}

TreeItem *ExportTemplateManager::_add_platform_item(const TreeFill &in_fill, TreeItem *in_parent, const PlatformInfo &in_platform) {
	TreeItem *item = in_parent->create_child();
	if (in_fill.is_available_tree() && !is_downloading()) {
		_set_item_type(item, TreeItem::CELL_MODE_CHECK);
	}
	_setup_item_text(item, in_platform.name);
	item->set_icon(0, in_platform.icon);
	item->set_icon_max_width(0, theme_cache.icon_width);
	return item;
}

void ExportTemplateManager::_fill_template_tree(Tree *in_tree_arg, const HashMap<TemplateID, LocalVector<String>> &in_installed_template_files, bool in_is_current_version) {
	TreeFill fill;
	fill.tree = in_tree_arg;
	fill.is_installed_tree = in_tree_arg == installed_templates_tree;
	fill.is_current_version = in_is_current_version;
	fill.installed_files = &in_installed_template_files;

	// The expanded and checked state of the old items is remembered by path.
	if (in_tree_arg->get_root()) {
		_update_folding_cache(in_tree_arg->get_root());
		in_tree_arg->clear();
	}

	TreeItem *parent_item = in_tree_arg->create_item();
	_setup_item_text(parent_item, String());

	const Color disabled_color = get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor));
	if (fill.is_available_tree() && !in_is_current_version) {
		TreeItem *notice = parent_item->create_child();
		notice->set_text(0, TTR("Downloads are only available for the current Orblit version."));
		notice->set_custom_color(0, disabled_color);
		return;
	}

	String current_group;
	for (const KeyValue<PlatformID, PlatformInfo> &entry : platform_map) {
		if (!_is_platform_listed(fill, entry.value)) {
			continue;
		}
		parent_item = _get_group_parent(fill, entry.value, parent_item, current_group);
		TreeItem *platform_item = _add_platform_item(fill, parent_item, entry.value);

		for (const TemplateID id : entry.value.templates) {
			_add_template_item(fill, platform_item, entry.value, id);
		}
		_apply_item_folding(platform_item);
	}

	if (fill.is_installed_tree) {
		delete_all_button->set_disabled(in_tree_arg->get_root()->get_child_count() == 0);
	}
	if (in_tree_arg->get_root()->get_child_count() == 0) {
		TreeItem *placeholder = in_tree_arg->create_item();
		placeholder->set_text(0, fill.is_available_tree() ? TTR("All templates installed.") : TTR("No templates installed."));
		placeholder->set_custom_color(0, disabled_color);
	}
}

void ExportTemplateManager::_add_template_item(const TreeFill &in_fill, TreeItem *in_platform_item, const PlatformInfo &in_platform, TemplateID in_id) {
	const TemplateInfo &template_info = template_data[in_id];

	const bool is_installed = in_fill.installed_files->has(in_id);
	const bool is_queued = queued_templates.has(template_info.name);
	// A queued template is shown in the available tree only. Any other one is shown where its state fits.
	if (is_queued ? in_fill.is_installed_tree : is_installed == in_fill.is_available_tree()) {
		return;
	}

	static const LocalVector<String> no_files;
	const LocalVector<String> &installed_files = is_installed ? (*in_fill.installed_files)[in_id] : no_files;

	// A platform with one template of its own name shows the template on the platform line.
	const bool is_same_line = in_platform.templates.size() == 1 && template_info.name == in_platform.name;
	TreeItem *template_item = is_same_line ? in_platform_item : in_platform_item->create_child();

	if (in_fill.is_available_tree()) {
		_set_available_template_mode(template_item, is_queued);
	}
	_setup_item_text(template_item, template_info.name);
	template_item->set_tooltip_text(0, TTR(template_info.description));

	bool any_missing = false;
	bool any_failed = false;
	_add_file_items(in_fill, template_item, template_info, installed_files, any_missing, any_failed);
	_mark_incomplete_template(in_fill, template_item, any_failed, any_missing);

	if (in_fill.is_installed_tree) {
		template_item->add_button(0, theme_cache.remove_icon, (int)ButtonID::REMOVE);
		template_item->set_button_tooltip_text(0, -1, TTR("Remove this template."));
	}
	_apply_item_folding(template_item, true);
}

void ExportTemplateManager::_set_available_template_mode(TreeItem *in_template_item, bool in_queued) {
	// A queued template shows a progress bar that can be cancelled. Otherwise it can be checked, unless files download.
	if (in_queued) {
		_set_item_type(in_template_item, TreeItem::CELL_MODE_CUSTOM);
		in_template_item->add_button(0, theme_cache.cancel_icon, (int)ButtonID::CANCEL);
		in_template_item->set_button_tooltip_text(0, -1, TTR("Cancel downloading this template."));
	} else if (!is_downloading()) {
		_set_item_type(in_template_item, TreeItem::CELL_MODE_CHECK);
	}
}

void ExportTemplateManager::_add_file_download_state(TreeItem *in_file_item, FileMetadata *in_meta, const String &in_file) {
	// A file that is not in the queue and not running has no bar.
	const bool is_in_queue = in_meta->download_status != DownloadStatus::NONE || queued_files.has(in_file);
	if (!is_in_queue || _status_is_finished(in_meta->download_status)) {
		return;
	}
	_set_item_type(in_file_item, TreeItem::CELL_MODE_CUSTOM);

	in_file_item->add_button(0, theme_cache.cancel_icon, (int)ButtonID::CANCEL);
	in_file_item->set_button_tooltip_text(0, -1, TTRC("Cancel downloading this file."));
	downloading_items.push_back(in_file_item);

	if (in_meta->download_status == DownloadStatus::NONE) {
		in_meta->download_status = DownloadStatus::PENDING;
	}
}

void ExportTemplateManager::_add_file_install_state(const TreeFill &in_fill, TreeItem *in_file_item, FileMetadata *in_meta, bool in_is_installed, bool &out_any_missing) {
	if (in_is_installed) {
		in_file_item->add_button(0, theme_cache.remove_icon, (int)ButtonID::REMOVE);
		in_file_item->set_button_tooltip_text(0, -1, TTR("Remove this file."));
		return;
	}

	// A missing file of the current version can be downloaded again.
	in_file_item->set_custom_color(0, theme_cache.missing_file_color);
	if (in_fill.is_current_version && !is_downloading() && _can_download_templates()) {
		in_file_item->add_button(0, theme_cache.install_icon, (int)ButtonID::DOWNLOAD);
		in_file_item->set_button_tooltip_text(0, -1, TTR("Download this missing file."));
	}
	in_meta->is_missing = true;
	out_any_missing = true;
}

void ExportTemplateManager::_add_file_items(const TreeFill &in_fill, TreeItem *in_template_item, const TemplateInfo &in_template, const LocalVector<String> &in_installed_files, bool &out_any_missing, bool &out_any_failed) {
	for (const String &file : in_template.file_list) {
		FileMetadata *meta = _get_file_metadata(file);

		TreeItem *file_item = in_template_item->create_child();
		file_item->set_meta(FILE_META, true);

		if (meta->download_status == DownloadStatus::FAILED) {
			_add_fail_reason_button(file_item, file);
			out_any_failed = true;
		}

		// A file is shown as a check box while nothing downloads, and as a progress bar while it does.
		if (in_fill.is_available_tree() && !is_downloading()) {
			_set_item_type(file_item, TreeItem::CELL_MODE_CHECK);
		} else {
			_add_file_download_state(file_item, meta, file);
		}
		_setup_item_text(file_item, file);

		if (in_fill.is_installed_tree) {
			_add_file_install_state(in_fill, file_item, meta, in_installed_files.has(file), out_any_missing);
		}
	}
}

void ExportTemplateManager::_mark_incomplete_template(const TreeFill &in_fill, TreeItem *in_template_item, bool in_any_failed, bool in_any_missing) {
	if (!in_any_failed && !in_any_missing) {
		return;
	}
	in_template_item->set_custom_color(0, theme_cache.incomplete_template_color);
	if (in_any_failed) {
		in_template_item->add_button(0, theme_cache.failure_icon, (int)ButtonID::NONE);
		in_template_item->set_button_tooltip_text(0, -1, TTR("Some files have failed to download."));
	}

	// Missing files of the current version can be fetched again.
	if (in_any_missing && in_fill.is_current_version && !is_downloading() && _can_download_templates()) {
		in_template_item->add_button(0, theme_cache.repair_icon, (int)ButtonID::REPAIR);
		in_template_item->set_button_tooltip_text(0, -1, TTR("Download missing template files."));
	}
}

// Folding and check state

void ExportTemplateManager::_update_folding_cache(TreeItem *in_item) {
	const String path = _get_item_path(in_item);
	folding_cache[path] = in_item->is_collapsed();
	if (in_item->get_cell_mode(0) == TreeItem::CELL_MODE_CHECK) {
		checked_cache[path] = ExportTemplateRules::get_check_cache_value(in_item->is_indeterminate(0), in_item->is_checked(0));
	}
	for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
		_update_folding_cache(child);
	}
}

void ExportTemplateManager::_apply_item_folding(TreeItem *in_item, bool in_default) {
	// Without a remembered state the item is folded only when the caller asks for it.
	const bool *cached = folding_cache.getptr(_get_item_path(in_item));
	if (cached) {
		in_item->set_collapsed(*cached);
	} else if (in_default) {
		in_item->set_collapsed(true);
	}
}

void ExportTemplateManager::_set_item_type(TreeItem *in_item, int in_type_arg) {
	switch (in_type_arg) {
		case TreeItem::CELL_MODE_CHECK: {
			in_item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
			in_item->set_editable(0, true);
		} break;

		case TreeItem::CELL_MODE_CUSTOM: {
			in_item->set_cell_mode(0, TreeItem::CELL_MODE_CUSTOM);
			in_item->set_custom_draw_callback(0, member_callable(this, &ExportTemplateManager::_draw_item_progress));
		} break;
	}
}

void ExportTemplateManager::_setup_item_text(TreeItem *in_item, const String &in_text) {
	if (in_item == in_item->get_tree()->get_root()) {
		// The two trees keep their paths apart, so a folder name can be in both.
		in_item->set_meta(PATH_META, in_item->get_tree() == installed_templates_tree ? "installed/" : "available/");
		return;
	}

	in_item->set_text(0, in_text);
	const String path = in_item->get_parent()->get_meta(PATH_META).operator String() + in_text;
	in_item->set_meta(PATH_META, path);

	const int *remembered = checked_cache.getptr(path);
	if (in_item->get_cell_mode(0) != TreeItem::CELL_MODE_CHECK || !remembered) {
		return;
	}
	if (*remembered == 1) {
		in_item->set_indeterminate(0, true);
	} else {
		in_item->set_checked(0, *remembered == 2);
	}
}

String ExportTemplateManager::_get_item_path(TreeItem *in_item) const {
	return in_item->get_meta(PATH_META, String());
}

bool ExportTemplateManager::_item_is_file(const TreeItem *in_item) const {
	return in_item->get_meta(FILE_META, false).operator bool();
}

ExportTemplateManager::FileMetadata *ExportTemplateManager::_get_file_metadata(const String &in_text) const {
	FileMetadata *meta = file_metadata.getptr(in_text);
	if (likely(meta)) {
		return meta;
	}
	HashMap<String, FileMetadata>::Iterator inserted = file_metadata.insert(in_text, FileMetadata());
	return &inserted->value;
}

ExportTemplateManager::FileMetadata *ExportTemplateManager::_get_file_metadata(const TreeItem *in_item) const {
	return _get_file_metadata(in_item->get_text(0));
}

// Progress bars

float ExportTemplateManager::_get_download_progress(const TreeItem *in_item) const {
	const FileMetadata *meta = _get_file_metadata(in_item);
	const DownloadStatus status = meta->download_status;
	if (status == DownloadStatus::COMPLETED) {
		return 1.0;
	}
	if (status == DownloadStatus::FAILED) {
		return meta->progress_cache; // The failed bar stops where the download stopped.
	}
	if (status == DownloadStatus::IN_PROGRESS && meta->downloader) {
		return meta->downloader->get_download_progress();
	}
	return 0.0;
}

void ExportTemplateManager::_draw_item_progress(TreeItem *in_item, const Rect2 &in_rect_arg) {
	Tree *owning_tree = in_item->get_tree();
	const RID canvas_item = owning_tree->get_custom_drawing_canvas_item();
	RenderingSystem *rendering = RS::get_singleton();
	rendering->canvas_item_add_rect(canvas_item, in_rect_arg, Color(0, 0, 0, 0.5));

	// A bar that fills the given share of the cell.
	const auto draw_share = [&](float in_share, const Color &in_color) {
		rendering->canvas_item_add_rect(canvas_item, Rect2(in_rect_arg.position, Vector2(in_rect_arg.size.x * in_share, in_rect_arg.size.y)), in_color);
	};

	if (!_item_is_file(in_item)) {
		// A template shows the average of its files that are downloading.
		Vector<float> progress;
		bool has_fail = false;
		for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
			if (!downloading_items.has(child)) {
				continue;
			}
			progress.push_back(_get_download_progress(child));
			has_fail = has_fail || _get_file_metadata(child)->download_status == DownloadStatus::FAILED;
		}
		draw_share(ExportTemplateRules::get_average_progress(progress), has_fail ? theme_cache.download_failed_color : theme_cache.download_progress_color);
		return;
	}

	FileMetadata *meta = _get_file_metadata(in_item);
	switch (meta->download_status) {
		case DownloadStatus::NONE: {
		} break;

		case DownloadStatus::PENDING: {
			// A turning icon waits at the right end until a downloader is free.
			const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
			const Ref<Texture2D> spinner = theme_cache.progress_icons[frame / 4 % 8];
			const Vector2 spinner_position(in_rect_arg.get_end().x - spinner->get_width(), in_rect_arg.position.y + in_rect_arg.size.y * 0.5 - spinner->get_height() * 0.5);
			rendering->canvas_item_add_texture_rect(canvas_item, Rect2(spinner_position, spinner->get_size()), spinner->get_rid());
		} break;

		case DownloadStatus::IN_PROGRESS: {
			meta->progress_cache = _get_download_progress(in_item);
			draw_share(meta->progress_cache, theme_cache.download_progress_color);
		} break;

		case DownloadStatus::COMPLETED: {
			rendering->canvas_item_add_rect(canvas_item, in_rect_arg, theme_cache.download_progress_color);
		} break;

		case DownloadStatus::FAILED: {
			draw_share(_get_download_progress(in_item), theme_cache.download_failed_color);
		} break;
	}
}

void ExportTemplateManager::_add_fail_reason_button(TreeItem *in_item, const String &in_filename) {
	FileMetadata *meta = _get_file_metadata(in_filename.is_empty() ? in_item->get_text(0) : in_filename);
	in_item->add_button(0, theme_cache.failure_icon, (int)ButtonID::FAIL);
	in_item->set_button_tooltip_text(0, -1, vformat(TTR("Download failed.\nReason: %s."), meta->fail_reason));
}
