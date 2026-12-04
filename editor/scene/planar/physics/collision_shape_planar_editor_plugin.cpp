/**************************************************************************/
/*  collision_shape_planar_editor_plugin.cpp                                  */

#include "collision_shape_planar_editor_plugin.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/planar/capsule_shape_planar.h"
#include "scene/resources/planar/circle_shape_planar.h"
#include "scene/resources/planar/concave_polygon_shape_planar.h"
#include "scene/resources/planar/convex_polygon_shape_planar.h"
#include "scene/resources/planar/rectangle_shape_planar.h"
#include "scene/resources/planar/segment_shape_planar.h"
#include "scene/resources/planar/separation_ray_shape_planar.h"
#include "scene/resources/planar/world_boundary_shape_planar.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"

CollisionShape2DEditor::CollisionShape2DEditor() {
	grab_threshold = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
}

void CollisionShape2DEditor::_node_removed(Entity *in_node_arg) {
	if (in_node_arg == node) {
		node = nullptr;
	}
}

Variant CollisionShape2DEditor::get_handle_value(int idx) const {
	switch (shape_type) {
		case CAPSULE_SHAPE: {
			Ref<CapsuleShape2D> capsule = node->get_shape();
			return Vector2(capsule->get_radius(), capsule->get_height());

		} break;

		case CIRCLE_SHAPE: {
			Ref<CircleShape2D> circle = node->get_shape();

			if (idx == 0) {
				return circle->get_radius();
			}

		} break;

		case CONCAVE_POLYGON_SHAPE: {
			Ref<ConcavePolygonShape2D> shape = node->get_shape();
			const Vector<Vector2> &segments = shape->get_segments();
			return segments[idx];

		} break;

		case CONVEX_POLYGON_SHAPE: {
			Ref<ConvexPolygonShape2D> shape = node->get_shape();
			const Vector<Vector2> &points = shape->get_points();
			return points[idx];

		} break;

		case WORLD_BOUNDARY_SHAPE: {
			Ref<WorldBoundaryShape2D> world_boundary = node->get_shape();

			if (idx == 0) {
				return world_boundary->get_distance();
			} else {
				return world_boundary->get_normal();
			}

		} break;

		case SEPARATION_RAY_SHAPE: {
			Ref<SeparationRayShape2D> ray = node->get_shape();

			if (idx == 0) {
				return ray->get_length();
			}

		} break;

		case RECTANGLE_SHAPE: {
			Ref<RectangleShape2D> rect = node->get_shape();

			if (idx < 8) {
				return rect->get_size().abs();
			}

		} break;

		case SEGMENT_SHAPE: {
			Ref<SegmentShape2D> seg = node->get_shape();

			if (idx == 0) {
				return seg->get_a();
			} else if (idx == 1) {
				return seg->get_b();
			}

		} break;
	}

	return Variant();
}

void CollisionShape2DEditor::set_handle(int idx, Point2 &in_point) {
	switch (shape_type) {
		case CAPSULE_SHAPE: {
			if (idx < 2) {
				Ref<CapsuleShape2D> capsule = node->get_shape();

				real_t parameter = Math::abs(in_point[idx]);

				if (idx == 0) {
					capsule->set_radius(parameter);
				} else if (idx == 1) {
					capsule->set_height(parameter * 2);
				}
			}

		} break;

		case CIRCLE_SHAPE: {
			Ref<CircleShape2D> circle = node->get_shape();
			circle->set_radius(in_point.length());
		} break;

		case CONCAVE_POLYGON_SHAPE: {
			Ref<ConcavePolygonShape2D> concave_shape = node->get_shape();

			Vector<Vector2> segments = concave_shape->get_segments();

			RETURN_IF_BAD_INDEX(idx, segments.size());
			segments.write[idx] = in_point;

			concave_shape->set_segments(segments);

		} break;

		case CONVEX_POLYGON_SHAPE: {
			Ref<ConvexPolygonShape2D> convex_shape = node->get_shape();

			Vector<Vector2> points = convex_shape->get_points();

			RETURN_IF_BAD_INDEX(idx, points.size());
			points.write[idx] = in_point;

			convex_shape->set_points(points);

		} break;

		case WORLD_BOUNDARY_SHAPE: {
			if (idx < 2) {
				Ref<WorldBoundaryShape2D> world_boundary = node->get_shape();

				if (idx == 0) {
					Vector2 normal = world_boundary->get_normal();
					world_boundary->set_distance(in_point.dot(normal) / normal.length_squared());
				} else {
					real_t dir = world_boundary->get_distance() < 0 ? -1 : 1;
					world_boundary->set_normal(in_point.normalized() * dir);
				}
			}
		} break;

		case SEPARATION_RAY_SHAPE: {
			Ref<SeparationRayShape2D> ray = node->get_shape();

			ray->set_length(Math::abs(in_point.y));
		} break;

		case RECTANGLE_SHAPE: {
			if (idx < 8) {
				Ref<RectangleShape2D> rect = node->get_shape();
				Vector2 size = (Point2)original;

				if (RECT_HANDLES[idx].x != 0) {
					size.x = in_point.x * RECT_HANDLES[idx].x * 2;
				}
				if (RECT_HANDLES[idx].y != 0) {
					size.y = in_point.y * RECT_HANDLES[idx].y * 2;
				}

				if (Input::get_singleton()->is_key_pressed(Key::ALT)) {
					rect->set_size(size.abs());
					node->set_global_position(original_transform.get_origin());
				} else {
					rect->set_size(((Point2)original + (size - (Point2)original) * 0.5).abs());
					Point2 pos;
					pos += (size - (Point2)original) * 0.5 * RECT_HANDLES[idx] * 0.5;
					node->set_global_position(original_transform.xform(pos));
				}
			}

		} break;

		case SEGMENT_SHAPE: {
			if (edit_handle < 2) {
				Ref<SegmentShape2D> seg = node->get_shape();

				if (idx == 0) {
					seg->set_a(in_point);
				} else if (idx == 1) {
					seg->set_b(in_point);
				}
			}
		} break;
	}
}

