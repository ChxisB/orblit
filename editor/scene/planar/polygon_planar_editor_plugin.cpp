/**************************************************************************/
/*  polygon_planar_editor_plugin.cpp                                      */

#include "polygon_planar_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/editor_dock.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "scene/planar/skeleton_planar.h"
#include "scene/stage/stage.h"
#include "scene/ui/check_box.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/slider.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/view_panner.h"

using PolygonEditRules::CanvasView;

namespace {

// The icon of each tool button, indexed by the Action value.
const char *const ACTION_ICONS[] = {
	"Edit",
	"EditInternal",
	"RemoveInternal",
	"ToolSelect",
	"ToolMove",
	"ToolRotate",
	"ToolScale",
	"Edit",
	"Close",
	"Bucket",
	"Clear",
};

} //namespace

void Polygon2DEditor::Snapshot::capture(Polygon2D *in_node) {
	uv = in_node->get_uv();
	polygon = in_node->get_polygon();
	internal_vertices = in_node->get_internal_vertex_count();
	colors = in_node->get_vertex_colors();
	bones = in_node->call("_get_bones");
	polygons = in_node->get_polygons();
}

void Polygon2DEditor::Snapshot::restore(Polygon2D *in_node) const {
	in_node->set_uv(uv);
	in_node->set_polygon(polygon);
	in_node->set_internal_vertex_count(internal_vertices);
	in_node->set_vertex_colors(colors);
	in_node->call("_set_bones", bones);
	in_node->set_polygons(polygons);
}

Entity2D *Polygon2DEditor::_get_node() const {
	return node;
}

void Polygon2DEditor::_watch_node(Polygon2D *in_node, bool in_watch) {
	// Every redraw of the polygon can change what the dock and the viewport overlay show.
	CanvasItem *viewport_control = CanvasItemEditor::get_singleton()->get_viewport_control();
	CanvasItem *canvas_node = Object::cast_to<CanvasItem>(canvas);
	const Callable listeners[] = {
		member_callable(canvas_node, &CanvasItem::queue_redraw),
		member_callable(this, &Polygon2DEditor::_update_available_modes),
		member_callable(viewport_control, &CanvasItem::queue_redraw),
	};
	for (const Callable &listener : listeners) {
		if (in_watch) {
			in_node->connect(SCENE_NAME(draw), listener);
		} else {
			in_node->disconnect(SCENE_NAME(draw), listener);
		}
	}
}

void Polygon2DEditor::_set_node(Entity *in_polygon) {
	if (node) {
		_watch_node(node, false);
	}

	node = Object::cast_to<Polygon2D>(in_polygon);
	_update_polygon_editing_state();
	canvas->queue_redraw();
	if (!node) {
		return;
	}

	const bool is_reopened = previous_node == node;
	previous_node = node;
	canvas->set_texture_filter(node->get_texture_filter_in_tree());

	_update_bone_list(node);
	_update_available_modes();
	if (current_mode == MODE_MAX) {
		_select_mode(MODE_POINTS); // The dock opens for the first time.
	}
	// A polygon that is shown again keeps its scroll position and zoom.
	if (!is_reopened) {
		_center_view_on_draw();
	}
	_watch_node(node, true);
}

Vector2 Polygon2DEditor::_get_offset(int in_idx_arg) const {
	return node->get_offset();
}

int Polygon2DEditor::_get_polygon_count() const {
	// A polygon with internal vertices is edited here only, never in the viewport.
	return node->get_internal_vertex_count() > 0 ? 0 : 1;
}

