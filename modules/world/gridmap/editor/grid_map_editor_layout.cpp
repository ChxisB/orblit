/**************************************************************************/
/*  grid_map_editor_layout.cpp                                            */

#include "grid_map_editor_plugin.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/separator.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"
#include "systems/rendering/rendering_system.h"

namespace {

// A button of the toolbar, with the shortcut that works while a 3D viewport has the focus.
struct LayoutToolRow {
	Button *GridMapEditor::*button;
	const char *shortcut_id;
	const char *text;
	const char *label;
	Key key;
	int option;
};

struct LayoutThemeIcon {
	Button *GridMapEditor::*button;
	const char *icon;
};

Ref<StandardMaterial3D> layout_make_unshaded_material(const Color &in_albedo) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_albedo(in_albedo);
	material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	return material;
}

// The inner and outer parts of the cursor, the selection and the paste preview are see-through.
// The outer lines are drawn on top of everything else.
Ref<StandardMaterial3D> layout_make_overlay_material(const Color &in_albedo, bool in_on_top) {
	Ref<StandardMaterial3D> material = layout_make_unshaded_material(in_albedo);
	if (in_on_top) {
		material->set_on_top_of_alpha();
	}
	material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	return material;
}

Ref<InputEventMouseButton> layout_make_left_release() {
	Ref<InputEventMouseButton> release;
	release.instantiate();
	release->set_button_index(MouseButton::LEFT);
	return release;
}

RID layout_make_instance(RS *in_rs, const RID &in_mesh, const RID &in_scenario) {
	const RID instance = in_rs->instance_create2(in_mesh, in_scenario);
	in_rs->instance_set_layer_mask(instance, 1 << Entity3DEditorViewport::MISC_TOOL_LAYER);
	return instance;
}

} //namespace

void GridMapEditor::_register_shortcuts() {
	struct FloorShortcut {
		const char *id;
		const char *text;
		Key key;
		bool physical;
	};
	static const FloorShortcut shortcuts[] = {
		{ "grid_map/previous_floor", TTRC("Previous Floor"), Key::KEY_1, true },
		{ "grid_map/next_floor", TTRC("Next Floor"), Key::KEY_3, true },
		{ "grid_map/edit_x_axis", TTRC("Edit X Axis"), KeyModifierMask::SHIFT + Key::Z, true },
		{ "grid_map/edit_y_axis", TTRC("Edit Y Axis"), KeyModifierMask::SHIFT + Key::X, true },
		{ "grid_map/edit_z_axis", TTRC("Edit Z Axis"), KeyModifierMask::SHIFT + Key::C, true },
		{ "grid_map/keep_selected", TTRC("Keep Selection"), Key::NONE, false },
		{ "grid_map/clear_rotation", TTRC("Clear Rotation"), KeyModifierMask::ALT | Key::G, true },
	};
	for (const FloorShortcut &entry : shortcuts) {
		ED_SHORTCUT(entry.id, entry.text, entry.key, entry.physical);
	}
}

void GridMapEditor::_build_settings_dialog() {
	settings_dialog = heap_new(ConfirmationDialog);
	settings_dialog->set_title(TTRC("GridMap Settings"));
	add_child(settings_dialog);

	settings_vbc = heap_new(VBoxContainer);
	settings_vbc->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	settings_dialog->add_child(settings_vbc);

	settings_pick_distance = heap_new(SpinBox);
	settings_pick_distance->set_step(1.0f);
	settings_pick_distance->set_max(10000.0f);
	settings_pick_distance->set_min(500.0f);
	settings_pick_distance->set_value(GET_EDITOR_SETTING("editors/grid_map/pick_distance"));
	settings_pick_distance->set_accessibility_name(TTRC("Pick Distance:"));
	settings_vbc->add_margin_child(TTRC("Pick Distance:"), settings_pick_distance);
}

Button *GridMapEditor::_add_tool_button(HBoxContainer *in_row, const Ref<Shortcut> &in_shortcut, const char *in_label) {
	Button *tool = heap_new(Button);
	tool->set_theme_type_variation(SCENE_NAME(FlatButton));
	tool->set_shortcut(in_shortcut);
	if (in_label) {
		tool->set_accessibility_name(in_label);
	}
	in_row->add_child(tool);
	viewport_shortcut_buttons.push_back(tool);
	return tool;
}