void CollisionShape2DEditor::commit_handle(int idx, Variant &in_org) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Set Handle"));

	switch (shape_type) {
		case CAPSULE_SHAPE: {
			Ref<CapsuleShape2D> capsule = node->get_shape();

			Vector2 values = in_org;

			if (idx == 0) {
				undo_redo->add_do_method(capsule.ptr(), "set_radius", capsule->get_radius());
			} else if (idx == 1) {
				undo_redo->add_do_method(capsule.ptr(), "set_height", capsule->get_height());
			}
			undo_redo->add_undo_method(capsule.ptr(), "set_radius", values[0]);
			undo_redo->add_undo_method(capsule.ptr(), "set_height", values[1]);

		} break;

		case CIRCLE_SHAPE: {
			Ref<CircleShape2D> circle = node->get_shape();

			undo_redo->add_do_method(circle.ptr(), "set_radius", circle->get_radius());
			undo_redo->add_undo_method(circle.ptr(), "set_radius", in_org);

		} break;

		case CONCAVE_POLYGON_SHAPE: {
			Ref<ConcavePolygonShape2D> concave_shape = node->get_shape();

			Vector2 values = in_org;

			Vector<Vector2> undo_segments = concave_shape->get_segments();

			RETURN_IF_BAD_INDEX(idx, undo_segments.size());
			undo_segments.write[idx] = values;

			undo_redo->add_do_method(concave_shape.ptr(), "set_segments", concave_shape->get_segments());
			undo_redo->add_undo_method(concave_shape.ptr(), "set_segments", undo_segments);

		} break;

		case CONVEX_POLYGON_SHAPE: {
			Ref<ConvexPolygonShape2D> convex_shape = node->get_shape();

			Vector2 values = in_org;

			Vector<Vector2> undo_points = convex_shape->get_points();

			RETURN_IF_BAD_INDEX(idx, undo_points.size());
			undo_points.write[idx] = values;

			undo_redo->add_do_method(convex_shape.ptr(), "set_points", convex_shape->get_points());
			undo_redo->add_undo_method(convex_shape.ptr(), "set_points", undo_points);

		} break;

		case WORLD_BOUNDARY_SHAPE: {
			Ref<WorldBoundaryShape2D> world_boundary = node->get_shape();

			if (idx == 0) {
				undo_redo->add_do_method(world_boundary.ptr(), "set_distance", world_boundary->get_distance());
				undo_redo->add_undo_method(world_boundary.ptr(), "set_distance", in_org);
			} else {
				undo_redo->add_do_method(world_boundary.ptr(), "set_normal", world_boundary->get_normal());
				undo_redo->add_undo_method(world_boundary.ptr(), "set_normal", in_org);
			}

		} break;

		case SEPARATION_RAY_SHAPE: {
			Ref<SeparationRayShape2D> ray = node->get_shape();

			undo_redo->add_do_method(ray.ptr(), "set_length", ray->get_length());
			undo_redo->add_undo_method(ray.ptr(), "set_length", in_org);

		} break;

		case RECTANGLE_SHAPE: {
			Ref<RectangleShape2D> rect = node->get_shape();

			undo_redo->add_do_method(rect.ptr(), "set_size", rect->get_size());
			undo_redo->add_do_method(node, "set_global_transform", node->get_global_transform());
			undo_redo->add_undo_method(rect.ptr(), "set_size", in_org);
			undo_redo->add_undo_method(node, "set_global_transform", original_transform);

		} break;

		case SEGMENT_SHAPE: {
			Ref<SegmentShape2D> seg = node->get_shape();
			if (idx == 0) {
				undo_redo->add_do_method(seg.ptr(), "set_a", seg->get_a());
				undo_redo->add_undo_method(seg.ptr(), "set_a", in_org);
			} else if (idx == 1) {
				undo_redo->add_do_method(seg.ptr(), "set_b", seg->get_b());
				undo_redo->add_undo_method(seg.ptr(), "set_b", in_org);
			}

		} break;
	}

	undo_redo->commit_action();
}