void Polygon2DEditor::_setup_panner() {
	const ViewPanner::ControlScheme scheme = (ViewPanner::ControlScheme)GET_EDITOR_SETTING("editors/panning/sub_editors_panning_scheme").operator int();
	panner->setup(scheme, ED_GET_SHORTCUT("canvas_item_editor/pan_view"), bool(GET_EDITOR_SETTING("editors/panning/simple_panning")));
	panner->setup_warped_panning(polygon_edit, GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
}

void Polygon2DEditor::_place_scroll_bars() {
	vscroll->set_anchors_and_offsets_preset(PRESET_RIGHT_WIDE);
	hscroll->set_anchors_and_offsets_preset(PRESET_BOTTOM_WIDE);
	// Each scroll bar stops short of the other, so they do not overlap in the corner.
	const Size2 hmin = hscroll->get_combined_minimum_size();
	const Size2 vmin = vscroll->get_combined_minimum_size();
	hscroll->set_anchor_and_offset(SIDE_RIGHT, ANCHOR_END, -vmin.width);
	vscroll->set_anchor_and_offset(SIDE_BOTTOM, ANCHOR_END, -hmin.height);
}

void Polygon2DEditor::_notification(int in_what) {
	switch (in_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/panning")) {
				_setup_panner();
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_setup_panner();
		} break;

		case NOTIFICATION_START:
		case NOTIFICATION_THEME_CHANGED: {
			if (in_what == NOTIFICATION_START) {
				for (int i = 0; i < ACTION_MAX; i++) {
					action_buttons[i]->set_button_icon(get_editor_theme_icon(StringName(ACTION_ICONS[i])));
				}
				b_snap_grid->set_button_icon(get_editor_theme_icon(CACHED_NAME("Grid")));
				b_snap_enable->set_button_icon(get_editor_theme_icon(CACHED_NAME("SnapGrid")));
				_place_scroll_bars();
			}
			// Both lists use the look of a tree.
			const Ref<StyleBox> tree_panel = get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree"));
			canvas->add_theme_style_override(SCENE_NAME(panel), tree_panel);
			bone_scroll->add_theme_style_override(SCENE_NAME(panel), tree_panel);
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			// The dock follows the editor: it opens with the editor and closes with it.
			if (!is_visible()) {
				polygon_edit->close();
				break;
			}
			polygon_edit->make_visible();
		} break;
	}
}

void Polygon2DEditor::_show_error(const String &in_text) {
	error->set_text(in_text);
	error->popup_centered();
}

// Bones

void Polygon2DEditor::_sync_bones() {
	const String no_skeleton = TTR("The skeleton property of the Polygon2D does not point to a Skeleton2D node");
	Skeleton2D *skeleton = nullptr;
	if (node->has_entity(node->get_skeleton())) {
		skeleton = Object::cast_to<Skeleton2D>(node->get_entity(node->get_skeleton()));
	} else {
		_show_error(no_skeleton);
	}

	const Array old_bones = node->call("_get_bones");
	node->clear_bones();

	if (skeleton) {
		const int weight_count = node->get_polygon().size();
		for (int i = 0; i < skeleton->get_bone_count(); i++) {
			const EntityPath path = skeleton->get_path_to(skeleton->get_bone(i));
			node->add_bone(path, PolygonEditRules::get_synced_weights(old_bones, path, weight_count));
		}
	} else {
		_show_error(no_skeleton);
	}

	const Array new_bones = node->call("_get_bones");

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Sync Bones"));
	undo_redo->add_undo_method(node, "_set_bones", old_bones);
	undo_redo->add_do_method(node, "_set_bones", new_bones);
	// The bone list is rebuilt for both redo and undo.
	undo_redo->add_undo_method(this, "_update_bone_list", node);
	undo_redo->add_do_method(this, "_update_bone_list", node);
	undo_redo->commit_action();
}

int Polygon2DEditor::_get_selected_bone() const {
	for (int i = 0; i < bone_scroll_vb->get_child_count(); i++) {
		const CheckBox *box = Object::cast_to<CheckBox>(bone_scroll_vb->get_child(i));
		if (box && box->is_pressed()) {
			return i;
		}
	}
	return -1;
}

void Polygon2DEditor::_update_bone_list(const Polygon2D *in_for_node) {
	RETURN_IF_NULL(in_for_node);
	if (in_for_node != node) {
		return;
	}

	// The bone that was on stays on after the list is rebuilt.
	EntityPath selected;
	while (bone_scroll_vb->get_child_count()) {
		CheckBox *box = Object::cast_to<CheckBox>(bone_scroll_vb->get_child(0));
		if (box && box->is_pressed()) {
			selected = box->get_meta("bone_path");
		}
		heap_delete(bone_scroll_vb->get_child(0));
	}

	Ref<ButtonGroup> group;
	group.instantiate();
	for (int i = 0; i < node->get_bone_count(); i++) {
		const EntityPath bone_path = node->get_bone_path(i);
		String label;
		if (bone_path.get_name_count()) {
			label = bone_path.get_name(bone_path.get_name_count() - 1);
		}
		if (label.is_empty()) {
			label = "Bone " + itos(i);
		}

		CheckBox *box = heap_new(CheckBox);
		box->set_text(label);
		box->set_button_group(group);
		box->set_meta("bone_path", bone_path);
		box->set_focus_mode(FOCUS_NONE);
		bone_scroll_vb->add_child(box);

		// The first bone is on when none was on before.
		if (bone_path == selected || bone_scroll_vb->get_child_count() < 2) {
			box->set_pressed(true);
		}
		box->connect(SCENE_NAME(pressed), member_callable(this, &Polygon2DEditor::_bone_paint_selected).bind(i));
	}

	canvas->queue_redraw();
}

