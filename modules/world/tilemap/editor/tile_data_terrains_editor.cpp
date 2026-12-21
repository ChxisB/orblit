/**************************************************************************/
/*  tile_data_terrains_editor.cpp                                         */

#include "tile_data_editors.h"
#include "tile_editor_support.h"
#include "tile_terrain_paint.h"

#include "core/math/geometry_planar.h"
#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_properties.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"

namespace {

// The four corners of the rectangle a drag spans, as a polygon.
Vector<Point2> corners_between(const Point2 &in_start, const Point2 &in_end) {
	return { in_start, Vector2(in_end.x, in_start.y), in_end, Vector2(in_start.x, in_end.y) };
}

Vector<Vector2> moved_by(const Vector<Vector2> &in_polygon, const Vector2 &in_offset) {
	Vector<Vector2> moved = in_polygon;
	for (int i = 0; i < moved.size(); i++) {
		moved.write[i] += in_offset;
	}
	return moved;
}

String peering_bit_suffix(int in_bit) {
	return String("terrains_peering_bit/") + TileSet::CELL_NEIGHBOR_ENUM_TO_TEXT[in_bit];
}

Dictionary painted_terrain(int in_terrain_set, int in_terrain) {
	Dictionary painted;
	painted["terrain_set"] = in_terrain_set;
	painted["terrain"] = in_terrain;
	return painted;
}

// Records painting a terrain set onto a tile: redo sets it, undo brings back what `in_before` holds.
// `in_keep_bit` tells which peering bits are worth restoring.
template <typename KeepBit>
void record_terrain_set_paint(EditorUndoRedoManager *in_undo_redo, TileSetAtlasSource *in_source, const TileMapCell &in_cell, const Dictionary &in_before, const Variant &in_new_set, KeepBit in_keep_bit) {
	const auto path = [&](const String &in_suffix) {
		return TileEditorSupport::property_path(in_cell.get_atlas_coords(), in_cell.alternative_tile, in_suffix);
	};
	in_undo_redo->add_do_property(in_source, path("terrain_set"), in_new_set);
	in_undo_redo->add_undo_property(in_source, path("terrain_set"), in_before["terrain_set"]);
	if (int(in_before["terrain_set"]) < 0) {
		return;
	}
	in_undo_redo->add_undo_property(in_source, path("terrain"), in_before["terrain"]);
	const Array bits = in_before["terrain_peering_bits"];
	for (int i = 0; i < bits.size(); i++) {
		if (in_keep_bit(i)) {
			in_undo_redo->add_undo_property(in_source, path(peering_bit_suffix(i)), bits[i]);
		}
	}
}

} // namespace

void TileDataTerrainsEditor::_update_terrain_selector() {
	RETURN_IF(tile_set.is_null());

	Vector<String> set_options = { String(TTR("No terrains")) + String(":-1") };
	for (int i = 0; i < tile_set->get_terrain_sets_count(); i++) {
		set_options.push_back(vformat("Terrain Set %d", i));
	}
	terrain_set_property_editor->setup(set_options);
	terrain_set_property_editor->update_property();

	const int terrain_set = int(dummy_object->get("terrain_set"));
	if (terrain_set == -1) {
		terrain_property_editor->hide();
		return;
	}

	Vector<String> options = { String(TTR("No terrain")) + String(":-1") };
	const int terrain_count = tile_set->get_terrains_count(terrain_set);
	for (int i = 0; i < terrain_count; i++) {
		const String name = tile_set->get_terrain_name(terrain_set, i);
		options.push_back(name.is_empty() ? vformat("Terrain %d", i) : name);
	}
	terrain_property_editor->setup(options);
	terrain_property_editor->update_property();

	// The selector has no way to set icons, so they are put on its option button directly.
	const Size2i icon_size = Size2(16, 16) * EDSCALE;
	OptionButton *option_button = terrain_property_editor->get_option_button();
	for (int terrain = 0; terrain < terrain_count; terrain++) {
		Ref<Image> pixel = Image::create_empty(1, 1, false, Image::FORMAT_RGBA8);
		pixel->set_pixel(0, 0, tile_set->get_terrain_color(terrain_set, terrain));
		Ref<ImageTexture> icon = ImageTexture::create_from_image(pixel);
		icon->set_size_override(icon_size);
		option_button->set_item_icon(terrain + 1, icon);
	}
	terrain_property_editor->show();
}

