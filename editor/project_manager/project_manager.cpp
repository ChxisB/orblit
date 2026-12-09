/**************************************************************************/
/*  project_manager.cpp                                                   */

#include "editor/project_manager/project_manager.h"

#include "core/config/engine.h"
#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/project_manager/project_list.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_startup_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_title_bar.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/file_dialog.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/display_system.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"

#ifndef PHYSICS_PLANAR_DISABLED
#include "systems/physics_planar/physics_system_planar.h"
#endif // PHYSICS_PLANAR_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/physics_system_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

ProjectManager *ProjectManager::singleton = nullptr;

// The window and the manager inside it resolve the same themes.
static void use_project_manager_themes(Entity *in_node, Vector<Ref<Theme>> &in_themes) {
	ThemeDB *theme_db = ThemeDB::get_singleton();
	if (ThemeContext *context = theme_db->get_theme_context(in_node)) {
		context->set_themes(in_themes);
	} else {
		theme_db->create_theme_context(in_node, in_themes);
	}
}

void ProjectManager::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE:
			_on_enter_stage();
			break;
		case NOTIFICATION_START:
			_on_start();
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
			_on_translation_changed();
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			set_shortcut_input_enabled(is_visible_in_stage());
			break;
		case NOTIFICATION_RESIZED:
			_update_compact_mode();
			break;
		case NOTIFICATION_WM_CLOSE_REQUEST:
			_dim_window();
			break;
		case NOTIFICATION_WM_ABOUT:
			_show_about();
			break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			_on_editor_settings_changed();
			break;
	}
}

void ProjectManager::_on_enter_stage() {
	Engine::get_singleton()->set_editor_hint(false);

	if (Window *host_window = get_window()) {
		// macOS full screen and extend to title move the window buttons.
		host_window->connect("titlebar_changed", member_callable(this, &ProjectManager::_titlebar_resized));
	}

	// The constructor already made the theme.
	_update_theme(true);
}

void ProjectManager::_on_start() {
	DisplaySystem::get_singleton()->screen_set_keep_on(GET_EDITOR_SETTING("interface/editor/display/keep_screen_on"));
	const int sort_order = GET_EDITOR_SETTING("project_manager/sorting_order");
	filter_option->select(sort_order);
	project_list->set_order_option(sort_order, false);

	_update_list_placeholder();
	_titlebar_resized();
	_update_compact_mode();

#ifndef ANDROID_ENABLED
	if (project_list->get_project_count() > 0) {
		// Focus on the next frame, or the outline always shows.
		member_callable((Control *)search_box, &Control::grab_focus).call_deferred(true);
	}
#endif
}

void ProjectManager::_on_translation_changed() {
	// TRANSLATORS: This refers to the application where users manage their Orblit projects.
	Stage::get_singleton()->get_root()->set_title(ORBLIT_VERSION_NAME + String(" - ") + TTR("Project Manager", "Application"));
	_titlebar_resized();
	EditorHelpBit::clear_cache();
}

void ProjectManager::_on_editor_settings_changed() {
	if (EditorThemeManager::is_generated_theme_outdated()) {
		_update_theme();
	}
	_update_list_placeholder();
}

Ref<Texture2D> ProjectManager::_file_dialog_get_icon(const String &in_path) {
	return singleton->icon_type_cache[in_path.has_extension("orblit") ? "OrblitMonochrome" : "Object"];
}

Ref<Texture2D> ProjectManager::_file_dialog_get_thumbnail(const String &in_path) {
	return in_path.has_extension("orblit") ? singleton->icon_type_cache["OrblitFile"] : Ref<Texture2D>();
}

void ProjectManager::_build_icon_type_cache(const Ref<Theme> &in_theme) {
	if (in_theme.is_null()) {
		return;
	}
	List<StringName> names;
	in_theme->get_icon_list(EditorStringName(EditorIcons), &names);
	for (const StringName &name : names) {
		icon_type_cache[name] = in_theme->get_icon(name, EditorStringName(EditorIcons));
	}
}

// Neither the columns nor the screen allow a smaller window.
void ProjectManager::_update_size_limits() {
	const Size2 screen = DisplaySystem::get_singleton()->screen_get_usable_rect(DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW).size;
	const Size2 minimum_size = (Size2(720, 450) * EDSCALE).minf(MIN(screen.width, screen.height));

	if (Window *root = Object::cast_to<Window>(Stage::get_singleton()->get_root())) {
		// This early, Window does not pass its size on to the display system.
		root->set_min_size(minimum_size);
		DisplaySystem::get_singleton()->window_set_min_size(minimum_size);
	}
}

void ProjectManager::_update_theme(bool in_skip_creation) {
	if (!in_skip_creation) {
		theme = EditorThemeManager::generate_theme(theme);
		DisplaySystem::set_early_window_clear_color_override(true, theme->get_color("background", EditorStringName(Editor)));
	}

	Vector<Ref<Theme>> themes = { theme, ThemeDB::get_singleton()->get_default_theme() };
	use_project_manager_themes(this, themes);
	if (Window *host_window = get_window()) {
		use_project_manager_themes(host_window, themes);
	}

	_apply_theme_to_controls();

#ifdef ANDROID_ENABLED
	DisplaySystem::get_singleton()->window_set_color(theme->get_color("background", EditorStringName(Editor)));
#endif
}

