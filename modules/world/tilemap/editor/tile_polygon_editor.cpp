/**************************************************************************/
/*  tile_polygon_editor.cpp                                               */

#include "tile_data_editors.h"
#include "tile_set_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/separator.h"
#include "scene/ui/spin_box.h"

namespace {

// The manager that records the editor's actions. An editor that opted out of undo gets a private
// manager that is dropped with the scope, so its actions are discarded.
class PolygonUndoScope {
	EditorUndoRedoManager *manager = nullptr;
	bool owns_manager = false;

public:
	explicit PolygonUndoScope(bool in_recorded) :
			manager(in_recorded ? EditorUndoRedoManager::get_singleton() : heap_new(EditorUndoRedoManager)),
			owns_manager(!in_recorded) {}
	PolygonUndoScope(const PolygonUndoScope &) = delete;
	PolygonUndoScope &operator=(const PolygonUndoScope &) = delete;
	~PolygonUndoScope() {
		if (owns_manager) {
			heap_delete(manager);
		}
	}

	[[nodiscard]] EditorUndoRedoManager *get() const { return manager; }
};

Button *new_flat_button(const String &in_tooltip, bool in_toggle) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_toggle_mode(in_toggle);
	button->set_tooltip_text(in_tooltip);
	return button;
}

} // namespace

Transform2D GenericTilePolygonEditor::_view_transform() const {
	const real_t zoom = editor_zoom_widget->get_zoom();
	Transform2D view;
	view.set_scale(Vector2(zoom, zoom));
	view.set_origin(base_control->get_size() / 2 + panning);
	return view;
}

Rect2 GenericTilePolygonEditor::_draw_tile_background(const TileData *in_tile_data, const Rect2 &in_region) {
	Rect2 texture_rect(Vector2(), in_region.size);
	if (in_tile_data) {
		texture_rect.position -= in_tile_data->get_texture_origin();
		if (in_tile_data->get_transpose()) {
			texture_rect.size = Size2(texture_rect.size.y, texture_rect.size.x);
		}
	}
	// The half-size offset comes after the transpose, which swaps the size.
	texture_rect.position -= texture_rect.size / 2;
	base_control->draw_rect(texture_rect, Color(1, 1, 1, 0.3));

	if (in_tile_data && background_atlas_source->get_texture().is_valid()) {
		Size2 flipped_size = in_region.size;
		flipped_size.x *= in_tile_data->get_flip_h() ? -1 : 1;
		flipped_size.y *= in_tile_data->get_flip_v() ? -1 : 1;
		// The destination position follows the transpose, the size does not.
		base_control->draw_texture_rect_region(background_atlas_source->get_texture(), Rect2(texture_rect.position, flipped_size), in_region, in_tile_data->get_modulate(), in_tile_data->get_transpose());
	}
	return texture_rect;
}

void GenericTilePolygonEditor::_draw_snap_grid(const Rect2 &in_area, const Size2 &in_tile_size) {
	const Vector2 spacing = in_tile_size / snap_subdivision->get_value();
	const Vector2 origin = -in_tile_size / 2;
	const Color line_color(1, 1, 1, 0.33);

	const auto sweep = [](real_t in_start, real_t in_step, real_t in_limit, const auto &in_draw_at) {
		for (real_t at = in_start; in_step > 0 ? at < in_limit : at > in_limit; at += in_step) {
			in_draw_at(at);
		}
	};
	const auto row = [&](real_t y) { base_control->draw_line(Vector2(in_area.get_position().x, y), Vector2(in_area.get_end().x, y), line_color); };
	const auto column = [&](real_t x) { base_control->draw_line(Vector2(x, in_area.get_position().y), Vector2(x, in_area.get_end().y), line_color); };

	// Lines run both ways from the tile corner, so the tile edges always have one.
	sweep(origin.y, spacing.y, in_area.get_end().y, row);
	sweep(origin.y - spacing.y, -spacing.y, in_area.get_position().y, row);
	sweep(origin.x, spacing.x, in_area.get_end().x, column);
	sweep(origin.x - spacing.x, -spacing.x, in_area.get_position().x, column);
}

void GenericTilePolygonEditor::_draw_polygons() {
	const bool creating = !in_creation_polygon.is_empty();
	for (const Vector<Vector2> &polygon : polygons) {
		Color color = creating ? polygon_color.darkened(0.3) : polygon_color;
		color.a = 0.5;
		base_control->draw_polygon(polygon, Vector<Color>{ color });

		color.a = 0.7;
		for (int j = 0; j < polygon.size(); j++) {
			// The last point joins the first. No modulo here, because MSVC reads it as a mod by zero.
			base_control->draw_line(polygon[j], polygon[j + 1 == polygon.size() ? 0 : j + 1], color);
		}
	}
	for (int i = 0; i + 1 < in_creation_polygon.size(); i++) {
		base_control->draw_line(in_creation_polygon[i], in_creation_polygon[i + 1], Color(1.0, 1.0, 1.0));
	}
}