void TileDataTerrainsEditor::_property_value_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field) {
	const Variant old_value = dummy_object->get(in_property);
	dummy_object->set(in_property, in_value);
	if (in_property == "terrain_set") {
		if (in_value != old_value) {
			dummy_object->set("terrain", -1);
		}
		_update_terrain_selector();
	}
	emit_signal(CACHED_NAME("needs_redraw"));
}

void TileDataTerrainsEditor::_tile_set_changed() {
	RETURN_IF(tile_set.is_null());

	// A selection that the tile set no longer has falls back to none.
	if (int(dummy_object->get("terrain_set")) >= tile_set->get_terrain_sets_count()) {
		dummy_object->set("terrain_set", -1);
	}
	const int terrain_set = int(dummy_object->get("terrain_set"));
	if (terrain_set >= 0 && int(dummy_object->get("terrain")) >= tile_set->get_terrains_count(terrain_set)) {
		dummy_object->set("terrain", -1);
	}

	_update_terrain_selector();
}

void TileDataTerrainsEditor::_begin_drag(DragType in_type, const Variant &in_painted_value) {
	drag_type = in_type;
	drag_modified.clear();
	drag_painted_value = in_painted_value;
}

void TileDataTerrainsEditor::_remember_tile(const TileMapCell &in_cell, TileData *in_tile_data) {
	if (!drag_modified.has(in_cell)) {
		drag_modified[in_cell] = TileTerrainPaint::snapshot(in_tile_data);
	}
}

void TileDataTerrainsEditor::_pick_terrain(TileData *in_tile_data, const Point2 &in_tile_point) {
	dummy_object->set("terrain_set", in_tile_data->get_terrain_set());
	dummy_object->set("terrain", TileTerrainPaint::terrain_at(tile_set.ptr(), in_tile_data, in_tile_point));
	terrain_set_property_editor->update_property();
	_update_terrain_selector();
	picker_button->set_pressed(false);
	accept_event();
}

void TileDataTerrainsEditor::_commit_terrain_bits_paint(TileSetAtlasSource *in_source) {
	const int terrain_set = int(Dictionary(drag_painted_value)["terrain_set"]);
	const int terrain = int(Dictionary(drag_painted_value)["terrain"]);
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Painting Terrain"));
	for (const KeyValue<TileMapCell, Variant> &entry : drag_modified) {
		const Dictionary before = entry.value;
		const Vector2i coords = entry.key.get_atlas_coords();
		const int alternative = entry.key.alternative_tile;
		const String terrain_path = TileEditorSupport::property_path(coords, alternative, "terrain");
		undo_redo->add_do_property(in_source, terrain_path, terrain);
		undo_redo->add_undo_property(in_source, terrain_path, before["terrain"]);
		const Array bits = before["terrain_peering_bits"];
		for (int i = 0; i < bits.size(); i++) {
			const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
			const String bit_path = TileEditorSupport::property_path(coords, alternative, peering_bit_suffix(i));
			if (tile_set->is_valid_terrain_peering_bit(terrain_set, bit)) {
				undo_redo->add_do_property(in_source, bit_path, terrain);
			}
			if (tile_set->is_valid_terrain_peering_bit(before["terrain_set"], bit)) {
				undo_redo->add_undo_property(in_source, bit_path, bits[i]);
			}
		}
	}
	undo_redo->commit_action(false);
	drag_type = DRAG_TYPE_NONE;
	accept_event();
}

