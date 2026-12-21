/**************************************************************************/
/*  editor_node_builder.cpp                                               */

#include "editor/editor_node_builder.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/native_extension/native_extension_manager.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/audio/audio_stream_editor_plugin.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/export/editor_export.h"
#include "editor/export/register_exporters.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/import/resource_importer_bitmask.h"
#include "editor/import/resource_importer_bmfont.h"
#include "editor/import/resource_importer_csv_translation.h"
#include "editor/import/resource_importer_dynamic_font.h"
#include "editor/import/resource_importer_image.h"
#include "editor/import/resource_importer_imagefont.h"
#include "editor/import/resource_importer_layered_texture.h"
#include "editor/import/resource_importer_shader_file.h"
#include "editor/import/resource_importer_streamed_texture.h"
#include "editor/import/resource_importer_svg.h"
#include "editor/import/resource_importer_texture.h"
#include "editor/import/resource_importer_texture_atlas.h"
#include "editor/import/resource_importer_wav.h"
#include "editor/import/spatial/editor_import_collada.h"
#include "editor/import/spatial/resource_importer_obj.h"
#include "editor/import/spatial/resource_importer_scene.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/project_upgrade/project_upgrade_tool.h"
#include "editor/scene/particle_process_material_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/root_motion_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_switcher.h"
#include "editor/widgets/progress_dialog.h"
#include "scene/animation/animation_tree.h"
#include "scene/resources/portable_compressed_texture.h"
#include "scene/resources/prefab.h"
#include "scene/resources/spatial/mesh_library.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/file_dialog.h"
#include "systems/audio/audio_system.h"
#include "systems/display/display_system.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_PLANAR_DISABLED
#include "systems/physics_planar/physics_system_planar.h"
#endif

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/physics_system_spatial.h"
#endif

namespace {
Entity *edited_scene_of_editor() {
	return EditorNode::get_singleton()->get_edited_scene();
}

// Adds a child and hands it back, so a member can be set in the same statement.
template <typename T>
T *make_child(Entity *in_parent, T *in_child) {
	in_parent->add_child(in_child);
	return in_child;
}

// The editor runs the engine systems paused. Only tool scripts and the navigation debug view stay live.
void pause_simulation_systems() {
	NavigationSystem3D *navigation = NavigationSystem3D::get_singleton();
	navigation->set_active(navigation->get_debug_enabled());
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->set_active(false);
#endif // PHYSICS_SPATIAL_DISABLED
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2D::get_singleton()->set_active(false);
#endif // PHYSICS_PLANAR_DISABLED
	ScriptSystem::set_scripting_enabled(false);
}

float scale_for_display_setting(int in_choice) {
	static const float FIXED_SCALES[] = { 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f };
	if (in_choice == 0) {
		return EditorSettings::get_auto_display_scale();
	}
	if (in_choice <= 6) {
		return FIXED_SCALES[in_choice - 1];
	}
	return GET_EDITOR_SETTING("interface/editor/appearance/custom_display_scale");
}

void apply_input_buffering() {
	Input *input = Input::get_singleton();
	input->set_agile_input_event_flushing(GET_EDITOR_SETTING("input/buffering/agile_event_flushing"));
	input->set_use_accumulated_input(GET_EDITOR_SETTING("input/buffering/use_accumulated_input"));
}

void apply_dialog_defaults() {
	FileDialog::set_default_show_hidden_files(GET_EDITOR_SETTING("filesystem/file_dialog/show_hidden_files"));
	FileDialog::set_default_display_mode(GET_EDITOR_SETTING("filesystem/file_dialog/display_mode"));

	// Zero means automatic, which register_scene sets from the display system.
	const int swap_cancel_ok = GET_EDITOR_SETTING("interface/editor/appearance/accept_dialog_cancel_ok_buttons");
	if (swap_cancel_ok != 0) {
		AcceptDialog::set_swap_cancel_ok(swap_cancel_ok == 2);
	}

	const int layout_direction = GET_EDITOR_SETTING("interface/editor/localization/ui_layout_direction");
	Control::set_root_layout_direction(layout_direction);
	Window::set_root_layout_direction(layout_direction);
}

template <typename T, typename... Args>
void add_importer(Args... in_args) {
	Ref<T> importer;
	importer.instantiate(in_args...);
	ResourceFormatImporter::get_singleton()->add_importer(importer);
}

void add_layered_importer(ResourceImporterLayeredTexture::Mode in_mode) {
	Ref<ResourceImporterLayeredTexture> importer;
	importer.instantiate();
	importer->set_mode(in_mode);
	ResourceFormatImporter::get_singleton()->add_importer(importer);
}

void add_scene_importer_for(const char *in_target_class) {
	Ref<ResourceImporterScene> importer;
	importer.instantiate(in_target_class);
	ResourceFormatImporter::get_singleton()->add_importer(importer);
}

template <typename T>
void add_inspector_plugin_of() {
	Ref<T> plugin;
	plugin.instantiate();
	EditorInspector::add_inspector_plugin(plugin);
}

void fill_extension_set(HashSet<String> &out_set, const char *in_setting) {
	for (const String &extension : String(GET_EDITOR_SETTING(in_setting)).split(",", false)) {
		out_set.insert(extension);
	}
}
} // namespace

