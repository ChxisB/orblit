/**************************************************************************/
/*  editor_node_tools.cpp                                                 */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/image.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/export/project_export.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/project_upgrade/project_upgrade_tool.h"
#include "editor/run/editor_run.h"
#include "editor/settings/editor_build_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "scene/resources/spatial/mesh_library.h"
#include "scene/stage/stage.h"
#include "scene/ui/popup_menu.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Calls the callable that a plugin stored in the metadata of a menu entry. A submenu has nothing to call.
void run_menu_callback(PopupMenu *in_menu, int in_index, const char *in_menu_name) {
	if (in_menu->get_item_submenu_entity(in_index)) {
		return;
	}
	const Callable callback = in_menu->get_item_metadata(in_index);
	Callable::CallError call_error;
	Variant result;
	callback.callp(nullptr, 0, result, call_error);
	if (call_error.error != Callable::CallError::CALL_OK) {
		PRINT_ERROR(vformat("Error calling function from %s menu: ", in_menu_name) + Variant::get_callable_error_text(callback, nullptr, 0, call_error));
	}
}

void open_screenshot_if_wanted(const String &in_path) {
	if (GET_EDITOR_SETTING("interface/editor/behavior/automatically_open_screenshots")) {
		OS::get_singleton()->shell_show_in_file_manager(ProjectSettings::get_singleton()->globalize_path(in_path), true);
	}
}

} //namespace

Ref<Image> EditorNode::_capture_editor_image() {
	Viewport *viewport = get_viewport();
	RETURN_VALUE_IF_NULL_MSG(viewport, Ref<Image>(), "Cannot get a viewport from the EditorNode.");
	const Ref<ViewportTexture> texture = viewport->get_texture();
	RETURN_VALUE_IF_MSG(texture.is_null(), Ref<Image>(), "Cannot get a viewport texture from the editor main screen.");
	const Ref<Image> image = texture->get_image();
	RETURN_VALUE_IF_MSG(image.is_null(), Ref<Image>(), "Cannot get an image from a viewport texture of the editor main screen.");
#ifdef RD_ENABLED
	// An HDR viewport holds linear colors, and a PNG expects sRGB.
	if (RenderingDevice::get_singleton() && RenderingSystem::get_singleton()->viewport_is_using_hdr_2d(viewport->get_viewport_rid())) {
		image->linear_to_srgb();
	}
#endif
	return image;
}

void EditorNode::_request_screenshot() {
	_screenshot();
}

void EditorNode::_screenshot(bool in_use_utc) {
	const String timestamp = Time::get_singleton()->get_datetime_string_from_system(in_use_utc).remove_char(':');
	const String path = "user://editor_screenshot_" + timestamp + ".png";
	// A game running inside the editor draws on its own, so it hands its picture over through the callback.
	if (!EditorRun::request_screenshot(member_callable(this, &EditorNode::_save_screenshot_with_embedded_process).bind(path))) {
		_save_screenshot(path);
	}
}

void EditorNode::_save_screenshot_with_embedded_process(int64_t in_w, int64_t in_h_arg, const String &in_emb_path, const Rect2i &in_rect_arg, const String &in_path) {
	const Ref<Image> editor_image = _capture_editor_image();
	if (editor_image.is_null()) {
		return;
	}
	if (in_emb_path.is_empty()) {
		return;
	}

	const Ref<Image> overlay = Image::load_from_file(in_emb_path);
	DirAccess::remove_absolute(in_emb_path);
	RETURN_IF_MSG(overlay.is_null(), "Cannot get an image from a embedded process.");
	overlay->convert(editor_image->get_format());
	overlay->resize(in_rect_arg.size.x, in_rect_arg.size.y);
	editor_image->blend_rect(overlay, Rect2i(0, 0, in_w, in_h_arg), in_rect_arg.position);

	RETURN_IF_MSG(editor_image->save_png(in_path) != OK, "Cannot save screenshot to file '" + in_path + "'.");
	open_screenshot_if_wanted(in_path);
}

void EditorNode::_save_screenshot(const String &in_path) {
	const Ref<Image> editor_image = _capture_editor_image();
	if (editor_image.is_null()) {
		return;
	}
	RETURN_IF_MSG(editor_image->save_png(in_path) != OK, "Cannot save screenshot to file '" + in_path + "'.");
	open_screenshot_if_wanted(in_path);
}