void TileDataTerrainsEditor::_draw_hovered_tile(CanvasItem *in_canvas_item, const Transform2D &in_transform, const Vector2i &in_mouse, int in_terrain_set, const Vector2i &in_centre, bool in_matches) {
	const Color highlight(1.0, 1.0, 1.0, 0.5);
	Transform2D tile_xform;
	tile_xform.set_origin(in_centre);

	if (!in_matches) {
		// A tile of another terrain set is shaded as a whole.
		tile_xform.set_scale(tile_set->get_tile_size());
		tile_set->draw_tile_shape(in_canvas_item, in_transform * tile_xform, highlight, true);
		return;
	}
	// Of a tile that matches, only the terrain bit under the mouse is shaded.
	for (const TileTerrainPaint::Part &part : TileTerrainPaint::parts_of(tile_set.ptr(), in_terrain_set)) {
		if (Geometry2D::is_point_in_polygon(tile_xform.affine_inverse().xform(in_mouse), part.polygon)) {
			in_canvas_item->draw_set_transform_matrix(in_transform * tile_xform);
			in_canvas_item->draw_polygon(part.polygon, Vector<Color>{ highlight });
		}
	}
}

void TileDataTerrainsEditor::_draw_dimmed_tile(CanvasItem *in_canvas_item, const Transform2D &in_transform, const Rect2i &in_region, const TileData *in_tile_data) {
	in_canvas_item->draw_set_transform_matrix(in_transform);
	in_canvas_item->draw_rect(in_region, Color(0.0, 0.0, 0.0, 0.3));

	// The number of the terrain set the tile belongs to, or a dash for none.
	in_canvas_item->draw_set_transform_matrix(Transform2D());
	const int terrain_set = in_tile_data->get_terrain_set();
	const String text = terrain_set >= 0 ? vformat("%d", terrain_set) : String("-");
	TileEditorSupport::draw_tile_label(in_canvas_item, in_transform.xform(TileEditorSupport::marker_position(in_region, in_tile_data)), text, Color(1, 1, 1), { 1, 2 });
}

void TileDataTerrainsEditor::_draw_bits_rect(TileAtlasView *in_view, TileSetAtlasSource *in_source, CanvasItem *in_canvas_item, const Transform2D &in_transform) {
	const int terrain_set = int(Dictionary(drag_painted_value)["terrain_set"]);
	const Vector2 mouse = in_transform.affine_inverse().xform(in_canvas_item->get_local_mouse_position());
	const Rect2i rect = TileEditorSupport::dragged_rect(in_view, drag_start_pos, mouse);
	const RBSet<TileMapCell> covered = TileEditorSupport::cells_in_rect(in_source, rect, [&](const Vector2i &coords) {
		return in_source->get_tile_data(coords, 0)->get_terrain_set() == terrain_set;
	});

	const Vector<Point2> mouse_rect = corners_between(drag_start_pos, mouse);
	const Vector<Color> highlight = { Color(1.0, 1.0, 1.0, 0.5) };
	in_canvas_item->draw_set_transform_matrix(in_transform);
	for (const TileMapCell &cell : covered) {
		const Vector2i coords = cell.get_atlas_coords();
		const Vector2i position = TileEditorSupport::marker_position(in_source->get_tile_texture_region(coords), in_source->get_tile_data(coords, 0));
		for (const TileTerrainPaint::Part &part : TileTerrainPaint::parts_of(tile_set.ptr(), terrain_set)) {
			const Vector<Vector2> polygon = moved_by(part.polygon, position);
			if (!Geometry2D::intersect_polygons(polygon, mouse_rect).is_empty()) {
				in_canvas_item->draw_polygon(polygon, highlight);
			}
		}
	}
	in_canvas_item->draw_set_transform_matrix(Transform2D());
}

