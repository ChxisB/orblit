/**************************************************************************/
/*  filesystem_dock_popup.cpp                                             */

#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/filesystem_dock_menu.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/plugins/editor_resource_conversion_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/ui_build_helpers.h"

namespace {

// Conversions are listed in a submenu once there is more than one target.
constexpr int CONVERSION_SUBMENU_THRESHOLD = 1;

// Options that plugins add for the create menu start here, so they cannot clash with the ones
// plugins add for the main menu.
constexpr int CREATE_PLUGIN_ID_OFFSET = 500;

PopupMenu *make_submenu(const Callable &in_on_pressed) {
	PopupMenu *submenu = heap_new(PopupMenu);
	submenu->connect(SCENE_NAME(id_pressed), in_on_pressed);
	return submenu;
}

} // namespace

void FileSystemDock::_add_icon_item(PopupMenu *in_popup, const char *in_icon, const String &in_text, int in_id) {
	in_popup->add_icon_item(get_editor_theme_icon(in_icon), in_text, in_id);
}

void FileSystemDock::_add_shortcut_item(PopupMenu *in_popup, const char *in_icon, const char *in_shortcut, int in_id) {
	in_popup->add_icon_shortcut(get_editor_theme_icon(in_icon), ED_GET_SHORTCUT(in_shortcut), in_id);
}

void FileSystemDock::_folder_color_index_pressed(int in_index, PopupMenu *in_menu) {
	const Variant chosen_color_name = in_menu->get_item_metadata(in_index);

	// The panel that has the focus tells which folders are meant.
	Vector<String> selected;
	if (files->has_focus()) {
		for (const int item : files->get_selected_items()) {
			selected.push_back(files->get_item_metadata(item));
		}
	} else {
		for (TreeItem *row = tree->get_next_selected(tree->get_root()); row; row = tree->get_next_selected(row)) {
			selected.push_back(row->get_metadata(0));
		}
	}

	for (const String &path : selected) {
		if (chosen_color_name) {
			assigned_folder_colors[path] = chosen_color_name;
		} else {
			assigned_folder_colors.erase(path);
		}
	}

	_update_folder_colors_setting();
	update_all();
	emit_signal(CACHED_NAME("folder_color_changed"));
}

void FileSystemDock::_add_open_items(PopupMenu *in_popup, const Vector<String> &in_files, bool in_all_scenes) {
	const bool single_file = in_files.size() == 1;
	if (in_all_scenes) {
		if (single_file) {
			_add_icon_item(in_popup, "Load", TTRC("Open Scene"), FILE_MENU_OPEN);
			_add_icon_item(in_popup, "Play", TTRC("Play Scene"), FILE_MENU_RUN_SCENE);
			_add_icon_item(in_popup, "CreateNewSceneFrom", TTRC("New Inherited Scene"), FILE_MENU_INHERIT);
			if (main_scene_path != in_files[0]) {
				_add_icon_item(in_popup, "PlayScene", TTRC("Set as Main Scene"), FILE_MENU_MAIN_SCENE);
			}
		} else {
			_add_icon_item(in_popup, "Load", TTRC("Open Scenes"), FILE_MENU_OPEN);
		}
		_add_icon_item(in_popup, "Instance", TTRC("Instantiate"), FILE_MENU_INSTANTIATE);
		in_popup->add_separator();
	} else if (single_file) {
		_add_icon_item(in_popup, "Load", TTRC("Open"), FILE_MENU_OPEN);
		if (_is_editor_script(in_files[0])) {
			_add_icon_item(in_popup, "MainPlay", TTRC("Run"), FILE_MENU_RUN_SCRIPT);
		}
		in_popup->add_separator();
	}

	if (single_file) {
		in_popup->add_item(TTRC("Edit Dependencies..."), FILE_MENU_DEPENDENCIES);
		in_popup->add_item(TTRC("View Owners..."), FILE_MENU_OWNERS);
		in_popup->add_separator();
	}
}

bool FileSystemDock::_is_editor_script(const String &in_path) {
	if (!ClassRegistry::is_parent_class(EditorFileSystem::get_singleton()->get_file_type(in_path), "Script")) {
		return false;
	}
	const Ref<Script> script = ResourceLoader::load(in_path);
	return script.is_valid() && ClassRegistry::is_parent_class(script->get_instance_base_type(), "EditorScript");
}

