/**************************************************************************/
/*  scene_import_settings_build.cpp                                       */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/import/spatial/scene_import_settings.h"
#include "editor/import/spatial/scene_import_settings_data.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/sky.h"
#include "scene/resources/surface_tool.h"
#include "scene/stage/timer.h"
#include "scene/ui/subviewport_container.h"

SceneImportSettingsDialog::SceneImportSettingsDialog() {
	singleton = this;
	_resource_importer_scene = heap_new(ResourceImporterScene("Prefab"));

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	add_child(main_vb);
	_build_action_menu(main_vb);

	tree_split = heap_new(HSplitContainer);
	tree_split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	main_vb->add_child(tree_split);
	_build_trees();
	_build_viewport();
	_build_inspector();
	scene_import_settings_data = heap_new(SceneImportSettingsData);

	set_ok_button_text(TTR("Reimport"));
	set_cancel_button_text(TTR("Close"));

	_build_external_paths();
	_build_save_pickers();

	// Waits for a run of edits to settle before the preview is redrawn.
	update_view_timer = heap_new(Timer);
	update_view_timer->set_wait_time(0.2);
	update_view_timer->set_one_shot(true);
	update_view_timer->connect("timeout", member_callable(this, &SceneImportSettingsDialog::_update_view_gizmos));
	add_child(update_view_timer);

	EditorNode::get_singleton()->register_hdr_viewport(base_viewport);
}

SceneImportSettingsDialog::~SceneImportSettingsDialog() {
	heap_delete(scene_import_settings_data);
}

void SceneImportSettingsDialog::_build_action_menu(VBoxContainer *in_parent) {
	HBoxContainer *menu_hb = heap_new(HBoxContainer);
	in_parent->add_child(menu_hb);

	action_menu = heap_new(MenuButton);
	action_menu->set_text(TTR("Actions..."));
	// A flat menu button is too easy to miss here.
	action_menu->set_flat(false);
	action_menu->set_focus_mode(Control::FOCUS_ALL);
	menu_hb->add_child(action_menu);

	PopupMenu *popup = action_menu->get_popup();
	popup->add_item(TTR("Extract Materials"), ACTION_EXTRACT_MATERIALS);
	popup->add_separator();
	popup->add_item(TTR("Set Animation Save Paths"), ACTION_CHOOSE_ANIMATION_SAVE_PATHS);
	popup->add_item(TTR("Set Mesh Save Paths"), ACTION_CHOOSE_MESH_SAVE_PATHS);
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &SceneImportSettingsDialog::_menu_callback));
}

void SceneImportSettingsDialog::_build_trees() {
	data_mode = heap_new(TabContainer);
	data_mode->set_custom_minimum_size(Size2(300 * EDSCALE, 0));
	data_mode->set_theme_type_variation("TabContainerOdd");
	tree_split->add_child(data_mode);

	property_split = heap_new(HSplitContainer);
	property_split->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	tree_split->add_child(property_split);

	scene_tree = _add_tab_tree(TTR("Scene"));
	mesh_tree = _add_tab_tree(TTR("Meshes"));
	mesh_tree->set_hide_root(true);
	material_tree = _add_tab_tree(TTR("Materials"));
	material_tree->set_hide_root(true);
}

// The node name is the tab title, which is why it is translated here and not again.
Tree *SceneImportSettingsDialog::_add_tab_tree(const String &in_title) {
	Tree *tree = heap_new(Tree);
	tree->set_name(in_title);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	data_mode->add_child(tree);
	tree->connect("cell_selected", member_callable(this, &SceneImportSettingsDialog::_tree_selected).bind(tree));
	return tree;
}

void SceneImportSettingsDialog::_build_viewport() {
	VBoxContainer *vp_vb = heap_new(VBoxContainer);
	vp_vb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	vp_vb->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vp_vb->set_anchors_and_offsets_preset(Control::LayoutPreset::PRESET_FULL_RECT);
	property_split->add_child(vp_vb);

	SubViewportContainer *vp_container = heap_new(SubViewportContainer);
	vp_container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vp_container->set_custom_minimum_size(Size2(10, 10));
	vp_container->set_stretch(true);
	vp_container->connect(SCENE_NAME(gui_input), member_callable(this, &SceneImportSettingsDialog::_viewport_input));
	vp_vb->add_child(vp_container);

	base_viewport = heap_new(SubViewport);
	vp_container->add_child(base_viewport);

	_build_animation_bar(vp_vb);
	base_viewport->set_use_own_world_3d(true);
	_build_light_switches(vp_container);
	_build_preview_world();
	_build_selection_box();
	_build_preview_overlays();
}