void TileDataTerrainsEditor::forward_draw_over_atlas(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_set_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) {
	RETURN_IF(tile_set.is_null());

	const int selected_set = int(dummy_object->get("terrain_set"));

	// The tile under the mouse is shaded, but only for the part the mouse is over when it matches.
	Vector2i hovered_coords = TileSetSource::INVALID_ATLAS_COORDS;
	if (drag_type == DRAG_TYPE_NONE) {
		const Vector2i mouse_pos = in_transform.affine_inverse().xform(in_canvas_item->get_local_mouse_position());
		hovered_coords = in_tile_set_atlas_source->get_tile_at_coords(in_tile_atlas_view->get_atlas_tile_coords_at_pos(mouse_pos));
		if (hovered_coords != TileSetSource::INVALID_ATLAS_COORDS) {
			TileData *tile_data = in_tile_set_atlas_source->get_tile_data(hovered_coords, 0);
			const int terrain_set = tile_data->get_terrain_set();
			const Vector2i center = TileEditorSupport::marker_position(in_tile_set_atlas_source->get_tile_texture_region(hovered_coords), tile_data);
			_draw_hovered_tile(in_canvas_item, in_transform, mouse_pos, terrain_set, center, terrain_set >= 0 && terrain_set == selected_set);
		}
	}

	// Tiles of another terrain set are dimmed.
	for (int i = 0; i < in_tile_set_atlas_source->get_tiles_count(); i++) {
		const Vector2i coords = in_tile_set_atlas_source->get_tile_id(i);
		TileData *tile_data = in_tile_set_atlas_source->get_tile_data(coords, 0);
		if (coords != hovered_coords && tile_data->get_terrain_set() != selected_set) {
			_draw_dimmed_tile(in_canvas_item, in_transform, in_tile_set_atlas_source->get_tile_texture_region(coords), tile_data);
		}
	}
	in_canvas_item->draw_set_transform_matrix(Transform2D());

	if (drag_type == DRAG_TYPE_PAINT_TERRAIN_SET_RECT) {
		TileEditorSupport::draw_rect_selection(in_canvas_item, in_transform, in_tile_atlas_view, in_tile_set_atlas_source, drag_start_pos);
	} else if (drag_type == DRAG_TYPE_PAINT_TERRAIN_BITS_RECT) {
		_draw_bits_rect(in_tile_atlas_view, in_tile_set_atlas_source, in_canvas_item, in_transform);
	}
}

void TileDataTerrainsEditor::forward_draw_over_alternatives(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_set_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) {
	RETURN_IF(tile_set.is_null());

	const int selected_set = int(dummy_object->get("terrain_set"));

	TileEditorSupport::AlternativeAt hovered = { TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE };
	if (drag_type == DRAG_TYPE_NONE) {
		const Vector2i mouse_pos = in_transform.affine_inverse().xform(in_canvas_item->get_local_mouse_position());
		hovered = TileEditorSupport::alternative_at(in_tile_atlas_view, mouse_pos);
		if (hovered.coords != TileSetSource::INVALID_ATLAS_COORDS) {
			TileData *tile_data = in_tile_set_atlas_source->get_tile_data(hovered.coords, hovered.alternative);
			const int terrain_set = tile_data->get_terrain_set();
			const Vector2i center = TileEditorSupport::marker_position(in_tile_atlas_view->get_alternative_tile_rect(hovered.coords, hovered.alternative), tile_data);
			_draw_hovered_tile(in_canvas_item, in_transform, mouse_pos, terrain_set, center, terrain_set == selected_set);
		}
	}

	for (int i = 0; i < in_tile_set_atlas_source->get_tiles_count(); i++) {
		const Vector2i coords = in_tile_set_atlas_source->get_tile_id(i);
		for (int j = 1; j < in_tile_set_atlas_source->get_alternative_tiles_count(coords); j++) {
			const int alternative = in_tile_set_atlas_source->get_alternative_tile_id(coords, j);
			TileData *tile_data = in_tile_set_atlas_source->get_tile_data(coords, alternative);
			const bool is_hovered = coords == hovered.coords && alternative == hovered.alternative;
			if (!is_hovered && tile_data->get_terrain_set() != selected_set) {
				_draw_dimmed_tile(in_canvas_item, in_transform, in_tile_atlas_view->get_alternative_tile_rect(coords, alternative), tile_data);
			}
		}
	}
	in_canvas_item->draw_set_transform_matrix(Transform2D());
}

