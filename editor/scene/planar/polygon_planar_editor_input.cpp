/**************************************************************************/
/*  polygon_planar_editor_input.cpp                                       */

#include "core/input/input_event.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/planar/polygon_planar_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/slider.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/view_panner.h"

using namespace PolygonEditRules;

namespace {

real_t get_grab_radius() {
	return GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
}

// One undo action that changes properties of the polygon. Each property is given its new and its
// old value, and the action is committed when the object goes out of scope.
class PropertyAction {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	Object *target;

public:
	PropertyAction(const String &in_name, Object *in_target) :
			target(in_target) {
		undo_redo->create_action(in_name);
	}

	~PropertyAction() { undo_redo->commit_action(); }

	void set(const StringName &in_method, const Variant &in_new, const Variant &in_old) {
		undo_redo->add_do_method(target, in_method, in_new);
		undo_redo->add_undo_method(target, in_method, in_old);
	}

	// The weights of one bone, which take two arguments.
	void set_bone_weights(int in_bone, const Vector<float> &in_new, const Vector<float> &in_old) {
		undo_redo->add_do_method(target, "set_bone_weights", in_bone, in_new);
		undo_redo->add_undo_method(target, "set_bone_weights", in_bone, in_old);
	}

	// Redo clears the bones. Undo puts the old ones back.
	void reset_bones(const Array &in_old_bones) {
		undo_redo->add_do_method(target, "clear_bones");
		undo_redo->add_undo_method(target, "_set_bones", in_old_bones);
	}

	// A call on another object that must run on both redo and undo.
	void refresh(Object *in_object, const StringName &in_method) {
		undo_redo->add_do_method(in_object, in_method);
		undo_redo->add_undo_method(in_object, in_method);
	}
};

} //namespace

void Polygon2DEditor::_canvas_input(const Ref<InputEvent> &in_input) {
	if (!_get_node()) {
		return;
	}

	if (panner->gui_input(in_input, canvas->get_global_rect())) {
		accept_event();
		return;
	}

	const Transform2D xform = _get_view().get_transform();

	Ref<InputEventMouseButton> button = in_input;
	if (button.is_valid()) {
		if (button->get_button_index() == MouseButton::LEFT) {
			if (button->is_pressed()) {
				_press_button(button, xform);
			} else {
				_release_button();
			}
		} else if (button->get_button_index() == MouseButton::RIGHT && button->is_pressed()) {
			// The right button cancels what the left one started.
			canvas->queue_redraw();
			_cancel_editing();
			// A stroke that was cancelled leaves the weights as they were before it.
			if (bone_painting) {
				node->set_bone_weights(bone_painting_bone, prev_weights);
			}
		}
	}

	Ref<InputEventMouseMotion> motion = in_input;
	if (motion.is_valid()) {
		_move_pointer(motion, xform);
	}
}

// Mouse buttons

void Polygon2DEditor::_press_button(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform) {
	drag_from = snap_point(in_event->get_position());
	is_dragging = true;
	editing_points = current_mode == MODE_UV ? node->get_uv() : node->get_polygon();

	current_action = selected_action;
	switch (current_action) {
		case ACTION_CREATE: {
			_press_create(in_event, in_xform);
		} break;
		case ACTION_CREATE_INTERNAL: {
			_press_create_internal(in_event, in_xform);
		} break;
		case ACTION_REMOVE_INTERNAL: {
			_press_remove_internal(in_event, in_xform);
		} break;
		case ACTION_EDIT_POINT: {
			_press_edit_point(in_event, in_xform);
		} break;
		case ACTION_ADD_POLYGON: {
			_press_add_polygon(in_event, in_xform);
		} break;
		case ACTION_REMOVE_POLYGON: {
			_press_remove_polygon(in_event, in_xform);
		} break;
		case ACTION_PAINT_WEIGHT:
		case ACTION_CLEAR_WEIGHT: {
			_press_paint_weight();
		} break;
		default:
			break;
	}
}

