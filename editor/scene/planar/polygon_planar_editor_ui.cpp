/**************************************************************************/
/*  polygon_planar_editor_ui.cpp                                          */

#include "core/object/callable_mp.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/scene/planar/polygon_planar_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/slider.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/split_container.h"
#include "scene/ui/view_panner.h"

namespace {

constexpr const char *SNAP_METADATA = "polygon_2d_uv_editor";

// The range of a slider or a spin box. The value comes last, so the limits do not clamp it.
void set_range_values(Range *in_range, double in_min, double in_max, double in_step, double in_value) {
	in_range->set_min(in_min);
	in_range->set_max(in_max);
	in_range->set_step(in_step);
	in_range->set_value(in_value);
}

// A grid setting box: a whole number of pixels from -256 to 256.
SpinBox *make_grid_spin_box(real_t in_value, const String &in_accessibility_name) {
	SpinBox *box = heap_new(SpinBox);
	set_range_values(box, -256, 256, 1, in_value);
	box->set_format("%s px");
	box->set_accessibility_name(in_accessibility_name);
	return box;
}

// A flat toggle button of the toolbar.
Button *make_toggle_button(const String &in_text, bool in_pressed, const String &in_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_text(in_text);
	button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	button->set_toggle_mode(true);
	button->set_pressed(in_pressed);
	button->set_tooltip_text(in_tooltip);
	return button;
}

} //namespace

void Polygon2DEditor::_load_snap_state() {
	EditorSettings *settings = EditorSettings::get_singleton();
	snap_offset = settings->get_project_metadata(SNAP_METADATA, "snap_offset", Vector2());
	// A power of two makes a better default grid size.
	snap_step = settings->get_project_metadata(SNAP_METADATA, "snap_step", Vector2(8, 8));
	use_snap = settings->get_project_metadata(SNAP_METADATA, "snap_enabled", false);
	snap_show_grid = settings->get_project_metadata(SNAP_METADATA, "show_grid", false);
}

VBoxContainer *Polygon2DEditor::_build_dock() {
	polygon_edit = heap_new(EditorDock);
	polygon_edit->set_name(TTRC("Polygon"));
	polygon_edit->set_icon_name("PolygonDock");
	polygon_edit->set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_polygon_2d_bottom_panel", TTRC("Toggle Polygon Dock")));
	polygon_edit->set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	polygon_edit->set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	polygon_edit->set_global(false);
	polygon_edit->set_transient(true);
	EditorDockManager::get_singleton()->add_dock(polygon_edit);
	polygon_edit->close();

	VBoxContainer *content = heap_new(VBoxContainer);
	polygon_edit->add_child(content);
	return content;
}

void Polygon2DEditor::_add_mode_buttons(HBoxContainer *in_toolbar) {
	const String labels[MODE_MAX] = { TTR("Points"), TTR("Polygons"), TTR("UV"), TTR("Bones") };

	Ref<ButtonGroup> group;
	group.instantiate();
	for (int i = 0; i < MODE_MAX; i++) {
		Button *button = heap_new(Button);
		mode_buttons[i] = button;
		in_toolbar->add_child(button);
		button->set_toggle_mode(true);
		button->set_button_group(group);
		button->connect(SCENE_NAME(pressed), member_callable(this, &Polygon2DEditor::_select_mode).bind(i));
		button->set_text(labels[i]);
	}
}

void Polygon2DEditor::_add_action_buttons(HBoxContainer *in_toolbar) {
	// A tooltip is shown to the user, so it is translated here. The accessibility name is only
	// marked, because the button translates it when it is read.
	struct ActionText {
		String tooltip;
		const char *accessibility_name;
	};
	const ActionText texts[ACTION_MAX] = {
		{ TTR("Create Polygon"), TTRC("Create Polygon") },
		{ TTR("Create Internal Vertex"), TTRC("Create Internal Vertex") },
		{ TTR("Remove Internal Vertex"), TTRC("Remove Internal Vertex") },
		{ String(), TTRC("Move Points") },
		{ TTR("Move Polygon"), TTRC("Move Polygon") },
		{ TTR("Rotate Polygon"), TTRC("Rotate Polygon") },
		{ TTR("Scale Polygon"), TTRC("Scale Polygon") },
		{ TTR("Create a custom polygon. Enables custom polygon rendering."), TTRC("Create a custom polygon. Enables custom polygon rendering.") },
		{ TTR("Remove a custom polygon. If none remain, custom polygon rendering is disabled."), TTRC("Remove a custom polygon. If none remain, custom polygon rendering is disabled.") },
		{ TTR("Paint weights with specified intensity."), TTRC("Paint weights with specified intensity.") },
		{ TTR("Unpaint weights with specified intensity."), TTRC("Unpaint weights with specified intensity.") },
	};

	for (int i = 0; i < ACTION_MAX; i++) {
		Button *button = heap_new(Button);
		action_buttons[i] = button;
		button->set_theme_type_variation(SCENE_NAME(FlatButton));
		button->set_toggle_mode(true);
		in_toolbar->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(this, &Polygon2DEditor::_set_action).bind(i));
		button->set_focus_mode(FOCUS_ACCESSIBILITY);
		button->set_tooltip_text(texts[i].tooltip);
		button->set_accessibility_name(texts[i].accessibility_name);
	}

	// The point tool lists what the modifier keys do.
	const String modifier_name = keycode_get_string(Key::CMD_OR_CTRL);
	// TRANSLATORS: %s is Control or Command key name.
	action_buttons[ACTION_EDIT_POINT]->set_tooltip_text(TTR("Move Points") + "\n" + vformat(TTR("%s: Rotate"), modifier_name) + "\n" + TTR("Shift: Move All") + "\n" + vformat(TTR("%s + Shift: Scale"), modifier_name));
}

