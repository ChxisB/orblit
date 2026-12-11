/**************************************************************************/
/*  canvas_item_editor_layout.cpp                                         */

#include "core/os/keyboard.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/canvas_item_snap_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/translations/editor_translation_preview_button.h"
#include "editor/translations/editor_translation_preview_menu.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "editor/widgets/ui_build_helpers.h"
#include "scene/resources/style_box_texture.h"
#include "scene/stage/timer.h"
#include "scene/ui/button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/subviewport_container.h"
#include "scene/ui/view_panner.h"

namespace {

struct MenuItemRow {
	const char *path; // A null path stands for a separator.
	const char *title = nullptr;
	Key key = Key::NONE;
	int id = 0;
	bool check = false;
};

void add_menu_rows(PopupMenu *in_menu, std::initializer_list<MenuItemRow> in_rows) {
	for (const MenuItemRow &row : in_rows) {
		if (!row.path) {
			in_menu->add_separator();
			continue;
		}
		const Ref<Shortcut> shortcut = ED_SHORTCUT(row.path, row.title, row.key);
		if (row.check) {
			in_menu->add_check_shortcut(shortcut, row.id);
		} else {
			in_menu->add_shortcut(shortcut, row.id);
		}
	}
}

VBoxContainer *new_corner_box(Control::LayoutPreset in_corner, const Point2 &in_end_offset) {
	VBoxContainer *box = heap_new(VBoxContainer);
	box->set_anchors_and_offsets_preset(in_corner);
	box->set_grow_direction_preset(in_corner);
	box->set_end(in_end_offset * EDSCALE);
	return box;
}

void fill_vertically(Control *in_control) {
	in_control->set_v_size_flags(Control::SIZE_EXPAND_FILL);
}

Button *new_flat_button() {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	return button;
}

Button *add_toggle_button(BoxContainer *in_parent, const Ref<Shortcut> &in_shortcut, const Callable &in_on_toggled, Control *in_context) {
	Button *button = new_flat_button();
	in_parent->add_child(button);
	button->set_toggle_mode(true);
	button->connect(SCENE_NAME(toggled), in_on_toggled);
	button->set_shortcut(in_shortcut);
	button->set_shortcut_context(in_context);
	return button;
}

MenuButton *add_menu_button(BoxContainer *in_parent, Control *in_context) {
	MenuButton *menu = add_new_child<MenuButton>(in_parent);
	menu->set_flat(false);
	menu->set_theme_type_variation("FlatMenuButton");
	menu->set_shortcut_context(in_context);
	menu->set_switch_on_hover(true);
	return menu;
}

struct ZoomShortcut {
	const char *path;
	const char *title;
	int32_t keys[4]; // Unused slots stay zero.
};

const ZoomShortcut ZOOM_SHORTCUTS[] = {
	{ "canvas_item_editor/zoom_3.125_percent", TTRC("Zoom to 3.125%"), { int32_t(KeyModifierMask::SHIFT | Key::KEY_5), int32_t(KeyModifierMask::SHIFT | Key::KP_5) } },
	{ "canvas_item_editor/zoom_6.25_percent", TTRC("Zoom to 6.25%"), { int32_t(KeyModifierMask::SHIFT | Key::KEY_4), int32_t(KeyModifierMask::SHIFT | Key::KP_4) } },
	{ "canvas_item_editor/zoom_12.5_percent", TTRC("Zoom to 12.5%"), { int32_t(KeyModifierMask::SHIFT | Key::KEY_3), int32_t(KeyModifierMask::SHIFT | Key::KP_3) } },
	{ "canvas_item_editor/zoom_25_percent", TTRC("Zoom to 25%"), { int32_t(KeyModifierMask::SHIFT | Key::KEY_2), int32_t(KeyModifierMask::SHIFT | Key::KP_2) } },
	{ "canvas_item_editor/zoom_50_percent", TTRC("Zoom to 50%"), { int32_t(KeyModifierMask::SHIFT | Key::KEY_1), int32_t(KeyModifierMask::SHIFT | Key::KP_1) } },
	{ "canvas_item_editor/zoom_100_percent", TTRC("Zoom to 100%"), { int32_t(Key::KEY_1), int32_t(KeyModifierMask::CMD_OR_CTRL | Key::KEY_0), int32_t(Key::KP_1), int32_t(KeyModifierMask::CMD_OR_CTRL | Key::KP_0) } },
	{ "canvas_item_editor/zoom_200_percent", TTRC("Zoom to 200%"), { int32_t(Key::KEY_2), int32_t(Key::KP_2) } },
	{ "canvas_item_editor/zoom_400_percent", TTRC("Zoom to 400%"), { int32_t(Key::KEY_3), int32_t(Key::KP_3) } },
	{ "canvas_item_editor/zoom_800_percent", TTRC("Zoom to 800%"), { int32_t(Key::KEY_4), int32_t(Key::KP_4) } },
	{ "canvas_item_editor/zoom_1600_percent", TTRC("Zoom to 1600%"), { int32_t(Key::KEY_5), int32_t(Key::KP_5) } },
};

} // namespace

