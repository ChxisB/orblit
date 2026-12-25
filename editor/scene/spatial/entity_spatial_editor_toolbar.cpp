/**************************************************************************/
/*  entity_spatial_editor_toolbar.cpp                                     */

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "editor/translations/editor_translation_preview_menu.h"
#include "editor/widgets/editor_icon_manager.h"
#include "editor/widgets/editor_tool_shelf.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "editor/widgets/tool_dock.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/separator.h"

// Where a shortcut of a toolbar button works.
enum class ShortcutScope {
	NONE,
	// Only while the 3D editor has the focus.
	EDITOR,
	// Anywhere, so it also works when the scene tree dock is focused.
	GLOBAL,
};

namespace {

constexpr int BUTTON_TOGGLE = 1 << 0;
// The tooltip is composed when the language changes, so the button must not translate it a second time.
constexpr int BUTTON_COMPOSED_TOOLTIP = 1 << 1;
// The button reports a change of its state. The others report a click.
constexpr int BUTTON_REPORTS_STATE = 1 << 2;

struct LayoutEntry {
	int menu_id;
	const char *shortcut_id;
	const char *label;
	Key key;
	const char *icon;
};

} // namespace

struct Entity3DEditor::ToolButtonSpec {
	Button **slot;
	int menu_option;
	const char *icon;
	const char *label;
	String tooltip;
	Ref<Shortcut> shortcut;
	ShortcutScope scope;
	int traits;
};

void Entity3DEditor::_add_tool_button(BoxContainer *in_group, const ToolButtonSpec &in_spec) {
	Button *button = heap_new(Button);
	*in_spec.slot = button;
	in_group->add_child(button);

	button->set_toggle_mode(in_spec.traits & BUTTON_TOGGLE);
	if (in_spec.traits & BUTTON_COMPOSED_TOOLTIP) {
		button->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	}
	button->set_theme_type_variation(SCENE_NAME(FlatButton));

	if (in_spec.traits & BUTTON_REPORTS_STATE) {
		button->connect(SCENE_NAME(toggled), member_callable(this, &Entity3DEditor::_menu_item_toggled).bind(in_spec.menu_option));
	} else {
		button->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_menu_item_pressed).bind(in_spec.menu_option));
	}

	if (!in_spec.tooltip.is_empty()) {
		button->set_tooltip_text(in_spec.tooltip);
	}
	if (in_spec.scope != ShortcutScope::NONE) {
		button->set_shortcut(in_spec.shortcut);
	}
	if (in_spec.scope == ShortcutScope::EDITOR) {
		button->set_shortcut_context(tool_dock);
	}
	button->set_accessibility_name(in_spec.label);
	button->set_button_icon(EditorIconManager::get_icon(StringName(in_spec.icon)));
}

