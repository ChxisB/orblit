/**************************************************************************/
/*  entity_spatial_editor_viewport_setup.cpp                              */

#include "core/input/input_map.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/composition_guides.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "editor/translations/editor_translation_preview_button.h"
#include "scene/resources/gradient.h"
#include "scene/resources/immediate_mesh.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/subviewport_container.h"
#include "systems/rendering/rendering_system.h"

using namespace Entity3DEditorConstants;

namespace {

constexpr int NAVIGATION_CONTROL_SIZE = 150;

Ref<StandardMaterial3D> make_ruler_material(const Color &in_albedo, bool in_xray, bool in_vertex_colored) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_albedo(in_albedo);
	material->set_flag(BaseMaterial3D::FLAG_DISABLE_FOG, true);
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	if (in_xray) {
		material->set_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
		material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
		material->set_render_priority(BaseMaterial3D::RENDER_PRIORITY_MAX);
	} else {
		material->set_depth_draw_mode(BaseMaterial3D::DEPTH_DRAW_DISABLED);
	}
	if (in_vertex_colored) {
		material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	}
	return material;
}

MeshInstance3D *make_ruler_mesh(Ref<ImmediateMesh> &out_mesh, const Ref<StandardMaterial3D> &in_material) {
	MeshInstance3D *instance = heap_new(MeshInstance3D);
	out_mesh.instantiate();
	instance->set_mesh(out_mesh);
	instance->set_material_override(in_material);
	return instance;
}

void set_grow(Control *in_control, Control::GrowDirection in_horizontal, Control::GrowDirection in_vertical) {
	in_control->set_h_grow_direction(in_horizontal);
	in_control->set_v_grow_direction(in_vertical);
}

void center_label(Label *in_label) {
	in_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	in_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
}

MenuButton *make_view_menu_button(Control *in_shortcut_context) {
	MenuButton *button = heap_new(MenuButton);
	button->set_flat(false);
	button->set_h_size_flags(Control::SIZE_SHRINK_BEGIN);
	button->set_shortcut_context(in_shortcut_context);
	button->set_accessibility_name(TTRC("View"));
	// The button shows the name of the view, which is not translated. Its menu is.
	button->set_auto_translate_mode(Control::AUTO_TRANSLATE_MODE_DISABLED);
	button->get_popup()->set_auto_translate_mode(Control::AUTO_TRANSLATE_MODE_ALWAYS);
	return button;
}

VBoxContainer *make_bottom_column() {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_anchors_preset(Control::PRESET_CENTER);
	column->set_anchor_and_offset(SIDE_TOP, Control::ANCHOR_END, -20 * EDSCALE);
	column->set_anchor_and_offset(SIDE_BOTTOM, Control::ANCHOR_END, -10 * EDSCALE);
	set_grow(column, Control::GROW_DIRECTION_BOTH, Control::GROW_DIRECTION_BEGIN);
	return column;
}

// The panel sits in the bottom right corner and grows towards the middle.
PanelContainer *make_info_panel() {
	static const struct {
		Side side;
		real_t offset;
	} EDGES[] = { { SIDE_LEFT, -90 }, { SIDE_TOP, -90 }, { SIDE_RIGHT, -10 }, { SIDE_BOTTOM, -10 } };
	PanelContainer *panel = heap_new(PanelContainer);
	for (const auto &edge : EDGES) {
		panel->set_anchor_and_offset(edge.side, Control::ANCHOR_END, edge.offset * EDSCALE);
	}
	set_grow(panel, Control::GROW_DIRECTION_BEGIN, Control::GROW_DIRECTION_BEGIN);
	panel->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	return panel;
}

RichTextLabel *make_tooltip_label(VBoxContainer *in_column) {
	RichTextLabel *label = heap_new(RichTextLabel);
	in_column->add_child(label);
	label->hide();
	set_grow(label, Control::GROW_DIRECTION_BEGIN, Control::GROW_DIRECTION_BEGIN);
	label->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	label->set_use_bbcode(true);
	label->set_fit_content(true);
	label->set_scroll_active(false);
	label->set_tab_size(1);
	label->set_autowrap_mode(TextSystem::AUTOWRAP_OFF);
	label->set_anchors_and_offsets_preset(Control::PRESET_TOP_LEFT);
	label->add_theme_color_override(SCENE_NAME(font_color), Color(0.8f, 0.8f, 0.8f, 1));
	label->add_theme_constant_override("paragraph_separation", 4);
	return label;
}