void FileSystemDock::_add_create_submenu(PopupMenu *in_popup, const String &in_path) {
	PopupMenu *create_menu = make_submenu(member_callable(this, &FileSystemDock::_generic_rmb_option_selected));
	_add_create_options(create_menu, in_path.get_base_dir());

	in_popup->add_submenu_entity_item(TTRC("Create New"), create_menu, FILE_MENU_NEW);
	in_popup->set_item_icon(-1, get_editor_theme_icon(CACHED_NAME("Add")));
	in_popup->add_separator();
}

void FileSystemDock::_add_folder_items(PopupMenu *in_popup, int in_folder_count, bool in_can_recolor, bool in_show_expand_options) {
	if (in_show_expand_options) {
		_add_icon_item(in_popup, "Load", TTRC("Expand Folder"), FILE_MENU_OPEN);
		if (in_folder_count == 1) {
			_add_icon_item(in_popup, "GuiTreeArrowDown", TTRC("Expand Hierarchy"), FILE_MENU_EXPAND_ALL);
			_add_icon_item(in_popup, "GuiTreeArrowRight", TTRC("Collapse Hierarchy"), FILE_MENU_COLLAPSE_ALL);
		}
		in_popup->add_separator();
	}
	if (!in_can_recolor) {
		return;
	}

	PopupMenu *colors_menu = heap_new(PopupMenu);
	connect_signal_links(colors_menu, { { SCENE_NAME(id_pressed), member_callable(this, &FileSystemDock::_folder_color_index_pressed).bind(colors_menu) } });
	in_popup->add_submenu_entity_item(TTRC("Set Folder Color..."), colors_menu);
	in_popup->set_item_icon(-1, get_editor_theme_icon(CACHED_NAME("Paint")));

	_add_icon_item(colors_menu, "Folder", TTRC("Default (Reset)"), -1);
	colors_menu->set_item_icon_modulate(0, get_theme_color(CACHED_NAME("folder_icon_color"), CACHED_NAME("FileDialog")));
	colors_menu->add_separator();
	for (const KeyValue<String, Color> &entry : folder_colors) {
		_add_icon_item(colors_menu, "Folder", entry.key.capitalize(), -1);
		colors_menu->set_item_icon_modulate(-1, editor_is_dark_icon_and_font ? entry.value : entry.value * 2);
		colors_menu->set_item_metadata(-1, entry.key);
	}
}

void FileSystemDock::_add_single_path_items(PopupMenu *in_popup, const String &in_path, bool in_can_change) {
	_add_shortcut_item(in_popup, "ActionCopy", "filesystem_dock/copy_path", FILE_MENU_COPY_PATH);
	in_popup->add_shortcut(ED_GET_SHORTCUT("filesystem_dock/copy_absolute_path"), FILE_MENU_COPY_ABSOLUTE_PATH);
	if (ResourceLoader::get_resource_uid(in_path) != ResourceUID::INVALID_ID) {
		_add_shortcut_item(in_popup, "Instance", "filesystem_dock/copy_uid", FILE_MENU_COPY_UID);
	}
	if (in_can_change) {
		_add_shortcut_item(in_popup, "Rename", "filesystem_dock/rename", FILE_MENU_RENAME);
		_add_shortcut_item(in_popup, "Duplicate", "filesystem_dock/duplicate", FILE_MENU_DUPLICATE);
	}
}

void FileSystemDock::_add_conversion_items(PopupMenu *in_popup, const Vector<String> &in_paths) {
	cached_valid_conversion_targets = _get_valid_conversions_for_file_paths(in_paths);
	if (cached_valid_conversion_targets.is_empty()) {
		return;
	}
	in_popup->add_separator();

	PopupMenu *target_menu = in_popup;
	String label_format = "Convert to %s";
	if (cached_valid_conversion_targets.size() > CONVERSION_SUBMENU_THRESHOLD) {
		target_menu = make_submenu(member_callable(this, &FileSystemDock::_generic_rmb_option_selected));
		in_popup->add_submenu_entity_item(TTRC("Convert to..."), target_menu, FILE_MENU_NEW);
		label_format = "%s";
	}

	int relative_id = 0;
	for (const String &target : cached_valid_conversion_targets) {
		const Ref<Texture2D> icon = get_editor_theme_icon(has_theme_icon(target, CACHED_NAME("EditorIcons")) ? StringName(target) : StringName("Object"));
		target_menu->add_icon_item(icon, vformat(TTR(label_format), target), CONVERT_BASE_ID + relative_id++);
	}
}

bool FileSystemDock::_can_reimport(const Vector<String> &in_paths) {
	List<String> resource_extensions;
	ResourceFormatImporter::get_singleton()->get_recognized_extensions_for_type("Resource", &resource_extensions);
	HashSet<String> recognized;
	for (const String &extension : resource_extensions) {
		recognized.insert(extension);
	}
	return FileSystemDockMenu::share_one_recognized_extension(in_paths, recognized);
}

