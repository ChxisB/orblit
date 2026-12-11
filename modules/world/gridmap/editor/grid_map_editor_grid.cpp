/**************************************************************************/
/*  grid_map_editor_grid.cpp                                              */

#include "grid_map_editor_plugin.h"

#include "core/math/plane.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/button.h"
#include "scene/ui/spin_box.h"
#include "systems/rendering/rendering_system.h"

namespace {

Entity3DEditorViewport *grid_find_viewport(const Viewport *in_viewport) {
	for (uint32_t i = 0; i < Entity3DEditor::VIEWPORTS_COUNT; i++) {
		Entity3DEditorViewport *candidate = Entity3DEditor::get_singleton()->get_editor_viewport(i);
		if (candidate->get_viewport_node() == in_viewport) {
			return candidate;
		}
	}
	return nullptr;
}

// The direction that a fixed view looks along, which tells what plane the view shows.
bool grid_get_view_direction(View3DController::ViewType in_type, Vector3 &out_direction) {
	switch (in_type) {
		case View3DController::VIEW_TYPE_TOP:
		case View3DController::VIEW_TYPE_BOTTOM:
			out_direction = Vector3::UP;
			return true;
		case View3DController::VIEW_TYPE_LEFT:
		case View3DController::VIEW_TYPE_RIGHT:
			out_direction = Vector3::LEFT;
			return true;
		case View3DController::VIEW_TYPE_FRONT:
		case View3DController::VIEW_TYPE_REAR:
			out_direction = Vector3::FORWARD;
			return true;
		default:
			return false;
	}
}

// The lines fade out with the distance from the cursor.
float grid_get_fade(int in_j, int in_k, int in_radius) {
	return Math::pow(MAX(0, 1.0 - (Vector2(in_j, in_k).length() / in_radius)), 2);
}

void grid_add_line(Vector<Vector3> &out_points, Vector<Color> &out_colors, const Vector3 &in_from, const Vector3 &in_to, float in_fade_from, float in_fade_to) {
	out_points.push_back(in_from);
	out_points.push_back(in_to);
	out_colors.push_back(Color(1, 1, 1, in_fade_from));
	out_colors.push_back(Color(1, 1, 1, in_fade_to));
}

} //namespace

void GridMapEditor::_update_edit_axis() {
	viewport_axis = edit_axis_select;

	Entity3DEditorViewport *viewport = allow_viewport_override ? grid_find_viewport(last_viewport) : nullptr;
	Vector3 view_direction;
	if (viewport && grid_get_view_direction(viewport->get_controller()->get_view_type(), view_direction)) {
		viewport_axis = GridMapEditorRules::get_facing_axis(node->get_global_basis().orthonormalized(), view_direction);
	}

	floor->set_tooltip_text(_get_edit_axis() == Vector3::AXIS_Y ? TTRC("Change Grid Floor") : TTRC("Change Grid Plane"));
	update_grid();
}

void GridMapEditor::_view_state_changed(Entity3DEditorViewport *in_viewport) {
	if (node && last_viewport == in_viewport->get_viewport_node()) {
		_update_edit_axis();
	}
}

void GridMapEditor::update_grid() {
	// The cached transform is moved off, so the next frame notification places the grid again.
	grid_xform.origin.x -= 1;

	const Vector3::Axis axis = _get_edit_axis();
	grid_ofs[axis] = edit_floor[axis] * node->get_cell_size()[axis];
	edit_grid_xform.basis = Basis();
	edit_grid_xform.origin = grid_ofs;

	for (int i = 0; i < 3; i++) {
		RS::get_singleton()->instance_set_visible(grid_instance[i], i == axis);
	}

	updating = true;
	floor->set_value(edit_floor[axis]);
	updating = false;
}