CanvasItemEditor::CanvasItemEditor() {
	set_name(TTRC("2D"));
	set_icon_name("2D");
	set_available_layouts(EditorDock::DOCK_LAYOUT_MAIN_SCREEN | EditorDock::DOCK_LAYOUT_FLOATING);
	set_default_slot(EditorDock::DOCK_SLOT_MAIN_SCREEN);
	set_dock_shortcut(ED_GET_SHORTCUT("editor/editor_2d"));
	set_allow_switch_screen(true);

	editor_selection = EditorNode::get_singleton()->get_editor_selection();
	editor_selection->add_editor_plugin(this);
	connect_signal_links(editor_selection, {
												   { "selection_changed", member_callable((CanvasItem *)this, &CanvasItem::queue_redraw) },
												   { "selection_changed", member_callable(this, &CanvasItemEditor::_selection_changed) },
										   });

	HFlowContainer *main_flow = _build_frame();
	// The toolbars are split into groups so they wrap onto several lines as the window narrows.
	BoxContainer *input_hbox = EditorToolbarGroup::create(main_flow);

	_define_zoom_shortcuts();
	_build_view_controls();
	_build_viewport();
	_build_manipulator();
	_build_tool_buttons(input_hbox);
	_build_selection_buttons(EditorToolbarGroup::create(main_flow));
	_build_snap_toolbar(main_flow);
	_build_skeleton_menu(main_flow);
	_build_view_menu(main_flow);
	_build_animation_controls(main_flow);
	_build_popups();

	skeleton_menu->get_popup()->set_item_checked(skeleton_menu->get_popup()->get_item_index(SKELETON_SHOW_BONES), true);

	singleton = this;

	set_shortcut_input_enabled(true);
	clear(); // Fills in the default values.

	// Updates the menu checkboxes once the state is loaded.
	member_callable(this, &CanvasItemEditor::set_state).call_deferred(get_state());
}

HFlowContainer *CanvasItemEditor::_build_frame() {
	VBoxContainer *main_vb = add_new_child<VBoxContainer>(this);

	MarginContainer *toolbar_margin = add_new_child<MarginContainer>(main_vb);
	toolbar_margin->set_theme_type_variation("MainToolBarMargin");
	HFlowContainer *main_flow = add_new_child<HFlowContainer>(toolbar_margin);

	bottom_split = add_new_child<VSplitContainer>(main_vb);
	fill_vertically(bottom_split);
	left_panel_split = add_new_child<HSplitContainer>(bottom_split);
	fill_vertically(left_panel_split);
	right_panel_split = add_new_child<HSplitContainer>(left_panel_split);
	fill_vertically(right_panel_split);

	viewport_scrollable = add_new_child<Control>(right_panel_split);
	viewport_scrollable->set_mouse_filter(MOUSE_FILTER_PASS);
	viewport_scrollable->set_clip_contents(true);
	viewport_scrollable->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	viewport_scrollable->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	viewport_scrollable->connect(SCENE_NAME(draw), member_callable(this, &CanvasItemEditor::_update_scrollbars));

	SubViewportContainer *scene_tree = add_new_child<SubViewportContainer>(viewport_scrollable);
	scene_tree->set_stretch(true);
	scene_tree->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	scene_tree->add_child(EditorNode::get_singleton()->get_scene_root());

	controls_vb = heap_new(VBoxContainer);
	controls_vb->set_begin(Point2(5, 5) * EDSCALE);
	info_panel_container = new_corner_box(Control::PRESET_BOTTOM_RIGHT, Point2(5, -5));
	frame_time_panel_container = new_corner_box(Control::PRESET_TOP_RIGHT, Point2(5, 5));
	return main_flow;
}

// The zoom widget reads these, so they exist before it is built.
void CanvasItemEditor::_define_zoom_shortcuts() {
	ED_SHORTCUT("canvas_item_editor/cancel_transform", TTRC("Cancel Transformation"), Key::ESCAPE);

	for (const ZoomShortcut &row : ZOOM_SHORTCUTS) {
		PackedInt32Array keys;
		for (const int32_t key : row.keys) {
			if (key != 0) {
				keys.push_back(key);
			}
		}
		ED_SHORTCUT_ARRAY(row.path, row.title, keys);
	}
}