Label *make_hidden_label() {
	Label *label = heap_new(Label);
	label->set_visible(false);
	return label;
}

CheckBox *make_preview_check_box(const char *in_text, const char *in_tooltip) {
	CheckBox *box = heap_new(CheckBox);
	box->set_text(in_text);
	box->set_tooltip_text(in_tooltip);
	return box;
}

void register_transform_shortcuts() {
	static const struct {
		const char *path;
		const char *label;
		Key key;
	} SHORTCUTS[] = {
		{ "spatial_editor/lock_transform_x", TTRC("Lock Transformation to X axis"), Key::X },
		{ "spatial_editor/lock_transform_y", TTRC("Lock Transformation to Y axis"), Key::Y },
		{ "spatial_editor/lock_transform_z", TTRC("Lock Transformation to Z axis"), Key::Z },
		{ "spatial_editor/lock_transform_yz", TTRC("Lock Transformation to YZ plane"), KeyModifierMask::SHIFT | Key::X },
		{ "spatial_editor/lock_transform_xz", TTRC("Lock Transformation to XZ plane"), KeyModifierMask::SHIFT | Key::Y },
		{ "spatial_editor/lock_transform_xy", TTRC("Lock Transformation to XY plane"), KeyModifierMask::SHIFT | Key::Z },
		{ "spatial_editor/cancel_transform", TTRC("Cancel Transformation"), Key::ESCAPE },
		{ "spatial_editor/instant_translate", TTRC("Begin Translate Transformation"), Key::NONE },
		{ "spatial_editor/instant_rotate", TTRC("Begin Rotate Transformation"), Key::NONE },
		{ "spatial_editor/instant_scale", TTRC("Begin Scale Transformation"), Key::NONE },
		{ "spatial_editor/collision_reposition", TTRC("Reposition Using Collisions"), KeyModifierMask::SHIFT | Key::G },
		{ "spatial_editor/reset_transform_position", TTRC("Reset Position"), KeyModifierMask::ALT + Key::W },
		{ "spatial_editor/reset_transform_rotation", TTRC("Reset Rotation"), KeyModifierMask::ALT + Key::E },
		{ "spatial_editor/reset_transform_scale", TTRC("Reset Scale"), KeyModifierMask::ALT + Key::R },
	};
	for (const auto &entry : SHORTCUTS) {
		ED_SHORTCUT(entry.path, entry.label, entry.key);
	}
}

} //namespace

Entity3DEditorViewport::Entity3DEditorViewport(Entity3DEditor *in_spatial_editor, int in_index) {
	index = in_index;
	spatial_editor = in_spatial_editor;
	editor_selection = EditorNode::get_singleton()->get_editor_selection();
	editor_selection->connect("selection_changed", member_callable(this, &Entity3DEditorViewport::_reset_follow_mode_count));

	_build_render_nodes();
	const OverlayRows rows = _build_overlay_rows();
	_build_view_menu(rows.menu_row);
	_load_viewport_inputs();
	InputMap::get_singleton()->connect("project_settings_loaded", member_callable(this, &Entity3DEditorViewport::_load_viewport_inputs));
	register_transform_shortcuts();

	_build_preview_widgets(rows);
	_build_status_labels();
	_build_tooltip_panel(rows.column);
	_build_navigation_controls();
	_build_selection_menu();
	if (in_index == 0) {
		_set_view_item_checked(VIEW_AUDIO_LISTENER, true);
		viewport->set_as_audio_listener_3d(true);
	}
	_build_ruler();
	_build_view_controller();

	_update_name();
	EditorNode::get_singleton()->register_hdr_viewport(viewport);
}

Entity3DEditorViewport::~Entity3DEditorViewport() {
	_finish_gizmo_instances();
	heap_delete(ruler);
}