bool CollisionShape2DEditor::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	if (!node) {
		return false;
	}

	if (!node->is_visible_in_stage()) {
		return false;
	}

	Viewport *vp = node->get_viewport();
	if (vp && !vp->is_visible_subviewport()) {
		return false;
	}

	if (shape_type == -1) {
		return false;
	}

	Ref<InputEventMouseButton> mb = in_event;

	if (mb.is_valid()) {
		Vector2 gpoint = mb->get_position();

		if (mb->get_button_index() == MouseButton::LEFT) {
			if (mb->is_pressed()) {
				edit_handle = hover_handle;
				if (edit_handle == -1) {
					pressed = false;

					return false;
				}

				original_mouse_pos = gpoint;
				original_point = handles[edit_handle];
				original = get_handle_value(edit_handle);
				original_transform = node->get_global_transform();
				last_point = original;
				pressed = true;

				return true;

			} else if (pressed) {
				Ref<InputEventMouse> m = in_event;
				if (m.is_valid() && original_mouse_pos != m->get_position()) {
					commit_handle(edit_handle, original);
				}

				edit_handle = -1;
				pressed = false;

				return true;
			}
		} else if (pressed) {
			// Cancel the drag.
			if (ED_IS_SHORTCUT("canvas_item_editor/cancel_transform", in_event) ||
					(mb->is_pressed() && mb->get_button_index() == MouseButton::RIGHT)) {
				Ref<InputEventMouse> m = in_event;
				if (m.is_valid() && original_mouse_pos != m->get_position()) {
					set_handle(edit_handle, original_point);
				}

				CanvasItemEditor::get_singleton()->set_cursor_shape_override();
				edit_handle = -1;
				pressed = false;

				return true;
			}
		}

		return false;
	}

	Ref<InputEventMouseMotion> mm = in_event;

	if (mm.is_valid()) {
		if (edit_handle == -1) {
			_update_hover(mm->get_position());
			return false;
		}

		if (!pressed) {
			return false;
		}

		Vector2 cpoint = canvas_item_editor->get_canvas_item_manipulator()->snap_point(canvas_item_editor->get_canvas_transform().affine_inverse().xform(mm->get_position()));
		cpoint = (node->get_viewport()->get_popup_base_transform() * node->get_canvas_transform()).affine_inverse().xform(cpoint);
		cpoint = original_transform.affine_inverse().xform(cpoint);
		last_point = cpoint;

		set_handle(edit_handle, cpoint);

		return true;
	}

	Ref<InputEventKey> k = in_event;

	if (k.is_valid()) {
		if (edit_handle == -1 || !pressed || k->is_echo()) {
			return false;
		}

		if (shape_type == RECTANGLE_SHAPE && k->get_keycode() == Key::ALT) {
			set_handle(edit_handle, last_point); // Update handle when Alt key is toggled.
		}
	}

	return false;
}