void GridMapEditor::_draw_grids(const Vector3 &cell_size) {
	const Vector3 edited_floor = node->get_meta("_editor_floor_", Vector3());
	RS *rs = RS::get_singleton();

	for (int i = 0; i < 3; i++) {
		rs->mesh_clear(grid[i]);
		edit_floor[i] = edited_floor[i];
	}

	for (int axis = 0; axis < 3; axis++) {
		// The two other axes span the plane of the grid.
		Vector3 step_j;
		step_j[(axis + 1) % 3] = cell_size[(axis + 1) % 3];
		Vector3 step_k;
		step_k[(axis + 2) % 3] = cell_size[(axis + 2) % 3];

		Vector<Vector3> points;
		Vector<Color> colors;
		for (int j = -GRID_CURSOR_SIZE; j <= GRID_CURSOR_SIZE; j++) {
			for (int k = -GRID_CURSOR_SIZE; k <= GRID_CURSOR_SIZE; k++) {
				const Vector3 corner = step_j * j + step_k * k;
				const float fade = grid_get_fade(j, k, GRID_CURSOR_SIZE);
				grid_add_line(points, colors, corner, step_j * j + step_k * (k + 1), fade, grid_get_fade(j, k + 1, GRID_CURSOR_SIZE));
				grid_add_line(points, colors, corner, step_j * (j + 1) + step_k * k, fade, grid_get_fade(j + 1, k, GRID_CURSOR_SIZE));
			}
		}

		Array surface;
		surface.resize(RenderingSystemEnums::ARRAY_MAX);
		surface[RenderingSystemEnums::ARRAY_VERTEX] = points;
		surface[RenderingSystemEnums::ARRAY_COLOR] = colors;
		rs->mesh_add_surface_from_arrays(grid[axis], RenderingSystemEnums::PRIMITIVE_LINES, surface);
		rs->mesh_surface_set_material(grid[axis], 0, indicator_mat->get_rid());
	}
}

void GridMapEditor::_floor_changed(float in_value) {
	if (updating) {
		return;
	}

	edit_floor[_get_edit_axis()] = in_value;
	node->set_meta("_editor_floor_", Vector3(edit_floor[0], edit_floor[1], edit_floor[2]));
	update_grid();
	_update_selection_transform();
}

void GridMapEditor::_floor_mouse_exited() {
	floor->get_line_edit()->release_focus();
}

void GridMapEditor::_show_viewports_transform_gizmo(bool in_value) {
	Dictionary state;
	state["transform_gizmo"] = in_value;
	for (uint32_t i = 0; i < Entity3DEditor::VIEWPORTS_COUNT; i++) {
		Entity3DEditor::get_singleton()->get_editor_viewport(i)->set_state(state);
	}
}

void GridMapEditor::_on_tool_mode_changed() {
	_show_viewports_transform_gizmo(mode_buttons_group->get_pressed_button() == transform_mode_button);
	_update_cursor_instance();
}

Vector3 GridMapEditor::_compute_cursor_origin() const {
	const Vector3 center_shift(0.5 * node->get_center_x(), 0.5 * node->get_center_y(), 0.5 * node->get_center_z());
	return (Vector3(cursor_gridpos) + center_shift) * node->get_cell_size();
}

void GridMapEditor::_update_cursor_transform() {
	Transform3D local;
	local.origin = cursor_origin;
	local.basis *= node->get_cell_scale();
	cursor_transform = node->get_global_transform() * local;

	if (mode_buttons_group->get_pressed_button() == paint_mode_button) {
		// Painting drops any selection, and the cursor takes the shape of the tile that is painted.
		if (selection.active) {
			_set_selection(false);
		}
		// Only the paint cursor turns. The box cursors of the other modes always sit square on the grid.
		cursor_transform.basis *= node->get_basis_with_orthogonal_index(cursor_rot);
		if (selected_palette >= 0 && node && node->get_mesh_library().is_valid()) {
			cursor_transform *= node->get_mesh_library()->get_item_mesh_transform(selected_palette);
		}
	} else {
		const Vector3 size = node->get_cell_size();
		Transform3D box;
		box.scale(size);
		box.origin = Vector3(node->get_center_x() ? -size.x / 2 : 0, node->get_center_y() ? -size.y / 2 : 0, node->get_center_z() ? -size.z / 2 : 0);
		cursor_transform *= box;
	}

	if (cursor_instance.is_valid()) {
		RS::get_singleton()->instance_set_transform(cursor_instance, cursor_transform);
		RS::get_singleton()->instance_set_visible(cursor_instance, cursor_visible);
	}
}