void EditorNodeBuilder::build() {
	configure_engine();
	connect_core_signals();
	register_selection_shortcuts();
	apply_editor_settings();
	register_importers();
	register_inspector_plugins();
	create_core_services();

	create_root_panels();
	create_content_area();
	create_dock_slots();
	create_dock_manager();
	create_timers();
	create_center_island();
	create_main_screen();
	create_tool_dialogs();
	register_menu_shortcuts();

	create_menu_bar();
	create_header_controls();
	create_header_widgets();
	create_docks();
	create_bottom_panel();
	create_chat_island();

	create_confirmation_dialogs();
	create_android_dialogs();
	create_file_dialogs();
	create_background_services();
	create_disk_changed_dialog();

	create_editor_plugins();
	create_registered_plugins();
	create_preview_generators();
	create_conversion_plugins();
	create_plugin_lists();
	create_export_plugins();
	activate_editing();

	create_late_dialogs();
	connect_filesystem_signals();
	create_project_prompts();
	finish_startup();
	create_default_layout();
}

void EditorNodeBuilder::configure_engine() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	node.cmdline_mode = display->get_name() == "headless";
	Resource::_get_local_scene_func = edited_scene_of_editor;

	PortableCompressedTexture2D::set_keep_all_compressed_buffers(true);
	RenderingSystem::get_singleton()->set_debug_generate_wireframes(true);
	AudioSystem::get_singleton()->set_enable_tagging_used_audio_streams(true);
	pause_simulation_systems();

	if (!display->is_touchscreen_available()) {
		Input::get_singleton()->set_emulate_touch_from_mouse(false);
	}
	if (display->has_feature(DisplaySystemEnums::FEATURE_CUSTOM_CURSOR_SHAPE)) {
		display->cursor_set_custom_image(Ref<Resource>());
	}

	SceneState::set_disable_placeholders(true);
	ResourceLoader::clear_translation_remaps();
	ResourceLoader::set_create_missing_resources_if_class_unavailable(true);
	node.add_child(heap_new(EditorPropertyNameProcessor));
}

void EditorNodeBuilder::connect_core_signals() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	for (const char *signal_name : { "version_changed", "history_changed" }) {
		history->connect(signal_name, member_callable(&node, &EditorNode::_update_undo_redo_allowed));
		history->connect(signal_name, member_callable(&node, &EditorNode::_update_unsaved_cache));
	}
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(&node, &EditorNode::_update_from_settings));
	NativeExtensionManager::get_singleton()->connect("extensions_reloaded", member_callable(&node, &EditorNode::_native_extensions_reloaded));

	TranslationSystem *translations = TranslationSystem::get_singleton();
	const Ref<TranslationDomain> domain = translations->get_main_domain();
	domain->set_enabled(false);
	domain->set_locale_override(translations->get_fallback_locale());

	if (!EditorSettings::get_singleton()) {
		EditorSettings::create();
	}
}

