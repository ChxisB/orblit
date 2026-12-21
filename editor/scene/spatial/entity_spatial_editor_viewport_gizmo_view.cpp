/**************************************************************************/
/*  entity_spatial_editor_viewport_gizmo_view.cpp                         */

#include "core/math/math_funcs.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/ui/subviewport_container.h"
#include "systems/rendering/rendering_system.h"

using namespace Entity3DEditorConstants;

namespace {

RID create_gizmo_instance(const RID &in_base, const RID &in_scenario, uint32_t in_layer, bool in_visible) {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const RID instance = rs->instance_create();
	rs->instance_set_base(instance, in_base);
	rs->instance_set_scenario(instance, in_scenario);
	rs->instance_set_visible(instance, in_visible);
	rs->instance_geometry_set_cast_shadows_setting(instance, RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF);
	rs->instance_set_layer_mask(instance, in_layer);
	rs->instance_geometry_set_flag(instance, RenderingSystemEnums::INSTANCE_FLAG_IGNORE_OCCLUSION_CULLING, true);
	rs->instance_geometry_set_flag(instance, RenderingSystemEnums::INSTANCE_FLAG_USE_BAKED_LIGHT, false);
	return instance;
}

template <size_t COUNT>
void free_instances(const RID (&in_instances)[COUNT]) {
	for (const RID &instance : in_instances) {
		RenderingSystem::get_singleton()->free_rid(instance);
	}
}

template <size_t COUNT>
void hide_instances(const RID (&in_instances)[COUNT]) {
	for (const RID &instance : in_instances) {
		RenderingSystem::get_singleton()->instance_set_visible(instance, false);
	}
}

void place_instance(const RID &in_instance, const Transform3D &in_transform, bool in_visible) {
	RenderingSystem::get_singleton()->instance_set_transform(in_instance, in_transform);
	RenderingSystem::get_singleton()->instance_set_visible(in_instance, in_visible);
}

// The frame of one axis of the gizmo. A pair of parallel axes gives no direction to look along, so the frame stays upright.
Transform3D get_axis_frame(const Transform3D &in_xform, int in_axis, const Vector3 &in_scale) {
	const Vector3 forward = in_xform.basis.get_column(in_axis).normalized();
	const Vector3 up = in_xform.basis.get_column((in_axis + 1) % 3).normalized();
	Transform3D frame;
	if (forward.dot(up) < 1.0) {
		frame = frame.looking_at(forward, up);
	}
	frame.basis.scale(in_scale);
	frame.origin = in_xform.origin;
	return frame;
}

// The handles of a plane point at the camera so the plane can be grabbed from any side.
Transform3D face_plane_towards(const Transform3D &in_frame, const Vector3 &in_direction) {
	Transform3D frame = in_frame;
	for (int column = 0; column < 3; column++) {
		const int sign = frame.basis.get_column(column).normalized().dot(in_direction) > CMP_EPSILON ? -1 : 1;
		frame.basis.set_column(column, sign * frame.basis.get_column(column));
	}
	return frame;
}

EntityGizmoLayout::Tool get_layout_tool(Entity3DEditor::ToolMode in_mode) {
	switch (in_mode) {
		case Entity3DEditor::TOOL_MODE_TRANSFORM:
			return EntityGizmoLayout::Tool::TRANSFORM;
		case Entity3DEditor::TOOL_MODE_MOVE:
			return EntityGizmoLayout::Tool::MOVE;
		case Entity3DEditor::TOOL_MODE_ROTATE:
			return EntityGizmoLayout::Tool::ROTATE;
		case Entity3DEditor::TOOL_MODE_SCALE:
			return EntityGizmoLayout::Tool::SCALE;
		default:
			return EntityGizmoLayout::Tool::OTHER;
	}
}

} //namespace