void CollisionShape2DEditor::_update_hover(const Vector2 &in_mouse_pos) {
	Transform2D xform = canvas_item_editor->get_canvas_transform() * node->get_screen_transform();

	int new_hover_handle = -1;
	for (int i = 0; i < handles.size(); i++) {
		if (xform.xform(handles[i]).distance_to(in_mouse_pos) < grab_threshold) {
			new_hover_handle = i;
			break;
		}
	}

	if (new_hover_handle == hover_handle) {
		return;
	}
	hover_handle = new_hover_handle;

	if (hover_handle == -1) {
		CanvasItemEditor::get_singleton()->set_cursor_shape_override();
		return;
	}

	CursorShape cursor_shape = CURSOR_ARROW;
	Vector2 local_dir;
	switch (shape_type) {
		case CAPSULE_SHAPE: {
			if (hover_handle == 0) {
				local_dir = Vector2(1, 0);
			} else if (hover_handle == 1) {
				local_dir = Vector2(0, 1);
			}
		} break;

		case CIRCLE_SHAPE: {
			local_dir = Vector2(1, 0);
		} break;

		case RECTANGLE_SHAPE: {
			local_dir = RECT_HANDLES[hover_handle];
		} break;

		case CONCAVE_POLYGON_SHAPE:
		case CONVEX_POLYGON_SHAPE:
		case WORLD_BOUNDARY_SHAPE:
		case SEPARATION_RAY_SHAPE:
		case SEGMENT_SHAPE: {
			cursor_shape = CURSOR_CROSS;
		} break;
	}

	if (local_dir != Vector2()) {
		real_t screen_angle = xform.basis_xform(local_dir).angle();
		CursorShape rect_shapes[] = { CURSOR_HSIZE, CURSOR_FDIAGSIZE, CURSOR_VSIZE, CURSOR_BDIAGSIZE }; // Handles are ordered angle-wise, cursors are symmetrical, hence 4 instead of 8.
		int cursor_shape_index = Math::posmod(Math::round(screen_angle / (Math::PI / 4)), 4);
		cursor_shape = rect_shapes[cursor_shape_index];
	}
	CanvasItemEditor::get_singleton()->set_cursor_shape_override(cursor_shape);
}

void CollisionShape2DEditor::_shape_changed() {
	canvas_item_editor->update_viewport();

	if (current_shape.is_valid()) {
		current_shape->disconnect_changed(member_callable(canvas_item_editor, &CanvasItemEditor::update_viewport));
		current_shape = Ref<Shape2D>();
		shape_type = -1;
	}

	if (!node) {
		return;
	}

	current_shape = node->get_shape();

	if (current_shape.is_valid() && !EditorNode::get_singleton()->is_resource_read_only(current_shape)) {
		current_shape->connect_changed(member_callable(canvas_item_editor, &CanvasItemEditor::update_viewport));
	} else {
		return;
	}

	if (Object::cast_to<CapsuleShape2D>(*current_shape)) {
		shape_type = CAPSULE_SHAPE;
	} else if (Object::cast_to<CircleShape2D>(*current_shape)) {
		shape_type = CIRCLE_SHAPE;
	} else if (Object::cast_to<ConcavePolygonShape2D>(*current_shape)) {
		shape_type = CONCAVE_POLYGON_SHAPE;
	} else if (Object::cast_to<ConvexPolygonShape2D>(*current_shape)) {
		shape_type = CONVEX_POLYGON_SHAPE;
	} else if (Object::cast_to<WorldBoundaryShape2D>(*current_shape)) {
		shape_type = WORLD_BOUNDARY_SHAPE;
	} else if (Object::cast_to<SeparationRayShape2D>(*current_shape)) {
		shape_type = SEPARATION_RAY_SHAPE;
	} else if (Object::cast_to<RectangleShape2D>(*current_shape)) {
		shape_type = RECTANGLE_SHAPE;
	} else if (Object::cast_to<SegmentShape2D>(*current_shape)) {
		shape_type = SEGMENT_SHAPE;
	}
}