void CanvasItemEditor::_build_view_controls() {
	HBoxContainer *controls_hb = add_new_child<HBoxContainer>(controls_vb);

	button_center_view = add_new_child<Button>(controls_hb);
	button_center_view->set_flat(true);
	button_center_view->set_tooltip_text(TTR("Center View"));
	button_center_view->connect(SCENE_NAME(pressed), member_callable(this, &CanvasItemEditor::_popup_callback).bind(VIEW_CENTER_TO_SELECTION));

	// The preset is applied before the widget has a parent, as the layout expects.
	zoom_widget = heap_new(EditorZoomWidget);
	zoom_widget->set_anchors_and_offsets_preset(Control::PRESET_TOP_LEFT, Control::PRESET_MODE_MINSIZE, 2 * EDSCALE);
	zoom_widget->set_shortcut_context(this);
	controls_hb->add_child(zoom_widget);
	zoom_widget->connect("zoom_changed", member_callable(this, &CanvasItemEditor::_update_zoom));

	EditorTranslationPreviewButton *translation_preview_button = add_new_child<EditorTranslationPreviewButton>(controls_hb);
	translation_preview_button->set_flat(true);
	translation_preview_button->add_theme_constant_override("outline_size", Math::ceil(2 * EDSCALE));
	translation_preview_button->add_theme_color_override("font_outline_color", Color(0, 0, 0));
	translation_preview_button->add_theme_color_override(SCENE_NAME(font_color), Color(1, 1, 1));
}

void CanvasItemEditor::_build_viewport() {
	panner.instantiate();
	panner->set_callbacks(member_callable(this, &CanvasItemEditor::_pan_callback), member_callable(this, &CanvasItemEditor::_zoom_callback));

	viewport = heap_new(CanvasItemEditorViewport(this));
	viewport->set_mouse_filter(MOUSE_FILTER_PASS);
	viewport->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	viewport->set_clip_contents(true);
	viewport->set_focus_mode(FOCUS_ALL);
	viewport_scrollable->add_child(viewport);
	connect_signal_links(viewport, {
										   { SCENE_NAME(draw), member_callable(this, &CanvasItemEditor::_draw_viewport) },
										   { SCENE_NAME(gui_input), member_callable(this, &CanvasItemEditor::_gui_input_viewport) },
										   { SCENE_NAME(focus_exited), member_callable(panner.ptr(), &ViewPanner::release_pan_key) },
								   });

	const Callable on_scroll = member_callable(this, &CanvasItemEditor::_update_scroll);
	h_scroll = add_new_child<HScrollBar>(viewport);
	h_scroll->connect(SCENE_NAME(value_changed), on_scroll);
	h_scroll->hide();
	v_scroll = add_new_child<VScrollBar>(viewport);
	v_scroll->connect(SCENE_NAME(value_changed), on_scroll);
	v_scroll->hide();

	viewport->add_child(controls_vb);
	viewport->add_child(info_panel_container);
	viewport->add_child(frame_time_panel_container);
}

void CanvasItemEditor::_build_manipulator() {
	ci_manipulator.instantiate();
	ci_manipulator->set_editor_mode_enabled(true);
	// The toolbar button starts pressed, so the manipulator starts in local space too.
	ci_manipulator->set_local_space_enabled(true);
	ci_manipulator->set_scale(EDSCALE);
	// Pixel snapping stays on even when pixel snap rendering is off in the project settings.
	// It keeps 2D nodes off subpixel coordinates, which looks crisper.
	ci_manipulator->set_snap_mode(SNAP_NODE_PARENT | SNAP_NODE_ANCHORS | SNAP_NODE_SIDES | SNAP_NODE_CENTER | SNAP_OTHER_NODES | SNAP_GUIDES | SNAP_PIXEL);

	connect_signal_links(ci_manipulator.ptr(), {
													   { "box_selected", member_callable(this, &CanvasItemEditor::_box_selected) },
													   { "box_selection_updated", member_callable(this, &CanvasItemEditor::_box_selection_updated) },
													   { "clear_selection_requested", member_callable(this, &CanvasItemEditor::_clear_selection_requested) },
													   { "selection_menu_requested", member_callable(this, &CanvasItemEditor::_selection_menu_requested) },
													   { "update_canvas_requested", member_callable((CanvasItem *)viewport, &CanvasItem::queue_redraw) },
													   { "tool_menu_requested", member_callable(this, &CanvasItemEditor::_tool_menu_requested) },
													   { "scene_double_clicked", member_callable(EditorNode::get_singleton(), &EditorNode::open_scene).bind(false, false, false) },
													   { "save_canvas_state_requested", member_callable(this, &CanvasItemEditor::_save_canvas_state_requested) },
													   { "restore_canvas_state_requested", member_callable(this, &CanvasItemEditor::_restore_canvas_state_requested) },
													   { "commit_canvas_state_requested", member_callable(this, &CanvasItemEditor::_commit_canvas_state_requested) },
													   { "commit_guide_meta_requested", member_callable(this, &CanvasItemEditor::_commit_guide_meta_requested) },
													   { "cursor_shape_changed", member_callable(this, &CanvasItemEditor::_update_cursor) },
													   { "warning_emitted", member_callable(EditorToaster::get_singleton(), &EditorToaster::popup_str).bind(EditorToaster::SEVERITY_WARNING, "") },
											   });
}