void GenericTilePolygonEditor::_draw_handles(const Transform2D &in_xform, const Point2 &in_creation_point) {
	const Ref<Texture2D> handle = get_editor_theme_icon(CACHED_NAME("EditorPathSharpHandle"));
	const Ref<Texture2D> add_handle = get_editor_theme_icon(CACHED_NAME("EditorHandleAdd"));
	const auto draw_handle = [&](const Point2 &in_point, const Color &in_modulate = Color(1, 1, 1)) {
		base_control->draw_texture(handle, in_xform.xform(in_point) - handle->get_size() / 2, in_modulate);
	};

	// The handle being dragged is tinted, or else the one under the mouse.
	const bool dragging_point = drag_type == DRAG_TYPE_DRAG_POINT;
	const int tinted_polygon = dragging_point ? drag_polygon_index : (hovered_point_index >= 0 ? hovered_polygon_index : -1);
	const int tinted_point = dragging_point ? drag_point_index : (hovered_point_index >= 0 ? hovered_point_index : -1);

	if (!in_creation_polygon.is_empty()) {
		for (const Point2 &point : in_creation_polygon) {
			draw_handle(point);
		}
	} else {
		for (unsigned int i = 0; i < polygons.size(); i++) {
			for (int j = 0; j < polygons[i].size(); j++) {
				const bool tinted = tinted_polygon == (int)i && tinted_point == j;
				draw_handle(polygons[i][j], tinted ? Color(0.4, 1, 1) : Color(1, 1, 1));
			}
		}
	}

	if (tinted_polygon >= 0) {
		const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
		const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
		const String text = multiple_polygon_mode ? vformat("%d:%d", tinted_polygon, tinted_point) : vformat("%d", tinted_point);
		const Size2 text_size = font->get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size);
		base_control->draw_string(font, in_xform.xform(polygons[tinted_polygon][tinted_point]) - text_size * 0.5, text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(1.0, 1.0, 1.0, 0.5));
	}

	if (drag_type == DRAG_TYPE_CREATE_POINT) {
		draw_handle(in_creation_point, Color(0.4, 1, 1));
	}
	if (hovered_segment_index >= 0) {
		base_control->draw_texture(add_handle, in_xform.xform(hovered_segment_point) - add_handle->get_size() / 2);
	}
}

void GenericTilePolygonEditor::_base_control_draw() {
	RETURN_IF(tile_set.is_null());

	TileData *tile_data = nullptr;
	Rect2 background_region(Vector2(), tile_set->get_tile_size());
	if (background_atlas_source.is_valid()) {
		tile_data = background_atlas_source->get_tile_data(background_atlas_coords, background_alternative_id);
		RETURN_IF_NULL(tile_data);
		background_region = background_atlas_source->get_tile_texture_region(background_atlas_coords);
	}

	if (base_control->has_focus()) {
		const Ref<StyleBox> focus_stylebox = get_theme_stylebox(CACHED_NAME("Focus"), EditorStringName(EditorStyles));
		base_control->draw_style_box(focus_stylebox, Rect2(Vector2(), base_control->get_size()));
	}

	const Transform2D xform = _view_transform();
	base_control->draw_set_transform_matrix(xform);
	const Rect2 texture_rect = _draw_tile_background(tile_data, background_region);

	const Size2 base_tile_size = tile_set->get_tile_size();
	Rect2 grid_area(-base_tile_size / 2, base_tile_size);
	grid_area.expand_to(texture_rect.get_end());
	grid_area.expand_to(texture_rect.position);
	base_control->draw_rect(grid_area, Color(1, 1, 1, 0.3), false);
	if (current_snap_option == SNAP_GRID) {
		_draw_snap_grid(grid_area, base_tile_size);
	}

	_draw_polygons();

	const Point2 mouse_point = _snapped_position(xform.affine_inverse().xform(base_control->get_local_mouse_position()));
	if (drag_type == DRAG_TYPE_CREATE_POINT && !in_creation_polygon.is_empty()) {
		base_control->draw_line(in_creation_polygon[in_creation_polygon.size() - 1], mouse_point, Color(1.0, 1.0, 1.0));
	}

	// Handles and their text are drawn in screen space, so the tile never scales them.
	base_control->draw_set_transform_matrix(Transform2D());
	_draw_handles(xform, mouse_point);

	const Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
	Transform2D shape_scale;
	shape_scale.set_scale(base_tile_size);
	base_control->draw_set_transform_matrix(xform);
	tile_set->draw_tile_shape(base_control, shape_scale, grid_color, false);
	base_control->draw_set_transform_matrix(Transform2D());
}

