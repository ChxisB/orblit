/**************************************************************************/
/*  editor_node_builder_services.cpp                                      */

#include "core/config/engine.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/audio/audio_stream_preview.h"
#include "editor/audio/editor_audio_buses.h"
#include "editor/debugger/debugger_editor_plugin.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/history_dock.h"
#include "editor/docks/import_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/editor_node_builder.h"
#include "editor/export/dedicated_server_export_plugin.h"
#include "editor/export/editor_export.h"
#include "editor/export/native_extension_export_plugin.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_preview_plugins.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/plugins/editor_plugin_list.h"
#include "editor/run/game_view_plugin.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/scene/material_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/material_spatial_conversion_plugins.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/shader/editor_native_shader_source_visualizer.h"
#include "editor/shader/shader_editor_plugin.h"
#include "editor/shader/shader_text_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/translations/editor_translation_parser.h"
#include "editor/translations/prefab_translation_parser_plugin.h"
#include "editor/version_control/version_control_editor_plugin.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "editor/widgets/editor_switcher.h"
#include "editor/widgets/editor_title_bar.h"
#include "editor/widgets/floating_view.h"
#include "scene/stage/timer.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/file_dialog.h"
#include "scene/ui/panel.h" // IWYU pragma: keep. `hide_while_floating` takes one as a `Control`.
#include "scene/ui/rich_text_label.h"
#include "systems/display/display_system.h"

#ifdef RD_ENABLED
#include "editor/export/shader_baker/shader_baker_export_plugin.h"
#include "editor/shader/shader_baker/shader_baker_export_plugin_platform_webgpu.h"
#ifdef VULKAN_ENABLED
#include "editor/shader/shader_baker/shader_baker_export_plugin_platform_vulkan.h"
#endif
#ifdef D3D12_ENABLED
#include "editor/shader/shader_baker/shader_baker_export_plugin_platform_d3d12.h"
#endif
#ifdef METAL_ENABLED
#include "editor/shader/shader_baker/shader_baker_export_plugin_platform_metal.h"
#endif
#endif

#ifdef MACOS_ENABLED
extern "C" GameViewPluginBase *get_game_view_plugin();
#else
static GameViewPluginBase *get_game_view_plugin() {
	return heap_new(GameViewPlugin);
}
#endif

namespace {
Label *add_label(Entity *in_parent, const String &in_text) {
	Label *label = heap_new(Label);
	label->set_text(in_text);
	return make_child(in_parent, label);
}

EditorFileDialog *make_file_dialog(EditorFileDialog::FileMode in_mode, EditorFileDialog::Access in_access) {
	EditorFileDialog *dialog = heap_new(EditorFileDialog);
	dialog->set_file_mode(in_mode);
	dialog->set_access(in_access);
	return dialog;
}

template <typename T>
void add_preview_generator_of(EditorResourcePreview *in_previews) {
	in_previews->add_preview_generator(Ref<T>(heap_new(T)));
}

template <typename T, typename Container>
void add_conversion_of(Container &out_plugins) {
	Ref<T> plugin;
	plugin.instantiate();
	out_plugins.push_back(plugin);
}

template <typename T>
void add_export_plugin_of() {
	Ref<T> plugin;
	plugin.instantiate();
	EditorExport::get_singleton()->add_export_plugin(plugin);
}

#ifdef RD_ENABLED
template <typename T>
void add_baker_platform(const Ref<ShaderBakerExportPlugin> &in_baker) {
	Ref<T> platform;
	platform.instantiate();
	in_baker->add_platform(platform);
}
#endif

template <typename... Docks>
String join_layout_keys(Docks *...in_docks) {
	PackedStringArray keys;
	(keys.push_back(in_docks ? in_docks->get_effective_layout_key() : String()), ...);
	return String(",").join(keys);
}

const char *const LAYOUT_SECTION = "EditorNode";
} // namespace