void Polygon2DEditor::_bone_paint_selected(int in_index) {
	canvas->queue_redraw();
}

// Modes and tools

void Polygon2DEditor::_show_actions(std::initializer_list<Action> in_actions) {
	for (const Action action : in_actions) {
		action_buttons[action]->show();
	}
}

void Polygon2DEditor::_show_bone_tools(bool in_visible) {
	for (Control *tool : std::initializer_list<Control *>{ bone_scroll_main_vb, bone_paint_strength, bone_paint_radius, bone_paint_radius_label }) {
		tool->set_visible(in_visible);
	}
}

void Polygon2DEditor::_select_mode(int in_mode) {
	current_mode = Mode(in_mode);
	mode_buttons[current_mode]->set_pressed(true);

	// Hide every tool, then show the ones of the new mode.
	for (Button *button : action_buttons) {
		button->hide();
	}
	_show_bone_tools(false);

	switch (current_mode) {
		case MODE_POINTS: {
			_show_actions({ ACTION_CREATE, ACTION_CREATE_INTERNAL, ACTION_REMOVE_INTERNAL, ACTION_EDIT_POINT, ACTION_MOVE, ACTION_ROTATE, ACTION_SCALE });
			_set_action(node->get_polygon().is_empty() ? ACTION_CREATE : ACTION_EDIT_POINT);
		} break;
		case MODE_POLYGONS: {
			_show_actions({ ACTION_ADD_POLYGON, ACTION_REMOVE_POLYGON });
			// Adding a custom polygon is the tool most users want here.
			_set_action(ACTION_ADD_POLYGON);
		} break;
		case MODE_UV: {
			// The UV mode needs one UV per point, so a polygon without a matching map gets a copy of its points.
			const bool lacks_uv = node->get_uv().size() != node->get_polygon().size();
			if (lacks_uv) {
				_edit_menu_option(MENU_POLYGON_TO_UV);
			}
			_show_actions({ ACTION_EDIT_POINT, ACTION_MOVE, ACTION_ROTATE, ACTION_SCALE });
			_set_action(ACTION_EDIT_POINT);
		} break;
		case MODE_BONES: {
			_show_actions({ ACTION_PAINT_WEIGHT, ACTION_CLEAR_WEIGHT });
			_set_action(ACTION_PAINT_WEIGHT);
			_show_bone_tools(true);
			_update_bone_list(node);
			bone_paint_pos = Vector2(-100000, -100000); // Park the brush far away until the pointer moves.
		} break;
		default:
			break;
	}
	canvas->queue_redraw();
}

void Polygon2DEditor::_set_action(int in_action_arg) {
	// A tool change drops whatever the old tool had under way.
	is_creating = false;
	is_dragging = false;
	polygon_create.clear();

	selected_action = Action(in_action_arg);
	for (int i = 0; i < ACTION_MAX; i++) {
		action_buttons[i]->set_pressed(in_action_arg == i);
	}
	canvas->queue_redraw();
}

void Polygon2DEditor::_update_available_modes() {
	// A polygon without points can only be edited as points.
	const bool has_polygon = !node->get_polygon().is_empty();
	if (!has_polygon && current_mode != MODE_POINTS) {
		_select_mode(MODE_POINTS);
	}
	for (const Mode each_mode : { MODE_UV, MODE_POLYGONS, MODE_BONES }) {
		mode_buttons[each_mode]->set_disabled(!has_polygon);
	}
}