void Entity3DEditor::_build_tool_buttons(FlowContainer *in_toolbar) {
	const int mode_traits = BUTTON_TOGGLE | BUTTON_COMPOSED_TOOLTIP;
	const ToolButtonSpec mode_specs[] = {
		// The transform mode button translates its own tooltip. The other modes get a composed one.
		{ &tool_button[TOOL_MODE_TRANSFORM], MENU_TOOL_TRANSFORM, "ToolTransform", TTRC("Transform Mode"), String(), ED_SHORTCUT("spatial_editor/tool_transform", TTRC("Transform Mode"), Key::Q, true), ShortcutScope::EDITOR, BUTTON_TOGGLE },
		{ &tool_button[TOOL_MODE_MOVE], MENU_TOOL_MOVE, "ToolMove", TTRC("Move Mode"), String(), ED_SHORTCUT("spatial_editor/tool_move", TTRC("Move Mode"), Key::W, true), ShortcutScope::EDITOR, mode_traits },
		{ &tool_button[TOOL_MODE_ROTATE], MENU_TOOL_ROTATE, "ToolRotate", TTRC("Rotate Mode"), String(), ED_SHORTCUT("spatial_editor/tool_rotate", TTRC("Rotate Mode"), Key::E, true), ShortcutScope::EDITOR, mode_traits },
		{ &tool_button[TOOL_MODE_SCALE], MENU_TOOL_SCALE, "ToolScale", TTRC("Scale Mode"), String(), ED_SHORTCUT("spatial_editor/tool_scale", TTRC("Scale Mode"), Key::R, true), ShortcutScope::EDITOR, mode_traits },
		{ &tool_button[TOOL_MODE_SELECT], MENU_TOOL_SELECT, "ToolSelect", TTRC("Select Mode"), String(), ED_SHORTCUT("spatial_editor/tool_select", TTRC("Select Mode"), Key::V, true), ShortcutScope::EDITOR, mode_traits },
	};
	BoxContainer *mode_group = EditorToolbarGroup::create(in_toolbar);
	for (const ToolButtonSpec &spec : mode_specs) {
		_add_tool_button(mode_group, spec);
	}
	tool_button[TOOL_MODE_TRANSFORM]->set_pressed(true);

	const String list_select_tooltip = TTR("Show list of selectable nodes at position clicked.") + "\n" + vformat(TTR("%s+RMB: Show list of all nodes at position clicked, including locked."), keycode_get_string((Key)KeyModifierMask::ALT));
	const ToolButtonSpec pick_specs[] = {
		{ &tool_button[TOOL_MODE_LIST_SELECT], MENU_TOOL_LIST_SELECT, "ListSelect", TTRC("Show List of Selectable Nodes"), list_select_tooltip, Ref<Shortcut>(), ShortcutScope::NONE, BUTTON_TOGGLE },
		{ &tool_button[TOOL_RULER], MENU_RULER, "Ruler", TTRC("Ruler Mode"), String(), ED_SHORTCUT("spatial_editor/measure", TTRC("Ruler Mode"), Key::M), ShortcutScope::GLOBAL, BUTTON_TOGGLE },
	};
	BoxContainer *pick_group = EditorToolbarGroup::create(in_toolbar);
	for (const ToolButtonSpec &spec : pick_specs) {
		_add_tool_button(pick_group, spec);
	}

	const ToolButtonSpec flag_specs[] = {
		{ &tool_button[TOOL_LOCK_SELECTED], MENU_LOCK_SELECTED, "Lock", TTRC("Lock"), TTRC("Lock selected node, preventing selection and movement."), ED_GET_SHORTCUT("editor/lock_selected_nodes"), ShortcutScope::GLOBAL, 0 },
		{ &tool_button[TOOL_UNLOCK_SELECTED], MENU_UNLOCK_SELECTED, "Unlock", TTRC("Unlock"), TTRC("Unlock selected node, allowing selection and movement."), ED_GET_SHORTCUT("editor/unlock_selected_nodes"), ShortcutScope::GLOBAL, 0 },
		{ &tool_button[TOOL_GROUP_SELECTED], MENU_GROUP_SELECTED, "Group", TTRC("Group"), TTRC("Groups the selected node with its children. This selects the parent when any child node is clicked in 2D and 3D view."), ED_GET_SHORTCUT("editor/group_selected_nodes"), ShortcutScope::GLOBAL, 0 },
		{ &tool_button[TOOL_UNGROUP_SELECTED], MENU_UNGROUP_SELECTED, "Ungroup", TTRC("Ungroup"), TTRC("Ungroups the selected node from its children. Child nodes will be individual items in 2D and 3D view."), ED_GET_SHORTCUT("editor/ungroup_selected_nodes"), ShortcutScope::GLOBAL, 0 },
	};
	BoxContainer *flag_group = EditorToolbarGroup::create(in_toolbar);
	// Lock and Unlock take turns in one slot, and so do Group and Ungroup.
	HBoxContainer *slot = nullptr;
	for (const ToolButtonSpec &spec : flag_specs) {
		if (spec.menu_option == MENU_LOCK_SELECTED || spec.menu_option == MENU_GROUP_SELECTED) {
			slot = heap_new(HBoxContainer);
			flag_group->add_child(slot);
		}
		_add_tool_button(slot, spec);
	}

	const int option_traits = BUTTON_TOGGLE | BUTTON_REPORTS_STATE;
	const ToolButtonSpec option_specs[] = {
		{ &tool_option_button[TOOL_OPT_LOCAL_COORDS], MENU_TOOL_LOCAL_COORDS, "Object", TTRC("Use Local Space"), String(), ED_SHORTCUT("spatial_editor/local_coords", TTRC("Use Local Space"), Key::T), ShortcutScope::EDITOR, option_traits },
		{ &tool_option_button[TOOL_OPT_USE_TRACKBALL], MENU_TOOL_USE_TRACKBALL, "Trackball", TTRC("Use Trackball"), String(), ED_SHORTCUT("spatial_editor/trackball", TTRC("Use Trackball"), Key::U), ShortcutScope::EDITOR, option_traits },
		{ &tool_option_button[TOOL_OPT_PRESERVE_CHILDREN_TRANSFORM], MENU_TOOL_PRESERVE_CHILDREN_TRANSFORM, "Pin", TTRC("Preserve Children Transform"), TTRC("When enabled, transforming a node will preserve the global transform of its children.\nThis also applies when editing transform properties in the Inspector."), ED_SHORTCUT("spatial_editor/preserve_children_transform", TTRC("Preserve Children Transform"), Key::P), ShortcutScope::EDITOR, option_traits },
	};
	BoxContainer *option_group = EditorToolbarGroup::create(in_toolbar);
	for (const ToolButtonSpec &spec : option_specs) {
		_add_tool_button(option_group, spec);
	}

	const ToolButtonSpec snap_spec = { &tool_option_button[TOOL_OPT_USE_SNAP], MENU_TOOL_USE_SNAP, "Snap", TTRC("Use Snap"), String(), ED_SHORTCUT("spatial_editor/snap", TTRC("Use Snap"), Key::Y), ShortcutScope::EDITOR, option_traits };
	BoxContainer *snap_group = EditorToolbarGroup::create(in_toolbar);
	_add_tool_button(snap_group, snap_spec);
	_build_snap_menu(snap_group);
}

