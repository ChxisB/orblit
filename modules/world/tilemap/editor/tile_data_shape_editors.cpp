/**************************************************************************/
/*  tile_data_shape_editors.cpp                                           */

#include "tile_data_editors.h"
#include "tile_editor_support.h"

#include "core/math/random_pcg.h"
#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_properties.h"
#include "scene/resources/planar/navigation_mesh_source_geometry_data_planar.h"
#include "scene/stage/stage.h"
#include "scene/ui/label.h"
#include "systems/navigation_planar/navigation_system_planar.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Every shape editor here lets a tile have several polygons.
GenericTilePolygonEditor *new_polygon_editor() {
	GenericTilePolygonEditor *editor = heap_new(GenericTilePolygonEditor);
	editor->set_multiple_polygon_mode(true);
	return editor;
}

void set_canvas_transform(CanvasItem *in_canvas_item, const Transform2D &in_transform) {
	RenderingSystem::get_singleton()->canvas_item_add_set_transform(in_canvas_item->get_canvas_item(), in_transform);
}

// One entry of a polygon in the collision values: its points and its one way settings.
Dictionary collision_polygon_entry(const Vector<Vector2> &in_points, const Variant &in_one_way, const Variant &in_margin) {
	Dictionary entry;
	entry["points"] = in_points;
	entry["one_way"] = in_one_way;
	entry["one_way_margin"] = in_margin;
	return entry;
}

Dictionary collision_values(const Variant &in_linear_velocity, const Variant &in_angular_velocity, const Array &in_polygons) {
	Dictionary values;
	values["linear_velocity"] = in_linear_velocity;
	values["angular_velocity"] = in_angular_velocity;
	values["polygons"] = in_polygons;
	return values;
}

// Calls `in_add(path, value)` for every property that makes up the collision values of a tile.
template <typename Add>
void for_each_collision_property(const Vector2i &in_coords, int in_alternative, int in_layer, const Dictionary &in_values, Add in_add) {
	const auto path = [&](const String &in_suffix) {
		return TileEditorSupport::property_path(in_coords, in_alternative, vformat("physics_layer_%d/", in_layer) + in_suffix);
	};
	in_add(path("linear_velocity"), in_values["linear_velocity"]);
	in_add(path("angular_velocity"), in_values["angular_velocity"]);
	const Array polygons = in_values["polygons"];
	in_add(path("polygons_count"), polygons.size());
	for (int i = 0; i < polygons.size(); i++) {
		const Dictionary polygon = polygons[i];
		for (const char *field : { "points", "one_way", "one_way_margin" }) {
			in_add(path(vformat("polygon_%d/", i) + field), polygon[field]);
		}
	}
}

Color navigation_face_color(bool in_selected) {
	if (in_selected) {
		Color selected = TileEditorSupport::selection_color();
		selected.a = 0.7;
		return selected;
	}
#ifdef DEBUG_ENABLED
	return NavigationSystem2D::get_singleton()->get_debug_navigation_geometry_face_color();
#else
	return Color(0.5, 1.0, 1.0, 1.0);
#endif // DEBUG_ENABLED
}

} // namespace

TileDataOcclusionShapeEditor::TileDataOcclusionShapeEditor() {
	polygon_editor = new_polygon_editor();
	add_child(polygon_editor);
}

void TileDataOcclusionShapeEditor::draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected) {
	TileData *tile_data = _get_tile_data(in_cell);
	RETURN_IF_NULL(tile_data);

	Color color = (in_selected ? TileEditorSupport::selection_color() : TileEditorSupport::grid_color()).darkened(0.2);
	color.a *= 0.5;
	const Vector<Color> fill = { color };

	set_canvas_transform(in_canvas_item, in_transform);
	for (int i = 0; i < tile_data->get_occluder_polygons_count(occlusion_layer); i++) {
		const Ref<OccluderPolygon2D> occluder = tile_data->get_occluder_polygon(occlusion_layer, i);
		if (occluder.is_valid() && occluder->get_polygon().size() >= 3) {
			in_canvas_item->draw_polygon(Variant(occluder->get_polygon()), fill);
		}
	}
	set_canvas_transform(in_canvas_item, Transform2D());
}