void Polygon2DEditor::_replace_polygon_data(const String &in_name, const StringName &in_property, const Vector<Vector2> &in_new, const Vector<Vector2> &in_old) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_name);
	undo_redo->add_do_method(node, in_property, in_new);
	undo_redo->add_undo_method(node, in_property, in_old);
	undo_redo->commit_action();
}

void Polygon2DEditor::_edit_menu_option(int in_option) {
	if (in_option == MENU_GRID_SETTINGS) {
		grid_settings->popup_centered();
		return;
	}

	switch (in_option) {
		case MENU_POLYGON_TO_UV: {
			const Vector<Vector2> points = node->get_polygon();
			if (!points.is_empty()) {
				_replace_polygon_data(TTR("Create UV Map"), "set_uv", points, node->get_uv());
			}
		} break;
		case MENU_UV_TO_POLYGON: {
			const Vector<Vector2> uvs = node->get_uv();
			if (!uvs.is_empty()) {
				_replace_polygon_data(TTR("Create Polygon"), "set_polygon", uvs, node->get_polygon());
			}
		} break;
		case MENU_UV_CLEAR: {
			const Vector<Vector2> uvs = node->get_uv();
			if (!uvs.is_empty()) {
				_replace_polygon_data(TTR("Create UV Map"), "set_uv", Vector<Vector2>(), uvs);
			}
		} break;
		default:
			break;
	}
}

void Polygon2DEditor::_cancel_editing() {
	const bool was_creating = is_creating;
	const bool was_dragging = is_dragging;
	is_creating = false;
	is_dragging = false;
	polygon_create.clear();

	if (was_creating) {
		// A new polygon that was not closed goes away, and the old one comes back.
		previous.restore(node);
		_update_polygon_editing_state();
		_update_available_modes();
	} else if (was_dragging) {
		_apply_points(editing_points);
	}
}

void Polygon2DEditor::_update_polygon_editing_state() {
	if (_get_node() == nullptr) {
		return;
	}

	const bool has_internal = node->get_internal_vertex_count() > 0;
	disable_polygon_editing(has_internal, has_internal ? TTR("Polygon 2D has internal vertices, so it can no longer be edited in the viewport.") : String());
}

void Polygon2DEditor::_commit_action() {
	// The viewport also refreshes when an undo or redo changes the polygon from outside this dock.
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	CanvasItemEditor *viewport_editor = CanvasItemEditor::get_singleton();
	undo_redo->add_undo_method(viewport_editor, "update_viewport");
	undo_redo->add_do_method(viewport_editor, "update_viewport");
	undo_redo->commit_action();
}

// Snapping

Vector2 Polygon2DEditor::snap_point(Vector2 in_target) const {
	return PolygonEditRules::snap_point(in_target, { use_snap, snap_offset, snap_step }, _get_view());
}

void Polygon2DEditor::_set_use_snap(bool in_use_arg) {
	use_snap = in_use_arg;
	EditorSettings::get_singleton()->set_project_metadata("polygon_2d_uv_editor", "snap_enabled", in_use_arg);
}

void Polygon2DEditor::_set_show_grid(bool in_show) {
	snap_show_grid = in_show;
	EditorSettings::get_singleton()->set_project_metadata("polygon_2d_uv_editor", "show_grid", in_show);
	canvas->queue_redraw();
}

void Polygon2DEditor::_store_snap_vector(const char *in_key, const Vector2 &in_value) {
	EditorSettings::get_singleton()->set_project_metadata("polygon_2d_uv_editor", in_key, in_value);
	canvas->queue_redraw();
}

void Polygon2DEditor::_set_snap_off_x(real_t in_val) {
	snap_offset.x = in_val;
	_store_snap_vector("snap_offset", snap_offset);
}

void Polygon2DEditor::_set_snap_off_y(real_t in_val) {
	snap_offset.y = in_val;
	_store_snap_vector("snap_offset", snap_offset);
}

void Polygon2DEditor::_set_snap_step_x(real_t in_val) {
	snap_step.x = in_val;
	_store_snap_vector("snap_step", snap_step);
}

void Polygon2DEditor::_set_snap_step_y(real_t in_val) {
	snap_step.y = in_val;
	_store_snap_vector("snap_step", snap_step);
}

// View