void EditorNodeBuilder::register_selection_shortcuts() {
	struct Row {
		const char *path;
		const char *label;
		Key key;
	};
	const Row rows[] = {
		{ "editor/lock_selected_nodes", TTRC("Lock Selected Node(s)"), KeyModifierMask::CMD_OR_CTRL | Key::L },
		{ "editor/unlock_selected_nodes", TTRC("Unlock Selected Node(s)"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::L },
		{ "editor/group_selected_nodes", TTRC("Group Selected Node(s)"), KeyModifierMask::CMD_OR_CTRL | Key::G },
		{ "editor/ungroup_selected_nodes", TTRC("Ungroup Selected Node(s)"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::G },
		{ "editor/toggle_selected_nodes_visibility", TTRC("Toggle Selected Node(s) Visibility"), Key::H },
	};
	for (const Row &row : rows) {
		ED_SHORTCUT(row.path, row.label, row.key);
	}
}

void EditorNodeBuilder::apply_editor_settings() {
	FileAccess::set_backup_save(GET_EDITOR_SETTING("filesystem/on_save/safe_save_on_backup_then_rename"));
	node._update_vsync_mode();

	// The upgrade tool is warmed up early because it may already be mid run after a restart.
	node.project_upgrade_tool = heap_new(ProjectUpgradeTool);
	ProjectUpgradeTool *upgrade = node.project_upgrade_tool;
	node.run_project_upgrade_tool = EditorSettings::get_singleton()->get_project_metadata(upgrade->META_PROJECT_UPGRADE_TOOL, upgrade->META_RUN_ON_RESTART, false);
	if (node.run_project_upgrade_tool) {
		upgrade->begin_upgrade();
	}

	apply_input_buffering();
	EditorScale::set_scale(scale_for_display_setting(GET_EDITOR_SETTING("interface/editor/appearance/display_scale")));
	node._update_window_minimum_size();
	apply_dialog_defaults();

	ResourceLoader::set_abort_on_missing_resources(false);
	ResourceLoader::set_error_notify_func(&EditorNode::add_io_error);
	ResourceLoader::set_dependency_error_notify_func(&EditorNode::_dependency_error_report);
	SceneState::set_instantiation_warning_notify_func([](const String &in_warning) {
		EditorNode::add_io_warning(in_warning);
		member_callable(EditorInterface::get_singleton(), &EditorInterface::mark_scene_as_unsaved).call_deferred();
	});
}

void EditorNodeBuilder::register_importers() {
	// Importers come first so that dialogs created later list the right extensions.
	add_importer<ResourceImporterTexture>(true);
	add_importer<ResourceImporterStreamedTexture>(true);
	add_layered_importer(ResourceImporterLayeredTexture::MODE_CUBEMAP);
	add_layered_importer(ResourceImporterLayeredTexture::MODE_2D_ARRAY);
	add_layered_importer(ResourceImporterLayeredTexture::MODE_CUBEMAP_ARRAY);
	{
		Ref<ResourceImporterLayeredTexture> volume = heap_new(ResourceImporterLayeredTexture(true));
		volume->set_mode(ResourceImporterLayeredTexture::MODE_3D);
		ResourceFormatImporter::get_singleton()->add_importer(volume);
	}
	add_importer<ResourceImporterImage>();
	add_importer<ResourceImporterSVG>();
	add_importer<ResourceImporterTextureAtlas>();
	add_importer<ResourceImporterDynamicFont>();
	add_importer<ResourceImporterBMFont>();
	add_importer<ResourceImporterImageFont>();
	add_importer<ResourceImporterCSVTranslation>();
	add_importer<ResourceImporterWAV>();
	add_importer<ResourceImporterShaderFile>();
	add_importer<ResourceImporterOBJ>();
	for (const char *target : { "Prefab", "AnimationLibrary", "MeshLibrary", "ArrayMesh" }) {
		add_scene_importer_for(target);
	}

	Ref<EditorSceneFormatImporterCollada> collada;
	collada.instantiate();
	ResourceImporterScene::add_scene_importer(collada);
	Ref<EditorOBJImporter> obj_scene;
	obj_scene.instantiate();
	ResourceImporterScene::add_scene_importer(obj_scene);

	add_importer<ResourceImporterBitMap>();
}

void EditorNodeBuilder::register_inspector_plugins() {
	add_inspector_plugin_of<EditorInspectorDefaultPlugin>();
	add_inspector_plugin_of<EditorInspectorRootMotionPlugin>();
	add_inspector_plugin_of<EditorInspectorParticleProcessMaterialPlugin>();
	add_inspector_plugin_of<EditorInspectorPluginAudioStreamWAV>();
}

void EditorNodeBuilder::create_core_services() {
	node.editor_selection = heap_new(EditorSelection);
	make_child(&node, heap_new(EditorFileSystem));
	EditorContextMenuPluginManager::create();

	// File dialogs show previews through the editor.
	FileDialog::set_get_icon_callback(static_callable(EditorNode::_file_dialog_get_icon));
	FileDialog::set_get_thumbnail_callback(static_callable(EditorNode::_file_dialog_get_thumbnail));
	FileDialog::register_func = EditorNode::_file_dialog_register;
	FileDialog::unregister_func = EditorNode::_file_dialog_unregister;

	node.editor_export = make_child(&node, heap_new(EditorExport));

	// Exporters might need the theme.
	EditorThemeManager::initialize();
	node.theme = EditorThemeManager::generate_theme();
	DisplaySystem::set_early_window_clear_color_override(true, node.theme->get_color(CACHED_NAME("background"), EditorStringName(Editor)));

	DEFINE_EDITOR_SETTING("_export_preset_advanced_mode", false); // Could be accessed in EditorExportPreset.
	register_exporters();
	ED_SHORTCUT("canvas_item_editor/pan_view", TTRC("Pan View"), Key::SPACE);

	fill_extension_set(node.textfile_extensions, "docks/filesystem/textfile_extensions");
	fill_extension_set(node.other_file_extensions, "docks/filesystem/other_file_extensions");
	node.force_textfile_extensions.insert("csv"); // CSV translation source, has `Translation` resource type, but not loadable as resource.

	node.resource_preview = make_child(&node, heap_new(EditorResourcePreview));
	node.progress_dialog = make_child(&node, heap_new(ProgressDialog));
	node.progress_dialog->connect(SCENE_NAME(visibility_changed), member_callable(&node, &EditorNode::_progress_dialog_visibility_changed));
}