RID GridMapEditor::_create_cursor_instance(const RID &in_scenario) {
	if (mesh_library.is_null()) {
		return RID();
	}

	RS *rs = RS::get_singleton();
	BaseButton *mode = mode_buttons_group->get_pressed_button();
	if (mode == paint_mode_button) {
		if (selected_palette < 0 || !node || !node->get_mesh_library().is_valid()) {
			return RID();
		}
		const Ref<Mesh> tile = node->get_mesh_library()->get_item_mesh(selected_palette);
		if (tile.is_null() || !tile->get_rid().is_valid()) {
			return RID();
		}
		const RID instance = rs->instance_create2(tile->get_rid(), in_scenario);
		const int shadows = node->get_mesh_library()->get_item_mesh_cast_shadow(selected_palette);
		rs->instance_geometry_set_cast_shadows_setting(instance, (RenderingSystemEnums::ShadowCastingSetting)shadows);
		return instance;
	}

	// The box cursors differ only in their color.
	const Color *tint = nullptr;
	if (mode == select_mode_button) {
		tint = &default_color;
	} else if (mode == erase_mode_button) {
		tint = &erase_color;
	} else if (mode == pick_mode_button) {
		tint = &pick_color;
	}
	if (tint == nullptr) {
		return RID();
	}
	cursor_inner_mat->set_albedo(Color(*tint, 0.2));
	cursor_outer_mat->set_albedo(Color(*tint, 0.8));
	return rs->instance_create2(cursor_mesh, in_scenario);
}

void GridMapEditor::_update_cursor_instance() {
	if (!node) {
		return;
	}

	if (cursor_instance.is_valid()) {
		RS::get_singleton()->free_rid(cursor_instance);
	}
	cursor_instance = _create_cursor_instance(get_stage()->get_root()->get_world_3d()->get_scenario());

	const bool was_visible = cursor_visible;
	cursor_visible = cursor_instance.is_valid();
	if (cursor_visible) {
		// The cursor is see-through, so that it can be told from the tiles that are already placed.
		RS::get_singleton()->instance_geometry_set_transparency(cursor_instance, 0.5);
	}
	if (was_visible != cursor_visible) {
		emit_signal(CACHED_NAME("overlay_update_requested"));
	}

	_update_cursor_transform();
}

bool GridMapEditor::_find_cursor_hit(Camera3D *in_camera, const Point2 &in_point, Vector3 &out_hit) const {
	const Transform3D to_local = node->get_global_transform().affine_inverse();
	const Vector3 from = to_local.xform(in_camera->project_ray_origin(in_point));
	const Vector3 direction = to_local.basis.xform(in_camera->project_ray_normal(in_point)).normalized();

	const Vector3::Axis axis = _get_edit_axis();
	Plane floor_plane;
	floor_plane.normal[axis] = 1.0;
	floor_plane.d = edit_floor[axis] * node->get_cell_size()[axis];
	if (!floor_plane.intersects_segment(from, from + direction * settings_pick_distance->get_value(), &out_hit)) {
		return false;
	}

	// A hit outside of the frustum would paint on cells that cannot be seen.
	for (const Plane &side : in_camera->get_frustum()) {
		if (to_local.xform(side).is_point_over(out_hit)) {
			return false;
		}
	}
	return true;
}

void GridMapEditor::_move_cursor_to(const Vector3 &in_hit) {
	const Vector3i before = cursor_gridpos;
	const Vector3 cell_size = node->get_cell_size();
	const Vector3::Axis axis = _get_edit_axis();

	for (int i = 0; i < 3; i++) {
		if (i == axis) {
			cursor_gridpos[i] = edit_floor[i];
			continue;
		}
		cursor_gridpos[i] = in_hit[i] / cell_size[i];
		if (in_hit[i] < 0) {
			cursor_gridpos[i] -= 1; // Cells below zero start one lower, as the cast cuts toward zero.
		}
		grid_ofs[i] = cursor_gridpos[i] * cell_size[i];
	}
	if (before != cursor_gridpos) {
		emit_signal(CACHED_NAME("overlay_update_requested"));
	}

	RS::get_singleton()->instance_set_transform(grid_instance[axis], node->get_global_transform() * edit_grid_xform);

	if (cursor_instance.is_valid()) {
		cursor_origin = _compute_cursor_origin();
		cursor_visible = input_action != INPUT_PASTE;
		_update_cursor_transform();
	}
}

String GridMapEditor::_get_cursor_coordinates() const {
	if (!cursor_visible && set_items.is_empty() && clipboard_items.is_empty()) {
		return String();
	}
	return GridMapEditorRules::get_cursor_text(cursor_gridpos, selection.active, { selection.begin, selection.end });
}