Variant TileDataOcclusionShapeEditor::_get_painted_value() {
	Array occluders;
	for (int i = 0; i < polygon_editor->get_polygon_count(); i++) {
		Ref<OccluderPolygon2D> occluder;
		occluder.instantiate();
		occluder->set_polygon(polygon_editor->get_polygon(i));
		occluders.push_back(occluder);
	}
	return occluders;
}

void TileDataOcclusionShapeEditor::_set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_IF_NULL(tile_data);

	polygon_editor->clear_polygons();
	for (int i = 0; i < tile_data->get_occluder_polygons_count(occlusion_layer); i++) {
		const Ref<OccluderPolygon2D> occluder = tile_data->get_occluder_polygon(occlusion_layer, i);
		if (occluder.is_valid()) {
			polygon_editor->add_polygon(occluder->get_polygon());
		}
	}
	polygon_editor->set_background_tile(in_tile_set_atlas_source, in_coords, in_alternative_tile);
}

void TileDataOcclusionShapeEditor::_set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_IF_NULL(tile_data);

	const Array occluders = in_value;
	tile_data->set_occluder_polygons_count(occlusion_layer, occluders.size());
	for (int i = 0; i < occluders.size(); i++) {
		tile_data->set_occluder_polygon(occlusion_layer, i, Ref<OccluderPolygon2D>(occluders[i]));
	}
	polygon_editor->set_background_tile(in_tile_set_atlas_source, in_coords, in_alternative_tile);
}

Variant TileDataOcclusionShapeEditor::_get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_VALUE_IF_NULL(tile_data, Variant());

	Array occluders;
	for (int i = 0; i < tile_data->get_occluder_polygons_count(occlusion_layer); i++) {
		occluders.push_back(tile_data->get_occluder_polygon(occlusion_layer, i));
	}
	return occluders;
}

void TileDataOcclusionShapeEditor::_setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) {
	TileEditorSupport::add_property_undo(in_tile_set_atlas_source, in_previous_values, in_new_value, vformat("occlusion_layer_%d/polygon", occlusion_layer));
}

void TileDataOcclusionShapeEditor::_tile_set_changed() {
	polygon_editor->set_tile_set(tile_set);
}

void TileDataOcclusionShapeEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		polygon_editor->set_polygons_color(get_stage()->get_debug_collisions_color());
	}
}

void TileDataCollisionEditor::_property_value_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field) {
	dummy_object->set(in_property, in_value);
}

void TileDataCollisionEditor::_property_selected(const StringName &in_path, int in_focusable) {
	// Only one property is selected at a time.
	for (KeyValue<StringName, EditorProperty *> &entry : property_editors) {
		if (entry.key != in_path) {
			entry.value->deselect();
		}
	}
}

void TileDataCollisionEditor::_add_property_editor(Variant::Type in_type, const StringName &in_name, const String &in_label) {
	EditorProperty *editor = EditorInspectorDefaultPlugin::get_editor_for_property(dummy_object, in_type, in_name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT);
	editor->set_object_and_property(dummy_object, in_name);
	editor->set_label(in_label);
	editor->connect("property_changed", member_callable(this, &TileDataCollisionEditor::_property_value_changed).unbind(1));
	editor->connect("selected", member_callable(this, &TileDataCollisionEditor::_property_selected));
	editor->set_tooltip_text(editor->get_edited_property());
	editor->update_property();
	add_child(editor);
	property_editors[in_name] = editor;
}