bool FileSystemDock::_is_selected_in_favorites() const {
	for (TreeItem *cursor = tree->get_selected(); cursor; cursor = cursor->get_parent()) {
		if (cursor == favorites_item) {
			return true;
		}
	}
	return false;
}

void FileSystemDock::_add_path_system_items(PopupMenu *in_popup, const String &in_path, bool in_has_separator) {
	// The Android and web editors cannot open the system file manager or an external program.
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
	if (!in_has_separator) {
		in_popup->add_separator();
	}
	const bool is_directory = in_path.ends_with("/");
	_add_shortcut_item(in_popup, "Terminal", "filesystem_dock/open_in_terminal", FILE_MENU_OPEN_IN_TERMINAL);
	in_popup->set_item_text(in_popup->get_item_index(FILE_MENU_OPEN_IN_TERMINAL), is_directory ? TTRC("Open in Terminal") : TTRC("Open Folder in Terminal"));
	if (!is_directory) {
		_add_shortcut_item(in_popup, "ExternalLink", "filesystem_dock/open_in_external_program", FILE_MENU_OPEN_EXTERNAL);
	}
	_add_shortcut_item(in_popup, "Filesystem", "filesystem_dock/show_in_explorer", FILE_MENU_SHOW_IN_EXPLORER);
	const OS::PlatformString manager_text = is_directory ? OS::PLATFORM_STRING_FILE_MANAGER_OPEN : OS::PLATFORM_STRING_FILE_MANAGER_SHOW;
	in_popup->set_item_text(in_popup->get_item_index(FILE_MENU_SHOW_IN_EXPLORER), OS::get_singleton()->get_platform_string(manager_text));
#endif
#ifdef WEB_ENABLED
	_add_shortcut_item(in_popup, "Download", "filesystem_dock/download_source", FILE_MENU_DOWNLOAD);
	in_popup->set_item_text(in_popup->get_item_index(FILE_MENU_DOWNLOAD), in_path.ends_with("/") ? TTRC("Download Folder as ZIP") : TTRC("Download File"));
#endif
}

void FileSystemDock::_add_system_items(PopupMenu *in_popup, const Vector<String> &in_paths, bool in_all_files, const Vector<String> &in_favorites) {
	if (in_paths.size() == 1) {
		const String &path = in_paths[0];
		bool has_separator = false;
		if (in_favorites.has(path) && _is_selected_in_favorites()) {
			in_popup->add_separator();
			_add_icon_item(in_popup, "ShowInFileSystem", TTRC("Show in FileSystem"), FILE_MENU_SHOW_IN_FILESYSTEM);
			has_separator = true;
		}
		_add_path_system_items(in_popup, path, has_separator);
		// The folder that the next action works on is the one of the menu.
		current_path = path;
	} else if (in_paths.is_empty()) {
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
		in_popup->add_separator();
		_add_shortcut_item(in_popup, "Terminal", "filesystem_dock/open_in_terminal", FILE_MENU_OPEN_IN_TERMINAL);
		_add_shortcut_item(in_popup, "Filesystem", "filesystem_dock/show_in_explorer", FILE_MENU_SHOW_IN_EXPLORER);
#endif
	}

#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
	if (in_all_files && in_paths.size() > 1) {
		in_popup->add_separator();
		_add_shortcut_item(in_popup, "ExternalLink", "filesystem_dock/open_in_external_program", FILE_MENU_OPEN_EXTERNAL);
	}
#endif
}