CanvasView Polygon2DEditor::_get_view() const {
	CanvasView view;
	view.offset = draw_offset;
	view.zoom = draw_zoom;
	return view;
}

void Polygon2DEditor::_scroll_to(const Vector2 &in_position) {
	hscroll->set_value_no_signal(in_position.x);
	vscroll->set_value_no_signal(in_position.y);
}

void Polygon2DEditor::_center_view() {
	const bool has_texture = node->get_texture().is_valid();
	const Size2 texture_size = _get_texture_size();
	zoom_widget->set_zoom(has_texture ? PolygonEditRules::get_fit_zoom(canvas->get_size(), texture_size, 50 * EDSCALE) : EDSCALE);

	// The scroll limits depend on the zoom, so they are set before the offset and again after it.
	_update_zoom_and_pan(false);
	_scroll_to((texture_size - canvas->get_size() / draw_zoom) / 2);
	_update_zoom_and_pan(false);
}

void Polygon2DEditor::_pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event) {
	_scroll_to(Vector2(hscroll->get_value(), vscroll->get_value()) - in_scroll_vec / draw_zoom);
	_update_zoom_and_pan(false);
}

void Polygon2DEditor::_zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event) {
	zoom_widget->set_zoom(draw_zoom * in_zoom_factor);
	// The point under the pointer stays where it is.
	draw_offset += in_origin / draw_zoom - in_origin / zoom_widget->get_zoom();
	_scroll_to(draw_offset);
	_update_zoom_and_pan(false);
}

Vector2 Polygon2DEditor::_get_texture_size() const {
	return node->get_texture().is_valid() ? Vector2(node->get_texture()->get_size()) : Vector2();
}

void Polygon2DEditor::_set_scroll_range(ScrollBar *in_bar, real_t in_min, real_t in_max, real_t in_page, real_t in_value) {
	// The signals stay off, because this runs from the value changed handler of the bars.
	in_bar->set_block_signals(true);
	in_bar->set_min(in_min);
	in_bar->set_max(in_max);
	in_bar->set_page(in_page);
	in_bar->set_value(in_value);
	in_bar->set_block_signals(false);
}

void Polygon2DEditor::_update_zoom_and_pan(bool in_zoom_at_center) {
	draw_offset = Vector2(hscroll->get_value(), vscroll->get_value());
	const real_t previous_zoom = draw_zoom;
	draw_zoom = zoom_widget->get_zoom();
	if (in_zoom_at_center) {
		const Vector2 center = canvas->get_size() / 2;
		draw_offset += center / previous_zoom - center / draw_zoom;
	}

	const Vector<Vector2> points = current_mode == MODE_UV ? node->get_uv() : node->get_polygon();
	PolygonEditRules::ContentBounds bounds = PolygonEditRules::get_content_bounds(_get_texture_size(), points);

	// The content can scroll until its far edge reaches the margin of the page.
	const Size2 page_size = canvas->get_size() / draw_zoom;
	const Vector2 margin = Vector2(50, 50) * EDSCALE / draw_zoom;
	bounds.min -= page_size - margin;
	bounds.max += page_size - margin;

	_set_scroll_range(hscroll, bounds.min.x, bounds.max.x, page_size.x, draw_offset.x);
	_set_scroll_range(vscroll, bounds.min.y, bounds.max.y, page_size.y, draw_offset.y);
	canvas->queue_redraw();
}

void Polygon2DEditor::_center_view_on_draw(bool in_enabled) {
	if (center_view_on_draw == in_enabled) {
		return;
	}
	center_view_on_draw = in_enabled;
	if (center_view_on_draw) {
		// The view is centered by the first draw, even if the canvas draws more than once in the frame.
		get_stage()->connect("process_frame", member_callable(this, &Polygon2DEditor::_center_view_on_draw).bind(false), CONNECT_ONE_SHOT);
	}
}

void Polygon2DEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_bone_list", "for_node"), &Polygon2DEditor::_update_bone_list);
	ClassRegistry::bind_method(D_METHOD("_update_polygon_editing_state"), &Polygon2DEditor::_update_polygon_editing_state);
}

Polygon2DEditorPlugin::Polygon2DEditorPlugin() :
		AbstractPolygon2DEditorPlugin(heap_new(Polygon2DEditor), "Polygon2D") {
}