void Entity3DEditor::_build_snap_menu(BoxContainer *in_group) {
	snap_menu = heap_new(MenuButton);
	in_group->add_child(snap_menu);
	snap_menu->set_tooltip_text(TTRC("Selection options."));
	snap_menu->set_h_size_flags(SIZE_SHRINK_END);
	snap_menu->set_theme_type_variation("FlatMenuButtonNoIconTint");
	snap_menu->set_flat(false);
	snap_menu->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("GuiDropdown")));

	PopupMenu *popup = snap_menu->get_popup();
	popup->set_hide_on_checkable_item_selection(false);
	popup->add_radio_check_item(TTRC("Snap Vertex to Vertex"), MENU_VERTEX_SNAP_BASE_VERTEX);
	popup->set_item_checked(popup->get_item_index(MENU_VERTEX_SNAP_BASE_VERTEX), true);
	popup->add_radio_check_item(TTRC("Snap Origin to Vertex"), MENU_VERTEX_SNAP_BASE_ORIGIN);

	popup->add_separator();
	popup->add_radio_check_item(TTRC("Snap to Mesh Vertices"), MENU_VERTEX_SNAP_SOURCE_MESH);
	popup->set_item_checked(popup->get_item_index(MENU_VERTEX_SNAP_SOURCE_MESH), true);
	popup->add_radio_check_item(TTRC("Snap to Collision Vertices"), MENU_VERTEX_SNAP_SOURCE_COLLISION);

	popup->add_separator();
	popup->add_shortcut(ED_SHORTCUT("spatial_editor/configure_snap", TTRC("Configure Snap...")), MENU_TRANSFORM_CONFIGURE_SNAP);
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditor::_menu_item_pressed));
}