void Polygon2DEditor::_release_button() {
	if (is_dragging && !is_creating) {
		const bool moves_points = current_action == ACTION_EDIT_POINT || current_action == ACTION_MOVE || current_action == ACTION_ROTATE || current_action == ACTION_SCALE;
		if (current_mode == MODE_UV) {
			PropertyAction(TTR("Transform UV Map"), node).set("set_uv", node->get_uv(), editing_points);
		} else if (current_mode == MODE_POINTS && moves_points) {
			PropertyAction(TTR("Transform Polygon"), node).set("set_polygon", node->get_polygon(), editing_points);
		}
		is_dragging = false;
	}

	if (bone_painting) {
		PropertyAction(TTR("Paint Bone Weights"), node).set_bone_weights(bone_painting_bone, node->get_bone_weights(bone_painting_bone), prev_weights);
		bone_painting = false;
	}
}

// Creating a polygon

void Polygon2DEditor::_press_create(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform) {
	const Vector2 point = in_xform.affine_inverse().xform(snap_point(in_event->get_position()));
	if (is_creating) {
		_add_polygon_point(point);
	} else {
		_start_polygon(point);
	}
	CanvasItemEditor::get_singleton()->update_viewport();
}

void Polygon2DEditor::_start_polygon(const Vector2 &in_point) {
	editing_points.clear();
	editing_points.push_back(in_point);
	create_to = in_point;
	point_drag_index = 0;
	drag_from = in_point;
	is_dragging = true;
	is_creating = true;

	// What the new polygon replaces is kept, for the undo and for a cancel.
	previous.capture(node);
	disable_polygon_editing(false, String());
	// The polygon and its UV both start as the single point.
	node->set_polygon(editing_points);
	node->set_uv(editing_points);
	// A new outline has no internal vertices yet.
	node->set_internal_vertex_count(0);

	canvas->queue_redraw();
}

void Polygon2DEditor::_add_polygon_point(const Vector2 &in_point) {
	// A point near the first one closes the polygon. The distance shrinks as the zoom grows.
	if (editing_points.size() > 2 && is_on_handle(in_point, editing_points[0], draw_zoom)) {
		_close_new_polygon();
	} else {
		editing_points.push_back(in_point);
		point_drag_index = editing_points.size() - 1;
		drag_from = in_point;
	}
	node->set_polygon(editing_points);
	node->set_uv(editing_points);
}

void Polygon2DEditor::_close_new_polygon() {
	{
		PropertyAction action(TTR("Create Polygon & UV"), node);
		action.set("set_uv", node->get_uv(), previous.uv);
		action.set("set_polygon", node->get_polygon(), previous.polygon);
		action.set("set_internal_vertex_count", 0, previous.internal_vertices);
		action.set("set_vertex_colors", Vector<Color>(), previous.colors);
		action.reset_bones(previous.bones);
		action.refresh(this, "_update_polygon_editing_state");
	}
	is_creating = false;
	is_dragging = false;

	// The polygon exists now, so the other modes are available and the points can be moved.
	_update_available_modes();
	_set_action(ACTION_EDIT_POINT);
	_menu_option(MODE_EDIT);
}

// Internal vertices

void Polygon2DEditor::_press_create_internal(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform) {
	previous.capture(node);
	const int internal_vertices = node->get_internal_vertex_count();

	VertexData vertices{ previous.polygon, previous.uv, previous.colors };
	append_vertex(vertices, in_xform.affine_inverse().xform(snap_point(in_event->get_position())));

	PropertyAction action(TTR("Create Internal Vertex"), node);
	action.set("set_uv", vertices.uv, node->get_uv());
	action.set("set_polygon", vertices.polygon, node->get_polygon());
	action.set("set_vertex_colors", vertices.colors, node->get_vertex_colors());
	// The new vertex starts without weight on every bone.
	for (int i = 0; i < node->get_bone_count(); i++) {
		Vector<float> weights = node->get_bone_weights(i);
		weights.push_back(0);
		action.set_bone_weights(i, weights, node->get_bone_weights(i));
	}
	action.set("set_internal_vertex_count", internal_vertices + 1, internal_vertices);
	action.refresh(this, "_update_polygon_editing_state");
}