void CanvasItemEditor::_build_tool_buttons(BoxContainer *in_hbox) {
	struct ToolRow {
		Button *CanvasItemEditor::*slot; // A null slot stands for a separator.
		CanvasItemManipulator::Tool tool{};
		const char *accessibility_name = nullptr;
		const char *shortcut_path = nullptr; // A null path means the button has no shortcut.
		const char *shortcut_title = nullptr;
		Key key = Key::NONE;
		bool physical_key = false;
		bool plain_tooltip = false;
		bool starts_pressed = false;
	};
	static const ToolRow rows[] = {
		{ &CanvasItemEditor::select_button, CanvasItemManipulator::TOOL_SELECT, TTRC("Select Mode"), "canvas_item_editor/select_mode", TTRC("Select Mode"), Key::Q, true, true, true },
		{ &CanvasItemEditor::scene_paint_button, CanvasItemManipulator::TOOL_SCENE_PAINT, TTRC("Scene Paint Mode"), "canvas_item_editor/scene_paint_mode", TTRC("Scene Paint Mode"), Key::B, true, false, false },
		{ nullptr },
		{ &CanvasItemEditor::move_button, CanvasItemManipulator::TOOL_MOVE, TTRC("Move Mode"), "canvas_item_editor/move_mode", TTRC("Move Mode"), Key::W, true, false, false },
		{ &CanvasItemEditor::rotate_button, CanvasItemManipulator::TOOL_ROTATE, TTRC("Rotate Mode"), "canvas_item_editor/rotate_mode", TTRC("Rotate Mode"), Key::E, true, false, false },
		{ &CanvasItemEditor::scale_button, CanvasItemManipulator::TOOL_SCALE, TTRC("Scale Mode"), "canvas_item_editor/scale_mode", TTRC("Scale Mode"), Key::R, true, false, false },
		{ nullptr },
		{ &CanvasItemEditor::list_select_button, CanvasItemManipulator::TOOL_LIST_SELECT, TTRC("List Selectable Nodes"), nullptr, nullptr, Key::NONE, false, false, false },
		{ &CanvasItemEditor::pivot_button, CanvasItemManipulator::TOOL_EDIT_PIVOT, TTRC("Change Pivot"), nullptr, nullptr, Key::NONE, false, true, false },
		{ &CanvasItemEditor::pan_button, CanvasItemManipulator::TOOL_PAN, TTRC("Pan View"), "canvas_item_editor/pan_mode", TTRC("Pan Mode"), Key::G, false, false, false },
		{ &CanvasItemEditor::ruler_button, CanvasItemManipulator::TOOL_RULER, TTRC("Ruler Mode"), "canvas_item_editor/ruler_mode", TTRC("Ruler Mode"), Key::M, false, false, false },
	};

	for (const ToolRow &row : rows) {
		if (!row.slot) {
			add_new_child<VSeparator>(in_hbox)->set_theme_type_variation("VSeparatorButtonGroup");
			continue;
		}
		Button *button = new_flat_button();
		this->*row.slot = button;
		if (row.plain_tooltip) {
			button->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		}
		in_hbox->add_child(button);
		button->set_toggle_mode(true);
		button->connect(SCENE_NAME(pressed), member_callable(this, &CanvasItemEditor::_button_tool_select).bind(row.tool));
		if (row.starts_pressed) {
			button->set_pressed(true);
		}
		if (row.shortcut_path) {
			button->set_shortcut(ED_SHORTCUT(row.shortcut_path, row.shortcut_title, row.key, row.physical_key));
			button->set_shortcut_context(this);
		}
		button->set_accessibility_name(row.accessibility_name);
	}
}