void EditorNode::_check_system_theme_changed() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	const bool dark_changed = display->is_dark_mode_supported() && display->is_dark_mode() != last_dark_mode_state;

	bool theme_changed = false;
	if (follow_system_theme) {
		if (display->get_base_color() != last_system_base_color) {
			last_system_base_color = display->get_base_color();
			theme_changed = true;
		}
		if (dark_changed) {
			last_dark_mode_state = display->is_dark_mode();
			theme_changed = true;
		}
	}
	if (use_system_accent_color && display->get_accent_color() != last_system_accent_color) {
		last_system_accent_color = display->get_accent_color();
		theme_changed = true;
	}

	if (theme_changed) {
		EditorThemeManager::set_theme_outdated();
		const Stage *stage = Object::cast_to<Stage>(OS::get_singleton()->get_main_loop());
		if (!stage) {
			return;
		}
		Entity *editor_root = stage->get_root()->get_child(0);
		if (!editor_root) {
			return;
		}
		// Other parts of the editor react to the settings notification, so it stands in for a manual theme change.
		editor_root->propagate_notification(EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED);
	} else if (menu_type == MENU_TYPE_GLOBAL && dark_changed) {
		// Only the icons of the system menus follow the system when the editor theme does not.
		last_dark_mode_state = display->is_dark_mode();
		_update_system_menu_icons(last_dark_mode_state);
		editor_dock_manager->update_docks_menu();
	}
}

void EditorNode::_tool_menu_option(int in_idx_arg) {
	switch (tool_menu->get_item_id(in_idx_arg)) {
		case TOOLS_ORPHAN_RESOURCES:
			orphan_resources->show();
			break;
		case TOOLS_BUILD_PROFILE_MANAGER:
			build_profile_manager->popup_centered_clamped(Size2(700, 800) * EDSCALE, 0.8);
			break;
		case TOOLS_PROJECT_UPGRADE:
			project_upgrade_tool->popup_dialog();
			break;
		case TOOLS_CLEAR_PROJECT_CACHE:
			clear_cache_dialog->popup_centered();
			break;
		case TOOLS_CUSTOM:
			run_menu_callback(tool_menu, in_idx_arg, "tool");
			break;
	}
}

void EditorNode::_export_as_menu_option(int in_idx_arg) {
	if (in_idx_arg != 0) {
		// Entries after the first one come from plugins.
		run_menu_callback(export_as_menu, in_idx_arg, "export_as");
		return;
	}

	current_menu_option = FILE_EXPORT_MESH_LIBRARY;
	if (!editor_data.get_edited_scene_root()) {
		show_warning(TTR("This operation can't be done without a scene."));
		return;
	}

	List<String> extensions;
	const Ref<MeshLibrary> library(heap_new(MeshLibrary));
	ResourceSaver::get_recognized_extensions(library, &extensions);
	file_export_lib->clear_filters();
	for (const String &extension : extensions) {
		file_export_lib->add_filter("*." + extension);
	}
	file_export_lib->set_title(TTR("Export Mesh Library"));
	file_export_lib->popup_file_dialog();
}

void EditorNode::_update_file_menu_opened() {
	bool has_unsaved = false;
	for (int i = 0; i < editor_data.get_edited_scene_count() && !has_unsaved; i++) {
		has_unsaved = is_scene_unsaved(i);
	}
	const int save_all_index = file_menu->get_item_index(SCENE_SAVE_ALL_SCENES);
	file_menu->set_item_disabled(save_all_index, !has_unsaved);
	file_menu->set_item_tooltip(save_all_index, has_unsaved ? String() : TTR("All scenes are already saved."));
}

void EditorNode::_palette_quick_open_dialog() {
	quick_open_color_palette->popup_dialog({ "ColorPalette" }, palette_file_selected_callback);
	quick_open_color_palette->set_title(TTRC("Quick Open Color Palette..."));
}

void EditorNode::_clear_cache_confirmed() {
	_menu_option_confirm(TOOLS_CLEAR_PROJECT_CACHE, false);
}