void GenericTilePolygonEditor::_center_view() {
	panning = Vector2();
	button_center_view->set_disabled(true);
	base_control->queue_redraw();
}

void GenericTilePolygonEditor::_zoom_changed() {
	base_control->queue_redraw();
}

void GenericTilePolygonEditor::_advanced_menu_item_pressed(int in_item_pressed) {
	PolygonUndoScope undo_scope(use_undo_redo);
	EditorUndoRedoManager *undo_redo = undo_scope.get();

	// Undo of a reset or a clear puts the current polygons back one by one.
	const auto undo_by_restoring = [&]() {
		undo_redo->add_undo_method(this, "clear_polygons");
		for (uint32_t i = 0; i < polygons.size(); i++) {
			undo_redo->add_undo_method(this, "add_polygon", polygons[i]);
		}
	};
	const auto commit = [&]() {
		// Both directions redraw first and tell the listeners second.
		undo_redo->add_do_method(base_control, "queue_redraw");
		undo_redo->add_undo_method(base_control, "queue_redraw");
		undo_redo->add_do_method(this, "emit_signal", "polygons_changed");
		undo_redo->add_undo_method(this, "emit_signal", "polygons_changed");
		undo_redo->commit_action(true);
	};

	struct TurnItem {
		int id;
		TilePolygonMath::Turn turn;
		String action;
	};
	const TurnItem turn_items[] = {
		{ ROTATE_RIGHT, TilePolygonMath::Turn::RIGHT, TTR("Rotate Polygons Right") },
		{ ROTATE_LEFT, TilePolygonMath::Turn::LEFT, TTR("Rotate Polygons Left") },
		{ FLIP_HORIZONTALLY, TilePolygonMath::Turn::FLIP_HORIZONTALLY, TTR("Flip Polygons Horizontally") },
		{ FLIP_VERTICALLY, TilePolygonMath::Turn::FLIP_VERTICALLY, TTR("Flip Polygons Vertically") },
	};

	if (in_item_pressed == RESET_TO_DEFAULT_TILE) {
		undo_redo->create_action(TTR("Reset Polygons"));
		undo_redo->add_do_method(this, "clear_polygons");
		undo_redo->add_do_method(this, "add_polygon", TilePolygonMath::scaled(tile_set->get_tile_shape_polygon(), tile_set->get_tile_size()));
		undo_by_restoring();
		commit();
	} else if (in_item_pressed == CLEAR_TILE) {
		undo_redo->create_action(TTR("Clear Polygons"));
		undo_redo->add_do_method(this, "clear_polygons");
		undo_by_restoring();
		commit();
	}
	for (const TurnItem &item : turn_items) {
		if (item.id != in_item_pressed) {
			continue;
		}
		undo_redo->create_action(item.action);
		for (unsigned int i = 0; i < polygons.size(); i++) {
			undo_redo->add_do_method(this, "set_polygon", i, TilePolygonMath::turned(polygons[i], item.turn));
			undo_redo->add_undo_method(this, "set_polygon", i, polygons[i]);
		}
		commit();
	}
}

TilePolygonMath::Hit GenericTilePolygonEditor::_vertex_near(const Point2 &in_position, const Transform2D &in_xform) const {
	const real_t grab_radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	return TilePolygonMath::nearest_vertex(polygons, in_position, in_xform, grab_radius);
}

TilePolygonMath::Hit GenericTilePolygonEditor::_edge_point_near(const Point2 &in_position, const Transform2D &in_xform) const {
	const real_t grab_radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	return TilePolygonMath::nearest_edge_point(polygons, in_position, in_xform, grab_radius, editor_zoom_widget->get_zoom());
}

Point2 GenericTilePolygonEditor::_snapped_position(const Point2 &in_point) const {
	const real_t grab_radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	Point2 point = in_point;
	if (tile_set.is_valid()) {
		const Vector<Point2> shape = TilePolygonMath::scaled(tile_set->get_tile_shape_polygon(), tile_set->get_tile_size());
		point = TilePolygonMath::snap_to_shape(point, shape, grab_radius / editor_zoom_widget->get_zoom(), grab_radius * 2.0).point;
	}
	switch (current_snap_option) {
		case SNAP_HALF_PIXEL:
			return point.snappedf(0.5);
		case SNAP_GRID:
			return TilePolygonMath::snapped_to_grid(point, tile_set->get_tile_size(), snap_subdivision->get_value());
		default:
			return point;
	}
}