void Entity3DEditorViewport::_build_render_nodes() {
	subviewport_container = heap_new(SubViewportContainer);
	subviewport_container->set_stretch(true);
	add_child(subviewport_container);
	subviewport_container->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	viewport = heap_new(SubViewport);
	viewport->set_disable_input(true);
	subviewport_container->add_child(viewport);

	surface = heap_new(Control);
	SET_DRAG_FORWARDING_CD(surface, Entity3DEditorViewport);
	surface->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	surface->set_clip_contents(true);
	surface->set_focus_mode(FOCUS_ALL);

	camera = heap_new(Camera3D);
	camera->set_disable_gizmos(true);
	// The camera sees the scene layers and this viewport's own gizmo layer, not those of the other viewports.
	camera->set_cull_mask(((1 << 20) - 1) | (1 << (GIZMO_BASE_LAYER + index)) | (1 << GIZMO_EDIT_LAYER) | (1 << GIZMO_GRID_LAYER) | (1 << MISC_TOOL_LAYER));
	viewport->add_child(camera);
	camera->make_current();
	add_child(surface);

	surface->connect(SCENE_NAME(draw), member_callable(this, &Entity3DEditorViewport::_draw));
	surface->connect(SCENE_NAME(gui_input), member_callable(this, &Entity3DEditorViewport::_sinput));
	surface->connect(SCENE_NAME(mouse_entered), member_callable(this, &Entity3DEditorViewport::_surface_mouse_enter));
	surface->connect(SCENE_NAME(mouse_exited), member_callable(this, &Entity3DEditorViewport::_surface_mouse_exit));
	surface->connect(SCENE_NAME(focus_entered), member_callable(this, &Entity3DEditorViewport::_surface_focus_enter));
	surface->connect(SCENE_NAME(focus_exited), member_callable(this, &Entity3DEditorViewport::_surface_focus_exit));
}

Entity3DEditorViewport::OverlayRows Entity3DEditorViewport::_build_overlay_rows() {
	// The corner items sit in this layer. Its edges move in from the side a toolbar floats over.
	overlay = heap_new(Control);
	overlay->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	overlay->set_mouse_filter(MOUSE_FILTER_IGNORE);
	surface->add_child(overlay);

	OverlayRows rows;
	rows.column = heap_new(VBoxContainer);
	overlay->add_child(rows.column);
	rows.column->set_offset(SIDE_LEFT, 10 * EDSCALE);
	rows.column->set_offset(SIDE_TOP, 10 * EDSCALE);

	rows.menu_row = heap_new(HBoxContainer);
	rows.column->add_child(rows.menu_row);
	return rows;
}

void Entity3DEditorViewport::_build_view_menu(HBoxContainer *in_row) {
	view_display_menu = make_view_menu_button(this);
	in_row->add_child(view_display_menu);

	PopupMenu *popup = view_display_menu->get_popup();
	popup->set_hide_on_checkable_item_selection(false);
	_fill_view_basic_items(popup);
	_fill_display_mode_items(popup);
	_fill_advanced_display_menu(popup);
	_fill_overlay_items(popup);
	_fill_guides_menu(popup);
	_fill_focus_items(popup);

	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditorViewport::_menu_option));
	display_submenu->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditorViewport::_menu_option));
	view_display_menu->set_disable_shortcuts(true);
}

void Entity3DEditorViewport::_fill_view_basic_items(PopupMenu *in_popup) {
	static const struct {
		const char *shortcut;
		int item;
	} DIRECTIONS[] = {
		{ "spatial_editor/top_view", VIEW_TOP },
		{ "spatial_editor/bottom_view", VIEW_BOTTOM },
		{ "spatial_editor/left_view", VIEW_LEFT },
		{ "spatial_editor/right_view", VIEW_RIGHT },
		{ "spatial_editor/front_view", VIEW_FRONT },
		{ "spatial_editor/rear_view", VIEW_REAR },
	};
	for (const auto &direction : DIRECTIONS) {
		in_popup->add_shortcut(ED_GET_SHORTCUT(direction.shortcut), direction.item);
	}

	in_popup->add_separator();
	in_popup->add_shortcut(ED_GET_SHORTCUT("spatial_editor/switch_perspective_orthogonal"), VIEW_SWITCH_PERSPECTIVE_ORTHOGONAL);
	in_popup->add_radio_check_item(TTRC("Perspective"), VIEW_PERSPECTIVE);
	in_popup->add_radio_check_item(TTRC("Orthogonal"), VIEW_ORTHOGONAL);
	_set_view_item_checked(VIEW_PERSPECTIVE, true);
	in_popup->add_check_item(TTRC("Auto Orthogonal Enabled"), VIEW_AUTO_ORTHOGONAL);
	_set_view_item_checked(VIEW_AUTO_ORTHOGONAL, true);
	in_popup->add_separator();
	in_popup->add_check_shortcut(ED_SHORTCUT("spatial_editor/view_lock_rotation", TTRC("Lock View Rotation")), VIEW_LOCK_ROTATION);
	in_popup->add_separator();
}