void EditorNodeBuilder::create_confirmation_dialogs() {
	Entity *base = node.gui_base;
	node.native_shader_source_visualizer = make_child(base, heap_new(EditorNativeShaderSourceVisualizer));
	node.orphan_resources = make_child(base, heap_new(OrphanResourcesDialog));

	// Both prompts offer to discard, and the button goes on the side the platform puts "cancel".
	const bool swap_buttons = DisplaySystem::get_singleton()->get_swap_cancel_ok();
	const auto make_prompt = [&](const Callable &in_on_cancel) {
		ConfirmationDialog *prompt = heap_new(ConfirmationDialog);
		prompt->set_min_size(Vector2(450.0 * EDSCALE, 0));
		prompt->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_menu_confirm_current));
		prompt->connect("custom_action", member_callable(&node, &EditorNode::_discard_changes));
		prompt->connect("canceled", in_on_cancel);
		return prompt;
	};

	node.confirmation = make_prompt(member_callable(&node, &EditorNode::_cancel_confirmation));
	node.confirmation_button = node.confirmation->add_button(TTRC("Don't Save"), swap_buttons, "discard");
	base->add_child(node.confirmation);

	node.save_confirmation = make_prompt(member_callable(&node, &EditorNode::_cancel_close_scene_tab));
	node.save_confirmation->add_button(TTRC("Don't Save"), swap_buttons, "discard");
	node.save_confirmation->connect("about_to_popup", member_callable(&node, &EditorNode::_prepare_save_confirmation_popup));
	base->add_child(node.save_confirmation);
}

void EditorNodeBuilder::create_android_dialogs() {
	Entity *base = node.gui_base;

	node.gradle_build_manage_templates = make_child(base, heap_new(ConfirmationDialog));
	ConfirmationDialog *missing = node.gradle_build_manage_templates;
	missing->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	missing->set_text(TTR("Android build template is missing, please install relevant templates."));
	missing->set_ok_button_text(TTR("Manage Templates"));
	missing->add_button(TTR("Install from file"))->connect(SCENE_NAME(pressed), member_callable(&node, &EditorNode::_android_install_build_template));
	missing->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_menu_option).bind(EditorNode::EDITOR_MANAGE_EXPORT_TEMPLATES));

	node.file_android_build_source = make_child(base, make_file_dialog(EditorFileDialog::FILE_MODE_OPEN_FILE, EditorFileDialog::ACCESS_FILESYSTEM));
	node.file_android_build_source->set_title(TTR("Select Android sources file"));
	node.file_android_build_source->add_filter("*.zip");
	node.file_android_build_source->connect("file_selected", member_callable(&node, &EditorNode::_android_build_source_selected));

	node.install_android_build_template_message = heap_new(Label);
	node.install_android_build_template_message->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	node.install_android_build_template_message->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	node.install_android_build_template_message->set_custom_minimum_size(Size2(300 * EDSCALE, 1));
	node.choose_android_export_profile = heap_new(OptionButton);
	node.choose_android_export_profile->connect(SCENE_NAME(item_selected), member_callable(&node, &EditorNode::_android_export_preset_selected));

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_child(node.install_android_build_template_message);
	column->add_child(node.choose_android_export_profile);
	node.install_android_build_template = heap_new(ConfirmationDialog);
	node.install_android_build_template->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	node.install_android_build_template->set_ok_button_text(TTR("Install"));
	node.install_android_build_template->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_menu_confirm_current));
	node.install_android_build_template->add_child(column);
	node.install_android_build_template->set_min_size(Vector2(500.0 * EDSCALE, 0));
	base->add_child(node.install_android_build_template);

	node.remove_android_build_template = make_child(base, heap_new(ConfirmationDialog));
	node.remove_android_build_template->set_ok_button_text(OS::get_singleton()->get_platform_string(OS::PLATFORM_STRING_FILE_MANAGER_OPEN));
	node.remove_android_build_template->set_autowrap(true);
	node.remove_android_build_template->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_android_explore_build_templates));
}