void SceneImportSettingsDialog::_build_animation_bar(VBoxContainer *in_parent) {
	animation_preview = heap_new(PanelContainer);
	animation_preview->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_parent->add_child(animation_preview);
	animation_preview->hide();

	HBoxContainer *bar = heap_new(HBoxContainer);
	animation_preview->add_child(bar);

	animation_play_button = heap_new(Button);
	animation_play_button->set_flat(true);
	animation_play_button->set_accessibility_name(TTRC("Selected Animation Play/Pause"));
	animation_play_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	bar->add_child(animation_play_button);
	animation_play_button->set_shortcut(ED_SHORTCUT("scene_import_settings/play_selected_animation", TTRC("Selected Animation Play/Pause"), Key::SPACE));
	animation_play_button->connect(SCENE_NAME(pressed), member_callable(this, &SceneImportSettingsDialog::_play_animation));

	animation_stop_button = heap_new(Button);
	animation_stop_button->set_flat(true);
	animation_stop_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	animation_stop_button->set_tooltip_text(TTR("Selected Animation Stop"));
	bar->add_child(animation_stop_button);
	animation_stop_button->connect(SCENE_NAME(pressed), member_callable(this, &SceneImportSettingsDialog::_stop_current_animation));

	// The slider runs from the start to the end of whatever is playing.
	animation_slider = heap_new(HSlider);
	animation_slider->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	animation_slider->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	animation_slider->set_max(1.0);
	animation_slider->set_step(1.0 / 100.0);
	animation_slider->set_value_no_signal(0.0);
	animation_slider->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	animation_slider->set_accessibility_name(TTRC("Animation"));
	bar->add_child(animation_slider);
	animation_slider->connect(SCENE_NAME(value_changed), member_callable(this, &SceneImportSettingsDialog::_animation_slider_value_changed));

	animation_toggle_skeleton_visibility = heap_new(Button);
	animation_toggle_skeleton_visibility->set_toggle_mode(true);
	animation_toggle_skeleton_visibility->set_theme_type_variation("FlatButton");
	animation_toggle_skeleton_visibility->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	animation_toggle_skeleton_visibility->set_tooltip_text(TTR("Toggle Animation Skeleton Visibility"));
	bar->add_child(animation_toggle_skeleton_visibility);
	animation_toggle_skeleton_visibility->connect(SCENE_NAME(pressed), member_callable(this, &SceneImportSettingsDialog::_animation_update_skeleton_visibility));
}

void SceneImportSettingsDialog::_build_light_switches(SubViewportContainer *in_parent) {
	HBoxContainer *corner = heap_new(HBoxContainer);
	in_parent->add_child(corner);
	corner->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, 2);
	corner->add_spacer();

	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	corner->add_child(column);

	light_rotate_switch = _add_light_switch(column, TTR("Rotate Lights With Model"), member_callable(this, &SceneImportSettingsDialog::_on_light_rotate_switch_pressed));
	light_1_switch = _add_light_switch(column, TTR("Primary Light"), member_callable(this, &SceneImportSettingsDialog::_on_light_1_switch_pressed));
	light_2_switch = _add_light_switch(column, TTR("Secondary Light"), member_callable(this, &SceneImportSettingsDialog::_on_light_2_switch_pressed));
}

Button *SceneImportSettingsDialog::_add_light_switch(VBoxContainer *in_parent, const String &in_tooltip, const Callable &in_pressed) {
	Button *toggle = heap_new(Button);
	toggle->set_theme_type_variation("PreviewLightButton");
	toggle->set_toggle_mode(true);
	toggle->set_pressed(true);
	toggle->set_tooltip_text(in_tooltip);
	toggle->connect(SCENE_NAME(pressed), in_pressed);
	in_parent->add_child(toggle);
	return toggle;
}

void SceneImportSettingsDialog::_build_preview_world() {
	camera = heap_new(Camera3D);
	base_viewport->add_child(camera);
	camera->make_current();
	if (GET_PROJECT_SETTING("rendering/lights_and_shadows/use_physical_light_units")) {
		camera_attributes.instantiate();
		camera->set_attributes(camera_attributes);
	}

	// A gray sky does not tint the model. Black below and white above also show which way is up.
	procedural_sky_material.instantiate();
	procedural_sky_material->set_sky_top_color(Color(1, 1, 1));
	procedural_sky_material->set_sky_horizon_color(Color(0.5, 0.5, 0.5));
	procedural_sky_material->set_ground_horizon_color(Color(0.5, 0.5, 0.5));
	procedural_sky_material->set_ground_bottom_color(Color(0, 0, 0));
	procedural_sky_material->set_sky_curve(2.0);
	procedural_sky_material->set_ground_curve(0.5);
	procedural_sky_material->set_sun_angle_max(0.0);
	sky.instantiate();
	sky->set_material(procedural_sky_material);

	environment.instantiate();
	environment->set_background(Environment::BG_SKY);
	environment->set_sky(sky);
	// The preview camera is orthogonal, which gives the sky no field of view of its own.
	environment->set_sky_custom_fov(50.0);
	camera->set_environment(environment);

	light1 = heap_new(DirectionalLight3D);
	light1->set_transform(Transform3D(Basis::looking_at(Vector3(-1, -1, -1))));
	light1->set_shadow(true);
	camera->add_child(light1);

	light2 = heap_new(DirectionalLight3D);
	light2->set_transform(Transform3D(Basis::looking_at(Vector3(0, 1, 0), Vector3(0, 0, 1))));
	light2->set_color(Color(0.5f, 0.5f, 0.5f));
	camera->add_child(light2);
}