Button *Entity3DEditor::_make_preview_toggle(const char *in_tooltip, const char *in_label, const char *in_icon) {
	Button *button = heap_new(Button);
	button->set_tooltip_text(in_tooltip);
	button->set_toggle_mode(true);
	button->set_accessibility_name(in_label);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_update_preview_environment), CONNECT_DEFERRED);
	// The preview starts on, also when the editor starts without a saved state.
	button->set_pressed(true);
	button->set_button_icon(EditorIconManager::get_icon(StringName(in_icon)));
	return button;
}

void Entity3DEditor::_build_preview_buttons(FlowContainer *in_toolbar) {
	BoxContainer *group = EditorToolbarGroup::create(in_toolbar);

	sun_button = _make_preview_toggle(TTRC("Toggle preview sunlight.\nIf a DirectionalLight3D node is added to the scene, preview sunlight is disabled."), TTRC("Toggle preview sunlight."), "PreviewSun");
	group->add_child(sun_button);

	environ_button = _make_preview_toggle(TTRC("Toggle preview environment.\nIf a WorldEnvironment node is added to the scene, preview environment is disabled."), TTRC("Toggle preview environment."), "PreviewEnvironment");
	group->add_child(environ_button);

	sun_environ_settings = heap_new(Button);
	sun_environ_settings->set_tooltip_text(TTRC("Edit Sun and Environment settings."));
	sun_environ_settings->set_theme_type_variation(SCENE_NAME(FlatButton));
	sun_environ_settings->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_sun_environ_settings_pressed));
	sun_environ_settings->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("GuiDropdown")));
	group->add_child(sun_environ_settings);
}

void Entity3DEditor::_register_view_shortcuts() {
	// The viewports look these shortcuts up by their ids.
	struct ViewShortcut {
		const char *id;
		const char *label;
		Key key;
	};
	const ViewShortcut simple_shortcuts[] = {
		{ "spatial_editor/bottom_view", TTRC("Bottom View"), KeyModifierMask::ALT + Key::KP_7 },
		{ "spatial_editor/top_view", TTRC("Top View"), Key::KP_7 },
		{ "spatial_editor/rear_view", TTRC("Rear View"), KeyModifierMask::ALT + Key::KP_1 },
		{ "spatial_editor/front_view", TTRC("Front View"), Key::KP_1 },
		{ "spatial_editor/left_view", TTRC("Left View"), KeyModifierMask::ALT + Key::KP_3 },
		{ "spatial_editor/right_view", TTRC("Right View"), Key::KP_3 },
		{ "spatial_editor/orbit_view_down", TTRC("Orbit View Down"), Key::KP_2 },
		{ "spatial_editor/orbit_view_left", TTRC("Orbit View Left"), Key::KP_4 },
		{ "spatial_editor/orbit_view_right", TTRC("Orbit View Right"), Key::KP_6 },
		{ "spatial_editor/orbit_view_up", TTRC("Orbit View Up"), Key::KP_8 },
		{ "spatial_editor/orbit_view_180", TTRC("Orbit View 180"), Key::KP_9 },
		{ "spatial_editor/switch_perspective_orthogonal", TTRC("Switch Perspective/Orthogonal View"), Key::KP_5 },
		{ "spatial_editor/insert_anim_key", TTRC("Insert Animation Key"), Key::K },
		{ "spatial_editor/focus_origin", TTRC("Focus Origin"), Key::O },
		{ "spatial_editor/focus_selection", TTRC("Focus Selection"), KeyModifierMask::CMD_OR_CTRL + Key::F },
		{ "spatial_editor/focus_aabb", TTRC("Focus and Frame Selection"), Key::F },
	};
	for (const ViewShortcut &view_shortcut : simple_shortcuts) {
		ED_SHORTCUT(view_shortcut.id, view_shortcut.label, view_shortcut.key);
	}

	// Aligning has several default keys. The macOS keys differ, as Ctrl is taken by the system there.
	const int32_t alt_ctrl = int32_t(KeyModifierMask::ALT | KeyModifierMask::CTRL);
	const int32_t alt_meta = int32_t(KeyModifierMask::ALT | KeyModifierMask::META);
	ED_SHORTCUT_ARRAY("spatial_editor/align_transform_with_view", TTRC("Align Transform with View"), { alt_ctrl | int32_t(Key::KP_0), alt_ctrl | int32_t(Key::M), alt_ctrl | int32_t(Key::G) });
	ED_SHORTCUT_OVERRIDE_ARRAY("spatial_editor/align_transform_with_view", "macos", { alt_meta | int32_t(Key::KP_0), alt_meta | int32_t(Key::G) });

	const ViewShortcut later_shortcuts[] = {
		{ "spatial_editor/align_rotation_with_view", TTRC("Align Rotation with View"), KeyModifierMask::ALT + KeyModifierMask::CMD_OR_CTRL + Key::F },
		{ "spatial_editor/freelook_toggle", TTRC("Toggle Freelook"), KeyModifierMask::SHIFT + Key::F },
		// The plus key is usually reached through the equal key.
		{ "spatial_editor/decrease_fov", TTRC("Decrease Field of View"), KeyModifierMask::CMD_OR_CTRL + Key::EQUAL },
		{ "spatial_editor/increase_fov", TTRC("Increase Field of View"), KeyModifierMask::CMD_OR_CTRL + Key::MINUS },
		{ "spatial_editor/reset_fov", TTRC("Reset Field of View to Default"), KeyModifierMask::CMD_OR_CTRL + Key::KEY_0 },
	};
	for (const ViewShortcut &view_shortcut : later_shortcuts) {
		ED_SHORTCUT(view_shortcut.id, view_shortcut.label, view_shortcut.key);
	}
}