bool GenericTilePolygonEditor::_remove_vertex_at(const Point2 &in_position, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo) {
	const TilePolygonMath::Hit hit = _vertex_near(in_position, in_xform);
	if (!hit.found()) {
		return false;
	}

	const PackedVector2Array before = polygons[hit.polygon];
	polygons[hit.polygon].remove_at(hit.index);
	in_undo_redo->create_action(TTR("Edit Polygons"));
	const bool polygon_vanishes = polygons[hit.polygon].size() < 3;
	if (polygon_vanishes) {
		remove_polygon(hit.polygon);
		in_undo_redo->add_do_method(this, "remove_polygon", hit.polygon);
		in_undo_redo->add_undo_method(this, "add_polygon", before, hit.polygon);
	} else {
		in_undo_redo->add_do_method(this, "set_polygon", hit.polygon, polygons[hit.polygon]);
		in_undo_redo->add_undo_method(this, "set_polygon", hit.polygon, before);
	}
	in_undo_redo->add_do_method(base_control, "queue_redraw");
	in_undo_redo->add_undo_method(base_control, "queue_redraw");
	in_undo_redo->commit_action(false);
	emit_signal(CACHED_NAME("polygons_changed"));
	return true;
}

void GenericTilePolygonEditor::_start_pan(const Point2 &in_position) {
	drag_type = DRAG_TYPE_PAN;
	drag_last_pos = in_position;
}

bool GenericTilePolygonEditor::_drag_motion(const Point2 &in_position, const Transform2D &in_xform) {
	if (drag_type == DRAG_TYPE_DRAG_POINT) {
		RETURN_VALUE_IF_BAD_INDEX(drag_polygon_index, (int)polygons.size(), false);
		RETURN_VALUE_IF_BAD_INDEX(drag_point_index, polygons[drag_polygon_index].size(), false);
		polygons[drag_polygon_index].write[drag_point_index] = _snapped_position(in_xform.affine_inverse().xform(in_position));
	} else if (drag_type == DRAG_TYPE_PAN) {
		panning += in_position - drag_last_pos;
		drag_last_pos = in_position;
		button_center_view->set_disabled(panning.is_zero_approx());
	} else {
		// Hover a vertex, and only when there is none, the edge under the mouse.
		const TilePolygonMath::Hit vertex = _vertex_near(in_position, in_xform);
		hovered_polygon_index = vertex.polygon;
		hovered_point_index = vertex.index;
		if (!vertex.found()) {
			const TilePolygonMath::Hit edge = _edge_point_near(in_position, in_xform);
			hovered_polygon_index = edge.polygon;
			hovered_segment_index = edge.index;
			hovered_segment_point = edge.point;
		}
	}
	return true;
}

void GenericTilePolygonEditor::_close_creation_polygon(EditorUndoRedoManager *in_undo_redo) {
	if (!multiple_polygon_mode) {
		clear_polygons();
	}
	const int added = add_polygon(in_creation_polygon);

	in_creation_polygon.clear();
	button_edit->set_pressed(true);
	in_undo_redo->create_action(TTR("Edit Polygons"));
	if (!multiple_polygon_mode) {
		in_undo_redo->add_do_method(this, "clear_polygons");
	}
	// The creation polygon was cleared above, so a redo adds nothing back.
	in_undo_redo->add_do_method(this, "add_polygon", in_creation_polygon);
	in_undo_redo->add_do_method(base_control, "queue_redraw");
	in_undo_redo->add_undo_method(this, "remove_polygon", added);
	in_undo_redo->add_undo_method(base_control, "queue_redraw");
	in_undo_redo->commit_action(false);
	emit_signal(CACHED_NAME("polygons_changed"));
}

void GenericTilePolygonEditor::_begin_point_drag(int in_polygon, int in_point) {
	drag_type = DRAG_TYPE_DRAG_POINT;
	drag_polygon_index = in_polygon;
	drag_point_index = in_point;
	drag_old_polygon = polygons[in_polygon];
}