void CanvasItemEditor::_build_selection_buttons(BoxContainer *in_hbox) {
	struct SelectionRow {
		Button *CanvasItemEditor::*slot;
		const char *accessibility_name;
		int op;
		const char *tooltip;
		const char *shortcut_id;
	};
	static const SelectionRow rows[] = {
		{ &CanvasItemEditor::lock_button, TTRC("Lock"), LOCK_SELECTED, TTRC("Lock selected node, preventing selection and movement."), "editor/lock_selected_nodes" },
		{ &CanvasItemEditor::unlock_button, TTRC("Unlock"), UNLOCK_SELECTED, TTRC("Unlock selected node, allowing selection and movement."), "editor/unlock_selected_nodes" },
		{ &CanvasItemEditor::group_button, TTRC("Group"), GROUP_SELECTED, TTRC("Groups the selected node with its children. This causes the parent to be selected when any child node is clicked in 2D and 3D view."), "editor/group_selected_nodes" },
		{ &CanvasItemEditor::ungroup_button, TTRC("Ungroup"), UNGROUP_SELECTED, TTRC("Ungroups the selected node from its children. Child nodes will be individual items in 2D and 3D view."), "editor/ungroup_selected_nodes" },
	};

	for (const SelectionRow &row : rows) {
		Button *button = new_flat_button();
		this->*row.slot = button;
		button->set_accessibility_name(row.accessibility_name);
		in_hbox->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(this, &CanvasItemEditor::_popup_callback).bind(row.op));
		button->set_tooltip_text(row.tooltip);
		// The shortcut has no context, so it also works while the scene tree dock has focus.
		button->set_shortcut(ED_GET_SHORTCUT(row.shortcut_id));
	}
}

// A popup that reports its item ids to the editor's menu handler.
void CanvasItemEditor::_wire_action_popup(PopupMenu *in_popup, bool in_stay_open) {
	in_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &CanvasItemEditor::_popup_callback));
	if (in_stay_open) {
		in_popup->set_hide_on_checkable_item_selection(false);
	}
}

void CanvasItemEditor::_build_snap_toolbar(HFlowContainer *in_flow) {
	local_space_button = add_toggle_button(EditorToolbarGroup::create(in_flow), ED_SHORTCUT("canvas_item_editor/use_local_space", TTRC("Use Local Space"), Key::T), member_callable(this, &CanvasItemEditor::_button_toggle_local_space), this);
	local_space_button->set_pressed_no_signal(true);
	local_space_button->set_accessibility_name(TTRC("Use Local Space"));

	BoxContainer *snap_hbox = EditorToolbarGroup::create(in_flow);
	smart_snap_button = add_toggle_button(snap_hbox, ED_SHORTCUT("canvas_item_editor/use_smart_snap", TTRC("Use Smart Snap"), KeyModifierMask::SHIFT | Key::S), member_callable(this, &CanvasItemEditor::_button_toggle_smart_snap), this);
	grid_snap_button = add_toggle_button(snap_hbox, ED_SHORTCUT("canvas_item_editor/use_grid_snap", TTRC("Use Grid Snap"), KeyModifierMask::SHIFT | Key::G), member_callable(this, &CanvasItemEditor::_button_toggle_grid_snap), this);

	snap_config_menu = add_menu_button(snap_hbox, this);
	snap_config_menu->set_h_size_flags(SIZE_SHRINK_END);
	snap_config_menu->set_tooltip_text(TTRC("Snapping Options"));

	PopupMenu *config = snap_config_menu->get_popup();
	_wire_action_popup(config, true);
	add_menu_rows(config, {
								  { "canvas_item_editor/use_rotation_snap", TTRC("Use Rotation Snap"), Key::NONE, SNAP_USE_ROTATION, true },
								  { "canvas_item_editor/use_scale_snap", TTRC("Use Scale Snap"), Key::NONE, SNAP_USE_SCALE, true },
								  { "canvas_item_editor/snap_relative", TTRC("Snap Relative"), Key::NONE, SNAP_RELATIVE, true },
								  { "canvas_item_editor/use_pixel_snap", TTRC("Use Pixel Snap"), Key::NONE, SNAP_USE_PIXEL, true },
						  });

	smartsnap_config_popup = heap_new(PopupMenu);
	_wire_action_popup(smartsnap_config_popup, true);
	add_menu_rows(smartsnap_config_popup, {
												  { "canvas_item_editor/snap_node_parent", TTRC("Snap to Parent"), Key::NONE, SNAP_USE_NODE_PARENT, true },
												  { "canvas_item_editor/snap_node_anchors", TTRC("Snap to Node Anchor"), Key::NONE, SNAP_USE_NODE_ANCHORS, true },
												  { "canvas_item_editor/snap_node_sides", TTRC("Snap to Node Sides"), Key::NONE, SNAP_USE_NODE_SIDES, true },
												  { "canvas_item_editor/snap_node_center", TTRC("Snap to Node Center"), Key::NONE, SNAP_USE_NODE_CENTER, true },
												  { "canvas_item_editor/snap_other_nodes", TTRC("Snap to Other Nodes"), Key::NONE, SNAP_USE_OTHER_NODES, true },
												  { "canvas_item_editor/snap_guides", TTRC("Snap to Guides"), Key::NONE, SNAP_USE_GUIDES, true },
										  });
	config->add_submenu_entity_item(TTRC("Smart Snapping"), smartsnap_config_popup);

	add_menu_rows(config, {
								  { nullptr },
								  { "canvas_item_editor/configure_snap", TTRC("Configure Snap..."), Key::NONE, SNAP_CONFIGURE, false },
						  });
}