void EditorNodeBuilder::create_file_dialogs() {
	const Callable on_selected = member_callable(&node, &EditorNode::_dialog_action);
	Entity *base = node.gui_base;

	node.file_templates = make_child(base, make_file_dialog(EditorFileDialog::FILE_MODE_OPEN_FILE, EditorFileDialog::ACCESS_FILESYSTEM));
	node.file_templates->set_title(TTR("Import Templates From ZIP File"));
	node.file_templates->clear_filters();
	node.file_templates->add_filter("*.tpz", TTR("Template Package"));

	node.file = make_child(base, heap_new(EditorFileDialog));
	node.file->set_current_dir("res://");
	node.file->set_transient_to_focused(true);

	node.file_export_lib = make_child(base, heap_new(EditorFileDialog));
	node.file_export_lib->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	node.file_export_lib->set_title(TTR("Export Library"));
	node.file_export_lib->connect("file_selected", on_selected);
	node.file_export_lib->add_option(TTR("Merge With Existing"), Vector<String>(), true);
	node.file_export_lib->add_option(TTR("Apply MeshInstance Transforms"), Vector<String>(), false);

	node.file_pack_zip = make_child(base, make_file_dialog(EditorFileDialog::FILE_MODE_SAVE_FILE, EditorFileDialog::ACCESS_FILESYSTEM));
	node.file_pack_zip->connect("file_selected", on_selected);
	node.file_pack_zip->add_filter("*.zip", "ZIP Archive");
	node.file_pack_zip->set_title(TTR("Pack Project as ZIP..."));

	node.file->connect("file_selected", on_selected);
	node.file_templates->connect("file_selected", on_selected);
}

void EditorNodeBuilder::create_background_services() {
	node.audio_preview_gen = make_child(&node, heap_new(AudioStreamPreviewGenerator));
	node.add_editor_plugin(heap_new(DebuggerEditorPlugin(node.debug_menu)));
}

void EditorNodeBuilder::create_disk_changed_dialog() {
	ConfirmationDialog *dialog = make_child(node.gui_base, heap_new(ConfirmationDialog));
	node.disk_changed = dialog;
	dialog->set_title(TTR("Files have been modified outside Orblit"));

	VBoxContainer *column = make_child(dialog, heap_new(VBoxContainer));
	add_label(column, TTR("The following files are newer on disk:"));
	node.disk_changed_list = make_child(column, heap_new(Tree));
	node.disk_changed_list->set_accessibility_name(TTRC("The following files are newer on disk:"));
	node.disk_changed_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	add_label(column, TTR("What action should be taken?"));

	dialog->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_reload_modified_scenes));
	dialog->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_reload_project_settings));
	dialog->set_ok_button_text(TTR("Reload from disk"));
	dialog->add_button(TTR("Ignore external changes"), !DisplaySystem::get_singleton()->get_swap_cancel_ok(), "resave");
	dialog->connect("custom_action", member_callable(&node, &EditorNode::_resave_externally_modified_scenes));

	node.project_data_missing = make_child(node.gui_base, heap_new(ConfirmationDialog));
	node.project_data_missing->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	node.project_data_missing->set_text(TTRC("Project data folder (.orblit) is missing. Please restart editor."));
	node.project_data_missing->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::restart_editor).bind(false));
	node.project_data_missing->set_ok_button_text(TTRC("Restart"));
}

void EditorNodeBuilder::create_editor_plugins() {
	node.add_editor_plugin(heap_new(CanvasItemEditorPlugin));
	node.add_editor_plugin(heap_new(Entity3DEditorPlugin));
	FloatingView *floating_view = Entity3DEditor::get_singleton()->get_floating_view();
	floating_view->float_over(view_layer);
	floating_view->hide_while_floating(screen_ring);
	node.add_editor_plugin(heap_new(ScriptEditorPlugin));
	node.main_screen_switcher->set_logic_modes(ScriptEditor::get_singleton()->get_script_container());
	if (!Engine::get_singleton()->is_recovery_mode_hint()) {
		node.add_editor_plugin(get_game_view_plugin());
	}

	audio_bus_editor = EditorAudioBuses::register_editor();
	ScriptTextEditor::register_editor();
	TextEditor::register_editor();
	ShaderTextEditor::register_editor();
	GraphScriptEditor::register_editor();

	// These come later because the tabs read better in this order.
	node.add_editor_plugin(heap_new(AnimationPlayerEditorPlugin));
	node.add_editor_plugin(heap_new(AnimationTrackKeyEditEditorPlugin));
	node.add_editor_plugin(heap_new(AnimationMarkerKeyEditEditorPlugin));
	node.add_editor_plugin(VersionControlEditorPlugin::get_singleton());
	node.add_editor_plugin(heap_new(AudioBusesEditorPlugin(audio_bus_editor)));
}