void Polygon2DEditor::_press_remove_internal(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform) {
	previous.capture(node);
	const int internal_vertices = node->get_internal_vertex_count();
	if (internal_vertices <= 0) {
		return;
	}

	// Only the internal vertices at the end of the list can be removed.
	const int closest = find_grab_point(previous.polygon, in_xform, in_event->get_position(), get_grab_radius(), editing_points.size() - internal_vertices);
	if (closest == -1) {
		return;
	}
	// The removed vertex cannot stay highlighted.
	hovered_point = closest == hovered_point ? -1 : hovered_point;

	VertexData vertices{ previous.polygon, previous.uv, previous.colors };
	remove_vertex(vertices, closest);

	PropertyAction action(TTR("Remove Internal Vertex"), node);
	action.set("set_uv", vertices.uv, node->get_uv());
	action.set("set_polygon", vertices.polygon, node->get_polygon());
	action.set("set_vertex_colors", vertices.colors, node->get_vertex_colors());
	action.set("set_polygons", get_polygons_without_vertex(node->get_polygons(), closest), node->get_polygons());
	for (int i = 0; i < node->get_bone_count(); i++) {
		Vector<float> weights = node->get_bone_weights(i);
		weights.remove_at(closest);
		action.set_bone_weights(i, weights, node->get_bone_weights(i));
	}
	action.set("set_internal_vertex_count", internal_vertices - 1, internal_vertices);
	action.refresh(this, "_update_polygon_editing_state");
}

// Moving points

void Polygon2DEditor::_press_edit_point(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform) {
	// A modifier key turns the point tool into one of the whole polygon tools.
	const bool shift = in_event->is_shift_pressed();
	const bool command = in_event->is_command_or_control_pressed();
	if (shift && command) {
		current_action = ACTION_SCALE;
	} else if (shift) {
		current_action = ACTION_MOVE;
	} else if (command) {
		current_action = ACTION_ROTATE;
	}
	if (current_action != ACTION_EDIT_POINT) {
		return;
	}

	point_drag_index = find_grab_point(editing_points, in_xform, in_event->get_position(), get_grab_radius());
	if (point_drag_index == -1) {
		is_dragging = false;
	} else {
		drag_from = in_event->get_position();
	}
}

// Custom polygons

void Polygon2DEditor::_press_add_polygon(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform) {
	const int closest = find_grab_point(editing_points, in_xform, in_event->get_position(), get_grab_radius());
	if (closest == -1) {
		return;
	}

	if (polygon_create.size() && closest == polygon_create[0]) {
		// The first point again closes the polygon.
		if (polygon_create.size() < 3) {
			_show_error(TTR("Invalid Polygon (need 3 different vertices)"));
		} else {
			Array polygons = node->get_polygons().duplicate(); // A copy, because the array is shared.
			polygons.push_back(polygon_create);
			PropertyAction(TTR("Add Custom Polygon"), node).set("set_polygons", polygons, node->get_polygons());
		}
		polygon_create.clear();
	} else if (!polygon_create.has(closest)) {
		// The point is added at once, and the line to the pointer follows the mouse.
		create_to = in_xform.affine_inverse().xform(in_event->get_position());
		polygon_create.push_back(closest);
	}
}

void Polygon2DEditor::_press_remove_polygon(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform) {
	const int index = find_polygon_at(node->get_polygons(), editing_points, in_xform, in_event->get_position());
	if (index == -1) {
		return;
	}

	Array polygons = node->get_polygons().duplicate(); // A copy, because the array is shared.
	polygons.remove_at(index);
	PropertyAction(TTR("Remove Custom Polygon"), node).set("set_polygons", polygons, node->get_polygons());
}

void Polygon2DEditor::_press_paint_weight() {
	const int bone = _get_selected_bone();
	if (bone != -1 && node->get_bone_weights(bone).size() == editing_points.size()) {
		prev_weights = node->get_bone_weights(bone);
		bone_painting = true;
		bone_painting_bone = bone;
	}
}

// Mouse motion