void GridMapEditor::_build_mode_buttons(HBoxContainer *in_toolbar) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_toolbar->add_child(row);
	mode_buttons_group.instantiate();

	static const LayoutToolRow modes[] = {
		{ &GridMapEditor::transform_mode_button, "grid_map/transform_tool", TTRC("Transform"), TTRC("Transform"), Key::T, 0 },
		{ &GridMapEditor::select_mode_button, "grid_map/selection_tool", TTRC("Selection"), TTRC("Selection"), Key::Q, 0 },
		{ &GridMapEditor::erase_mode_button, "grid_map/erase_tool", TTRC("Erase"), TTRC("Erase"), Key::W, 0 },
		{ &GridMapEditor::paint_mode_button, "grid_map/paint_tool", TTRC("Paint"), TTRC("Paint"), Key::E, 0 },
		{ &GridMapEditor::pick_mode_button, "grid_map/pick_tool", TTRC("Pick"), TTRC("Pick"), Key::R, 0 },
	};
	for (const LayoutToolRow &mode : modes) {
		Button *tool = _add_tool_button(row, ED_SHORTCUT(mode.shortcut_id, mode.text, mode.key, true), mode.label);
		tool->set_toggle_mode(true);
		tool->set_button_group(mode_buttons_group);
		tool->connect(SCENE_NAME(toggled), member_callable(this, &GridMapEditor::_on_tool_mode_changed).unbind(1));
		this->*mode.button = tool;
		// The transform mode stands apart from the tools that edit cells.
		if (mode.button == &GridMapEditor::transform_mode_button) {
			row->add_child(heap_new(VSeparator));
		}
	}
}

void GridMapEditor::_build_action_buttons(HBoxContainer *in_toolbar) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_toolbar->add_child(row);

	static const LayoutToolRow actions[] = {
		{ &GridMapEditor::fill_action_button, "grid_map/fill_tool", TTRC("Fill"), TTRC("Fill"), Key::Z, MENU_OPTION_SELECTION_FILL },
		{ &GridMapEditor::move_action_button, "grid_map/move_tool", TTRC("Move"), nullptr, Key::X, MENU_OPTION_SELECTION_MOVE },
		{ &GridMapEditor::duplicate_action_button, "grid_map/duplicate_tool", TTRC("Duplicate"), TTRC("Duplicate"), Key::C, MENU_OPTION_SELECTION_DUPLICATE },
		{ &GridMapEditor::delete_action_button, "grid_map/delete_tool", TTRC("Delete"), TTRC("Delete"), Key::V, MENU_OPTION_SELECTION_CLEAR },
	};
	for (const LayoutToolRow &action : actions) {
		Button *tool = _add_tool_button(row, ED_SHORTCUT(action.shortcut_id, action.text, action.key, true), action.label);
		tool->connect(SCENE_NAME(pressed), member_callable(this, &GridMapEditor::_menu_option).bind(action.option));
		this->*action.button = tool;
	}
	// The move button has no name of its own, and the fill button carries it. Readers have heard it that way.
	fill_action_button->set_accessibility_name(TTRC("Move"));
}

void GridMapEditor::_build_rotation_buttons(HBoxContainer *in_toolbar) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_toolbar->add_child(row);

	static const LayoutToolRow turns[] = {
		{ &GridMapEditor::rotate_x_button, "grid_map/cursor_rotate_x", TTRC("Cursor Rotate X"), TTRC("Cursor Rotate X"), Key::A, MENU_OPTION_CURSOR_ROTATE_X },
		{ &GridMapEditor::rotate_y_button, "grid_map/cursor_rotate_y", TTRC("Cursor Rotate Y"), TTRC("Cursor Rotate Y"), Key::S, MENU_OPTION_CURSOR_ROTATE_Y },
		{ &GridMapEditor::rotate_z_button, "grid_map/cursor_rotate_z", TTRC("Cursor Rotate Z"), TTRC("Cursor Rotate Z"), Key::D, MENU_OPTION_CURSOR_ROTATE_Z },
	};
	for (const LayoutToolRow &turn : turns) {
		Button *tool = _add_tool_button(row, ED_SHORTCUT(turn.shortcut_id, turn.text, turn.key, true), turn.label);
		tool->connect(SCENE_NAME(pressed), member_callable(this, &GridMapEditor::_menu_option).bind(turn.option));
		this->*turn.button = tool;
	}

	// This one shares the shortcut that the options menu registered.
	clear_rotation_button = _add_tool_button(row, ED_GET_SHORTCUT("grid_map/clear_rotation"), TTRC("Cursor Reset Rotation"));
	clear_rotation_button->connect(SCENE_NAME(pressed), member_callable(this, &GridMapEditor::_menu_option).bind(MENU_OPTION_CURSOR_CLEAR_ROTATION));
}