void CanvasItemEditor::_build_skeleton_menu(HFlowContainer *in_flow) {
	skeleton_menu = add_menu_button(EditorToolbarGroup::create(in_flow), this);
	skeleton_menu->set_tooltip_text(TTRC("Skeleton Options"));

	PopupMenu *popup = skeleton_menu->get_popup();
	popup->set_hide_on_checkable_item_selection(false);
	add_menu_rows(popup, {
								 { "canvas_item_editor/skeleton_show_bones", TTRC("Show Bones"), Key::NONE, SKELETON_SHOW_BONES, false },
								 { nullptr },
								 { "canvas_item_editor/skeleton_make_bones", TTRC("Make Bone2D Node(s) from Node(s)"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::B, SKELETON_MAKE_BONES, false },
						 });
	_wire_action_popup(popup, false);
}

void CanvasItemEditor::_build_view_menu(HFlowContainer *in_flow) {
	view_menu = add_menu_button(EditorToolbarGroup::create(in_flow), this);
	// TRANSLATORS: Noun, name of the 2D/3D View menus.
	view_menu->set_text(TTRC("View"));

	PopupMenu *popup = view_menu->get_popup();
	_wire_action_popup(popup, true);
	popup->connect("about_to_popup", member_callable(this, &CanvasItemEditor::_prepare_view_menu));

	grid_menu = heap_new(PopupMenu);
	connect_signal_links(grid_menu, {
											{ "about_to_popup", member_callable(this, &CanvasItemEditor::_prepare_grid_menu) },
											{ SCENE_NAME(id_pressed), member_callable(this, &CanvasItemEditor::_on_grid_menu_id_pressed) },
									});
	grid_menu->add_radio_check_item(TTRC("Show"), GRID_VISIBILITY_SHOW);
	grid_menu->add_radio_check_item(TTRC("Show When Snapping"), GRID_VISIBILITY_SHOW_WHEN_SNAPPING);
	grid_menu->add_radio_check_item(TTRC("Hide"), GRID_VISIBILITY_HIDE);
	grid_menu->add_separator();
	grid_menu->add_shortcut(ED_SHORTCUT("canvas_item_editor/toggle_grid", TTRC("Toggle Grid"), KeyModifierMask::CMD_OR_CTRL | Key::APOSTROPHE));
	popup->add_submenu_entity_item(TTRC("Grid"), grid_menu);

	add_menu_rows(popup, {
								 { "canvas_item_editor/show_helpers", TTRC("Show Helpers"), KeyModifierMask::SHIFT | Key::H, SHOW_HELPERS, true },
								 { "canvas_item_editor/show_rulers", TTRC("Show Rulers"), Key::NONE, SHOW_RULERS, true },
								 { "canvas_item_editor/show_guides", TTRC("Show Guides"), Key::Y, SHOW_GUIDES, true },
								 { "canvas_item_editor/show_origin", TTRC("Show Origin"), Key::NONE, SHOW_ORIGIN, true },
								 { "canvas_item_editor/show_viewport", TTRC("Show Viewport"), Key::NONE, SHOW_VIEWPORT, true },
								 { "canvas_item_editor/show_information", TTRC("Show Information"), Key::NONE, SHOW_INFORMATION, true },
								 { "canvas_item_editor/show_frame_time", TTRC("Show Frame Time"), Key::NONE, SHOW_FRAME_TIME, true },
								 { nullptr },
						 });

	gizmos_menu = heap_new(PopupMenu);
	gizmos_menu->set_name("GizmosMenu");
	_wire_action_popup(gizmos_menu, true);
	add_menu_rows(gizmos_menu, {
									   { "canvas_item_editor/show_position_gizmos", TTRC("Position"), Key::NONE, SHOW_POSITION_GIZMOS, true },
									   { "canvas_item_editor/show_lock_gizmos", TTRC("Lock"), Key::NONE, SHOW_LOCK_GIZMOS, true },
									   { "canvas_item_editor/show_group_gizmos", TTRC("Group"), Key::NONE, SHOW_GROUP_GIZMOS, true },
									   { "canvas_item_editor/show_transformation_gizmos", TTRC("Transformation"), Key::NONE, SHOW_TRANSFORMATION_GIZMOS, true },
							   });
	popup->add_submenu_entity_item(TTRC("Gizmos"), gizmos_menu);

	add_menu_rows(popup, {
								 { nullptr },
								 { "canvas_item_editor/center_selection", TTRC("Center Selection"), Key::F, VIEW_CENTER_TO_SELECTION, false },
								 { "canvas_item_editor/frame_selection", TTRC("Frame Selection"), KeyModifierMask::SHIFT | Key::F, VIEW_FRAME_TO_SELECTION, false },
								 { "canvas_item_editor/clear_guides", TTRC("Clear Guides"), Key::NONE, CLEAR_GUIDES, false },
								 { nullptr },
								 { "canvas_item_editor/auto_resample_canvas_items", TTRC("Auto Resample CanvasItems"), Key::NONE, AUTO_RESAMPLE_CANVAS_ITEMS, true },
						 });
	auto_resampling_enabled = EditorSettings::get_singleton()->get_project_metadata("2d_editor", "auto_resampling_enabled", true);
	popup->set_item_checked(popup->get_item_index(AUTO_RESAMPLE_CANVAS_ITEMS), auto_resampling_enabled);
	add_menu_rows(popup, { { "canvas_item_editor/preview_canvas_scale", TTRC("Preview Canvas Scale"), Key::NONE, PREVIEW_CANVAS_SCALE, true } });

	theme_menu = heap_new(PopupMenu);
	theme_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &CanvasItemEditor::_switch_theme_preview));
	theme_menu->add_radio_check_item(TTRC("Project theme"), THEME_PREVIEW_PROJECT);
	theme_menu->add_radio_check_item(TTRC("Editor theme"), THEME_PREVIEW_EDITOR);
	theme_menu->add_radio_check_item(TTRC("Default theme"), THEME_PREVIEW_DEFAULT);
	popup->add_submenu_entity_item(TTRC("Preview Theme"), theme_menu);

	theme_preview = (ThemePreviewMode)(int)EditorSettings::get_singleton()->get_project_metadata("2d_editor", "theme_preview", THEME_PREVIEW_PROJECT);
	for (int i = 0; i < THEME_PREVIEW_MAX; i++) {
		theme_menu->set_item_checked(i, i == theme_preview);
	}

	popup->add_submenu_entity_item(TTRC("Preview Translation"), heap_new(EditorTranslationPreviewMenu));
}