void GenericTilePolygonEditor::_press_left(const Point2 &in_position, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo) {
	const BaseButton *tool = tools_button_group->get_pressed_button();
	if (tool != button_create) {
		in_creation_polygon.clear();
	}

	if (tool == button_create) {
		const real_t grab_radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
		const bool on_first_point = in_creation_polygon.size() >= 3 && in_position.distance_to(in_xform.xform(in_creation_polygon[0])) < grab_radius;
		if (on_first_point) {
			_close_creation_polygon(in_undo_redo);
		} else {
			drag_type = DRAG_TYPE_CREATE_POINT;
		}
	} else if (tool == button_edit) {
		const TilePolygonMath::Hit vertex = _vertex_near(in_position, in_xform);
		if (vertex.found()) {
			_begin_point_drag(vertex.polygon, vertex.index);
			return;
		}
		// Pressing an edge adds a vertex there and drags it.
		const TilePolygonMath::Hit edge = _edge_point_near(in_position, in_xform);
		if (edge.found()) {
			polygons[edge.polygon].insert(edge.index + 1, edge.point);
			_begin_point_drag(edge.polygon, edge.index + 1);
		}
	} else if (tool == button_delete) {
		_remove_vertex_at(in_position, in_xform, in_undo_redo);
	}
}

void GenericTilePolygonEditor::_release_left(const Point2 &in_position, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo) {
	if (drag_type == DRAG_TYPE_DRAG_POINT) {
		in_undo_redo->create_action(TTR("Edit Polygons"));
		in_undo_redo->add_do_method(this, "set_polygon", drag_polygon_index, polygons[drag_polygon_index]);
		in_undo_redo->add_do_method(base_control, "queue_redraw");
		in_undo_redo->add_undo_method(this, "set_polygon", drag_polygon_index, drag_old_polygon);
		in_undo_redo->add_undo_method(base_control, "queue_redraw");
		in_undo_redo->commit_action(false);
		emit_signal(CACHED_NAME("polygons_changed"));
	} else if (drag_type == DRAG_TYPE_CREATE_POINT) {
		in_creation_polygon.push_back(_snapped_position(in_xform.affine_inverse().xform(in_position)));
	}
	drag_type = DRAG_TYPE_NONE;
	drag_point_index = -1;
}

void GenericTilePolygonEditor::_press_right(const Point2 &in_position, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo) {
	// With the edit tool a right click removes a vertex, and pans when there is none under it.
	if (tools_button_group->get_pressed_button() == button_edit && _remove_vertex_at(in_position, in_xform, in_undo_redo)) {
		drag_type = DRAG_TYPE_NONE;
		return;
	}
	_start_pan(in_position);
}

void GenericTilePolygonEditor::_mouse_button(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo) {
	const MouseButton button = in_event->get_button_index();
	const Point2 position = in_event->get_position();
	const bool pressed = in_event->is_pressed();

	if ((button == MouseButton::WHEEL_UP || button == MouseButton::WHEEL_DOWN) && in_event->is_command_or_control_pressed()) {
		editor_zoom_widget->set_zoom_by_increments(button == MouseButton::WHEEL_UP ? 1 : -1);
		_zoom_changed();
		accept_event();
	} else if (button == MouseButton::LEFT) {
		if (pressed) {
			_press_left(position, in_xform, in_undo_redo);
		} else {
			_release_left(position, in_xform, in_undo_redo);
		}
	} else if (button == MouseButton::RIGHT && pressed) {
		_press_right(position, in_xform, in_undo_redo);
	} else if (button == MouseButton::MIDDLE && pressed) {
		_start_pan(position);
	} else if (button == MouseButton::RIGHT || button == MouseButton::MIDDLE) {
		drag_type = DRAG_TYPE_NONE;
	}
}

void GenericTilePolygonEditor::_base_control_gui_input(Ref<InputEvent> in_event) {
	PolygonUndoScope undo_scope(use_undo_redo);

	hovered_segment_point = Vector2();
	hovered_segment_index = -1;
	hovered_point_index = -1;
	hovered_polygon_index = -1;

	const Transform2D xform = _view_transform();

	const Ref<InputEventPanGesture> pan_gesture = in_event;
	if (pan_gesture.is_valid()) {
		drag_last_pos = Vector2();
		panning += pan_gesture->get_delta();
		button_center_view->set_disabled(panning.is_zero_approx());
		accept_event();
	}

	const Ref<InputEventMagnifyGesture> magnify_gesture = in_event;
	if (magnify_gesture.is_valid()) {
		const float zoomed = editor_zoom_widget->get_zoom() * magnify_gesture->get_factor();
		editor_zoom_widget->set_zoom(zoomed);
		_zoom_changed();
		accept_event();
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && !_drag_motion(motion->get_position(), xform)) {
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_mouse_button(button, xform, undo_scope.get());
	}

	base_control->queue_redraw();
}

void GenericTilePolygonEditor::_set_snap_option(int in_index) {
	current_snap_option = in_index;
	button_pixel_snap->set_button_icon(button_pixel_snap->get_popup()->get_item_icon(in_index));
	snap_subdivision->set_visible(in_index == SNAP_GRID);

	if (initializing) {
		return;
	}

	_store_snap_options();
	base_control->queue_redraw();
}