void TileDataCollisionEditor::_polygons_changed() {
	// The old headers go first, so none is duplicated.
	for (Entity *child : iterate_children()) {
		if (Object::cast_to<Label>(child)) {
			child->queue_destroy();
		}
	}

	// Each polygon gets a header and the two editors of its one way settings.
	const int polygon_count = polygon_editor->get_polygon_count();
	for (int i = 0; i < polygon_count; i++) {
		Label *header = heap_new(Label);
		header->set_text(vformat(TTR("Polygon %d"), i));
		header->set_theme_type_variation("HeaderSmall");
		add_child(header);

		struct PolygonSetting {
			StringName name;
			Variant::Type type;
			Variant initial_value;
			const char *label;
		};
		const PolygonSetting settings[] = {
			{ vformat("polygon_%d_one_way", i), Variant::BOOL, false, TTRC("One Way") },
			{ vformat("polygon_%d_one_way_margin", i), Variant::FLOAT, 1.0, TTRC("One Way Margin") },
		};
		for (const PolygonSetting &setting : settings) {
			if (!dummy_object->has_dummy_property(setting.name)) {
				dummy_object->add_dummy_property(setting.name);
				dummy_object->set(setting.name, setting.initial_value);
			}
		}
		for (const PolygonSetting &setting : settings) {
			if (property_editors.has(setting.name)) {
				move_child(property_editors[setting.name], -1);
			} else {
				_add_property_editor(setting.type, setting.name, setting.label);
			}
		}
	}

	// Settings of polygons that are gone are dropped with their editors.
	for (const char *name_format : { "polygon_%d_one_way", "polygon_%d_one_way_margin" }) {
		for (int i = polygon_count; dummy_object->has_dummy_property(vformat(name_format, i)); i++) {
			dummy_object->remove_dummy_property(vformat(name_format, i));
		}
		for (int i = polygon_count; property_editors.has(vformat(name_format, i)); i++) {
			property_editors[vformat(name_format, i)]->queue_destroy();
			property_editors.erase(vformat(name_format, i));
		}
	}
}

Variant TileDataCollisionEditor::_get_painted_value() {
	Array polygons;
	for (int i = 0; i < polygon_editor->get_polygon_count(); i++) {
		RETURN_VALUE_IF(polygon_editor->get_polygon(i).size() < 3, Variant());
		polygons.push_back(collision_polygon_entry(polygon_editor->get_polygon(i), dummy_object->get(vformat("polygon_%d_one_way", i)), dummy_object->get(vformat("polygon_%d_one_way_margin", i))));
	}
	return collision_values(dummy_object->get("linear_velocity"), dummy_object->get("angular_velocity"), polygons);
}

void TileDataCollisionEditor::_set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_IF_NULL(tile_data);

	polygon_editor->clear_polygons();
	const int stored_count = tile_data->get_collision_polygons_count(physics_layer);
	for (int i = 0; i < stored_count; i++) {
		const Vector<Vector2> points = tile_data->get_collision_polygon_points(physics_layer, i);
		if (points.size() >= 3) {
			polygon_editor->add_polygon(points);
		}
	}

	_polygons_changed();
	dummy_object->set("linear_velocity", tile_data->get_constant_linear_velocity(physics_layer));
	dummy_object->set("angular_velocity", tile_data->get_constant_angular_velocity(physics_layer));
	for (int i = 0; i < stored_count; i++) {
		dummy_object->set(vformat("polygon_%d_one_way", i), tile_data->is_collision_polygon_one_way(physics_layer, i));
		dummy_object->set(vformat("polygon_%d_one_way_margin", i), tile_data->get_collision_polygon_one_way_margin(physics_layer, i));
	}
	for (const KeyValue<StringName, EditorProperty *> &entry : property_editors) {
		entry.value->update_property();
	}

	polygon_editor->set_background_tile(in_tile_set_atlas_source, in_coords, in_alternative_tile);
}

void TileDataCollisionEditor::_set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_IF_NULL(tile_data);

	const Dictionary values = in_value;
	tile_data->set_constant_linear_velocity(physics_layer, values["linear_velocity"]);
	tile_data->set_constant_angular_velocity(physics_layer, values["angular_velocity"]);
	const Array polygons = values["polygons"];
	tile_data->set_collision_polygons_count(physics_layer, polygons.size());
	for (int i = 0; i < polygons.size(); i++) {
		const Dictionary entry = polygons[i];
		tile_data->set_collision_polygon_points(physics_layer, i, entry["points"]);
		tile_data->set_collision_polygon_one_way(physics_layer, i, entry["one_way"]);
		tile_data->set_collision_polygon_one_way_margin(physics_layer, i, entry["one_way_margin"]);
	}

	polygon_editor->set_background_tile(in_tile_set_atlas_source, in_coords, in_alternative_tile);
}