void EditorNodeBuilder::create_registered_plugins() {
	for (int i = 0; i < EditorPlugins::get_plugin_count(); i++) {
		node.add_editor_plugin(EditorPlugins::create(i));
	}
	node._hook_extension_plugins();

	for (int i = 0; i < EditorNode::plugin_init_callback_count; i++) {
		EditorNode::plugin_init_callbacks[i]();
	}
}

void EditorNodeBuilder::create_preview_generators() {
	EditorResourcePreview *previews = node.resource_preview;
	add_preview_generator_of<EditorTexturePreviewPlugin>(previews);
	add_preview_generator_of<EditorImagePreviewPlugin>(previews);
	add_preview_generator_of<EditorPrefabPreviewPlugin>(previews);
	add_preview_generator_of<EditorMaterialPreviewPlugin>(previews);
	add_preview_generator_of<EditorScriptPreviewPlugin>(previews);
	add_preview_generator_of<EditorAudioStreamPreviewPlugin>(previews);
	add_preview_generator_of<EditorMeshPreviewPlugin>(previews);
	add_preview_generator_of<EditorBitmapPreviewPlugin>(previews);
	add_preview_generator_of<EditorFontPreviewPlugin>(previews);
	add_preview_generator_of<EditorGradientPreviewPlugin>(previews);
}

void EditorNodeBuilder::create_conversion_plugins() {
	auto &plugins = node.resource_conversion_plugins;
	add_conversion_of<CanvasItemMaterialConversionPlugin>(plugins);
	add_conversion_of<BlitMaterialConversionPlugin>(plugins);
	add_conversion_of<ParticleProcessMaterialConversionPlugin>(plugins);
	add_conversion_of<StandardMaterial3DConversionPlugin>(plugins);
	add_conversion_of<ORMMaterial3DConversionPlugin>(plugins);
	add_conversion_of<ProceduralSkyMaterialConversionPlugin>(plugins);
	add_conversion_of<PanoramaSkyMaterialConversionPlugin>(plugins);
	add_conversion_of<PhysicalSkyMaterialConversionPlugin>(plugins);
	add_conversion_of<FogMaterialConversionPlugin>(plugins);
}

void EditorNodeBuilder::create_plugin_lists() {
	node.update_spinner_step_msec = OS::get_singleton()->get_ticks_msec();
	node.update_spinner_step_frame = Engine::get_singleton()->get_frames_drawn();
	node.editor_plugins_over = heap_new(EditorPluginList);
	node.editor_plugins_force_over = heap_new(EditorPluginList);
	node.editor_plugins_force_input_forwarding = heap_new(EditorPluginList);
}

void EditorNodeBuilder::create_export_plugins() {
	add_export_plugin_of<NativeExtensionExportPlugin>();
	add_export_plugin_of<DedicatedServerExportPlugin>();

#ifdef RD_ENABLED
	Ref<ShaderBakerExportPlugin> baker;
	baker.instantiate();
#ifdef VULKAN_ENABLED
	add_baker_platform<ShaderBakerExportPluginPlatformVulkan>(baker);
#endif
#ifdef D3D12_ENABLED
	add_baker_platform<ShaderBakerExportPluginPlatformD3D12>(baker);
#endif
#ifdef METAL_ENABLED
	add_baker_platform<ShaderBakerExportPluginPlatformMetal>(baker);
#endif
	add_baker_platform<ShaderBakerExportPluginPlatformWebGPU>(baker);
	EditorExport::get_singleton()->add_export_plugin(baker);
#endif // RD_ENABLED

	Ref<PrefabEditorTranslationParserPlugin> prefab_parser;
	prefab_parser.instantiate();
	EditorTranslationParser::get_singleton()->add_parser(prefab_parser, EditorTranslationParser::STANDARD);
}

void EditorNodeBuilder::activate_editing() {
	node._edit_current();
	node.saving_resource = Ref<Resource>();
	node.set_frame_enabled(true);
}