void GenericTilePolygonEditor::_store_snap_options() {
	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_project_metadata("editor_metadata", "tile_snap_option", current_snap_option);
	settings->set_project_metadata("editor_metadata", "tile_snap_subdiv", snap_subdivision->get_value());
}

void GenericTilePolygonEditor::_toggle_expand(bool in_expand) {
	if (in_expand) {
		TileSetEditor::get_singleton()->add_expanded_editor(this);
	} else {
		TileSetEditor::get_singleton()->remove_expanded_editor();
	}
}

void GenericTilePolygonEditor::set_use_undo_redo(bool in_use_undo_redo) {
	use_undo_redo = in_use_undo_redo;
}

void GenericTilePolygonEditor::set_tile_set(Ref<TileSet> in_tile_set) {
	RETURN_IF(in_tile_set.is_null());
	if (tile_set == in_tile_set) {
		return;
	}

	// The default polygon is the tile shape.
	clear_polygons();
	add_polygon(TilePolygonMath::scaled(in_tile_set->get_tile_shape_polygon(), in_tile_set->get_tile_size()));

	// A change of the tile set redraws the view.
	const Callable redraw_callback = member_callable((CanvasItem *)base_control, &CanvasItem::queue_redraw);
	if (tile_set.is_valid()) {
		tile_set->disconnect_changed(redraw_callback);
	}
	tile_set = in_tile_set;
	tile_set->connect_changed(redraw_callback);

	// Zoom in steps until the tile is about as tall as the view, then back off one step.
	const int target_height = 200 * EDSCALE;
	const auto zoom_while = [&](int in_step, float in_limit, auto in_wanted) {
		Vector2 zoomed_tile = editor_zoom_widget->get_zoom() * tile_set->get_tile_size();
		while (in_wanted(zoomed_tile.y)) {
			editor_zoom_widget->set_zoom_by_increments(in_step, false);
			const float zoom = editor_zoom_widget->get_zoom();
			zoomed_tile = zoom * tile_set->get_tile_size();
			if (Math::is_equal_approx(zoom, in_limit)) {
				break;
			}
		}
	};
	zoom_while(6, editor_zoom_widget->get_max_zoom(), [&](float height) { return height < target_height; });
	zoom_while(-6, editor_zoom_widget->get_min_zoom(), [&](float height) { return height > target_height; });
	editor_zoom_widget->set_zoom_by_increments(-6, false);
	_zoom_changed();
}

void GenericTilePolygonEditor::set_background_tile(const TileSetAtlasSource *in_atlas_source, const Vector2 &in_atlas_coords, int in_alternative_id) {
	RETURN_IF_NULL(in_atlas_source);
	background_atlas_source = in_atlas_source;
	background_atlas_coords = in_atlas_coords;
	background_alternative_id = in_alternative_id;
	base_control->queue_redraw();
}

int GenericTilePolygonEditor::get_polygon_count() {
	return polygons.size();
}

int GenericTilePolygonEditor::add_polygon(const Vector<Point2> &in_polygon, int in_index) {
	RETURN_VALUE_IF(in_polygon.size() < 3, -1);
	RETURN_VALUE_IF(!multiple_polygon_mode && polygons.size() >= 1, -1);

	const bool at_end = in_index < 0;
	if (at_end) {
		polygons.push_back(in_polygon);
	} else {
		polygons.insert(in_index, in_polygon);
	}
	button_edit->set_pressed(true);
	base_control->queue_redraw();
	return at_end ? polygons.size() - 1 : in_index;
}

void GenericTilePolygonEditor::remove_polygon(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, (int)polygons.size());
	polygons.remove_at(in_index);
	base_control->queue_redraw();

	// With nothing left to edit, the next click starts a new polygon.
	if (polygons.is_empty()) {
		button_create->set_pressed(true);
	}
}

void GenericTilePolygonEditor::clear_polygons() {
	base_control->queue_redraw();
	polygons.clear();
}

void GenericTilePolygonEditor::set_polygon(int in_polygon_index, const Vector<Point2> &in_polygon) {
	RETURN_IF_BAD_INDEX(in_polygon_index, (int)polygons.size());
	RETURN_IF(in_polygon.size() < 3);
	polygons[in_polygon_index] = in_polygon;
	button_edit->set_pressed(true);
	base_control->queue_redraw();
}

Vector<Point2> GenericTilePolygonEditor::get_polygon(int in_polygon_index) {
	RETURN_VALUE_IF_BAD_INDEX(in_polygon_index, (int)polygons.size(), Vector<Point2>());
	return polygons[in_polygon_index];
}