void FileSystemDock::_file_and_folders_fill_popup(PopupMenu *in_popup, const Vector<String> &in_paths, bool in_display_path_dependent_options, bool in_show_expand_options) {
	const Vector<String> favorites_list = EditorSettings::get_singleton()->get_favorites();
	const FileSystemDockMenu::SelectionTraits traits = FileSystemDockMenu::describe_selection(in_paths, favorites_list, [](const String &in_path) {
		return EditorFileSystem::get_singleton()->get_file_type(in_path) == "Prefab";
	});

	if (traits.all_files) {
		_add_open_items(in_popup, in_paths, traits.all_scenes);
	}

	if (traits.none) {
		_add_create_options(in_popup, String());
	} else if (traits.single && in_display_path_dependent_options) {
		_add_create_submenu(in_popup, in_paths[0]);
	}

	if (traits.all_folders) {
		_add_folder_items(in_popup, in_paths.size(), traits.root_unselected, in_show_expand_options);
	}
	if (traits.single) {
		_add_single_path_items(in_popup, in_paths[0], traits.root_unselected);
	}
	if (traits.root_unselected) {
		_add_icon_item(in_popup, "MoveUp", TTRC("Move/Duplicate To..."), FILE_MENU_MOVE);
		_add_shortcut_item(in_popup, "Remove", "filesystem_dock/delete", FILE_MENU_REMOVE);
	}
	// A separator is only needed when options were added since the last one.
	if (traits.single || traits.root_unselected) {
		in_popup->add_separator();
	}

	if (!traits.none) {
		if (!traits.all_favorites) {
			_add_icon_item(in_popup, "Favorites", TTRC("Add to Favorites"), FILE_MENU_ADD_FAVORITE);
		}
		if (!traits.all_not_favorites) {
			_add_icon_item(in_popup, "Unfavorite", TTRC("Remove from Favorites"), FILE_MENU_REMOVE_FAVORITE);
		}
		if (traits.root_unselected) {
			_add_conversion_items(in_popup, in_paths);
		}
		if (_can_reimport(in_paths)) {
			_add_icon_item(in_popup, "Load", TTRC("Reimport"), FILE_MENU_REIMPORT);
		}
	}

	_add_system_items(in_popup, in_paths, traits.all_files, favorites_list);

	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	if (plugins->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM)) {
		plugins->add_options_from_plugins(in_popup, EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM, FileSystemDock::_get_context_data(in_paths));
	}
}

void FileSystemDock::_add_create_options(PopupMenu *in_popup, const String &in_base_folder, const String &in_plugin_folder) {
	struct CreateOption {
		const char *icon;
		const char *label_with_prefix;
		const char *label;
		FileMenu id;
		const char *shortcut;
	};
	const bool prefix_new = in_base_folder.is_empty();
	const CreateOption options[] = {
		{ "Folder", TTRC("New Folder..."), TTRC("Folder..."), FILE_MENU_NEW_FOLDER, "filesystem_dock/new_folder" },
		{ "Prefab", TTRC("New Scene..."), TTRC("Scene..."), FILE_MENU_NEW_SCENE, "filesystem_dock/new_scene" },
		{ "Script", TTRC("New Script..."), TTRC("Script..."), FILE_MENU_NEW_SCRIPT, "filesystem_dock/new_script" },
		{ "Object", TTRC("New Resource..."), TTRC("Resource..."), FILE_MENU_NEW_RESOURCE, "filesystem_dock/new_resource" },
		{ "TextFile", TTRC("New TextFile..."), TTRC("TextFile..."), FILE_MENU_NEW_TEXTFILE, "filesystem_dock/new_textfile" },
	};
	for (const CreateOption &option : options) {
		_add_icon_item(in_popup, option.icon, prefix_new ? option.label_with_prefix : option.label, option.id);
		in_popup->set_item_shortcut(-1, ED_GET_SHORTCUT(option.shortcut));
	}

	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	if (plugins->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM_CREATE)) {
		const String base_directory = prefix_new ? in_plugin_folder : in_base_folder;
		plugins->add_options_from_plugins(in_popup, EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM_CREATE, FileSystemDock::_get_context_data_for_create(base_directory, prefix_new), CREATE_PLUGIN_ID_OFFSET);
	}
}

namespace {

[[nodiscard]] HashSet<String> conversion_targets_of(const String &in_path) {
	const Vector<Ref<EditorResourceConversionPlugin>> conversions = EditorNode::get_singleton()->find_resource_conversion_plugin_for_type_name(EditorFileSystem::get_singleton()->get_file_type(in_path));
	HashSet<String> targets;
	for (const Ref<EditorResourceConversionPlugin> &conversion : conversions) {
		targets.insert(conversion->converts_to());
	}
	return targets;
}

} // namespace

HashSet<String> FileSystemDock::_get_valid_conversions_for_file_paths(const Vector<String> &in_paths) {
	HashSet<String> common_targets;
	for (const String &path : in_paths) {
		if (path.is_empty() || path == "res://" || !FileAccess::exists(path) || FileAccess::exists(path + ".import")) {
			return HashSet<String>();
		}
		const HashSet<String> targets = conversion_targets_of(path);
		// A resource that converts to nothing rules out the whole selection.
		if (targets.is_empty()) {
			return HashSet<String>();
		}
		if (common_targets.is_empty()) {
			common_targets = targets;
		} else {
			common_targets = FileSystemDockMove::intersect_targets(common_targets, targets);
		}
		if (common_targets.is_empty()) {
			break;
		}
	}
	return common_targets;
}