void TileDataTerrainsEditor::_atlas_motion(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Point2 &in_position) {
	const bool painting_sets = drag_type == DRAG_TYPE_PAINT_TERRAIN_SET;
	if (!painting_sets && drag_type != DRAG_TYPE_PAINT_TERRAIN_BITS) {
		return;
	}
	const int terrain_set = painting_sets ? int(drag_painted_value) : int(Dictionary(drag_painted_value)["terrain_set"]);
	const int terrain = painting_sets ? -1 : int(Dictionary(drag_painted_value)["terrain"]);

	const Vector2i from = in_view->get_atlas_tile_coords_at_pos(drag_last_pos, true);
	const Vector2i to = in_view->get_atlas_tile_coords_at_pos(in_position, true);
	for (const Vector2i &step : Geometry2D::bresenham_line(from, to)) {
		const Vector2i coords = in_source->get_tile_at_coords(step);
		if (coords == TileSetSource::INVALID_ATLAS_COORDS) {
			continue;
		}
		TileData *tile_data = in_source->get_tile_data(coords, 0);
		if (painting_sets) {
			_remember_tile(TileEditorSupport::atlas_cell(coords), tile_data);
			tile_data->set_terrain_set(terrain_set);
		} else if (tile_data->get_terrain_set() == terrain_set) {
			_remember_tile(TileEditorSupport::atlas_cell(coords), tile_data);
			const Vector2i marker = TileEditorSupport::marker_position(in_source->get_tile_texture_region(coords), tile_data);
			TileTerrainPaint::paint_stroke(tile_set.ptr(), tile_data, in_position - marker, drag_last_pos - marker, terrain);
		}
	}
	drag_last_pos = in_position;
	accept_event();
}

void TileDataTerrainsEditor::_atlas_press(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Ref<InputEventMouseButton> &in_event) {
	const Point2 position = in_event->get_position();
	const bool control = in_event->is_command_or_control_pressed();
	const bool shift = in_event->is_shift_pressed();
	const bool is_rect = control && shift;
	const bool is_right = in_event->get_button_index() == MouseButton::RIGHT;

	const Vector2i coords = in_source->get_tile_at_coords(in_view->get_atlas_tile_coords_at_pos(position));
	TileData *tile_data = coords != TileSetSource::INVALID_ATLAS_COORDS ? in_source->get_tile_data(coords, 0) : nullptr;

	if (picker_button->is_pressed() || (control && !shift)) {
		if (tile_data) {
			_pick_terrain(tile_data, position - Vector2(TileEditorSupport::marker_position(in_source->get_tile_texture_region(coords), tile_data)));
		}
		return;
	}

	int terrain_set = int(dummy_object->get("terrain_set"));
	int terrain = int(dummy_object->get("terrain"));
	if (terrain_set == -1 || !tile_data || tile_data->get_terrain_set() != terrain_set) {
		// Paint terrain sets. A right click paints none.
		const int painted_set = is_right ? -1 : terrain_set;
		_begin_drag(is_rect ? DRAG_TYPE_PAINT_TERRAIN_SET_RECT : DRAG_TYPE_PAINT_TERRAIN_SET, painted_set);
		if (is_rect) {
			drag_start_pos = position;
		} else {
			if (tile_data) {
				_remember_tile(TileEditorSupport::atlas_cell(coords), tile_data);
				tile_data->set_terrain_set(painted_set);
			}
			drag_last_pos = position;
		}
		accept_event();
		return;
	}

	// Paint terrain bits.
	terrain = is_right ? -1 : terrain;
	_begin_drag(is_rect ? DRAG_TYPE_PAINT_TERRAIN_BITS_RECT : DRAG_TYPE_PAINT_TERRAIN_BITS, painted_terrain(terrain_set, terrain));
	if (is_rect) {
		drag_start_pos = position;
	} else {
		_remember_tile(TileEditorSupport::atlas_cell(coords), tile_data);
		const Vector2i marker = TileEditorSupport::marker_position(in_source->get_tile_texture_region(coords), tile_data);
		TileTerrainPaint::paint_point(tile_set.ptr(), tile_data, position - marker, terrain);
		drag_last_pos = position;
	}
	accept_event();
}