void Polygon2DEditor::_add_bone_paint_controls(HBoxContainer *in_toolbar) {
	bone_paint_strength = heap_new(HSlider);
	in_toolbar->add_child(bone_paint_strength);
	bone_paint_strength->set_custom_minimum_size(Size2(75 * EDSCALE, 0));
	bone_paint_strength->set_v_size_flags(SIZE_SHRINK_CENTER);
	set_range_values(bone_paint_strength, 0, 1, 0.01, 0.5);
	bone_paint_strength->set_accessibility_name(TTRC("Strength"));

	bone_paint_radius_label = heap_new(Label(TTR("Radius:")));
	in_toolbar->add_child(bone_paint_radius_label);
	bone_paint_radius = heap_new(SpinBox);
	in_toolbar->add_child(bone_paint_radius);
	set_range_values(bone_paint_radius, 1, 100, 1, 32);
	bone_paint_radius->set_accessibility_name(TTRC("Radius:"));
}

void Polygon2DEditor::_build_canvas(HSplitContainer *in_split) {
	canvas_background = heap_new(Panel);
	in_split->add_child(canvas_background);
	canvas_background->set_clip_contents(true);
	canvas_background->set_custom_minimum_size(Size2(200, 200) * EDSCALE);
	canvas_background->set_h_size_flags(SIZE_EXPAND_FILL);

	preview_polygon = heap_new(Polygon2D);
	canvas_background->add_child(preview_polygon);

	canvas = heap_new(Control);
	canvas_background->add_child(canvas);
	canvas->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
}

void Polygon2DEditor::_add_edit_menu_and_snap_buttons(HBoxContainer *in_toolbar) {
	// The spacer pushes the menu and the snap buttons to the right edge.
	Control *space = heap_new(Control);
	in_toolbar->add_child(space);
	space->set_h_size_flags(SIZE_EXPAND_FILL);

	edit_menu = heap_new(MenuButton);
	in_toolbar->add_child(edit_menu);
	edit_menu->set_flat(false);
	edit_menu->set_theme_type_variation("FlatMenuButton");
	edit_menu->set_text(TTR("Edit"));
	PopupMenu *popup = edit_menu->get_popup();
	popup->add_item(TTR("Copy Polygon to UV"), MENU_POLYGON_TO_UV);
	popup->add_item(TTR("Copy UV to Polygon"), MENU_UV_TO_POLYGON);
	popup->add_separator();
	popup->add_item(TTR("Clear UV"), MENU_UV_CLEAR);
	popup->add_separator();
	popup->add_item(TTR("Grid Settings"), MENU_GRID_SETTINGS);
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &Polygon2DEditor::_edit_menu_option));

	in_toolbar->add_child(heap_new(VSeparator));

	b_snap_enable = make_toggle_button(TTR("Snap"), use_snap, TTR("Enable Snap"));
	in_toolbar->add_child(b_snap_enable);
	b_snap_enable->connect(SCENE_NAME(toggled), member_callable(this, &Polygon2DEditor::_set_use_snap));

	b_snap_grid = make_toggle_button(TTR("Grid"), snap_show_grid, TTR("Show Grid"));
	in_toolbar->add_child(b_snap_grid);
	b_snap_grid->connect(SCENE_NAME(toggled), member_callable(this, &Polygon2DEditor::_set_show_grid));
}