void Polygon2DEditor::_move_pointer(const Ref<InputEventMouseMotion> &in_event, const Transform2D &in_xform) {
	_update_hover(in_event, in_xform);

	if (is_dragging) {
		_drag_pointer(in_event, in_xform);
		CanvasItemEditor::get_singleton()->update_viewport();
		canvas->queue_redraw();
	} else if (polygon_create.size()) {
		create_to = in_xform.affine_inverse().xform(in_event->get_position());
		canvas->queue_redraw();
	} else if (selected_action == ACTION_PAINT_WEIGHT || selected_action == ACTION_CLEAR_WEIGHT) {
		bone_paint_pos = in_event->get_position();
		canvas->queue_redraw();
	}
}

void Polygon2DEditor::_update_hover(const Ref<InputEventMouseMotion> &in_event, const Transform2D &in_xform) {
	const Vector2 position = in_xform.affine_inverse().xform(in_event->get_position());
	int new_hover = hovered_point;

	// While a polygon is drawn, its first point lights up when a click would close it.
	if (is_creating) {
		if (editing_points.size() > 2 && is_on_handle(position, node->get_polygon()[0], draw_zoom)) {
			new_hover = 0;
		} else if (hovered_point == 0) {
			new_hover = -1;
		}
	}

	if (selected_action == ACTION_REMOVE_INTERNAL || selected_action == ACTION_EDIT_POINT || selected_action == ACTION_ADD_POLYGON) {
		const bool shows_polygon = current_mode == MODE_POINTS || current_mode == MODE_POLYGONS;
		const int under_pointer = find_hovered_point(shows_polygon ? node->get_polygon() : node->get_uv(), position, draw_zoom);
		if (under_pointer >= 0 || new_hover >= 0) {
			new_hover = under_pointer;
		}
	}

	if (new_hover != hovered_point) {
		hovered_point = new_hover;
		canvas->queue_redraw();
	}
}

void Polygon2DEditor::_apply_points(const Vector<Vector2> &in_points) {
	if (current_mode == MODE_UV) {
		node->set_uv(in_points);
	} else if (current_mode == MODE_POINTS) {
		node->set_polygon(in_points);
	}
}

void Polygon2DEditor::_drag_pointer(const Ref<InputEventMouseMotion> &in_event, const Transform2D &in_xform) {
	const Transform2D inverse = in_xform.affine_inverse();
	const Vector2 drag_to = snap_point(in_event->get_position());

	switch (current_action) {
		case ACTION_EDIT_POINT: {
			Vector<Vector2> moved = editing_points;
			moved.set(point_drag_index, inverse.xform(snap_point(in_event->get_position())));
			_apply_points(moved);
		} break;
		case ACTION_MOVE: {
			_apply_points(move_points(editing_points, inverse.basis_xform(drag_to - drag_from)));
		} break;
		case ACTION_ROTATE: {
			const Vector2 center = get_center(editing_points);
			_apply_points(rotate_points(editing_points, center, get_drag_angle(drag_from, drag_to, in_xform.xform(center))));
		} break;
		case ACTION_SCALE: {
			const Vector2 center = get_center(editing_points);
			real_t scale = 1.0;
			if (!get_drag_scale(drag_from, drag_to, in_xform.xform(center), scale)) {
				break;
			}
			_apply_points(scale_points(editing_points, center, scale));
		} break;
		case ACTION_PAINT_WEIGHT:
		case ACTION_CLEAR_WEIGHT: {
			bone_paint_pos = in_event->get_position();
		} break;
		// The line of a new polygon follows the pointer.
		case ACTION_CREATE: {
			if (is_creating) {
				create_to = inverse.xform(snap_point(in_event->get_position()));
			}
		} break;
		default: {
		}
	}

	if (bone_painting) {
		_paint_bone_weights(in_xform);
	}
}

void Polygon2DEditor::_paint_bone_weights(const Transform2D &in_xform) {
	Vector<float> weights = node->get_bone_weights(bone_painting_bone);
	// The clear tool takes weight away with the same brush.
	const real_t strength = bone_paint_strength->get_value();
	const real_t amount = selected_action == ACTION_CLEAR_WEIGHT ? -strength : strength;
	paint_weights(weights, prev_weights, editing_points, in_xform, bone_paint_pos, bone_paint_radius->get_value() * EDSCALE, amount);
	node->set_bone_weights(bone_painting_bone, weights);
}