void Entity3DEditorViewport::_init_gizmo_instance(int in_idx_arg) {
	const uint32_t layer = 1 << (GIZMO_BASE_LAYER + in_idx_arg);
	const RID scenario = get_stage()->get_root()->get_world_3d()->get_scenario();

	for (int i = 0; i < 3; i++) {
		move_gizmo_instance[i] = create_gizmo_instance(spatial_editor->get_move_gizmo(i)->get_rid(), scenario, layer, false);
		move_plane_gizmo_instance[i] = create_gizmo_instance(spatial_editor->get_move_plane_gizmo(i)->get_rid(), scenario, layer, false);
		scale_gizmo_instance[i] = create_gizmo_instance(spatial_editor->get_scale_gizmo(i)->get_rid(), scenario, layer, false);
		scale_plane_gizmo_instance[i] = create_gizmo_instance(spatial_editor->get_scale_plane_gizmo(i)->get_rid(), scenario, layer, false);
		axis_gizmo_instance[i] = create_gizmo_instance(spatial_editor->get_axis_gizmo(i)->get_rid(), scenario, layer, true);
	}
	for (int i = 0; i < 4; i++) {
		rotate_gizmo_instance[i] = create_gizmo_instance(spatial_editor->get_rotate_gizmo(i)->get_rid(), scenario, layer, false);
	}
	trackball_sphere_instance = create_gizmo_instance(spatial_editor->get_trackball_sphere_gizmo()->get_rid(), scenario, layer, false);
}

void Entity3DEditorViewport::_finish_gizmo_instances() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	free_instances(move_gizmo_instance);
	free_instances(move_plane_gizmo_instance);
	free_instances(rotate_gizmo_instance);
	free_instances(scale_gizmo_instance);
	free_instances(scale_plane_gizmo_instance);
	free_instances(axis_gizmo_instance);
	RenderingSystem::get_singleton()->free_rid(trackball_sphere_instance);
}

void Entity3DEditorViewport::_hide_gizmo_instances() {
	hide_instances(move_gizmo_instance);
	hide_instances(move_plane_gizmo_instance);
	hide_instances(rotate_gizmo_instance);
	hide_instances(scale_gizmo_instance);
	hide_instances(scale_plane_gizmo_instance);
	hide_instances(axis_gizmo_instance);
}

real_t Entity3DEditorViewport::_get_gizmo_pixel_span(const Transform3D &in_xform, const Transform3D &in_camera_xform) const {
	const Vector3 forward = -in_camera_xform.get_basis().get_column(2).normalized();
	const Vector3 up = -in_camera_xform.get_basis().get_column(1).normalized();
	const Plane camera_plane = Plane(forward, in_camera_xform.origin);
	const real_t gizmo_depth = MAX(Math::abs(camera_plane.distance_to(in_xform.origin)), CMP_EPSILON);
	const Vector3 at_gizmo = in_camera_xform.origin + forward * gizmo_depth;
	const real_t bottom = camera->unproject_position(at_gizmo).y;
	const real_t top = camera->unproject_position(at_gizmo + up).y;
	return MAX(Math::abs(bottom - top), CMP_EPSILON);
}

EntityGizmoLayout::GizmoInput Entity3DEditorViewport::_get_gizmo_layout_input() const {
	const int show_during_rotation = GET_EDITOR_SETTING("editors/spatial/show_gizmo_during_rotation");
	const int mode_mask = spatial_editor->are_local_coords_enabled() ? Entity3DEditor::TRANSFORM_MODE_LOCAL : Entity3DEditor::TRANSFORM_MODE_GLOBAL;

	EntityGizmoLayout::GizmoInput input;
	input.tool = get_layout_tool(spatial_editor->get_tool_mode());
	input.gizmo_visible = spatial_editor->is_gizmo_visible();
	input.transform_gizmo_visible = transform_gizmo_visible;
	input.instant = _edit.instant;
	input.collision_reposition = collision_reposition;
	input.arc_visible = _is_rotation_arc_visible();
	input.keep_gizmo_with_arc = show_during_rotation & mode_mask;
	input.transforming = _edit.mode != TRANSFORM_NONE;
	input.rotating = _edit.mode == TRANSFORM_ROTATE;
	input.trackball = _edit.is_trackball;
	input.plane = _get_edit_handle();
	return input;
}

EntityTransformRules::Handle Entity3DEditorViewport::_get_edit_handle() const {
	switch (_edit.plane) {
		case TRANSFORM_X_AXIS:
			return EntityTransformRules::Handle::X_AXIS;
		case TRANSFORM_Y_AXIS:
			return EntityTransformRules::Handle::Y_AXIS;
		case TRANSFORM_Z_AXIS:
			return EntityTransformRules::Handle::Z_AXIS;
		case TRANSFORM_YZ:
			return EntityTransformRules::Handle::YZ;
		case TRANSFORM_XZ:
			return EntityTransformRules::Handle::XZ;
		case TRANSFORM_XY:
			return EntityTransformRules::Handle::XY;
		default:
			return EntityTransformRules::Handle::VIEW;
	}
}