void ProjectManager::_apply_theme_to_controls() {
	const struct {
		Button *button;
		const char *icon;
	} button_icons[] = {
		{ title_bar_logo, "OrblitWordmark" },
		{ new_project_button, "Add" },
		{ open_project_button, "Load" },
		{ clone_project_button, "Download" },
		{ more_button, "GuiEllipsis" },
		{ learn_button, "Help" },
		{ quick_settings_button, "Tools" },
		{ empty_list_create_project, "Add" },
		{ empty_list_open_sample, "Object" },
		{ create_tag_btn, "Add" },
	};
	for (const auto &entry : button_icons) {
		entry.button->set_button_icon(get_editor_theme_icon(entry.icon));
	}

	background_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox("Background", EditorStringName(EditorStyles)));
	loading_label->add_theme_font_override(SCENE_NAME(font), get_theme_font("bold", EditorStringName(EditorFonts)));
	search_box->set_right_icon(get_editor_theme_icon("Search"));
	empty_list_icon->set_texture(get_editor_theme_icon("Folder"));

	const Color error_color = get_theme_color("error_color", EditorStringName(Editor));
	tag_error->add_theme_color_override(SCENE_NAME(font_color), error_color);
	tag_edit_error->add_theme_color_override(SCENE_NAME(font_color), error_color);
}

// Shows that the window is busy. Call it before quit, as nothing animates after that.
void ProjectManager::_dim_window() {
	set_modulate(Color(0.5, 0.5, 0.5));
}

// The project manager borrows editor code, so it needs editor settings but no simulation.
void ProjectManager::_prepare_editor_services() {
	NavigationSystem3D::get_singleton()->set_active(false);
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->set_active(false);
#endif // PHYSICS_SPATIAL_DISABLED
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2D::get_singleton()->set_active(false);
#endif // PHYSICS_PLANAR_DISABLED

	if (!EditorSettings::get_singleton()) {
		EditorSettings::create();
	}
	// There is no save button here, so settings are written as they change.
	EditorSettings::get_singleton()->set_optimize_save(false);

	apply_editor_input_buffering();
	EditorScale::set_scale(get_editor_display_scale());
	FileDialog::set_get_icon_callback(static_callable(ProjectManager::_file_dialog_get_icon));
	FileDialog::set_get_thumbnail_callback(static_callable(ProjectManager::_file_dialog_get_thumbnail));
	apply_editor_dialog_defaults();
	OS::get_singleton()->set_low_processor_usage_mode(true);
}

void ProjectManager::_build_theme() {
	EditorThemeManager::initialize();
	theme = EditorThemeManager::generate_theme();
	DisplaySystem::set_early_window_clear_color_override(true, theme->get_color(CACHED_NAME("background"), EditorStringName(Editor)));

	set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	_build_icon_type_cache(theme);
}

// Creates a configured project folder that is missing, and says so if it cannot.
static void make_project_folder(const Ref<DirAccess> &in_dir_access, const String &in_path, const char *in_kind) {
	if (in_dir_access->make_dir_recursive(in_path) != OK) {
		PRINT_ERROR(vformat("Could not create %s directory at: %s", in_kind, in_path));
	}
}

void ProjectManager::_load_projects() {
	project_list->load_project_list();

	Ref<DirAccess> dir_access = DirAccess::create(DirAccess::AccessType::ACCESS_FILESYSTEM);
	const String default_path = GET_EDITOR_SETTING("filesystem/directories/default_project_path");
	if (!default_path.is_empty() && !dir_access->dir_exists(default_path)) {
		make_project_folder(dir_access, default_path, "default project");
	}

	const String autoscan_path = GET_EDITOR_SETTING("filesystem/directories/autoscan_project_path");
	if (!autoscan_path.is_empty()) {
		if (dir_access->dir_exists(autoscan_path)) {
			project_list->find_projects(autoscan_path);
		} else {
			make_project_folder(dir_access, autoscan_path, "project autoscan");
		}
	}
	project_list->update_project_list();
	initialized = true;
}

void ProjectManager::_extend_to_title() {
	DisplaySystem::get_singleton()->process_events();
	DisplaySystem::get_singleton()->window_set_flag(DisplaySystemEnums::WINDOW_FLAG_EXTEND_TO_TITLE, true, DisplaySystemEnums::MAIN_WINDOW_ID);
	title_bar->set_can_move_window(true);
	title_bar->connect(SCENE_NAME(item_rect_changed), member_callable(this, &ProjectManager::_titlebar_resized));
}

ProjectManager::ProjectManager() {
	singleton = this;
	_prepare_editor_services();
	Stage::get_singleton()->get_root()->connect("files_dropped", member_callable(this, &ProjectManager::_files_dropped));
	_build_theme();

	const bool can_expand = bool(GET_EDITOR_SETTING("interface/editor/appearance/expand_to_title")) && DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_EXTEND_TO_TITLE);
	_build_window(can_expand);
	_build_dialogs();
	_build_tag_manage_dialog();
	_build_create_tag_dialog();
	_load_projects();

	if (can_expand) {
		_extend_to_title();
	}
	_update_size_limits();
}

ProjectManager::~ProjectManager() {
	singleton = nullptr;
	EditorInspector::cleanup_plugins();
	EditorHelp::cleanup_doc();

	if (EditorSettings::get_singleton()) {
		EditorSettings::destroy();
	}

	EditorThemeManager::finalize();
}
