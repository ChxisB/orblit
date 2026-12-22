/**************************************************************************/
/*  tile_data_inspector_plugin.cpp                                        */

#include "tile_data_inspector_plugin.h"

#include "tile_atlas_rules.h"
#include "tile_set_atlas_source_editor.h"

#include "core/object/callable_mp.h"
#include "scene/resources/planar/navigation_mesh_source_geometry_data_planar.h"
#include "systems/navigation_planar/navigation_system_planar.h"

void EditorPropertyTilePolygon::_add_focusable_children(Entity *in_node_arg) {
	Control *control = Object::cast_to<Control>(in_node_arg);
	if (control && control->get_focus_mode_with_override() != Control::FOCUS_NONE) {
		add_focusable(control);
	}
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_add_focusable_children(in_node_arg->get_child(i));
	}
}

void EditorPropertyTilePolygon::_emit_navigation_polygon() {
	Ref<NavigationPolygon> navigation_polygon;
	const int count = polygon_editor->get_polygon_count();
	if (count >= 1) {
		navigation_polygon.instantiate();
		Ref<NavigationMeshSourceGeometryData2D> geometry;
		geometry.instantiate();
		for (int i = 0; i < count; i++) {
			const Vector<Vector2> outline = polygon_editor->get_polygon(i);
			navigation_polygon->add_outline(outline);
			geometry->add_traversable_outline(outline);
		}
		navigation_polygon->set_agent_radius(0.0);
		NavigationSystem2D::get_singleton()->bake_from_source_geometry_data(navigation_polygon, geometry);
	}
	emit_changed(get_edited_property(), navigation_polygon);
}

void EditorPropertyTilePolygon::_emit_polygon_list() {
	const int count = polygon_editor->get_polygon_count();
	Vector<String> changed_properties = { count_property };
	Array values = { count };
	for (int i = 0; i < count; i++) {
		changed_properties.push_back(vformat(element_pattern, i));
		if (base_type.is_empty()) {
			values.push_back(polygon_editor->get_polygon(i));
		} else if (base_type == "OccluderPolygon2D") {
			Ref<OccluderPolygon2D> occluder;
			occluder.instantiate();
			occluder->set_polygon(polygon_editor->get_polygon(i));
			values.push_back(occluder);
		}
	}
	emit_signal(CACHED_NAME("multiple_properties_changed"), changed_properties, values, false);
}

void EditorPropertyTilePolygon::_polygons_changed() {
	if (!String(count_property).is_empty()) {
		_emit_polygon_list();
	} else if (base_type == "NavigationPolygon") {
		_emit_navigation_polygon();
	}
}

void EditorPropertyTilePolygon::_show_navigation_polygon() {
	if (base_type != "NavigationPolygon") {
		return;
	}
	const Ref<NavigationPolygon> navigation_polygon = get_edited_property_value();
	if (navigation_polygon.is_null()) {
		return;
	}
	for (int i = 0; i < navigation_polygon->get_outline_count(); i++) {
		polygon_editor->add_polygon(navigation_polygon->get_outline(i));
	}
}

void EditorPropertyTilePolygon::_show_polygon_list() {
	const int count = get_edited_object()->get(count_property);
	if (base_type.is_empty()) {
		for (int i = 0; i < count; i++) {
			polygon_editor->add_polygon(get_edited_object()->get(vformat(element_pattern, i)));
		}
	} else if (base_type == "OccluderPolygon2D") {
		for (int i = 0; i < count; i++) {
			const Ref<OccluderPolygon2D> occluder = get_edited_object()->get(vformat(element_pattern, i));
			if (occluder.is_valid()) {
				polygon_editor->add_polygon(occluder->get_polygon());
			}
		}
	}
}

void EditorPropertyTilePolygon::update_property() {
	TileSetAtlasSourceEditor::AtlasTileProxyObject *proxy = Object::cast_to<TileSetAtlasSourceEditor::AtlasTileProxyObject>(get_edited_object());
	RETURN_IF_NULL(proxy);
	const RBSet<TileSetAtlasSourceEditor::TileSelection> edited_tiles = proxy->get_edited_tiles();
	if (edited_tiles.is_empty()) {
		return;
	}

	const Ref<TileSetAtlasSource> atlas_source = proxy->get_edited_tile_set_atlas_source();
	const Ref<TileSet> tile_set(atlas_source->get_tile_set());
	polygon_editor->set_tile_set(tile_set);

	// The first selected tile is drawn behind the outlines.
	const TileSetAtlasSourceEditor::TileSelection &first = edited_tiles.front()->get();
	polygon_editor->set_background_tile(*atlas_source, first.tile, first.alternative);

	polygon_editor->clear_polygons();
	if (String(count_property).is_empty()) {
		_show_navigation_polygon();
	} else {
		_show_polygon_list();
	}
}

void EditorPropertyTilePolygon::setup_single_mode(const StringName &in_property, const String &in_base_type) {
	set_object_and_property(nullptr, in_property);
	base_type = in_base_type;
	polygon_editor->set_multiple_polygon_mode(false);
}

void EditorPropertyTilePolygon::setup_multiple_mode(const StringName &in_property, const StringName &in_count_property, const String &in_element_pattern, const String &in_base_type) {
	set_object_and_property(nullptr, in_property);
	count_property = in_count_property;
	element_pattern = in_element_pattern;
	base_type = in_base_type;
	polygon_editor->set_multiple_polygon_mode(true);
}