void Entity3DEditorViewport::_fill_display_mode_items(PopupMenu *in_popup) {
	static const struct {
		const char *path;
		const char *label;
		int item;
	} MODES[] = {
		// TRANSLATORS: "Normal" as in "normal life", not "normal vector".
		{ "spatial_editor/view_display_normal", TTRC("Display Normal"), VIEW_DISPLAY_NORMAL },
		{ "spatial_editor/view_display_wireframe", TTRC("Display Wireframe"), VIEW_DISPLAY_WIREFRAME },
		{ "spatial_editor/view_display_overdraw", TTRC("Display Overdraw"), VIEW_DISPLAY_OVERDRAW },
		{ "spatial_editor/view_display_lighting", TTRC("Display Lighting"), VIEW_DISPLAY_LIGHTING },
		{ "spatial_editor/view_display_unshaded", TTRC("Display Unshaded"), VIEW_DISPLAY_UNSHADED },
	};
	for (const auto &mode : MODES) {
		in_popup->add_radio_check_shortcut(ED_SHORTCUT(mode.path, mode.label), mode.item);
	}
	_set_view_item_checked(VIEW_DISPLAY_NORMAL, true);
}

void Entity3DEditorViewport::_fill_advanced_display_menu(PopupMenu *in_popup) {
	// Each mode works with some rendering methods only. A separator before an item starts a new group.
	static const struct {
		const char *label;
		int item;
		SupportedRenderingMethods methods;
		const char *tooltip;
		bool separator_before;
	} MODES[] = {
		{ TTRC("Directional Shadow Splits"), VIEW_DISPLAY_DEBUG_PSSM_SPLITS, SupportedRenderingMethods::FORWARD_PLUS_MOBILE, TTRC("Displays directional shadow splits in different colors to make adjusting split thresholds easier. \nRed: 1st split (closest to the camera), Green: 2nd split, Blue: 3rd split, Yellow: 4th split (furthest from the camera)"), false },
		// TRANSLATORS: "Normal" as in "normal vector", not "normal life".
		{ TTRC("Normal Buffer"), VIEW_DISPLAY_NORMAL_BUFFER, SupportedRenderingMethods::FORWARD_PLUS, "", true },
		{ TTRC("Shadow Atlas"), VIEW_DISPLAY_DEBUG_SHADOW_ATLAS, SupportedRenderingMethods::ALL, TTRC("Displays the shadow atlas used for positional (omni/spot) shadow mapping.\nRequires a visible OmniLight3D or SpotLight3D node with shadows enabled to have a visible effect."), true },
		{ TTRC("Directional Shadow Map"), VIEW_DISPLAY_DEBUG_DIRECTIONAL_SHADOW_ATLAS, SupportedRenderingMethods::ALL, TTRC("Displays the shadow map used for directional shadow mapping.\nRequires a visible DirectionalLight3D node with shadows enabled to have a visible effect."), false },
		{ TTRC("Decal Atlas"), VIEW_DISPLAY_DEBUG_DECAL_ATLAS, SupportedRenderingMethods::FORWARD_PLUS_MOBILE, "", true },
		{ TTRC("AreaLight3D Atlas"), VIEW_DISPLAY_DEBUG_AREA_LIGHT_ATLAS, SupportedRenderingMethods::FORWARD_PLUS_MOBILE, "", false },
		{ TTRC("VoxelGI Lighting"), VIEW_DISPLAY_DEBUG_VOXEL_GI_LIGHTING, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Requires a visible VoxelGI node that has been baked to have a visible effect."), true },
		{ TTRC("VoxelGI Albedo"), VIEW_DISPLAY_DEBUG_VOXEL_GI_ALBEDO, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Requires a visible VoxelGI node that has been baked to have a visible effect."), false },
		{ TTRC("VoxelGI Emission"), VIEW_DISPLAY_DEBUG_VOXEL_GI_EMISSION, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Requires a visible VoxelGI node that has been baked to have a visible effect."), false },
		{ TTRC("SDFGI Cascades"), VIEW_DISPLAY_DEBUG_SDFGI, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Requires SDFGI to be enabled in Environment to have a visible effect."), true },
		{ TTRC("SDFGI Probes"), VIEW_DISPLAY_DEBUG_SDFGI_PROBES, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Left-click a SDFGI probe to display its occlusion information (white = not occluded, red = fully occluded).\nRequires SDFGI to be enabled in Environment to have a visible effect."), false },
		{ TTRC("Scene Luminance"), VIEW_DISPLAY_DEBUG_SCENE_LUMINANCE, SupportedRenderingMethods::FORWARD_PLUS_MOBILE, TTRC("Displays the scene luminance computed from the 3D buffer. This is used for Auto Exposure calculation.\nRequires Auto Exposure to be enabled in CameraAttributes to have a visible effect."), true },
		{ TTRC("SSAO"), VIEW_DISPLAY_DEBUG_SSAO, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Displays the screen-space ambient occlusion buffer. Requires SSAO to be enabled in Environment to have a visible effect."), true },
		{ TTRC("SSIL"), VIEW_DISPLAY_DEBUG_SSIL, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Displays the screen-space indirect lighting buffer. Requires SSIL to be enabled in Environment to have a visible effect."), false },
		{ TTRC("VoxelGI/SDFGI Buffer"), VIEW_DISPLAY_DEBUG_GI_BUFFER, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Requires SDFGI or VoxelGI to be enabled to have a visible effect."), true },
		{ TTRC("Disable Mesh LOD"), VIEW_DISPLAY_DEBUG_DISABLE_LOD, SupportedRenderingMethods::ALL, TTRC("Renders all meshes with their highest level of detail regardless of their distance from the camera."), true },
		{ TTRC("OmniLight3D Cluster"), VIEW_DISPLAY_DEBUG_CLUSTER_OMNI_LIGHTS, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Highlights tiles of pixels that are affected by at least one OmniLight3D."), true },
		{ TTRC("SpotLight3D Cluster"), VIEW_DISPLAY_DEBUG_CLUSTER_SPOT_LIGHTS, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Highlights tiles of pixels that are affected by at least one SpotLight3D."), false },
		{ TTRC("AreaLight3D Cluster"), VIEW_DISPLAY_DEBUG_CLUSTER_AREA_LIGHTS, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Highlights tiles of pixels that are affected by at least one AreaLight3D."), false },
		{ TTRC("Decal Cluster"), VIEW_DISPLAY_DEBUG_CLUSTER_DECALS, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Highlights tiles of pixels that are affected by at least one Decal."), false },
		{ TTRC("ReflectionProbe Cluster"), VIEW_DISPLAY_DEBUG_CLUSTER_REFLECTION_PROBES, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Highlights tiles of pixels that are affected by at least one ReflectionProbe."), false },
		{ TTRC("Occlusion Culling Buffer"), VIEW_DISPLAY_DEBUG_OCCLUDERS, SupportedRenderingMethods::FORWARD_PLUS_MOBILE, TTRC("Represents occluders with black pixels. Requires occlusion culling to be enabled to have a visible effect."), false },
		{ TTRC("Motion Vectors"), VIEW_DISPLAY_MOTION_VECTORS, SupportedRenderingMethods::FORWARD_PLUS, TTRC("Represents motion vectors with colored lines in the direction of motion. Gray dots represent areas with no per-pixel motion."), false },
		{ TTRC("Internal Buffer"), VIEW_DISPLAY_INTERNAL_BUFFER, SupportedRenderingMethods::FORWARD_PLUS_MOBILE, TTRC("Shows the scene rendered in linear colorspace before any tonemapping or post-processing."), false },
	};

	display_submenu = heap_new(PopupMenu);
	display_submenu->set_hide_on_checkable_item_selection(false);
	for (const auto &mode : MODES) {
		if (mode.separator_before) {
			display_submenu->add_separator();
		}
		_add_advanced_debug_draw_mode_item(mode.label, mode.item, mode.methods, mode.tooltip);
	}
	in_popup->add_submenu_entity_item(TTRC("Display Advanced..."), display_submenu, VIEW_DISPLAY_ADVANCED);
}

void Entity3DEditorViewport::_fill_overlay_items(PopupMenu *in_popup) {
	static const struct {
		const char *path;
		const char *label;
		int item;
		bool separator_before;
	} TOGGLES[] = {
		{ "spatial_editor/view_environment", TTRC("View Environment"), VIEW_ENVIRONMENT, true },
		{ "spatial_editor/view_gizmos", TTRC("View Gizmos"), VIEW_GIZMOS, false },
		{ "spatial_editor/view_transform_gizmo", TTRC("View Transform Gizmo"), VIEW_TRANSFORM_GIZMO, false },
		{ "spatial_editor/view_grid_lines", TTRC("View Grid"), VIEW_GRID, false },
		{ "spatial_editor/view_information", TTRC("View Information"), VIEW_INFORMATION, false },
		{ "spatial_editor/view_fps", TTRC("View Frame Time"), VIEW_FRAME_TIME, false },
		{ "spatial_editor/view_half_resolution", TTRC("Half Resolution"), VIEW_HALF_RESOLUTION, true },
		{ "spatial_editor/view_audio_listener", TTRC("Audio Listener"), VIEW_AUDIO_LISTENER, true },
		{ "spatial_editor/view_audio_doppler", TTRC("Enable Doppler"), VIEW_AUDIO_DOPPLER, false },
		{ "spatial_editor/view_cinematic_preview", TTRC("Cinematic Preview"), VIEW_CINEMATIC_PREVIEW, true },
	};
	for (const auto &toggle : TOGGLES) {
		if (toggle.separator_before) {
			in_popup->add_separator();
		}
		in_popup->add_check_shortcut(ED_SHORTCUT(toggle.path, toggle.label), toggle.item);
	}
	for (const int item : { VIEW_ENVIRONMENT, VIEW_GIZMOS, VIEW_TRANSFORM_GIZMO, VIEW_GRID }) {
		_set_view_item_checked(item, true);
	}
}

void Entity3DEditorViewport::_fill_guides_menu(PopupMenu *in_popup) {
	guides_submenu = heap_new(PopupMenu);
	guides_submenu->set_hide_on_checkable_item_selection(false);
	guides_submenu->add_check_item(TTRC("Rule of Thirds"), CompositionGuides::GUIDE_THIRDS);
	guides_submenu->add_check_item(TTRC("Center Lines"), CompositionGuides::GUIDE_CENTER);
	guides_submenu->add_check_item(TTRC("Diagonals"), CompositionGuides::GUIDE_DIAGONALS);
	guides_submenu->add_check_item(TTRC("Center Square"), CompositionGuides::GUIDE_SQUARE);
	guides_submenu->add_separator();
	guides_submenu->add_radio_check_item(TTRC("No Frame"), CompositionGuides::GUIDE_MAX + CompositionGuides::FRAME_NONE);
	guides_submenu->add_radio_check_item(TTRC("Project Window Frame"), CompositionGuides::GUIDE_MAX + CompositionGuides::FRAME_PROJECT);
	for (int i = 0; i < CompositionGuides::FRAME_RATIO_COUNT; i++) {
		const int id = CompositionGuides::GUIDE_MAX + CompositionGuides::FRAME_FIRST_RATIO + i;
		guides_submenu->add_radio_check_item(vformat(TTR("%s Frame"), String(CompositionGuides::FRAME_RATIOS[i].label)), id);
	}
	guides_submenu->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditorViewport::_guides_option));
	in_popup->add_submenu_entity_item(TTRC("Composition Guides..."), guides_submenu, VIEW_GUIDES);
	_set_guides(0, 0);
}

void Entity3DEditorViewport::_fill_focus_items(PopupMenu *in_popup) {
	in_popup->add_separator();
	in_popup->add_shortcut(ED_GET_SHORTCUT("spatial_editor/focus_origin"), VIEW_CENTER_TO_ORIGIN);
	in_popup->add_shortcut(ED_GET_SHORTCUT("spatial_editor/focus_selection"), VIEW_CENTER_TO_SELECTION);
	in_popup->add_shortcut(ED_GET_SHORTCUT("spatial_editor/focus_aabb"), VIEW_CENTER_TO_AABB);
	in_popup->set_item_tooltip(-1, TTR("Press Focus Selection twice to start following the selection as it moves. Press it yet another time to stop following the selection."));
	in_popup->add_shortcut(ED_GET_SHORTCUT("spatial_editor/align_transform_with_view"), VIEW_ALIGN_TRANSFORM_WITH_VIEW);
	in_popup->add_shortcut(ED_GET_SHORTCUT("spatial_editor/align_rotation_with_view"), VIEW_ALIGN_ROTATION_WITH_VIEW);
}

void Entity3DEditorViewport::_build_preview_widgets(const OverlayRows &in_rows) {
	translation_preview_button = heap_new(EditorTranslationPreviewButton);
	in_rows.menu_row->add_child(translation_preview_button);

	follow_mode = heap_new(Button);
	follow_mode->set_tooltip_text(TTR("Click to stop following this node as it moves."));
	follow_mode->hide();
	in_rows.column->add_child(follow_mode);
	follow_mode->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditorViewport::_disable_follow_mode));

	preview_camera = make_preview_check_box(TTRC("Preview"), TTRC("Preview through the selected camera.\nHold Shift while clicking to also enable Pilot mode."));
	// Control, even on macOS, so it does not clash with the Quick Open shortcut.
	preview_camera->set_shortcut(ED_SHORTCUT("spatial_editor/toggle_camera_preview", TTRC("Toggle Camera Preview"), KeyModifierMask::CTRL | Key::P));
	pilot_camera = make_preview_check_box(TTRC("Pilot"), TTRC("Enable pilot mode for the preview camera.\nAllows WASD movement and mouse look when in preview mode."));
	pilot_camera->set_shortcut(ED_SHORTCUT("spatial_editor/toggle_pilot_preview", TTRC("Toggle Pilot Mode in Preview")));

	for (CheckBox *box : { preview_camera, pilot_camera }) {
		in_rows.column->add_child(box);
		box->set_h_size_flags(SIZE_SHRINK_BEGIN);
		box->set_theme_type_variation("CheckBoxNoIconTintNoDim");
		box->hide();
	}
	preview_camera->connect(SCENE_NAME(toggled), member_callable(this, &Entity3DEditorViewport::_toggle_camera_preview));
	pilot_camera->connect(SCENE_NAME(toggled), member_callable(this, &Entity3DEditorViewport::_toggle_pilot_preview));
}

void Entity3DEditorViewport::_build_status_labels() {
	bottom_center_vbox = make_bottom_column();
	overlay->add_child(bottom_center_vbox);

	info_panel = make_info_panel();
	overlay->add_child(info_panel);
	info_panel->hide();

	info_label = heap_new(Label);
	info_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	info_panel->add_child(info_label);

	cinema_label = heap_new(Label);
	cinema_label->set_anchor_and_offset(SIDE_TOP, ANCHOR_BEGIN, 10 * EDSCALE);
	cinema_label->set_h_grow_direction(GROW_DIRECTION_END);
	center_label(cinema_label);
	overlay->add_child(cinema_label);
	cinema_label->set_text(TTRC("Cinematic Preview"));
	cinema_label->hide();

	locked_label = heap_new(Label);
	center_label(locked_label);
	locked_label->set_h_size_flags(SIZE_SHRINK_CENTER);
	bottom_center_vbox->add_child(locked_label);
	locked_label->set_text(TTRC("View Rotation Locked"));
	locked_label->hide();

	zoom_limit_label = heap_new(Label);
	zoom_limit_label->set_text(TTRC(U"To zoom further, change the camera's clipping planes (View → Settings...)"));
	zoom_limit_label->set_name("ZoomLimitMessageLabel");
	zoom_limit_label->add_theme_color_override(SCENE_NAME(font_color), Color(1, 1, 1, 1));
	zoom_limit_label->hide();
	bottom_center_vbox->add_child(zoom_limit_label);
}

void Entity3DEditorViewport::_build_tooltip_panel(VBoxContainer *in_column) {
	tooltip_panel = make_tooltip_label(in_column);

	frame_time_gradient = heap_new(Gradient);
	// The color is set when the theme changes.
	frame_time_gradient->add_point(0.5, Color());
}

ViewportNavigationControl *Entity3DEditorViewport::_make_navigation_control(View3DController::NavigationMode in_mode, bool in_on_left) {
	const real_t extent = NAVIGATION_CONTROL_SIZE * EDSCALE;
	ViewportNavigationControl *control = heap_new(ViewportNavigationControl);
	control->set_navigation_mode(in_mode);
	control->set_custom_minimum_size(Size2(extent, extent));
	control->set_h_size_flags(SIZE_SHRINK_END);
	control->set_anchor_and_offset(SIDE_LEFT, in_on_left ? ANCHOR_BEGIN : ANCHOR_END, in_on_left ? 0 : -extent);
	control->set_anchor_and_offset(SIDE_TOP, ANCHOR_END, -extent);
	control->set_anchor_and_offset(SIDE_RIGHT, in_on_left ? ANCHOR_BEGIN : ANCHOR_END, in_on_left ? extent : 0);
	control->set_anchor_and_offset(SIDE_BOTTOM, ANCHOR_END, 0);
	control->set_viewport(this);
	overlay->add_child(control);
	return control;
}

void Entity3DEditorViewport::_build_navigation_controls() {
	top_right_vbox = heap_new(VBoxContainer);
	top_right_vbox->add_theme_constant_override("separation", 10.0 * EDSCALE);
	top_right_vbox->set_anchors_and_offsets_preset(PRESET_TOP_RIGHT, PRESET_MODE_MINSIZE, 10.0 * EDSCALE);
	top_right_vbox->set_h_grow_direction(GROW_DIRECTION_BEGIN);

	position_control = _make_navigation_control(View3DController::NAV_MODE_MOVE, true);
	look_control = _make_navigation_control(View3DController::NAV_MODE_LOOK, false);

	rotation_control = heap_new(ViewportRotationControl);
	rotation_control->set_viewport(this);
	rotation_control->set_custom_minimum_size(Size2(80, 80) * EDSCALE);
	rotation_control->set_h_size_flags(SIZE_SHRINK_END);
	rotation_control->set_focus_mode(FOCUS_CLICK);
	top_right_vbox->add_child(rotation_control);

	frame_time_panel = heap_new(PanelContainer);
	top_right_vbox->add_child(frame_time_panel);
	frame_time_panel->set_mouse_filter(MOUSE_FILTER_IGNORE);
	frame_time_panel->hide();

	frame_time_vbox = heap_new(VBoxContainer);
	frame_time_panel->add_child(frame_time_vbox);

	// One label per value so each can have its own color.
	cpu_time_label = heap_new(Label);
	gpu_time_label = heap_new(Label);
	fps_label = heap_new(Label);
	for (Label *label : { cpu_time_label, gpu_time_label, fps_label }) {
		frame_time_vbox->add_child(label);
	}

	overlay->add_child(top_right_vbox);
}

void Entity3DEditorViewport::_build_selection_menu() {
	selection_menu = heap_new(PopupMenu);
	add_child(selection_menu);
	selection_menu->set_min_size(Size2(100, 0) * EDSCALE);
	selection_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditorViewport::_selection_result_pressed));
	selection_menu->connect("popup_hide", member_callable(this, &Entity3DEditorViewport::_selection_menu_hide));
}

void Entity3DEditorViewport::_build_ruler() {
	static const Color LINE_COLOR(1.0, 0.9, 0.0);
	static const Color TRIANGLE_COLOR(1.0, 1.0, 1.0);
	static const real_t XRAY_OPACITY = 0.15;

	ruler = heap_new(Entity);
	ruler_start_point = heap_new(Entity3D);
	ruler_start_point->set_visible(false);
	ruler_end_point = heap_new(Entity3D);
	ruler_end_point->set_visible(false);

	ruler_material = make_ruler_material(LINE_COLOR, false, false);
	ruler_material_xray = make_ruler_material(Color(LINE_COLOR, XRAY_OPACITY), true, false);
	ruler_triangle_material = make_ruler_material(TRIANGLE_COLOR, false, true);
	ruler_triangle_material_xray = make_ruler_material(Color(TRIANGLE_COLOR, XRAY_OPACITY), true, true);

	ruler_line = make_ruler_mesh(geometry, ruler_material);
	ruler_line_xray = make_ruler_mesh(geometry_xray, ruler_material_xray);
	ruler_triangle_lines = make_ruler_mesh(triangle_mesh, ruler_triangle_material);
	ruler_triangle_lines_xray = make_ruler_mesh(triangle_mesh_xray, ruler_triangle_material_xray);

	ruler_label = make_hidden_label();
	ruler_label_x = make_hidden_label();
	ruler_label_y = make_hidden_label();
	ruler_label_z = make_hidden_label();

	Entity *const parts[] = { ruler_start_point, ruler_end_point, ruler_line, ruler_line_xray, ruler_triangle_lines, ruler_triangle_lines_xray };
	for (Entity *part : parts) {
		ruler->add_child(part);
	}
	for (Label *label : { ruler_label, ruler_label_x, ruler_label_y, ruler_label_z }) {
		viewport->add_child(label);
	}
}

void Entity3DEditorViewport::_build_view_controller() {
	view_3d_controller.instantiate();
	view_3d_controller->set_auto_orthogonal_allowed(_is_view_item_checked(VIEW_AUTO_ORTHOGONAL));
	view_3d_controller->connect("view_state_changed", member_callable(this, &Entity3DEditorViewport::_view_state_changed));
	view_3d_controller->connect("fov_scaled", member_callable((CanvasItem *)surface, &CanvasItem::queue_redraw));
	view_3d_controller->connect("freelook_changed", member_callable(this, &Entity3DEditorViewport::_freelook_changed));
	view_3d_controller->connect("freelook_speed_scaled", member_callable(this, &Entity3DEditorViewport::_freelook_speed_scaled));
	view_3d_controller->connect("cursor_panned", member_callable(this, &Entity3DEditorViewport::_disable_follow_mode));
	view_3d_controller->connect("cursor_interpolated", member_callable(this, &Entity3DEditorViewport::_cursor_interpolated));
	view_3d_controller->connect("cursor_distance_scaled", member_callable(this, &Entity3DEditorViewport::_cursor_distance_scaled));
	_update_view_3d_controller(true);
}