static Ref<StandardMaterial3D> _make_flat_material(const Color &in_color) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	material->set_albedo(in_color);
	return material;
}

// Only the corners of the box are drawn, so it outlines a mesh without hiding it.
void SceneImportSettingsDialog::_build_selection_box() {
	Ref<SurfaceTool> lines;
	lines.instantiate();
	lines->begin(Mesh::PRIMITIVE_LINES);

	const AABB unit_box(Vector3(), Vector3(1, 1, 1));
	for (int i = 0; i < 12; i++) {
		Vector3 from, to;
		unit_box.get_edge(i, from, to);
		lines->add_vertex(from);
		lines->add_vertex(from.lerp(to, 0.2));
		lines->add_vertex(to);
		lines->add_vertex(to.lerp(from, 0.2));
	}

	selection_mesh.instantiate();
	lines->commit(selection_mesh);
	selection_mesh->surface_set_material(0, _make_flat_material(Color(1, 0.8, 1.0)));

	node_selected = heap_new(MeshInstance3D);
	node_selected->set_mesh(selection_mesh);
	node_selected->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	base_viewport->add_child(node_selected);
	node_selected->hide();
}

void SceneImportSettingsDialog::_build_preview_overlays() {
	mesh_preview = heap_new(MeshInstance3D);
	base_viewport->add_child(mesh_preview);
	mesh_preview->hide();
	material_preview.instantiate();

	collider_mat = _make_flat_material(Color(0.5, 0.5, 1.0));

	bones_mesh_preview = heap_new(MeshInstance3D);
	bones_mesh_preview->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	bones_mesh_preview->set_skeleton_path(EntityPath());
	base_viewport->add_child(bones_mesh_preview);
}

void SceneImportSettingsDialog::_build_inspector() {
	inspector = heap_new(EditorInspector);
	inspector->set_custom_minimum_size(Size2(300 * EDSCALE, 0));
	inspector->connect(CACHED_NAME("property_edited"), member_callable(this, &SceneImportSettingsDialog::_inspector_property_edited));
	// Borrows the tooltips that the Import dock shows.
	inspector->set_object_class(ResourceImporterScene::get_static_class_name());
	inspector->set_use_doc_hints(true);
	inspector->set_theme_type_variation(CACHED_NAME("EditorInspectorForeground"));
	property_split->add_child(inspector);
}

void SceneImportSettingsDialog::_build_external_paths() {
	external_paths = heap_new(ConfirmationDialog);
	add_child(external_paths);
	external_paths->connect(SCENE_NAME(confirmed), member_callable(this, &SceneImportSettingsDialog::_save_dir_confirm));

	external_path_tree = heap_new(Tree);
	external_paths->add_child(external_path_tree);
	external_path_tree->connect("button_clicked", member_callable(this, &SceneImportSettingsDialog::_browse_save_callback));
	external_path_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	external_path_tree->set_hide_root(true);
	external_path_tree->set_columns(3);
	external_path_tree->set_column_titles_visible(true);

	const String titles[3] = { TTR("Resource"), TTR("Path"), TTR("Status") };
	const int widths[3] = { 100, 100, 200 };
	for (int column = 0; column < 3; column++) {
		external_path_tree->set_column_title(column, titles[column]);
		// The status text is short, so the spare width goes to the first two columns.
		external_path_tree->set_column_expand(column, column < 2);
		external_path_tree->set_column_custom_minimum_width(column, widths[column] * EDSCALE);
	}
}

void SceneImportSettingsDialog::_build_save_pickers() {
	save_path = heap_new(EditorFileDialog);
	save_path->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
	HBoxContainer *extension_hb = heap_new(HBoxContainer);
	save_path->get_vbox()->add_child(extension_hb);
	extension_hb->add_spacer();
	extension_hb->add_child(heap_new(Label(TTR("Save Extension:"))));
	external_extension_type = heap_new(OptionButton);
	extension_hb->add_child(external_extension_type);
	external_extension_type->add_item(TTR("Text: *.ores"));
	external_extension_type->add_item(TTR("Binary: *.oresb"));
	add_child(save_path);
	save_path->connect("dir_selected", member_callable(this, &SceneImportSettingsDialog::_save_dir_callback));

	item_save_path = heap_new(EditorFileDialog);
	item_save_path->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	item_save_path->add_filter("*.ores", TTR("Text Resource"));
	item_save_path->add_filter("*.oresb", TTR("Binary Resource"));
	add_child(item_save_path);
	item_save_path->connect("file_selected", member_callable(this, &SceneImportSettingsDialog::_save_path_changed));
}