void TileDataTerrainsEditor::_atlas_release(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Point2 &in_position) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const auto any_tile = [](const Vector2i &) { return true; };
	const auto restorable_bit = [&](const Dictionary &before) {
		return [&](int bit) { return tile_set->is_valid_terrain_peering_bit(before["terrain_set"], TileSet::CellNeighbor(bit)); };
	};

	if (drag_type == DRAG_TYPE_PAINT_TERRAIN_SET_RECT) {
		const Rect2i rect = TileEditorSupport::dragged_rect(in_view, drag_start_pos, in_position);
		undo_redo->create_action(TTR("Painting Terrain Set"));
		for (const TileMapCell &cell : TileEditorSupport::cells_in_rect(in_source, rect, any_tile)) {
			const Dictionary before = TileTerrainPaint::snapshot(in_source->get_tile_data(cell.get_atlas_coords(), 0));
			record_terrain_set_paint(undo_redo, in_source, cell, before, drag_painted_value, restorable_bit(before));
		}
		undo_redo->commit_action(true);
	} else if (drag_type == DRAG_TYPE_PAINT_TERRAIN_SET) {
		undo_redo->create_action(TTR("Painting Terrain Set"));
		for (const KeyValue<TileMapCell, Variant> &entry : drag_modified) {
			const Dictionary before = entry.value;
			record_terrain_set_paint(undo_redo, in_source, entry.key, before, drag_painted_value, restorable_bit(before));
		}
		undo_redo->commit_action(false);
	} else if (drag_type == DRAG_TYPE_PAINT_TERRAIN_BITS) {
		_commit_terrain_bits_paint(in_source);
		return;
	} else if (drag_type == DRAG_TYPE_PAINT_TERRAIN_BITS_RECT) {
		_commit_bits_rect(in_view, in_source, in_position);
		return;
	} else {
		return;
	}
	drag_type = DRAG_TYPE_NONE;
	accept_event();
}

void TileDataTerrainsEditor::_commit_bits_rect(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Point2 &in_position) {
	const int terrain_set = int(Dictionary(drag_painted_value)["terrain_set"]);
	const int terrain = int(Dictionary(drag_painted_value)["terrain"]);
	const Rect2i rect = TileEditorSupport::dragged_rect(in_view, drag_start_pos, in_position);
	const Vector<Point2> mouse_rect = corners_between(drag_start_pos, in_position);
	const Vector<TileTerrainPaint::Part> parts = TileTerrainPaint::parts_of(tile_set.ptr(), terrain_set);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Painting Terrain"));
	const auto terrain_covered = [&](const Vector2i &coords) {
		return in_source->get_tile_data(coords, 0)->get_terrain_set() == terrain_set;
	};
	for (const TileMapCell &cell : TileEditorSupport::cells_in_rect(in_source, rect, terrain_covered)) {
		const Vector2i coords = cell.get_atlas_coords();
		TileData *tile_data = in_source->get_tile_data(coords, 0);
		const Vector2i position = TileEditorSupport::marker_position(in_source->get_tile_texture_region(coords), tile_data);
		for (const TileTerrainPaint::Part &part : parts) {
			if (Geometry2D::intersect_polygons(moved_by(part.polygon, position), mouse_rect).is_empty()) {
				continue;
			}
			const bool is_centre = part.bit == TileTerrainPaint::Part::CENTER;
			const String path = TileEditorSupport::property_path(coords, cell.alternative_tile, is_centre ? String("terrain") : peering_bit_suffix(part.bit));
			undo_redo->add_do_property(in_source, path, terrain);
			undo_redo->add_undo_property(in_source, path, is_centre ? tile_data->get_terrain() : tile_data->get_terrain_peering_bit(TileSet::CellNeighbor(part.bit)));
		}
	}
	undo_redo->commit_action(true);
	drag_type = DRAG_TYPE_NONE;
	accept_event();
}