void Polygon2DEditor::_build_grid_settings() {
	grid_settings = heap_new(AcceptDialog);
	grid_settings->set_title(TTR("Configure Grid:"));
	polygon_edit->add_child(grid_settings);
	VBoxContainer *rows = heap_new(VBoxContainer);
	grid_settings->add_child(rows);

	SpinBox *offset_x = make_grid_spin_box(snap_offset.x, TTRC("Grid Offset X:"));
	offset_x->connect(SCENE_NAME(value_changed), member_callable(this, &Polygon2DEditor::_set_snap_off_x));
	rows->add_margin_child(TTR("Grid Offset X:"), offset_x);

	SpinBox *offset_y = make_grid_spin_box(snap_offset.y, TTRC("Grid Offset Y:"));
	offset_y->connect(SCENE_NAME(value_changed), member_callable(this, &Polygon2DEditor::_set_snap_off_y));
	rows->add_margin_child(TTR("Grid Offset Y:"), offset_y);

	SpinBox *step_x = make_grid_spin_box(snap_step.x, TTRC("Grid Step X:"));
	step_x->connect(SCENE_NAME(value_changed), member_callable(this, &Polygon2DEditor::_set_snap_step_x));
	rows->add_margin_child(TTR("Grid Step X:"), step_x);

	SpinBox *step_y = make_grid_spin_box(snap_step.y, TTRC("Grid Step Y:"));
	step_y->connect(SCENE_NAME(value_changed), member_callable(this, &Polygon2DEditor::_set_snap_step_y));
	rows->add_margin_child(TTR("Grid Step Y:"), step_y);
}

void Polygon2DEditor::_build_canvas_controls() {
	zoom_widget = heap_new(EditorZoomWidget);
	canvas->add_child(zoom_widget);
	zoom_widget->set_anchors_and_offsets_preset(Control::PRESET_TOP_LEFT, Control::PRESET_MODE_MINSIZE, 2 * EDSCALE);
	zoom_widget->connect("zoom_changed", member_callable(this, &Polygon2DEditor::_update_zoom_and_pan).bind(true).unbind(1));
	zoom_widget->set_shortcut_context(nullptr);

	// A change of a scroll bar moves the view without changing the zoom.
	const Callable scrolled = member_callable(this, &Polygon2DEditor::_update_zoom_and_pan).bind(false).unbind(1);
	vscroll = heap_new(VScrollBar);
	vscroll->set_step(0.001);
	canvas->add_child(vscroll);
	vscroll->connect(SCENE_NAME(value_changed), scrolled);
	hscroll = heap_new(HScrollBar);
	hscroll->set_step(0.001);
	canvas->add_child(hscroll);
	hscroll->connect(SCENE_NAME(value_changed), scrolled);
}

void Polygon2DEditor::_build_bone_panel(HSplitContainer *in_split) {
	bone_scroll_main_vb = heap_new(VBoxContainer);
	bone_scroll_main_vb->set_custom_minimum_size(Size2(150 * EDSCALE, 0));
	sync_bones = heap_new(Button(TTR("Sync Bones to Polygon")));
	bone_scroll_main_vb->add_child(sync_bones);
	sync_bones->set_h_size_flags(SIZE_SHRINK_BEGIN);
	sync_bones->connect(SCENE_NAME(pressed), member_callable(this, &Polygon2DEditor::_sync_bones));
	in_split->add_child(bone_scroll_main_vb);

	bone_scroll = heap_new(ScrollContainer);
	bone_scroll_main_vb->add_child(bone_scroll);
	bone_scroll->set_h_scroll(false);
	bone_scroll->set_v_scroll(true);
	bone_scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	bone_scroll_vb = heap_new(VBoxContainer);
	bone_scroll->add_child(bone_scroll_vb);
}

Polygon2DEditor::Polygon2DEditor() {
	_load_snap_state();
	selected_action = ACTION_EDIT_POINT;

	VBoxContainer *edit_vbox = _build_dock();

	HBoxContainer *toolbar = heap_new(HBoxContainer);
	_add_mode_buttons(toolbar);
	toolbar->add_child(heap_new(VSeparator));
	edit_vbox->add_child(toolbar);
	_add_action_buttons(toolbar);
	_add_bone_paint_controls(toolbar);

	HSplitContainer *main_split = heap_new(HSplitContainer);
	edit_vbox->add_child(main_split);
	main_split->set_v_size_flags(SIZE_EXPAND_FILL);

	_build_canvas(main_split);
	_add_edit_menu_and_snap_buttons(toolbar);
	_build_grid_settings();
	_build_canvas_controls();
	_build_bone_panel(main_split);

	panner.instantiate();
	panner->set_callbacks(member_callable(this, &Polygon2DEditor::_pan_callback), member_callable(this, &Polygon2DEditor::_zoom_callback));

	canvas->connect(SCENE_NAME(draw), member_callable(this, &Polygon2DEditor::_canvas_draw));
	canvas->connect(SCENE_NAME(gui_input), member_callable(this, &Polygon2DEditor::_canvas_input));
	canvas->connect(SCENE_NAME(focus_exited), member_callable(panner.ptr(), &ViewPanner::release_pan_key));
	canvas->set_focus_mode(FOCUS_CLICK);

	error = heap_new(AcceptDialog);
	error->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(error);
}