void EditorNodeBuilder::create_late_dialogs() {
	Entity *base = node.gui_base;

	node.open_imported = make_child(base, heap_new(ConfirmationDialog));
	node.open_imported->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	node.open_imported->set_ok_button_text(TTR("Open Anyway"));
	node.new_inherited_button = node.open_imported->add_button(TTR("New Inherited"), !DisplaySystem::get_singleton()->get_swap_cancel_ok(), "inherit");
	node.open_imported->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_open_imported));
	node.open_imported->connect("custom_action", member_callable(&node, &EditorNode::_inherit_imported));

	node.quick_open_dialog = make_child(base, heap_new(EditorQuickOpenDialog));
	node.quick_open_color_palette = make_child(base, heap_new(EditorQuickOpenDialog));
	node._update_recent_scenes();
	node.set_shortcut_input_enabled(true);

	node.load_errors = heap_new(RichTextLabel);
	node.load_error_dialog = heap_new(AcceptDialog);
	node.load_error_dialog->set_unparent_when_invisible(true);
	node.load_error_dialog->add_child(node.load_errors);
	node.load_error_dialog->set_title(TTR("Load Errors"));
	node.load_error_dialog->connect(SCENE_NAME(visibility_changed), member_callable(&node, &EditorNode::_load_error_dialog_visibility_changed));

	node.execute_outputs = heap_new(RichTextLabel);
	node.execute_outputs->set_selection_enabled(true);
	node.execute_outputs->set_context_menu_enabled(true);
	node.execute_output_dialog = heap_new(AcceptDialog);
	node.execute_output_dialog->set_unparent_when_invisible(true);
	node.execute_output_dialog->add_child(node.execute_outputs);
	node.execute_output_dialog->set_title("");
}

void EditorNodeBuilder::connect_filesystem_signals() {
	EditorFileSystem *files = EditorFileSystem::get_singleton();
	files->connect("sources_changed", member_callable(&node, &EditorNode::_sources_changed));
	files->connect("filesystem_changed", member_callable(&node, &EditorNode::_fs_changed));
	files->connect("resources_reimporting", member_callable(&node, &EditorNode::_resources_reimporting));
	files->connect("resources_reimported", member_callable(&node, &EditorNode::_resources_reimported));
	files->connect("resources_reload", member_callable(&node, &EditorNode::_resources_changed));
	node._build_icon_type_cache();
}

void EditorNodeBuilder::create_project_prompts() {
	node.pick_main_scene = make_child(node.gui_base, heap_new(ConfirmationDialog));
	node.pick_main_scene->set_ok_button_text(TTR("Select"));
	node.pick_main_scene->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_menu_option).bind(EditorNode::SETTINGS_PICK_MAIN_SCENE));
	node.select_current_scene_button = node.pick_main_scene->add_button(TTR("Select Current"), true, "select_current");
	node.pick_main_scene->connect("custom_action", member_callable(&node, &EditorNode::_pick_main_scene_custom_action));

	node.open_project_settings = make_child(node.gui_base, heap_new(ConfirmationDialog));
	node.open_project_settings->set_ok_button_text(TTRC("Open Project Settings"));
	node.open_project_settings->connect(SCENE_NAME(confirmed), member_callable(&node, &EditorNode::_menu_option).bind(EditorNode::PROJECT_OPEN_SETTINGS));
}