Variant TileDataCollisionEditor::_get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_VALUE_IF_NULL(tile_data, Variant());

	Array polygons;
	for (int i = 0; i < tile_data->get_collision_polygons_count(physics_layer); i++) {
		polygons.push_back(collision_polygon_entry(tile_data->get_collision_polygon_points(physics_layer, i), tile_data->is_collision_polygon_one_way(physics_layer, i), tile_data->get_collision_polygon_one_way_margin(physics_layer, i)));
	}
	return collision_values(tile_data->get_constant_linear_velocity(physics_layer), tile_data->get_constant_angular_velocity(physics_layer), polygons);
}

void TileDataCollisionEditor::_setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const Dictionary new_values = in_new_value;
	for (const KeyValue<TileMapCell, Variant> &entry : in_previous_values) {
		const Vector2i coords = entry.key.get_atlas_coords();
		const int alternative = entry.key.alternative_tile;
		for_each_collision_property(coords, alternative, physics_layer, entry.value, [&](const String &path, const Variant &value) {
			undo_redo->add_undo_property(in_tile_set_atlas_source, path, value);
		});
		for_each_collision_property(coords, alternative, physics_layer, new_values, [&](const String &path, const Variant &value) {
			undo_redo->add_do_property(in_tile_set_atlas_source, path, value);
		});
	}
}

void TileDataCollisionEditor::_tile_set_changed() {
	polygon_editor->set_tile_set(tile_set);
	_polygons_changed();
}

void TileDataCollisionEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		polygon_editor->set_polygons_color(get_stage()->get_debug_collisions_color());
	} else if (in_what == NOTIFICATION_TRANSLATION_CHANGED && is_ready()) {
		_polygons_changed();
	}
}

TileDataCollisionEditor::TileDataCollisionEditor() {
	polygon_editor = new_polygon_editor();
	polygon_editor->connect("polygons_changed", member_callable(this, &TileDataCollisionEditor::_polygons_changed));
	add_child(polygon_editor);

	dummy_object->add_dummy_property("linear_velocity");
	dummy_object->set("linear_velocity", Vector2());
	dummy_object->add_dummy_property("angular_velocity");
	dummy_object->set("angular_velocity", 0.0);

	_add_property_editor(Variant::VECTOR2, "linear_velocity", TTRC("Linear Velocity"));
	_add_property_editor(Variant::FLOAT, "angular_velocity", TTRC("Angular Velocity"));

	_polygons_changed();
}

TileDataCollisionEditor::~TileDataCollisionEditor() {
	heap_delete(dummy_object);
}

void TileDataCollisionEditor::draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected) {
	TileData *tile_data = _get_tile_data(in_cell);
	RETURN_IF_NULL(tile_data);

	Color shape_color = in_canvas_item->get_stage()->get_debug_collisions_color();
	if (in_selected) {
		shape_color = TileEditorSupport::selection_color();
		shape_color.a = 0.7;
	}
	const Vector<Color> fill = { shape_color };
	const Vector<Color> one_way_fill = { Color(1, 1, 1, 0.4) };
	const Ref<Texture2D> one_way_icon = get_editor_theme_icon(CACHED_NAME("OneWayTile"));
	const Vector2 uv_scale = Vector2(1, 1) / tile_set->get_tile_size();

	set_canvas_transform(in_canvas_item, in_transform);
	for (int i = 0; i < tile_data->get_collision_polygons_count(physics_layer); i++) {
		const Vector<Vector2> polygon = tile_data->get_collision_polygon_points(physics_layer, i);
		if (polygon.size() < 3) {
			continue;
		}
		in_canvas_item->draw_polygon(polygon, fill);

		if (tile_data->is_collision_polygon_one_way(physics_layer, i)) {
			// The one way arrows are the icon stretched over the tile.
			PackedVector2Array uvs;
			uvs.resize(polygon.size());
			for (int j = 0; j < polygon.size(); j++) {
				uvs.write[j] = polygon[j] * uv_scale + Vector2(0.5, 0.5);
			}
			in_canvas_item->draw_polygon(polygon, one_way_fill, uvs, one_way_icon);
		}
	}
	set_canvas_transform(in_canvas_item, Transform2D());
}

TileDataNavigationEditor::TileDataNavigationEditor() {
	polygon_editor = new_polygon_editor();
	add_child(polygon_editor);
}