void TileDataTerrainsEditor::forward_painting_atlas_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_set_atlas_source, const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_atlas_motion(in_tile_atlas_view, in_tile_set_atlas_source, motion->get_position());
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null() || (button->get_button_index() != MouseButton::LEFT && button->get_button_index() != MouseButton::RIGHT)) {
		return;
	}
	if (button->is_pressed()) {
		_atlas_press(in_tile_atlas_view, in_tile_set_atlas_source, button);
	} else {
		_atlas_release(in_tile_atlas_view, in_tile_set_atlas_source, button->get_position());
	}
}

void TileDataTerrainsEditor::_alternatives_motion(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Point2 &in_position) {
	const bool painting_sets = drag_type == DRAG_TYPE_PAINT_TERRAIN_SET;
	if (!painting_sets && drag_type != DRAG_TYPE_PAINT_TERRAIN_BITS) {
		return;
	}
	const int terrain_set = int(Dictionary(drag_painted_value)["terrain_set"]);
	const int terrain = int(Dictionary(drag_painted_value)["terrain"]);

	const TileEditorSupport::AlternativeAt hit = TileEditorSupport::alternative_at(in_view, in_position);
	if (hit.coords != TileSetSource::INVALID_ATLAS_COORDS) {
		const TileMapCell cell = TileEditorSupport::atlas_cell(hit.coords, hit.alternative);
		TileData *tile_data = in_source->get_tile_data(hit.coords, hit.alternative);
		if (painting_sets) {
			_remember_tile(cell, tile_data);
			tile_data->set_terrain_set(drag_painted_value);
		} else if (tile_data->get_terrain_set() == terrain_set) {
			_remember_tile(cell, tile_data);
			const Vector2i marker = TileEditorSupport::marker_position(in_view->get_alternative_tile_rect(hit.coords, hit.alternative), tile_data);
			TileTerrainPaint::paint_stroke(tile_set.ptr(), tile_data, in_position - marker, drag_last_pos - marker, terrain);
		}
	}
	drag_last_pos = in_position;
	accept_event();
}

void TileDataTerrainsEditor::_alternatives_press(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Ref<InputEventMouseButton> &in_event) {
	const Point2 position = in_event->get_position();
	const TileEditorSupport::AlternativeAt hit = TileEditorSupport::alternative_at(in_view, position);
	const bool on_tile = hit.coords != TileSetSource::INVALID_ATLAS_COORDS;
	const bool is_right = in_event->get_button_index() == MouseButton::RIGHT;

	if (!is_right && picker_button->is_pressed()) {
		if (on_tile) {
			TileData *tile_data = in_source->get_tile_data(hit.coords, hit.alternative);
			const Vector2i marker = TileEditorSupport::marker_position(in_view->get_alternative_tile_rect(hit.coords, hit.alternative), tile_data);
			_pick_terrain(tile_data, position - Vector2(marker));
		}
		return;
	}
	if (!on_tile) {
		return;
	}

	const int terrain_set = int(dummy_object->get("terrain_set"));
	int terrain = int(dummy_object->get("terrain"));
	const TileMapCell cell = TileEditorSupport::atlas_cell(hit.coords, hit.alternative);
	TileData *tile_data = in_source->get_tile_data(hit.coords, hit.alternative);

	if (terrain_set == -1 || !tile_data || tile_data->get_terrain_set() != terrain_set) {
		_begin_drag(DRAG_TYPE_PAINT_TERRAIN_SET, terrain_set);
		// Only the set and the bits are remembered here, so undoing this first tile writes no terrain back.
		Dictionary before = TileTerrainPaint::snapshot(tile_data);
		before.erase("terrain");
		drag_modified[cell] = before;
		tile_data->set_terrain_set(drag_painted_value);
		drag_last_pos = position;
		accept_event();
		return;
	}

	terrain = is_right ? -1 : terrain;
	_begin_drag(DRAG_TYPE_PAINT_TERRAIN_BITS, painted_terrain(terrain_set, terrain));
	_remember_tile(cell, tile_data);
	const Vector2i marker = TileEditorSupport::marker_position(in_view->get_alternative_tile_rect(hit.coords, hit.alternative), tile_data);
	TileTerrainPaint::paint_point(tile_set.ptr(), tile_data, position - marker, terrain);
	drag_last_pos = position;
	accept_event();
}