void GridMapEditor::_build_floor_and_search(HBoxContainer *in_toolbar) {
	floor = heap_new(SpinBox);
	floor->set_accessibility_name(TTRC("Change Grid Floor:"));
	floor->set_step(1);
	floor->set_max(32767);
	floor->set_min(-32767);
	in_toolbar->add_child(floor);
	floor->get_line_edit()->add_theme_constant_override("minimum_character_width", 2);
	floor->get_line_edit()->set_context_menu_enabled(false);
	floor->connect(SCENE_NAME(value_changed), member_callable(this, &GridMapEditor::_floor_changed));
	floor->connect(SCENE_NAME(mouse_exited), member_callable(this, &GridMapEditor::_floor_mouse_exited));
	floor->get_line_edit()->connect(SCENE_NAME(mouse_exited), member_callable(this, &GridMapEditor::_floor_mouse_exited));

	search_box = heap_new(FilterLineEdit);
	search_box->set_accessibility_name(TTRC("Filter Meshes"));
	search_box->set_placeholder(TTRC("Filter Meshes"));
	search_box->set_h_size_flags(SIZE_EXPAND_FILL);
	search_box->add_theme_constant_override("minimum_character_width", 10);
	in_toolbar->add_child(search_box);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &GridMapEditor::_text_changed));

	zoom_widget = heap_new(EditorZoomWidget);
	in_toolbar->add_child(zoom_widget);
	zoom_widget->set_anchors_and_offsets_preset(Control::PRESET_TOP_LEFT, Control::PRESET_MODE_MINSIZE, 2 * EDSCALE);
	zoom_widget->setup_zoom_limits(0.2, 4);
	zoom_widget->set_zoom(1.0);
	zoom_widget->connect("zoom_changed", member_callable(this, &GridMapEditor::_icon_size_changed));
	zoom_widget->set_shortcut_context(this);
}

void GridMapEditor::_build_view_controls(HBoxContainer *in_toolbar) {
	Ref<ButtonGroup> view_modes;
	view_modes.instantiate();

	struct ViewRow {
		Button *GridMapEditor::*button;
		const char *label;
		DisplayMode mode;
	};
	static const ViewRow views[] = {
		{ &GridMapEditor::mode_thumbnail, TTRC("View as Thumbnails"), DISPLAY_THUMBNAIL },
		{ &GridMapEditor::mode_list, TTRC("View as List"), DISPLAY_LIST },
	};
	for (const ViewRow &view : views) {
		Button *toggle = heap_new(Button);
		toggle->set_theme_type_variation(SCENE_NAME(FlatButton));
		toggle->set_toggle_mode(true);
		toggle->set_accessibility_name(view.label);
		toggle->set_pressed(view.mode == DISPLAY_THUMBNAIL);
		toggle->set_button_group(view_modes);
		in_toolbar->add_child(toggle);
		toggle->connect(SCENE_NAME(pressed), member_callable(this, &GridMapEditor::_set_display_mode).bind(view.mode));
		this->*view.button = toggle;
	}
}