EditorPropertyTilePolygon::EditorPropertyTilePolygon() {
	polygon_editor = heap_new(GenericTilePolygonEditor);
	polygon_editor->set_use_undo_redo(false);
	polygon_editor->clear_polygons();
	add_child(polygon_editor);
	polygon_editor->connect("polygons_changed", member_callable(this, &EditorPropertyTilePolygon::_polygons_changed));

	// Every control inside the polygon editor can take focus, so the inspector row has to know about them.
	_add_focusable_children(polygon_editor);
}

// How the polygons of one kind of layer are stored: the property prefix, the field of each polygon and its type.
struct EditorInspectorPluginTileData::PolygonListSpec {
	const char *prefix;
	const char *field;
	const char *base_type;
};

bool EditorInspectorPluginTileData::can_handle(Object *in_object) {
	return Object::cast_to<TileSetAtlasSourceEditor::AtlasTileProxyObject>(in_object) != nullptr;
}

bool EditorInspectorPluginTileData::_parse_polygon_list(Object *in_object, const String &in_path, int in_layer, const PolygonListSpec &in_spec) {
	const String layer_key = vformat("%s%d", in_spec.prefix, in_layer);
	const String count_key = layer_key + "/polygons_count";

	EditorPropertyTilePolygon *editor = heap_new(EditorPropertyTilePolygon);
	editor->setup_multiple_mode(layer_key + "/polygons", count_key, vformat("%s/polygon_%%d/%s", layer_key, in_spec.field), in_spec.base_type);

	Vector<String> properties = { in_path };
	const int count = in_object->get(count_key);
	for (int i = 0; i < count; i++) {
		properties.push_back(vformat("%s/polygon_%d/%s", layer_key, i, in_spec.field));
	}
	add_property_editor_for_multiple_properties("Polygons", properties, editor);
	return true;
}

bool EditorInspectorPluginTileData::_parse_navigation_layer(const String &in_path, const Vector<String> &in_parts) {
	int layer_index = 0;
	if (in_parts.size() != 2 || !TileAtlasRules::parse_indexed_name(in_parts[0], "navigation_layer_", layer_index)) {
		return false;
	}
	RETURN_VALUE_IF(layer_index < 0, false);
	if (in_parts[1] != "polygon") {
		return false;
	}
	EditorPropertyTilePolygon *editor = heap_new(EditorPropertyTilePolygon);
	editor->setup_single_mode(in_path, "NavigationPolygon");
	add_property_editor(in_path, editor);
	return true;
}

bool EditorInspectorPluginTileData::_parse_custom_data(Object *in_object, Variant::Type in_type_arg, const String &in_path) {
	int layer_index = 0;
	if (!TileAtlasRules::parse_indexed_name(in_path, "custom_data_", layer_index)) {
		return false;
	}
	RETURN_VALUE_IF(layer_index < 0, false);
	EditorProperty *editor = EditorInspectorDefaultPlugin::get_editor_for_property(in_object, in_type_arg, in_path, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT);
	const TileSetAtlasSourceEditor::AtlasTileProxyObject *proxy = Object::cast_to<TileSetAtlasSourceEditor::AtlasTileProxyObject>(in_object);
	const TileSetAtlasSource *atlas_source = *proxy->get_edited_tile_set_atlas_source();
	RETURN_VALUE_IF_NULL(atlas_source, false);
	const TileSet *tile_set = atlas_source->get_tile_set();
	RETURN_VALUE_IF_NULL(tile_set, false);
	add_property_editor(in_path, editor, false, tile_set->get_custom_data_layer_name(layer_index));
	return true;
}

bool EditorInspectorPluginTileData::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	static const PolygonListSpec OCCLUSION = { "occlusion_layer_", "polygon", "OccluderPolygon2D" };
	static const PolygonListSpec PHYSICS = { "physics_layer_", "points", "" };

	const Vector<String> parts = in_path.split("/", true, 2);
	int layer_index = 0;
	if (parts.size() >= 2 && TileAtlasRules::parse_indexed_name(parts[0], "occlusion_layer_", layer_index)) {
		RETURN_VALUE_IF(layer_index < 0, false);
		return parts[1] == "polygons_count" && _parse_polygon_list(in_object, in_path, layer_index, OCCLUSION);
	}
	if (parts.size() >= 2 && TileAtlasRules::parse_indexed_name(parts[0], "physics_layer_", layer_index)) {
		RETURN_VALUE_IF(layer_index < 0, false);
		if (parts[1] == "polygons_count") {
			return _parse_polygon_list(in_object, in_path, layer_index, PHYSICS);
		}
		// The inspector would add a plain editor for each polygon, and the list editor covers them.
		int polygon_index = 0;
		if (parts.size() == 3 && TileAtlasRules::parse_indexed_name(parts[1], "polygon_", polygon_index)) {
			RETURN_VALUE_IF(polygon_index < 0, false);
			return parts[2] == "points";
		}
		return false;
	}
	if (_parse_navigation_layer(in_path, parts)) {
		return true;
	}
	return _parse_custom_data(in_object, in_type_arg, in_path);
}