Variant TileDataNavigationEditor::_get_painted_value() {
	Ref<NavigationPolygon> nav_polygon;
	nav_polygon.instantiate();
	if (polygon_editor->get_polygon_count() == 0) {
		nav_polygon->clear();
		return nav_polygon;
	}

	Ref<NavigationMeshSourceGeometryData2D> source_geometry_data;
	source_geometry_data.instantiate();
	for (int i = 0; i < polygon_editor->get_polygon_count(); i++) {
		const Vector<Vector2> outline = polygon_editor->get_polygon(i);
		nav_polygon->add_outline(outline);
		source_geometry_data->add_traversable_outline(outline);
	}
	nav_polygon->set_agent_radius(0.0);
	NavigationSystem2D::get_singleton()->bake_from_source_geometry_data(nav_polygon, source_geometry_data);
	return nav_polygon;
}

void TileDataNavigationEditor::_set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_IF_NULL(tile_data);

	polygon_editor->clear_polygons();
	const Ref<NavigationPolygon> nav_polygon = tile_data->get_navigation_polygon(navigation_layer);
	for (int i = 0; nav_polygon.is_valid() && i < nav_polygon->get_outline_count(); i++) {
		polygon_editor->add_polygon(nav_polygon->get_outline(i));
	}
	polygon_editor->set_background_tile(in_tile_set_atlas_source, in_coords, in_alternative_tile);
}

void TileDataNavigationEditor::_set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_IF_NULL(tile_data);

	tile_data->set_navigation_polygon(navigation_layer, Ref<NavigationPolygon>(in_value));
	polygon_editor->set_background_tile(in_tile_set_atlas_source, in_coords, in_alternative_tile);
}

Variant TileDataNavigationEditor::_get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_VALUE_IF_NULL(tile_data, Variant());
	return tile_data->get_navigation_polygon(navigation_layer);
}

void TileDataNavigationEditor::_setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) {
	TileEditorSupport::add_property_undo(in_tile_set_atlas_source, in_previous_values, in_new_value, vformat("navigation_layer_%d/polygon", navigation_layer));
}

void TileDataNavigationEditor::_tile_set_changed() {
	polygon_editor->set_tile_set(tile_set);
}

void TileDataNavigationEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_STAGE) {
#ifdef DEBUG_ENABLED
		polygon_editor->set_polygons_color(NavigationSystem2D::get_singleton()->get_debug_navigation_geometry_face_color());
#endif // DEBUG_ENABLED
	}
}

void TileDataNavigationEditor::draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected) {
	TileData *tile_data = _get_tile_data(in_cell);
	RETURN_IF_NULL(tile_data);

	// Returning early below leaves the transform set, as it always did.
	set_canvas_transform(in_canvas_item, in_transform);

	const Ref<NavigationPolygon> nav_polygon = tile_data->get_navigation_polygon(navigation_layer);
	if (nav_polygon.is_valid()) {
		const Vector<Vector2> vertices = nav_polygon->get_vertices();
		if (vertices.size() < 3) {
			return;
		}

		const Color base_color = navigation_face_color(in_selected);
		RandomPCG random;
		for (int i = 0; i < nav_polygon->get_polygon_count(); i++) {
			const Vector<int> indices = nav_polygon->get_polygon(i);
			Vector<Vector2> corners;
			corners.resize(indices.size());
			for (int j = 0; j < indices.size(); j++) {
				RETURN_IF_BAD_INDEX(indices[j], vertices.size());
				corners.write[j] = vertices[indices[j]];
			}

			// Each polygon gets a slightly different shade, so the triangles can be told apart.
			const double hue_shift = random.random(-1.0, 1.0) * 0.05;
			const double value_shift = random.random(-1.0, 1.0) * 0.1;
			Color shade;
			shade.set_hsv(base_color.get_h() + hue_shift, base_color.get_s(), base_color.get_v() + value_shift);
			shade.a = base_color.a;
			RenderingSystem::get_singleton()->canvas_item_add_polygon(in_canvas_item->get_canvas_item(), corners, Vector<Color>{ shade });
		}
	}

	set_canvas_transform(in_canvas_item, Transform2D());
}