void GridMapEditor::_build_options_menu(HBoxContainer *in_toolbar) {
	options = heap_new(MenuButton);
	options->set_theme_type_variation(SCENE_NAME(FlatButton));
	PopupMenu *popup = options->get_popup();
	const auto set_checked = [popup](int in_id, bool in_checked) {
		popup->set_item_checked(popup->get_item_index(in_id), in_checked);
	};

	popup->add_radio_check_shortcut(ED_GET_SHORTCUT("grid_map/edit_x_axis"), MENU_OPTION_X_AXIS);
	popup->add_radio_check_shortcut(ED_GET_SHORTCUT("grid_map/edit_y_axis"), MENU_OPTION_Y_AXIS);
	popup->add_radio_check_shortcut(ED_GET_SHORTCUT("grid_map/edit_z_axis"), MENU_OPTION_Z_AXIS);
	set_checked(MENU_OPTION_Y_AXIS, true);
	popup->add_check_item(TTRC("Allow Viewport Override"), MENU_OPTION_VIEWPORT_OVERRIDE);
	set_checked(MENU_OPTION_VIEWPORT_OVERRIDE, true);
	popup->add_separator();
	// TRANSLATORS: This is a toggle to select after pasting the new content.
	popup->add_shortcut(ED_GET_SHORTCUT("grid_map/clear_rotation"), MENU_OPTION_CURSOR_CLEAR_ROTATION);
	popup->add_check_shortcut(ED_GET_SHORTCUT("grid_map/keep_selected"), MENU_OPTION_PASTE_SELECTS);
	set_checked(MENU_OPTION_PASTE_SELECTS, true);
	popup->add_separator();
	popup->add_item(TTRC("Settings..."), MENU_OPTION_GRIDMAP_SETTINGS);
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &GridMapEditor::_menu_option));
	in_toolbar->add_child(options);
}

void GridMapEditor::_build_toolbar(VBoxContainer *in_column) {
	toolbar = heap_new(HBoxContainer);
	toolbar->set_h_size_flags(SIZE_EXPAND_FILL);
	in_column->add_child(toolbar);
	viewport_shortcut_buttons.reserve(12);

	_build_mode_buttons(toolbar);
	toolbar->add_child(heap_new(VSeparator));
	_build_action_buttons(toolbar);
	toolbar->add_child(heap_new(VSeparator));
	_build_rotation_buttons(toolbar);

	// A wide empty control pushes the rest of the toolbar to the right edge.
	Control *spacer = heap_new(Control);
	spacer->set_mouse_filter(MOUSE_FILTER_PASS);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	toolbar->add_child(spacer);

	_build_floor_and_search(toolbar);
	_build_view_controls(toolbar);
	_build_options_menu(toolbar);
}

void GridMapEditor::_build_palette(VBoxContainer *in_column) {
	HSplitContainer *split = heap_new(HSplitContainer);
	split->set_split_offset(256 * EDSCALE);
	split->set_h_size_flags(SIZE_EXPAND_FILL);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	in_column->add_child(split);

	categories = heap_new(Tree);
	categories->set_theme_type_variation("TreeSecondary");
	categories->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	categories->set_hide_root(false);
	categories->set_columns(2);
	categories->set_select_mode(Tree::SelectMode::SELECT_ROW);
	categories->set_column_custom_minimum_width(1, 64 * EDSCALE);
	categories->set_column_expand(1, false);
	categories->set_column_expand(0, true);
	categories->hide();
	split->add_child(categories);
	categories->connect(CACHED_NAME("item_activated"), member_callable(this, &GridMapEditor::_on_categories_item_activated));
	categories->connect(SCENE_NAME(item_selected), member_callable(this, &GridMapEditor::update_palette));

	item_palette_mc = heap_new(MarginContainer);
	item_palette_mc->set_theme_type_variation("NoBorderHorizontal");
	split->add_child(item_palette_mc);

	mesh_library_palette = heap_new(ItemList);
	mesh_library_palette->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	mesh_library_palette->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	mesh_library_palette->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	item_palette_mc->add_child(mesh_library_palette);
	search_box->set_forward_control(mesh_library_palette);
	mesh_library_palette->connect(SCENE_NAME(gui_input), member_callable(this, &GridMapEditor::_mesh_library_palette_input));
	mesh_library_palette->connect(SCENE_NAME(item_selected), member_callable(this, &GridMapEditor::_item_selected_cbk));

	info_message = heap_new(Label);
	info_message->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	info_message->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	info_message->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	info_message->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	info_message->set_text(TTRC("Give a MeshLibrary resource to this GridMap to use its meshes."));
	info_message->set_focus_mode(FOCUS_ACCESSIBILITY);
	info_message->set_anchors_and_offsets_preset(PRESET_FULL_RECT, PRESET_MODE_KEEP_SIZE, 8 * EDSCALE);
	mesh_library_palette->add_child(info_message);
}