void CanvasItemEditor::_build_animation_controls(HFlowContainer *in_flow) {
	in_flow->add_child(heap_new(VSeparator));

	context_toolbar_panel = add_new_child<PanelContainer>(in_flow);
	context_toolbar_hbox = add_new_child<HBoxContainer>(context_toolbar_panel);

	animation_hb = heap_new(HBoxContainer);
	add_control_to_menu_panel(animation_hb);
	animation_hb->hide();

	// The keying buttons share one look and report to the menu handler.
	const auto add_keying_button = [this](const char *in_tooltip, bool in_toggle, bool in_pressed) {
		Button *button = new_flat_button();
		if (in_toggle) {
			button->set_toggle_mode(true);
		}
		if (in_pressed) {
			button->set_pressed(true);
		}
		button->set_focus_mode(FOCUS_ACCESSIBILITY);
		button->set_tooltip_text(in_tooltip);
		animation_hb->add_child(button);
		return button;
	};
	const auto report_to_menu = [this](Button *in_button, int in_op) {
		in_button->connect(SCENE_NAME(pressed), member_callable(this, &CanvasItemEditor::_popup_callback).bind(in_op));
	};

	key_loc_button = add_keying_button(TTRC("Translation mask for inserting keys."), true, true);
	report_to_menu(key_loc_button, ANIM_INSERT_POS);
	key_rot_button = add_keying_button(TTRC("Rotation mask for inserting keys."), true, true);
	report_to_menu(key_rot_button, ANIM_INSERT_ROT);
	key_scale_button = add_keying_button(TTRC("Scale mask for inserting keys."), true, false);
	report_to_menu(key_scale_button, ANIM_INSERT_SCALE);

	key_insert_button = add_keying_button(TTRC("Insert keys (based on mask)."), false, false);
	report_to_menu(key_insert_button, ANIM_INSERT_KEY);
	key_insert_button->set_shortcut(ED_SHORTCUT("canvas_item_editor/anim_insert_key", TTRC("Insert Key"), Key::INSERT));
	key_insert_button->set_shortcut_context(this);

	key_auto_insert_button = add_keying_button(TTRC("Auto insert keys when objects are translated, rotated or scaled (based on mask).\nKeys are only added to existing tracks, no new tracks will be created.\nKeys must be inserted manually for the first time."), true, false);
	key_auto_insert_button->set_shortcut(ED_SHORTCUT("canvas_item_editor/anim_auto_insert_key", TTRC("Auto Insert Key")));
	key_auto_insert_button->set_accessibility_name(TTRC("Auto Insert Key"));
	key_auto_insert_button->set_shortcut_context(this);

	animation_menu = add_menu_button(animation_hb, this);
	animation_menu->set_tooltip_text(TTRC("Animation Key and Pose Options"));
	PopupMenu *popup = animation_menu->get_popup();
	_wire_action_popup(popup, false);
	popup->add_shortcut(ED_GET_SHORTCUT("canvas_item_editor/anim_insert_key"), ANIM_INSERT_KEY);
	add_menu_rows(popup, {
								 { "canvas_item_editor/anim_insert_key_existing_tracks", TTRC("Insert Key (Existing Tracks)"), KeyModifierMask::CMD_OR_CTRL + Key::INSERT, ANIM_INSERT_KEY_EXISTING, false },
								 { nullptr },
								 { "canvas_item_editor/anim_copy_pose", TTRC("Copy Pose"), Key::NONE, ANIM_COPY_POSE, false },
								 { "canvas_item_editor/anim_paste_pose", TTRC("Paste Pose"), Key::NONE, ANIM_PASTE_POSE, false },
								 { "canvas_item_editor/anim_clear_pose", TTRC("Clear Pose"), KeyModifierMask::SHIFT | Key::K, ANIM_CLEAR_POSE, false },
						 });
}