void GenericTilePolygonEditor::set_polygons_color(Color in_color) {
	polygon_color = in_color;
	base_control->queue_redraw();
}

void GenericTilePolygonEditor::set_multiple_polygon_mode(bool in_multiple_polygon_mode) {
	multiple_polygon_mode = in_multiple_polygon_mode;
}

void GenericTilePolygonEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!get_meta("reparented", false)) {
				button_expand->set_pressed_no_signal(false);
			}
		} break;

		case NOTIFICATION_START: {
			get_parent()->connect(SCENE_NAME(stage_exited), member_callable(TileSetEditor::get_singleton(), &TileSetEditor::remove_expanded_editor));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			const std::pair<Button *, StringName> button_icons[] = {
				{ button_expand, CACHED_NAME("DistractionFree") },
				{ button_create, CACHED_NAME("CurveCreate") },
				{ button_edit, CACHED_NAME("CurveEdit") },
				{ button_delete, CACHED_NAME("CurveDelete") },
				{ button_center_view, CACHED_NAME("CenterView") },
			};
			for (const auto &[button, icon] : button_icons) {
				button->set_button_icon(get_editor_theme_icon(icon));
			}
			button_advanced_menu->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));

			PopupMenu *snap_popup = button_pixel_snap->get_popup();
			snap_popup->set_item_icon(SNAP_NONE, get_editor_theme_icon(CACHED_NAME("SnapDisable")));
			snap_popup->set_item_icon(SNAP_HALF_PIXEL, get_editor_theme_icon(CACHED_NAME("Snap")));
			snap_popup->set_item_icon(SNAP_GRID, get_editor_theme_icon(CACHED_NAME("SnapGrid")));
			button_pixel_snap->set_button_icon(snap_popup->get_item_icon(current_snap_option));

			PopupMenu *menu = button_advanced_menu->get_popup();
			const std::pair<AdvancedMenuOption, StringName> menu_icons[] = {
				{ ROTATE_RIGHT, CACHED_NAME("RotateRight") },
				{ ROTATE_LEFT, CACHED_NAME("RotateLeft") },
				{ FLIP_HORIZONTALLY, CACHED_NAME("MirrorX") },
				{ FLIP_VERTICALLY, CACHED_NAME("MirrorY") },
			};
			for (const auto &[option, icon] : menu_icons) {
				menu->set_item_icon(menu->get_item_index(option), get_editor_theme_icon(icon));
			}
		} break;
	}
}

void GenericTilePolygonEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_polygon_count"), &GenericTilePolygonEditor::get_polygon_count);
	ClassRegistry::bind_method(D_METHOD("add_polygon", "polygon", "index"), &GenericTilePolygonEditor::add_polygon, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("remove_polygon", "index"), &GenericTilePolygonEditor::remove_polygon);
	ClassRegistry::bind_method(D_METHOD("clear_polygons"), &GenericTilePolygonEditor::clear_polygons);
	ClassRegistry::bind_method(D_METHOD("set_polygon", "index", "polygon"), &GenericTilePolygonEditor::set_polygon);
	ClassRegistry::bind_method(D_METHOD("get_polygon", "index"), &GenericTilePolygonEditor::get_polygon);

	ADD_SIGNAL(MethodInfo("polygons_changed"));
}