void GridMapEditor::_build_materials() {
	default_color = Color(0.0, 0.565, 1.0);
	erase_color = Color(1.0, 0.2, 0.2);
	pick_color = Color(1, 0.7, 0);

	cursor_inner_mat = layout_make_overlay_material(Color(default_color, 0.2), false);
	cursor_outer_mat = layout_make_overlay_material(Color(default_color, 0.8), true);
	inner_mat = layout_make_overlay_material(Color(default_color, 0.2), false);
	outer_mat = layout_make_overlay_material(Color(default_color, 0.8), true);

	// The outline of the edited floor is opaque.
	selection_floor_mat = layout_make_unshaded_material(Color(0.80, 0.80, 1.0, 1));
	selection_floor_mat->set_on_top_of_alpha();

	// The grid lines take their fade from the vertex colors.
	indicator_mat = layout_make_unshaded_material(GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/gridmap_grid"));
	indicator_mat->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	indicator_mat->set_flag(StandardMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
	indicator_mat->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
}

void GridMapEditor::_build_cursor_meshes() {
	RS *rs = RS::get_singleton();
	cursor_mesh = rs->mesh_create();
	selection_mesh = rs->mesh_create();
	paste_mesh = rs->mesh_create();

	// The cursor, the selection and the paste preview are the same cube with their own colors.
	struct CubeShape {
		RID mesh;
		Ref<StandardMaterial3D> fill;
		Ref<StandardMaterial3D> edge;
	};
	const CubeShape shapes[] = {
		{ cursor_mesh, cursor_inner_mat, cursor_outer_mat },
		{ selection_mesh, inner_mat, outer_mat },
		{ paste_mesh, inner_mat, outer_mat },
	};

	const GridMapEditorRules::CubeGeometry cube = GridMapEditorRules::get_cube_geometry();
	Array surface;
	surface.resize(RenderingSystemEnums::ARRAY_MAX);
	for (const CubeShape &shape : shapes) {
		surface[RenderingSystemEnums::ARRAY_VERTEX] = cube.triangles;
		rs->mesh_add_surface_from_arrays(shape.mesh, RenderingSystemEnums::PRIMITIVE_TRIANGLES, surface);
		rs->mesh_surface_set_material(shape.mesh, 0, shape.fill->get_rid());

		surface[RenderingSystemEnums::ARRAY_VERTEX] = cube.lines;
		rs->mesh_add_surface_from_arrays(shape.mesh, RenderingSystemEnums::PRIMITIVE_LINES, surface);
		rs->mesh_surface_set_material(shape.mesh, 1, shape.edge->get_rid());
	}

	for (int i = 0; i < 3; i++) {
		surface[RenderingSystemEnums::ARRAY_VERTEX] = cube.plane_outlines[i];
		selection_level_mesh[i] = rs->mesh_create();
		rs->mesh_add_surface_from_arrays(selection_level_mesh[i], RenderingSystemEnums::PRIMITIVE_LINES, surface);
		rs->mesh_surface_set_material(selection_level_mesh[i], 0, selection_floor_mat->get_rid());
	}
}

GridMapEditor::GridMapEditor() {
	set_transient(true);
	set_global(false);
	set_custom_minimum_size(Size2(0, 200 * EDSCALE));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_icon_name("GridMapDock");
	set_name(TTRC("GridMap"));
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_grid_map_bottom_panel", TTRC("Toggle GridMap Dock")));

	_register_shortcuts();
	_build_settings_dialog();

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);
	_build_toolbar(column);
	_build_palette(column);

	for (int &level : edit_floor) {
		level = -1;
	}

	_build_materials();
	_build_cursor_meshes();
	_set_selection(false);
}

GridMapEditor::~GridMapEditor() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	_clear_clipboard_data();

	RS *rs = RS::get_singleton();
	const auto release = [rs](const RID &in_handle) {
		if (in_handle.is_valid()) {
			rs->free_rid(in_handle);
		}
	};
	for (int i = 0; i < 3; i++) {
		release(grid[i]);
		release(grid_instance[i]);
		release(selection_level_instance[i]);
		release(selection_level_mesh[i]);
	}
	for (const RID &handle : { cursor_mesh, cursor_instance, selection_mesh, selection_instance, paste_mesh, paste_instance }) {
		release(handle);
	}
}