void CollisionShape2DEditor::forward_canvas_draw_over_viewport(Control *in_overlay) {
	if (!node) {
		return;
	}

	if (!node->is_visible_in_stage()) {
		return;
	}

	Viewport *vp = node->get_viewport();
	if (vp && !vp->is_visible_subviewport()) {
		return;
	}

	if (shape_type == -1) {
		return;
	}

	Transform2D gt = canvas_item_editor->get_canvas_transform() * node->get_screen_transform();

	Ref<Texture2D> h = get_editor_theme_icon(CACHED_NAME("EditorHandle"));
	Vector2 size = h->get_size() * 0.5;

	handles.clear();

	switch (shape_type) {
		case CAPSULE_SHAPE: {
			Ref<CapsuleShape2D> shape = current_shape;

			handles.resize(2);
			float radius = shape->get_radius();
			float height = shape->get_height() / 2;

			handles.write[0] = Point2(radius, 0);
			handles.write[1] = Point2(0, height);

			in_overlay->draw_texture(h, gt.xform(handles[0]) - size);
			in_overlay->draw_texture(h, gt.xform(handles[1]) - size);

		} break;

		case CIRCLE_SHAPE: {
			Ref<CircleShape2D> shape = current_shape;

			handles.resize(1);
			handles.write[0] = Point2(shape->get_radius(), 0);

			in_overlay->draw_texture(h, gt.xform(handles[0]) - size);

		} break;

		case CONCAVE_POLYGON_SHAPE: {
			Ref<ConcavePolygonShape2D> shape = current_shape;

			const Vector<Vector2> &segments = shape->get_segments();

			handles.resize(segments.size());
			for (int i = 0; i < handles.size(); i++) {
				handles.write[i] = segments[i];
				in_overlay->draw_texture(h, gt.xform(handles[i]) - size);
			}

		} break;

		case CONVEX_POLYGON_SHAPE: {
			Ref<ConvexPolygonShape2D> shape = current_shape;

			const Vector<Vector2> &points = shape->get_points();

			handles.resize(points.size());
			for (int i = 0; i < handles.size(); i++) {
				handles.write[i] = points[i];
				in_overlay->draw_texture(h, gt.xform(handles[i]) - size);
			}

		} break;

		case WORLD_BOUNDARY_SHAPE: {
			Ref<WorldBoundaryShape2D> shape = current_shape;

			handles.resize(2);
			handles.write[0] = shape->get_normal() * shape->get_distance();
			handles.write[1] = shape->get_normal() * (shape->get_distance() + 30.0);

			in_overlay->draw_texture(h, gt.xform(handles[0]) - size);
			in_overlay->draw_texture(h, gt.xform(handles[1]) - size);

		} break;

		case SEPARATION_RAY_SHAPE: {
			Ref<SeparationRayShape2D> shape = current_shape;

			handles.resize(1);
			handles.write[0] = Point2(0, shape->get_length());

			in_overlay->draw_texture(h, gt.xform(handles[0]) - size);

		} break;

		case RECTANGLE_SHAPE: {
			Ref<RectangleShape2D> shape = current_shape;

			handles.resize(8);
			Vector2 ext = shape->get_size() / 2;
			for (int i = 0; i < handles.size(); i++) {
				handles.write[i] = RECT_HANDLES[i] * ext;
				in_overlay->draw_texture(h, gt.xform(handles[i]) - size);
			}

		} break;

		case SEGMENT_SHAPE: {
			Ref<SegmentShape2D> shape = current_shape;

			handles.resize(2);
			handles.write[0] = shape->get_a();
			handles.write[1] = shape->get_b();

			in_overlay->draw_texture(h, gt.xform(handles[0]) - size);
			in_overlay->draw_texture(h, gt.xform(handles[1]) - size);

		} break;
	}
}

void CollisionShape2DEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect("entity_removed", member_callable(this, &CollisionShape2DEditor::_node_removed));
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			get_stage()->disconnect("entity_removed", member_callable(this, &CollisionShape2DEditor::_node_removed));
		} break;

		case NOTIFICATION_FRAME: {
			if (node && node->get_shape() != current_shape) {
				_shape_changed();
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/polygon_editor")) {
				grab_threshold = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
			}
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_OUT: {
			// Commit the drag if the window is focused out.
			if (pressed && edit_handle > 0) {
				commit_handle(edit_handle, original);

				edit_handle = -1;
				pressed = false;
			}
		} break;
	}
}

void CollisionShape2DEditor::edit(Entity *in_node_arg) {
	if (!canvas_item_editor) {
		canvas_item_editor = CanvasItemEditor::get_singleton();
	}

	if (in_node_arg) {
		node = Object::cast_to<CollisionShape2D>(in_node_arg);
		set_frame_enabled(true);
	} else {
		if (pressed) {
			set_handle(edit_handle, original_point);
			CanvasItemEditor::get_singleton()->set_cursor_shape_override();
			pressed = false;
		}
		edit_handle = -1;
		node = nullptr;
		set_frame_enabled(false);
	}
	_shape_changed();
}

void CollisionShape2DEditorPlugin::edit(Object *in_obj) {
	collision_shape_2d_editor->edit(Object::cast_to<Entity>(in_obj));
}

bool CollisionShape2DEditorPlugin::handles(Object *in_obj) const {
	return in_obj->is_class("CollisionShape2D");
}

void CollisionShape2DEditorPlugin::make_visible(bool visible) {
	if (!visible) {
		edit(nullptr);
	}
}

CollisionShape2DEditorPlugin::CollisionShape2DEditorPlugin() {
	collision_shape_2d_editor = heap_new(CollisionShape2DEditor);
	EditorNode::get_singleton()->get_gui_base()->add_child(collision_shape_2d_editor);
}