void EditorNodeBuilder::finish_startup() {
	for (int i = 0; i < node._init_callbacks.size(); i++) {
		node._init_callbacks[i]();
	}

	node.editor_data.add_edited_scene(-1);
	node.editor_data.set_edited_scene(0);
	node.scene_tabs->update_scene_tabs();
	ImportDock::get_singleton()->initialize_import_options();

	FileAccess::set_file_close_fail_notify_callback(EditorNode::_file_access_close_error_notify);
	node.print_handler.printfunc = EditorNode::_print_handler;
	node.print_handler.userdata = &node;
	add_print_handler(&node.print_handler);
	ResourceSaver::set_save_callback(EditorNode::_resource_saved);
	ResourceLoader::set_load_callback(EditorNode::_resource_loaded);

	// The settings file can miss values, so the presets are applied again.
	EditorSettingsDialog::update_3d_navigation_preset();

	node.screenshot_timer = heap_new(Timer);
	node.screenshot_timer->set_one_shot(true);
	node.screenshot_timer->set_wait_time(node.settings_menu->get_submenu_popup_delay() + 0.1f);
	node.screenshot_timer->connect("timeout", member_callable(&node, &EditorNode::_request_screenshot));
	node.add_child(node.screenshot_timer);
	node.screenshot_timer->set_owner(node.get_owner());

	if (can_expand_into_title) {
		DisplaySystem::get_singleton()->process_events();
		DisplaySystem::get_singleton()->window_set_flag(DisplaySystemEnums::WINDOW_FLAG_EXTEND_TO_TITLE, true, DisplaySystemEnums::MAIN_WINDOW_ID);
		node.title_bar->set_can_move_window(true);
	}

	// Third party tools find the editor through this path.
	EditorSettings *settings = EditorSettings::get_singleton();
	const String executable = OS::get_singleton()->get_executable_path();
	const String known_executable = settings->get_project_metadata("editor_metadata", "executable_path", "");
	if (executable != known_executable) {
		settings->set_project_metadata("editor_metadata", "executable_path", executable);
	}
	node.follow_system_theme = GET_EDITOR_SETTING("interface/theme/follow_system_theme");
	node.use_system_accent_color = GET_EDITOR_SETTING("interface/theme/use_system_accent_color");
}

void EditorNodeBuilder::create_default_layout() {
	// The layout is defined last because it needs every dock to exist.
	node.default_layout.instantiate();
	const Ref<ConfigFile> &layout = node.default_layout;
	const auto set_tabs = [&](EditorDock::DockSlot in_slot, const String &in_keys, bool in_select_first) {
		layout->set_value("docks", DockTabContainer::get_config_key(in_slot), in_keys);
		if (in_select_first) {
			layout->set_value("docks", DockTabContainer::get_config_key(in_slot) + "_selected_tab_idx", 0);
		}
	};
	set_tabs(EditorDock::DOCK_SLOT_LEFT_UR, join_layout_keys(StageDock::get_singleton(), ImportDock::get_singleton()), true);
	// The bottom docks are named once every plugin has added its own. FileSystem is the first.
	layout->set_value("docks", DockTabContainer::get_config_key(EditorDock::DOCK_SLOT_BOTTOM) + "_selected_tab_idx", 0);
	set_tabs(EditorDock::DOCK_SLOT_RIGHT_UL, join_layout_keys(InspectorDock::get_singleton(), SignalsDock::get_singleton(), GroupsDock::get_singleton()), true);
	set_tabs(EditorDock::DOCK_SLOT_MAIN_SCREEN, join_layout_keys(CanvasItemEditor::get_singleton(), Entity3DEditor::get_singleton(), ScriptEditor::get_singleton(), GameView::get_dock()), false);

	const int side_offsets[] = { 0, SIDE_DOCK_WIDTH, -SIDE_DOCK_WIDTH, 0 };
	for (size_t i = 0; i < std_size(side_offsets); i++) {
		layout->set_value("docks", "dock_hsplit_" + itos(i + 1), side_offsets[i]);
	}
	for (int i = 0; i < node.editor_dock_manager->get_vsplit_count(); i++) {
		layout->set_value("docks", "dock_split_" + itos(i + 1), 0);
	}

	// The first three tabs share a height, so the viewport holds still between them.
	const int browser_offset = -300;
	Dictionary offsets;
	offsets[filesystem_dock->get_effective_layout_key()] = browser_offset;
	offsets[node.history_dock->get_effective_layout_key()] = browser_offset;
	offsets[node.log->get_effective_layout_key()] = browser_offset;
	offsets[audio_bus_editor->get_effective_layout_key()] = -450;
	offsets[ShaderEditorPlugin::get_singleton()->get_shader_dock()->get_effective_layout_key()] = -348;
	layout->set_value(LAYOUT_SECTION, "bottom_panel_offsets", offsets);

	node._update_layouts_menu();
}