void Entity3DEditorViewport::_place_gizmo_axes(const Transform3D &in_xform, const Transform3D &in_camera_xform, const EntityGizmoLayout::GizmoParts &in_parts) {
	const Vector3 scale = Vector3(1, 1, 1) * gizmo_scale;
	const bool face_camera = camera->get_projection() != Camera3D::ProjectionType::PROJECTION_ORTHOGONAL;
	// During an edit the plane handles keep to where the edit began, so they stay under the cursor.
	const Vector3 plane_target = _edit.mode == TRANSFORM_NONE ? in_xform.origin : _edit.original.origin;
	const Vector3 camera_direction = in_camera_xform.origin.direction_to(plane_target);

	for (int i = 0; i < 3; i++) {
		const Transform3D axis_frame = get_axis_frame(in_xform, i, scale);
		const Transform3D plane_frame = face_camera ? face_plane_towards(axis_frame, camera_direction) : axis_frame;

		place_instance(move_gizmo_instance[i], axis_frame, in_parts.move);
		place_instance(move_plane_gizmo_instance[i], plane_frame, in_parts.move);
		place_instance(rotate_gizmo_instance[i], axis_frame, in_parts.rings[i]);
		place_instance(scale_gizmo_instance[i], axis_frame, in_parts.scale);
		place_instance(scale_plane_gizmo_instance[i], plane_frame, in_parts.scale);
		RenderingSystem::get_singleton()->instance_set_transform(axis_gizmo_instance[i], in_xform);
		RenderingSystem::get_singleton()->instance_set_visible(axis_gizmo_instance[i], in_parts.axes[i]);
	}
}

void Entity3DEditorViewport::_place_gizmo_view_parts(const Transform3D &in_xform, const EntityGizmoLayout::GizmoParts &in_parts) {
	const Vector3 scale = Vector3(1, 1, 1) * gizmo_scale;
	Transform3D view_xform = in_xform;
	view_xform.orthonormalize();

	Transform3D trackball_xform = view_xform;
	trackball_xform.basis.scale(scale);
	place_instance(trackball_sphere_instance, trackball_xform, in_parts.trackball);

	const Vector3 ring_scale = in_parts.shrink_view_ring ? scale : scale * (spatial_editor->gizmo_view_rotation_scale / GIZMO_CIRCLE_SIZE);
	view_xform.basis.scale(ring_scale);
	place_instance(rotate_gizmo_instance[3], view_xform, in_parts.view_ring);
}

void Entity3DEditorViewport::update_transform_gizmo_view() {
	if (!camera->is_inside_stage()) {
		return;
	}

	const Transform3D xform = spatial_editor->get_gizmo_transform();
	const Transform3D camera_xform = camera->get_transform();
	if (xform.origin.is_equal_approx(camera_xform.origin)) {
		_hide_gizmo_instances();
		return;
	}

	const real_t gizmo_size = GET_EDITOR_SETTING("editors/spatial/manipulator_gizmo_size");
	gizmo_scale = EntityGizmoLayout::get_gizmo_scale(gizmo_size, _get_gizmo_pixel_span(xform, camera_xform), EDSCALE, subviewport_container->get_size().height);

	// A flat basis would give the renderer bad values, so the gizmo stays hidden.
	if (xform.basis.determinant() == 0) {
		_hide_gizmo_instances();
		return;
	}

	const EntityGizmoLayout::GizmoParts parts = EntityGizmoLayout::get_gizmo_parts(_get_gizmo_layout_input());
	_place_gizmo_axes(xform, camera_xform, parts);
	_place_gizmo_view_parts(xform, parts);
}

void Entity3DEditorViewport::update_transform_gizmo_highlight() {
	const Point2 mouse_position = surface->get_local_mouse_position();
	if (!is_visible_in_stage() || !Rect2(Vector2(), surface->get_size()).has_point(mouse_position)) {
		return;
	}
	_transform_gizmo_select(mouse_position, true);
}