GenericTilePolygonEditor::GenericTilePolygonEditor() {
	toolbar = heap_new(HBoxContainer);
	add_child(toolbar);

	tools_button_group.instantiate();

	button_expand = new_flat_button(TTR("Expand editor"), true);
	button_expand->set_pressed(false);
	button_expand->connect(SCENE_NAME(toggled), member_callable(this, &GenericTilePolygonEditor::_toggle_expand));
	toolbar->add_child(button_expand);

	toolbar->add_child(heap_new(VSeparator));

	button_create = new_flat_button(TTR("Add polygon tool"), true);
	button_edit = new_flat_button(TTR("Edit points tool"), true);
	button_delete = new_flat_button(TTR("Delete points tool"), true);
	for (Button *tool : { button_create, button_edit, button_delete }) {
		tool->set_button_group(tools_button_group);
		toolbar->add_child(tool);
	}
	button_create->set_pressed(true);

	button_advanced_menu = heap_new(MenuButton);
	button_advanced_menu->set_theme_type_variation("FlatMenuButton");
	button_advanced_menu->set_accessibility_name(TTRC("Advanced"));
	button_advanced_menu->set_toggle_mode(true);
	button_advanced_menu->set_flat(false);
	PopupMenu *advanced_popup = button_advanced_menu->get_popup();
	advanced_popup->add_item(TTR("Reset to default tile shape"), RESET_TO_DEFAULT_TILE, Key::F);
	advanced_popup->add_item(TTR("Clear"), CLEAR_TILE, Key::C);
	advanced_popup->add_separator();
	advanced_popup->add_item(TTR("Rotate Right"), ROTATE_RIGHT, Key::R);
	advanced_popup->add_item(TTR("Rotate Left"), ROTATE_LEFT, Key::E);
	advanced_popup->add_item(TTR("Flip Horizontally"), FLIP_HORIZONTALLY, Key::H);
	advanced_popup->add_item(TTR("Flip Vertically"), FLIP_VERTICALLY, Key::V);
	advanced_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &GenericTilePolygonEditor::_advanced_menu_item_pressed));
	button_advanced_menu->set_focus_mode(FOCUS_ALL);
	button_advanced_menu->set_shortcut_context(this);
	toolbar->add_child(button_advanced_menu);

	toolbar->add_child(heap_new(VSeparator));

	button_pixel_snap = heap_new(MenuButton);
	toolbar->add_child(button_pixel_snap);
	button_pixel_snap->set_flat(false);
	button_pixel_snap->set_accessibility_name(TTRC("Snap"));
	button_pixel_snap->set_theme_type_variation("FlatMenuButton");
	button_pixel_snap->set_tooltip_text(TTR("Toggle Grid Snap"));
	PopupMenu *snap_popup = button_pixel_snap->get_popup();
	snap_popup->add_item(TTR("Disable Snap"), SNAP_NONE);
	snap_popup->add_item(TTR("Half-Pixel Snap"), SNAP_HALF_PIXEL);
	snap_popup->add_item(TTR("Grid Snap"), SNAP_GRID);
	snap_popup->connect("index_pressed", member_callable(this, &GenericTilePolygonEditor::_set_snap_option));

	snap_subdivision = heap_new(SpinBox);
	toolbar->add_child(snap_subdivision);
	snap_subdivision->set_accessibility_name(TTRC("Subdivision"));
	snap_subdivision->get_line_edit()->add_theme_constant_override("minimum_character_width", 2);
	snap_subdivision->set_min(1);
	snap_subdivision->set_max(99);

	Control *root = heap_new(Control);
	root->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	root->set_custom_minimum_size(Size2(0, 200 * EDSCALE));
	root->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	add_child(root);

	panel = heap_new(Panel);
	panel->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	panel->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	root->add_child(panel);

	base_control = heap_new(Control);
	base_control->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	base_control->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	base_control->connect(SCENE_NAME(draw), member_callable(this, &GenericTilePolygonEditor::_base_control_draw));
	base_control->connect(SCENE_NAME(gui_input), member_callable(this, &GenericTilePolygonEditor::_base_control_gui_input));
	base_control->set_clip_contents(true);
	base_control->set_focus_mode(Control::FOCUS_CLICK);
	root->add_child(base_control);
	snap_subdivision->connect(SCENE_NAME(value_changed), member_callable((CanvasItem *)base_control, &CanvasItem::queue_redraw).unbind(1));
	snap_subdivision->connect(SCENE_NAME(value_changed), member_callable(this, &GenericTilePolygonEditor::_store_snap_options).unbind(1));

	editor_zoom_widget = heap_new(EditorZoomWidget);
	editor_zoom_widget->setup_zoom_limits(0.125, 128.0);
	editor_zoom_widget->set_position(Vector2(5, 5));
	editor_zoom_widget->connect("zoom_changed", member_callable(this, &GenericTilePolygonEditor::_zoom_changed).unbind(1));
	editor_zoom_widget->set_shortcut_context(this);
	root->add_child(editor_zoom_widget);

	button_center_view = new_flat_button(TTR("Center View"), false);
	button_center_view->set_anchors_and_offsets_preset(Control::PRESET_TOP_RIGHT, Control::PRESET_MODE_MINSIZE, 5);
	button_center_view->set_grow_direction_preset(Control::PRESET_TOP_RIGHT);
	button_center_view->connect(SCENE_NAME(pressed), member_callable(this, &GenericTilePolygonEditor::_center_view));
	button_center_view->set_disabled(true);
	root->add_child(button_center_view);

	EditorSettings *settings = EditorSettings::get_singleton();
	snap_subdivision->set_value_no_signal(settings->get_project_metadata("editor_metadata", "tile_snap_subdiv", 4));
	_set_snap_option(settings->get_project_metadata("editor_metadata", "tile_snap_option", SNAP_NONE));
	initializing = false;
}