void TileDataTerrainsEditor::_alternatives_release(TileSetAtlasSource *in_source) {
	if (drag_type == DRAG_TYPE_PAINT_TERRAIN_BITS) {
		_commit_terrain_bits_paint(in_source);
		return;
	}
	if (drag_type != DRAG_TYPE_PAINT_TERRAIN_SET) {
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Painting Tiles Property"));
	for (const KeyValue<TileMapCell, Variant> &entry : drag_modified) {
		record_terrain_set_paint(undo_redo, in_source, entry.key, entry.value, drag_painted_value, [](int) { return true; });
	}
	undo_redo->commit_action(false);
	drag_type = DRAG_TYPE_NONE;
	accept_event();
}

void TileDataTerrainsEditor::forward_painting_alternatives_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_set_atlas_source, const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_alternatives_motion(in_tile_atlas_view, in_tile_set_atlas_source, motion->get_position());
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null() || (button->get_button_index() != MouseButton::LEFT && button->get_button_index() != MouseButton::RIGHT)) {
		return;
	}
	if (button->is_pressed()) {
		_alternatives_press(in_tile_atlas_view, in_tile_set_atlas_source, button);
	} else {
		_alternatives_release(in_tile_set_atlas_source);
	}
}

void TileDataTerrainsEditor::draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected) {
	TileData *tile_data = _get_tile_data(in_cell);
	RETURN_IF_NULL(tile_data);

	tile_set->draw_terrains(in_canvas_item, in_transform, tile_data);
}

void TileDataTerrainsEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		picker_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ColorPick")));
	}
}

TileDataTerrainsEditor::TileDataTerrainsEditor() {
	label = heap_new(Label);
	label->set_text(TTR("Painting:"));
	label->set_theme_type_variation("HeaderSmall");
	add_child(label);

	picker_button = heap_new(Button);
	picker_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	picker_button->set_toggle_mode(true);
	picker_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/picker"));
	picker_button->set_accessibility_name(TTRC("Pick"));
	toolbar->add_child(picker_button);

	dummy_object->add_dummy_property("terrain_set");
	dummy_object->set("terrain_set", -1);
	dummy_object->add_dummy_property("terrain");
	dummy_object->set("terrain", -1);

	const auto add_enum_editor = [&](const char *in_property, const char *in_label) {
		EditorPropertyEnum *editor = heap_new(EditorPropertyEnum);
		editor->set_object_and_property(dummy_object, in_property);
		editor->set_label(in_label);
		editor->connect("property_changed", member_callable(this, &TileDataTerrainsEditor::_property_value_changed).unbind(1));
		add_child(editor);
		return editor;
	};
	terrain_set_property_editor = add_enum_editor("terrain_set", "Terrain Set");
	terrain_set_property_editor->set_tooltip_text(terrain_set_property_editor->get_edited_property());
	terrain_property_editor = add_enum_editor("terrain", "Terrain");
}

TileDataTerrainsEditor::~TileDataTerrainsEditor() {
	toolbar->queue_destroy();
	heap_delete(dummy_object);
}