void CanvasItemEditor::_build_popups() {
	snap_dialog = heap_new(SnapDialog);
	snap_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &CanvasItemEditor::_snap_changed));
	add_child(snap_dialog);

	select_sb.instantiate();

	selection_menu = add_new_child<PopupMenu>(this);
	selection_menu->set_min_size(Vector2(100, 0));
	selection_menu->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	selection_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &CanvasItemEditor::_selection_result_pressed));
	selection_menu->connect("popup_hide", member_callable(this, &CanvasItemEditor::_selection_menu_hide), CONNECT_DEFERRED);

	add_node_menu = add_new_child<PopupMenu>(this);
	add_node_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &CanvasItemEditor::_add_node_pressed));

	add_node_dialog = heap_new(CreateDialog);
	add_node_dialog->set_base_type("CanvasItem");
	add_child(add_node_dialog);
	add_node_dialog->connect("create", member_callable(this, &CanvasItemEditor::_create_node));

	resample_timer = add_new_child<Timer>(this);
	resample_timer->set_wait_time(resample_delay);
	resample_timer->set_one_shot(true);
	resample_timer->connect("timeout", member_callable(this, &CanvasItemEditor::_update_oversampling));

	multiply_grid_step_shortcut = ED_SHORTCUT("canvas_item_editor/multiply_grid_step", TTRC("Multiply grid step by 2"), Key::KP_MULTIPLY);
	divide_grid_step_shortcut = ED_SHORTCUT("canvas_item_editor/divide_grid_step", TTRC("Divide grid step by 2"), Key::KP_DIVIDE);
	reset_transform_position_shortcut = ED_SHORTCUT("canvas_item_editor/reset_transform_position", TTRC("Reset Position"), KeyModifierMask::ALT + Key::W);
	reset_transform_rotation_shortcut = ED_SHORTCUT("canvas_item_editor/reset_transform_rotation", TTRC("Reset Rotation"), KeyModifierMask::ALT + Key::E);
	reset_transform_scale_shortcut = ED_SHORTCUT("canvas_item_editor/reset_transform_scale", TTRC("Reset Scale"), KeyModifierMask::ALT + Key::R);
}