MenuButton *Entity3DEditor::_make_menu_button(BoxContainer *in_group, const char *in_variation) {
	MenuButton *menu = heap_new(MenuButton);
	menu->set_flat(false);
	menu->set_theme_type_variation(in_variation);
	menu->set_switch_on_hover(true);
	menu->set_shortcut_context(tool_dock);
	in_group->add_child(menu);
	return menu;
}

void Entity3DEditor::_build_view_menus(FlowContainer *in_toolbar) {
	BoxContainer *group = EditorToolbarGroup::create(in_toolbar);
	// The menus move from this group into the shelf once both exist.
	tool_shelf = heap_new(EditorToolShelf("editors/spatial/toolbar_hidden_tools"));
	group->add_child(tool_shelf);

	// The preview node and its bounds are what the viewports show while a file is dragged over them.
	preview_node = heap_new(Entity3D);
	preview_bounds = AABB();

	_register_view_shortcuts();

	transform_menu = _make_menu_button(group, "FlatMenuButton");
	transform_menu->set_text(TTRC("Transform"));
	PopupMenu *transform_popup = transform_menu->get_popup();
	transform_popup->add_shortcut(ED_SHORTCUT("spatial_editor/snap_to_floor", TTRC("Snap Object to Floor"), Key::PAGEDOWN), MENU_SNAP_TO_FLOOR);
	transform_popup->add_shortcut(ED_SHORTCUT("spatial_editor/transform_dialog", TTRC("Transform Dialog...")), MENU_TRANSFORM_DIALOG);
	ED_SHORTCUT("spatial_editor/vertex_snap", TTRC("Vertex Snap"), Key::B);
	_update_vertex_snap_tooltips();
	transform_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditor::_menu_item_pressed));

	view_layout_menu = _make_menu_button(group, "FlatMenuButton");
	// TRANSLATORS: Noun, name of the 2D/3D View menus.
	view_layout_menu->set_text(TTRC("View"));
	_fill_tool_shelf();
}

void Entity3DEditor::_build_context_toolbar(FlowContainer *in_toolbar) {
	context_toolbar_panel = heap_new(PanelContainer);
	context_toolbar_hbox = heap_new(HBoxContainer);
	context_toolbar_panel->add_child(context_toolbar_hbox);
	in_toolbar->add_child(context_toolbar_panel);
}