void GridMapEditor::_update_theme() {
	static const LayoutThemeIcon tool_icons[] = {
		{ &GridMapEditor::transform_mode_button, "ToolMove" },
		{ &GridMapEditor::select_mode_button, "ToolSelect" },
		{ &GridMapEditor::erase_mode_button, "Eraser" },
		{ &GridMapEditor::paint_mode_button, "Paint" },
		{ &GridMapEditor::pick_mode_button, "ColorPick" },
		{ &GridMapEditor::fill_action_button, "Bucket" },
		{ &GridMapEditor::move_action_button, "ActionCut" },
		{ &GridMapEditor::duplicate_action_button, "ActionCopy" },
		{ &GridMapEditor::delete_action_button, "Clear" },
		{ &GridMapEditor::rotate_x_button, "RotateLeft" },
		{ &GridMapEditor::rotate_y_button, "ToolRotate" },
		{ &GridMapEditor::rotate_z_button, "RotateRight" },
		{ &GridMapEditor::clear_rotation_button, "UndoRedo" },
		{ &GridMapEditor::mode_thumbnail, "FileThumbnail" },
		{ &GridMapEditor::mode_list, "FileList" },
	};
	for (const LayoutThemeIcon &entry : tool_icons) {
		(this->*entry.button)->set_button_icon(get_theme_icon(StringName(entry.icon), EditorStringName(EditorIcons)));
	}
	options->set_button_icon(get_theme_icon(CACHED_NAME("Tools"), EditorStringName(EditorIcons)));
}

void GridMapEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_update_theme();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			const String modifier = keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL);
			const String previous = ED_GET_SHORTCUT("grid_map/previous_floor")->get_as_text();
			const String next = ED_GET_SHORTCUT("grid_map/next_floor")->get_as_text();
			floor->set_tooltip_text(vformat(TTR("Change Grid Floor (%s + Mouse Wheel):\nPrevious Plane (%s)\nNext Plane (%s)\nCan be done while selecting for multi-floor selections."), modifier, previous, next));

			TreeItem *all_items = categories->get_root();
			if (all_items) {
				all_items->set_text(0, TTRC("All"));
			}
		} break;

		case NOTIFICATION_START: {
			RS *rs = RS::get_singleton();
			const RID scenario = get_stage()->get_root()->get_world_3d()->get_scenario();

			for (int i = 0; i < 3; i++) {
				grid[i] = rs->mesh_create();
				grid_instance[i] = layout_make_instance(rs, grid[i], scenario);
				selection_level_instance[i] = layout_make_instance(rs, selection_level_mesh[i], scenario);
			}
			cursor_instance = layout_make_instance(rs, cursor_mesh, scenario);
			rs->instance_set_visible(cursor_instance, false);
			selection_instance = layout_make_instance(rs, selection_mesh, scenario);
			paste_instance = layout_make_instance(rs, paste_mesh, scenario);

			_update_selection_transform();
			_update_paste_indicator();

			last_viewport = Entity3DEditor::get_singleton()->get_editor_viewport(0)->get_viewport_node();
			for (uint32_t i = 0; i < Entity3DEditor::VIEWPORTS_COUNT; i++) {
				Entity3DEditorViewport *viewport = Entity3DEditor::get_singleton()->get_editor_viewport(i);
				viewport->get_controller()->connect("view_state_changed", member_callable(this, &GridMapEditor::_view_state_changed).bind(viewport));
			}
		} break;

		case NOTIFICATION_FRAME: {
			if (!node) {
				return;
			}

			// The grid follows the map when it moves.
			const Transform3D moved = node->get_global_transform();
			if (moved != grid_xform) {
				for (const RID &lines : grid_instance) {
					RS::get_singleton()->instance_set_transform(lines, moved * edit_grid_xform);
				}
				grid_xform = moved;
				_update_cursor_transform();
				// The selection box and the axis follow the new transform as well, in this order.
				_update_selection_transform();
				_update_edit_axis();
			}
		} break;

		case NOTIFICATION_APPLICATION_FOCUS_OUT: {
			if (input_action == INPUT_PAINT || input_action == INPUT_ERASE || input_action == INPUT_SELECT) {
				// A button release ends the stroke, as the editor lost the focus before the player could let go.
				forward_spatial_input_event(nullptr, layout_make_left_release());
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			indicator_mat->set_albedo(GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/gridmap_grid"));
			// The size of the previews may have changed.
			update_palette();
		} break;
	}
}

void GridMapEditor::register_members() {
	ClassRegistry::bind_method("_set_selection", &GridMapEditor::_set_selection);

	ADD_SIGNAL(MethodInfo("overlay_update_requested"));
}