void Entity3DEditor::_build_view_popup() {
	// Layout entries come in the order of EntityPanelRules::ViewLayout.
	const LayoutEntry layouts[] = {
		{ MENU_VIEW_USE_1_VIEWPORT, "spatial_editor/1_viewport", TTRC("1 Viewport"), KeyModifierMask::CMD_OR_CTRL + Key::KEY_1, "Panels1" },
		{ MENU_VIEW_USE_2_VIEWPORTS, "spatial_editor/2_viewports", TTRC("2 Viewports"), KeyModifierMask::CMD_OR_CTRL + Key::KEY_2, "Panels2" },
		{ MENU_VIEW_USE_2_VIEWPORTS_ALT, "spatial_editor/2_viewports_alt", TTRC("2 Viewports (Alt)"), KeyModifierMask::ALT + KeyModifierMask::CMD_OR_CTRL + Key::KEY_2, "Panels2Alt" },
		{ MENU_VIEW_USE_3_VIEWPORTS, "spatial_editor/3_viewports", TTRC("3 Viewports"), KeyModifierMask::CMD_OR_CTRL + Key::KEY_3, "Panels3" },
		{ MENU_VIEW_USE_3_VIEWPORTS_ALT, "spatial_editor/3_viewports_alt", TTRC("3 Viewports (Alt)"), KeyModifierMask::ALT + KeyModifierMask::CMD_OR_CTRL + Key::KEY_3, "Panels3Alt" },
		{ MENU_VIEW_USE_4_VIEWPORTS, "spatial_editor/4_viewports", TTRC("4 Viewports"), KeyModifierMask::CMD_OR_CTRL + Key::KEY_4, "Panels4" },
	};

	// A checkable item keeps the menu open, so several settings can be changed in a row.
	PopupMenu *popup = view_layout_menu->get_popup();
	popup->set_hide_on_checkable_item_selection(false);

	accept = heap_new(AcceptDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(accept);

	for (const LayoutEntry &entry : layouts) {
		popup->add_radio_check_shortcut(ED_SHORTCUT(entry.shortcut_id, entry.label, entry.key, true), entry.menu_id);
	}
	for (const LayoutEntry &entry : layouts) {
		popup->set_item_icon(popup->get_item_index(entry.menu_id), EditorIconManager::get_icon(StringName(entry.icon)));
	}
	popup->add_separator();

	gizmos_menu = heap_new(PopupMenu);
	gizmos_menu->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	gizmos_menu->set_hide_on_checkable_item_selection(false);
	popup->add_submenu_entity_item(TTRC("Gizmos"), gizmos_menu);
	gizmos_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditor::_menu_gizmo_toggled));

	// The ids are the `Side` values, which is also how the setting stores the choice.
	toolbar_side_menu = heap_new(PopupMenu);
	toolbar_side_menu->add_radio_check_item(TTRC("Left"), SIDE_LEFT);
	toolbar_side_menu->add_radio_check_item(TTRC("Top"), SIDE_TOP);
	toolbar_side_menu->add_radio_check_item(TTRC("Right"), SIDE_RIGHT);
	toolbar_side_menu->add_radio_check_item(TTRC("Bottom"), SIDE_BOTTOM);
	popup->add_submenu_entity_item(TTRC("Toolbar Position"), toolbar_side_menu);
	toolbar_side_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditor::_toolbar_side_chosen));

	popup->add_separator();
	popup->add_check_shortcut(ED_SHORTCUT("spatial_editor/view_origin", TTRC("View Origin")), MENU_VIEW_ORIGIN);
	popup->add_check_shortcut(ED_SHORTCUT("spatial_editor/view_grid", TTRC("View Grid"), Key::NUMBERSIGN), MENU_VIEW_GRID);

	popup->add_separator();
	popup->add_submenu_entity_item(TTRC("Preview Translation"), heap_new(EditorTranslationPreviewMenu));

	popup->add_separator();
	popup->add_shortcut(ED_SHORTCUT("spatial_editor/settings", TTRC("Settings...")), MENU_VIEW_CAMERA_SETTINGS);

	popup->set_item_checked(popup->get_item_index(MENU_VIEW_ORIGIN), true);
	popup->set_item_checked(popup->get_item_index(MENU_VIEW_GRID), true);

	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &Entity3DEditor::_menu_item_pressed));
}
