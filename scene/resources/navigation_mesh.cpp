/**************************************************************************/
/*  navigation_mesh.cpp                                                   */

#include "navigation_mesh.h"

#include "core/object/class_registry.h"

#ifdef DEBUG_ENABLED
#include "systems/navigation_spatial/navigation_system_spatial.h"
#endif // DEBUG_ENABLED

void NavigationMesh::create_from_mesh(const Ref<Mesh> &in_mesh) {
	RWLockWrite write_lock(rwlock);
	RETURN_IF(in_mesh.is_null());

	vertices = Vector<Vector3>();
	polygons.clear();

	for (int i = 0; i < in_mesh->get_surface_count(); i++) {
		if (in_mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			PRINT_WARNING("A mesh surface was skipped when creating a NavigationMesh due to wrong primitive type in the source mesh. Mesh surface must be made out of triangles.");
			continue;
		}
		Array arr = in_mesh->surface_get_arrays(i);
		CONTINUE_IF(arr.size() != Mesh::ARRAY_MAX);

		Vector<Vector3> varr = arr[Mesh::ARRAY_VERTEX];
		Vector<int> iarr = arr[Mesh::ARRAY_INDEX];
		if (varr.is_empty() || iarr.is_empty()) {
			PRINT_WARNING("A mesh surface was skipped when creating a NavigationMesh due to an empty vertex or index array.");
			continue;
		}

		int from = vertices.size();
		vertices.append_array(varr);
		int rlen = iarr.size();
		const int *r = iarr.ptr();

		Vector<int> polygon;
		for (int j = 0; j < rlen; j += 3) {
			polygon.resize(3);
			polygon.write[0] = r[j + 0] + from;
			polygon.write[1] = r[j + 1] + from;
			polygon.write[2] = r[j + 2] + from;
			polygons.push_back(polygon);
		}
	}
}

void NavigationMesh::set_sample_partition_type(SamplePartitionType in_value) {
	RETURN_IF_BAD_INDEX(in_value, SAMPLE_PARTITION_MAX);
	partition_type = in_value;
}

NavigationMesh::SamplePartitionType NavigationMesh::get_sample_partition_type() const {
	return partition_type;
}

void NavigationMesh::set_parsed_geometry_type(ParsedGeometryType in_value) {
	RETURN_IF_BAD_INDEX(in_value, PARSED_GEOMETRY_MAX);
	parsed_geometry_type = in_value;
	notify_property_list_changed();
}

NavigationMesh::ParsedGeometryType NavigationMesh::get_parsed_geometry_type() const {
	return parsed_geometry_type;
}

void NavigationMesh::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
}

uint32_t NavigationMesh::get_collision_mask() const {
	return collision_mask;
}

void NavigationMesh::set_collision_mask_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	uint32_t mask = get_collision_mask();
	if (in_value) {
		mask |= 1 << (in_layer_number - 1);
	} else {
		mask &= ~(1 << (in_layer_number - 1));
	}
	set_collision_mask(mask);
}

bool NavigationMesh::get_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_mask() & (1 << (in_layer_number - 1));
}

void NavigationMesh::set_source_geometry_mode(SourceGeometryMode in_geometry_mode) {
	RETURN_IF_BAD_INDEX(in_geometry_mode, SOURCE_GEOMETRY_MAX);
	source_geometry_mode = in_geometry_mode;
	notify_property_list_changed();
}

NavigationMesh::SourceGeometryMode NavigationMesh::get_source_geometry_mode() const {
	return source_geometry_mode;
}

void NavigationMesh::set_source_group_name(const StringName &in_group_name) {
	source_group_name = in_group_name;
}

StringName NavigationMesh::get_source_group_name() const {
	return source_group_name;
}

void NavigationMesh::set_cell_size(float in_value) {
	RETURN_IF(in_value <= 0);
	cell_size = in_value;
}

float NavigationMesh::get_cell_size() const {
	return cell_size;
}

void NavigationMesh::set_cell_height(float in_value) {
	RETURN_IF(in_value <= 0);
	cell_height = in_value;
}

float NavigationMesh::get_cell_height() const {
	return cell_height;
}

void NavigationMesh::set_border_size(float in_value) {
	RETURN_IF(in_value < 0);
	border_size = in_value;
}

float NavigationMesh::get_border_size() const {
	return border_size;
}

void NavigationMesh::set_agent_height(float in_value) {
	RETURN_IF(in_value < 0);
	agent_height = in_value;
}

float NavigationMesh::get_agent_height() const {
	return agent_height;
}

void NavigationMesh::set_agent_radius(float in_value) {
	RETURN_IF(in_value < 0);
	agent_radius = in_value;
}

float NavigationMesh::get_agent_radius() {
	return agent_radius;
}

void NavigationMesh::set_agent_max_climb(float in_value) {
	RETURN_IF(in_value < 0);
	agent_max_climb = in_value;
}

float NavigationMesh::get_agent_max_climb() const {
	return agent_max_climb;
}

void NavigationMesh::set_agent_max_slope(float in_value) {
	RETURN_IF(in_value < 0 || in_value > 90);
	agent_max_slope = in_value;
}

float NavigationMesh::get_agent_max_slope() const {
	return agent_max_slope;
}

void NavigationMesh::set_region_min_size(float in_value) {
	RETURN_IF(in_value < 0);
	region_min_size = in_value;
}

float NavigationMesh::get_region_min_size() const {
	return region_min_size;
}

void NavigationMesh::set_region_merge_size(float in_value) {
	RETURN_IF(in_value < 0);
	region_merge_size = in_value;
}

float NavigationMesh::get_region_merge_size() const {
	return region_merge_size;
}

void NavigationMesh::set_edge_max_length(float in_value) {
	RETURN_IF(in_value < 0);
	edge_max_length = in_value;
}

float NavigationMesh::get_edge_max_length() const {
	return edge_max_length;
}

void NavigationMesh::set_edge_max_error(float in_value) {
	RETURN_IF(in_value < 0);
	edge_max_error = in_value;
}

float NavigationMesh::get_edge_max_error() const {
	return edge_max_error;
}

void NavigationMesh::set_vertices_per_polygon(float in_value) {
	RETURN_IF(in_value < 3);
	vertices_per_polygon = in_value;
}

float NavigationMesh::get_vertices_per_polygon() const {
	return vertices_per_polygon;
}

void NavigationMesh::set_detail_sample_distance(float in_value) {
	RETURN_IF(in_value < 0.1);
	detail_sample_distance = in_value;
}

float NavigationMesh::get_detail_sample_distance() const {
	return detail_sample_distance;
}

void NavigationMesh::set_detail_sample_max_error(float in_value) {
	RETURN_IF(in_value < 0);
	detail_sample_max_error = in_value;
}

float NavigationMesh::get_detail_sample_max_error() const {
	return detail_sample_max_error;
}

void NavigationMesh::set_filter_low_hanging_obstacles(bool in_value) {
	filter_low_hanging_obstacles = in_value;
}

bool NavigationMesh::get_filter_low_hanging_obstacles() const {
	return filter_low_hanging_obstacles;
}

void NavigationMesh::set_filter_ledge_spans(bool in_value) {
	filter_ledge_spans = in_value;
}

bool NavigationMesh::get_filter_ledge_spans() const {
	return filter_ledge_spans;
}

void NavigationMesh::set_filter_walkable_low_height_spans(bool in_value) {
	filter_walkable_low_height_spans = in_value;
}

bool NavigationMesh::get_filter_walkable_low_height_spans() const {
	return filter_walkable_low_height_spans;
}

void NavigationMesh::set_filter_baking_aabb(const AABB &in_aabb_arg) {
	filter_baking_aabb = in_aabb_arg;
	emit_changed();
}

AABB NavigationMesh::get_filter_baking_aabb() const {
	return filter_baking_aabb;
}

void NavigationMesh::set_filter_baking_aabb_offset(const Vector3 &in_aabb_offset) {
	filter_baking_aabb_offset = in_aabb_offset;
	emit_changed();
}

Vector3 NavigationMesh::get_filter_baking_aabb_offset() const {
	return filter_baking_aabb_offset;
}

void NavigationMesh::set_vertices(const Vector<Vector3> &in_vertices) {
	RWLockWrite write_lock(rwlock);
	vertices = in_vertices;
	notify_property_list_changed();
}

Vector<Vector3> NavigationMesh::get_vertices() const {
	RWLockRead read_lock(rwlock);
	return vertices;
}

void NavigationMesh::_set_polygons(const Array &in_array) {
	RWLockWrite write_lock(rwlock);
	polygons.resize(in_array.size());
	for (int i = 0; i < in_array.size(); i++) {
		polygons.write[i] = in_array[i];
	}
	notify_property_list_changed();
}

Array NavigationMesh::_get_polygons() const {
	RWLockRead read_lock(rwlock);
	Array ret;
	ret.resize(polygons.size());
	for (int i = 0; i < ret.size(); i++) {
		ret[i] = polygons[i];
	}

	return ret;
}

void NavigationMesh::set_polygons(const Vector<Vector<int>> &in_polygons) {
	RWLockWrite write_lock(rwlock);
	polygons = in_polygons;
	notify_property_list_changed();
}

Vector<Vector<int>> NavigationMesh::get_polygons() const {
	RWLockRead read_lock(rwlock);
	return polygons;
}

void NavigationMesh::add_polygon(const Vector<int> &in_polygon) {
	RWLockWrite write_lock(rwlock);
	polygons.push_back(in_polygon);
	notify_property_list_changed();
}

int NavigationMesh::get_polygon_count() const {
	RWLockRead read_lock(rwlock);
	return polygons.size();
}

Vector<int> NavigationMesh::get_polygon(int in_idx_arg) {
	RWLockRead read_lock(rwlock);
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, polygons.size(), Vector<int>());
	return polygons[in_idx_arg];
}

void NavigationMesh::clear_polygons() {
	RWLockWrite write_lock(rwlock);
	polygons.clear();
}

void NavigationMesh::clear() {
	RWLockWrite write_lock(rwlock);
	polygons.clear();
	vertices.clear();
}

void NavigationMesh::set_data(const Vector<Vector3> &in_vertices, const Vector<Vector<int>> &in_polygons) {
	RWLockWrite write_lock(rwlock);
	vertices = in_vertices;
	polygons = in_polygons;
}

void NavigationMesh::get_data(Vector<Vector3> &out_vertices, Vector<Vector<int>> &out_polygons_arg) {
	RWLockRead read_lock(rwlock);
	out_vertices = vertices;
	out_polygons_arg = polygons;
}

#ifdef DEBUG_ENABLED
Ref<ArrayMesh> NavigationMesh::get_debug_mesh() {
	if (debug_mesh.is_valid()) {
		// Blocks further updates for now, code below is intended for dynamic updates e.g. when settings change.
		return debug_mesh;
	}

	if (debug_mesh.is_null()) {
		debug_mesh.instantiate();
	} else {
		debug_mesh->clear_surfaces();
	}

	if (vertices.is_empty()) {
		return debug_mesh;
	}

	RWLockRead read_lock(rwlock);

	int polygon_count = get_polygon_count();

	if (polygon_count < 1) {
		// no face, no play
		return debug_mesh;
	}

	// build geometry face surface
	Vector<Vector3> face_vertex_array;
	face_vertex_array.resize(polygon_count * 3);

	for (int i = 0; i < polygon_count; i++) {
		Vector<int> polygon = get_polygon(i);

		face_vertex_array.push_back(vertices[polygon[0]]);
		face_vertex_array.push_back(vertices[polygon[1]]);
		face_vertex_array.push_back(vertices[polygon[2]]);
	}

	Array face_mesh_array;
	face_mesh_array.resize(Mesh::ARRAY_MAX);
	face_mesh_array[Mesh::ARRAY_VERTEX] = face_vertex_array;

	// if enabled add vertex colors to colorize each face individually
	bool enabled_geometry_face_random_color = NavigationSystem3D::get_singleton()->get_debug_navigation_enable_geometry_face_random_color();
	if (enabled_geometry_face_random_color) {
		Color debug_navigation_geometry_face_color = NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_face_color();
		Color polygon_color = debug_navigation_geometry_face_color;

		Vector<Color> face_color_array;
		face_color_array.resize(polygon_count * 3);

		for (int i = 0; i < polygon_count; i++) {
			polygon_color = debug_navigation_geometry_face_color * (Color(Math::randf(), Math::randf(), Math::randf()));

			face_color_array.push_back(polygon_color);
			face_color_array.push_back(polygon_color);
			face_color_array.push_back(polygon_color);
		}
		face_mesh_array[Mesh::ARRAY_COLOR] = face_color_array;
	}

	debug_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, face_mesh_array);
	Ref<StandardMaterial3D> debug_geometry_face_material = NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_face_material();
	debug_mesh->surface_set_material(0, debug_geometry_face_material);

	// if enabled build geometry edge line surface
	bool enabled_edge_lines = NavigationSystem3D::get_singleton()->get_debug_navigation_enable_edge_lines();

	if (enabled_edge_lines) {
		Vector<Vector3> line_vertex_array;
		line_vertex_array.resize(polygon_count * 6);

		for (int i = 0; i < polygon_count; i++) {
			Vector<int> polygon = get_polygon(i);

			line_vertex_array.push_back(vertices[polygon[0]]);
			line_vertex_array.push_back(vertices[polygon[1]]);
			line_vertex_array.push_back(vertices[polygon[1]]);
			line_vertex_array.push_back(vertices[polygon[2]]);
			line_vertex_array.push_back(vertices[polygon[2]]);
			line_vertex_array.push_back(vertices[polygon[0]]);
		}

		Array line_mesh_array;
		line_mesh_array.resize(Mesh::ARRAY_MAX);
		line_mesh_array[Mesh::ARRAY_VERTEX] = line_vertex_array;
		debug_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, line_mesh_array);
		Ref<StandardMaterial3D> debug_geometry_edge_material = NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_edge_material();
		debug_mesh->surface_set_material(1, debug_geometry_edge_material);
	}

	return debug_mesh;
}
#endif // DEBUG_ENABLED

void NavigationMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_sample_partition_type", "sample_partition_type"), &NavigationMesh::set_sample_partition_type);
	ClassRegistry::bind_method(D_METHOD("get_sample_partition_type"), &NavigationMesh::get_sample_partition_type);

	ClassRegistry::bind_method(D_METHOD("set_parsed_geometry_type", "geometry_type"), &NavigationMesh::set_parsed_geometry_type);
	ClassRegistry::bind_method(D_METHOD("get_parsed_geometry_type"), &NavigationMesh::get_parsed_geometry_type);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &NavigationMesh::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &NavigationMesh::get_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &NavigationMesh::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &NavigationMesh::get_collision_mask_value);

	ClassRegistry::bind_method(D_METHOD("set_source_geometry_mode", "mask"), &NavigationMesh::set_source_geometry_mode);
	ClassRegistry::bind_method(D_METHOD("get_source_geometry_mode"), &NavigationMesh::get_source_geometry_mode);

	ClassRegistry::bind_method(D_METHOD("set_source_group_name", "mask"), &NavigationMesh::set_source_group_name);
	ClassRegistry::bind_method(D_METHOD("get_source_group_name"), &NavigationMesh::get_source_group_name);

	ClassRegistry::bind_method(D_METHOD("set_cell_size", "cell_size"), &NavigationMesh::set_cell_size);
	ClassRegistry::bind_method(D_METHOD("get_cell_size"), &NavigationMesh::get_cell_size);

	ClassRegistry::bind_method(D_METHOD("set_cell_height", "cell_height"), &NavigationMesh::set_cell_height);
	ClassRegistry::bind_method(D_METHOD("get_cell_height"), &NavigationMesh::get_cell_height);

	ClassRegistry::bind_method(D_METHOD("set_border_size", "border_size"), &NavigationMesh::set_border_size);
	ClassRegistry::bind_method(D_METHOD("get_border_size"), &NavigationMesh::get_border_size);

	ClassRegistry::bind_method(D_METHOD("set_agent_height", "agent_height"), &NavigationMesh::set_agent_height);
	ClassRegistry::bind_method(D_METHOD("get_agent_height"), &NavigationMesh::get_agent_height);

	ClassRegistry::bind_method(D_METHOD("set_agent_radius", "agent_radius"), &NavigationMesh::set_agent_radius);
	ClassRegistry::bind_method(D_METHOD("get_agent_radius"), &NavigationMesh::get_agent_radius);

	ClassRegistry::bind_method(D_METHOD("set_agent_max_climb", "agent_max_climb"), &NavigationMesh::set_agent_max_climb);
	ClassRegistry::bind_method(D_METHOD("get_agent_max_climb"), &NavigationMesh::get_agent_max_climb);

	ClassRegistry::bind_method(D_METHOD("set_agent_max_slope", "agent_max_slope"), &NavigationMesh::set_agent_max_slope);
	ClassRegistry::bind_method(D_METHOD("get_agent_max_slope"), &NavigationMesh::get_agent_max_slope);

	ClassRegistry::bind_method(D_METHOD("set_region_min_size", "region_min_size"), &NavigationMesh::set_region_min_size);
	ClassRegistry::bind_method(D_METHOD("get_region_min_size"), &NavigationMesh::get_region_min_size);

	ClassRegistry::bind_method(D_METHOD("set_region_merge_size", "region_merge_size"), &NavigationMesh::set_region_merge_size);
	ClassRegistry::bind_method(D_METHOD("get_region_merge_size"), &NavigationMesh::get_region_merge_size);

	ClassRegistry::bind_method(D_METHOD("set_edge_max_length", "edge_max_length"), &NavigationMesh::set_edge_max_length);
	ClassRegistry::bind_method(D_METHOD("get_edge_max_length"), &NavigationMesh::get_edge_max_length);

	ClassRegistry::bind_method(D_METHOD("set_edge_max_error", "edge_max_error"), &NavigationMesh::set_edge_max_error);
	ClassRegistry::bind_method(D_METHOD("get_edge_max_error"), &NavigationMesh::get_edge_max_error);

	ClassRegistry::bind_method(D_METHOD("set_vertices_per_polygon", "vertices_per_polygon"), &NavigationMesh::set_vertices_per_polygon);
	ClassRegistry::bind_method(D_METHOD("get_vertices_per_polygon"), &NavigationMesh::get_vertices_per_polygon);

	ClassRegistry::bind_method(D_METHOD("set_detail_sample_distance", "detail_sample_dist"), &NavigationMesh::set_detail_sample_distance);
	ClassRegistry::bind_method(D_METHOD("get_detail_sample_distance"), &NavigationMesh::get_detail_sample_distance);

	ClassRegistry::bind_method(D_METHOD("set_detail_sample_max_error", "detail_sample_max_error"), &NavigationMesh::set_detail_sample_max_error);
	ClassRegistry::bind_method(D_METHOD("get_detail_sample_max_error"), &NavigationMesh::get_detail_sample_max_error);

	ClassRegistry::bind_method(D_METHOD("set_filter_low_hanging_obstacles", "filter_low_hanging_obstacles"), &NavigationMesh::set_filter_low_hanging_obstacles);
	ClassRegistry::bind_method(D_METHOD("get_filter_low_hanging_obstacles"), &NavigationMesh::get_filter_low_hanging_obstacles);

	ClassRegistry::bind_method(D_METHOD("set_filter_ledge_spans", "filter_ledge_spans"), &NavigationMesh::set_filter_ledge_spans);
	ClassRegistry::bind_method(D_METHOD("get_filter_ledge_spans"), &NavigationMesh::get_filter_ledge_spans);

	ClassRegistry::bind_method(D_METHOD("set_filter_walkable_low_height_spans", "filter_walkable_low_height_spans"), &NavigationMesh::set_filter_walkable_low_height_spans);
	ClassRegistry::bind_method(D_METHOD("get_filter_walkable_low_height_spans"), &NavigationMesh::get_filter_walkable_low_height_spans);
	ClassRegistry::bind_method(D_METHOD("set_filter_baking_aabb", "baking_aabb"), &NavigationMesh::set_filter_baking_aabb);
	ClassRegistry::bind_method(D_METHOD("get_filter_baking_aabb"), &NavigationMesh::get_filter_baking_aabb);
	ClassRegistry::bind_method(D_METHOD("set_filter_baking_aabb_offset", "baking_aabb_offset"), &NavigationMesh::set_filter_baking_aabb_offset);
	ClassRegistry::bind_method(D_METHOD("get_filter_baking_aabb_offset"), &NavigationMesh::get_filter_baking_aabb_offset);

	ClassRegistry::bind_method(D_METHOD("set_vertices", "vertices"), &NavigationMesh::set_vertices);
	ClassRegistry::bind_method(D_METHOD("get_vertices"), &NavigationMesh::get_vertices);

	ClassRegistry::bind_method(D_METHOD("add_polygon", "polygon"), &NavigationMesh::add_polygon);
	ClassRegistry::bind_method(D_METHOD("get_polygon_count"), &NavigationMesh::get_polygon_count);
	ClassRegistry::bind_method(D_METHOD("get_polygon", "idx"), &NavigationMesh::get_polygon);
	ClassRegistry::bind_method(D_METHOD("clear_polygons"), &NavigationMesh::clear_polygons);

	ClassRegistry::bind_method(D_METHOD("create_from_mesh", "mesh"), &NavigationMesh::create_from_mesh);

	ClassRegistry::bind_method(D_METHOD("_set_polygons", "polygons"), &NavigationMesh::_set_polygons);
	ClassRegistry::bind_method(D_METHOD("_get_polygons"), &NavigationMesh::_get_polygons);

	ClassRegistry::bind_method(D_METHOD("clear"), &NavigationMesh::clear);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR3_ARRAY, "vertices", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "set_vertices", "get_vertices");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "polygons", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_polygons", "_get_polygons");

	ADD_GROUP("Sampling", "sample_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sample_partition_type", PROPERTY_HINT_ENUM, "Watershed,Monotone,Layers"), "set_sample_partition_type", "get_sample_partition_type");
	ADD_GROUP("Geometry", "geometry_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "geometry_parsed_geometry_type", PROPERTY_HINT_ENUM, "Mesh Instances,Static Colliders,Both"), "set_parsed_geometry_type", "get_parsed_geometry_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "geometry_collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY_DEFAULT("geometry_collision_mask", 0xFFFFFFFF);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "geometry_source_geometry_mode", PROPERTY_HINT_ENUM, "Root Entity Children,Group With Children,Group Explicit"), "set_source_geometry_mode", "get_source_geometry_mode");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "geometry_source_group_name"), "set_source_group_name", "get_source_group_name");
	ADD_PROPERTY_DEFAULT("geometry_source_group_name", StringName("navigation_mesh_source_group"));
	ADD_GROUP("Cells", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_size", PROPERTY_HINT_RANGE, "0.01,500.0,0.01,or_greater,suffix:m"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_height", PROPERTY_HINT_RANGE, "0.01,500.0,0.01,or_greater,suffix:m"), "set_cell_height", "get_cell_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "border_size", PROPERTY_HINT_RANGE, "0.0,500.0,0.01,or_greater,suffix:m"), "set_border_size", "get_border_size");
	ADD_GROUP("Agents", "agent_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "agent_height", PROPERTY_HINT_RANGE, "0.0,500.0,0.01,or_greater,suffix:m"), "set_agent_height", "get_agent_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "agent_radius", PROPERTY_HINT_RANGE, "0.0,500.0,0.01,or_greater,suffix:m"), "set_agent_radius", "get_agent_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "agent_max_climb", PROPERTY_HINT_RANGE, "0.0,500.0,0.01,or_greater,suffix:m"), "set_agent_max_climb", "get_agent_max_climb");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "agent_max_slope", PROPERTY_HINT_RANGE, "0.02,90.0,0.01,degrees"), "set_agent_max_slope", "get_agent_max_slope");
	ADD_GROUP("Regions", "region_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "region_min_size", PROPERTY_HINT_RANGE, "0.0,150.0,0.01,or_greater"), "set_region_min_size", "get_region_min_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "region_merge_size", PROPERTY_HINT_RANGE, "0.0,150.0,0.01,or_greater"), "set_region_merge_size", "get_region_merge_size");
	ADD_GROUP("Edges", "edge_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "edge_max_length", PROPERTY_HINT_RANGE, "0.0,50.0,0.01,or_greater,suffix:m"), "set_edge_max_length", "get_edge_max_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "edge_max_error", PROPERTY_HINT_RANGE, "0.1,3.0,0.01,or_greater,suffix:m"), "set_edge_max_error", "get_edge_max_error");
	ADD_GROUP("Polygons", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "vertices_per_polygon", PROPERTY_HINT_RANGE, "3.0,12.0,1.0,or_greater"), "set_vertices_per_polygon", "get_vertices_per_polygon");
	ADD_GROUP("Details", "detail_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "detail_sample_distance", PROPERTY_HINT_RANGE, "0.1,16.0,0.01,or_greater,suffix:m"), "set_detail_sample_distance", "get_detail_sample_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "detail_sample_max_error", PROPERTY_HINT_RANGE, "0.0,16.0,0.01,or_greater,suffix:m"), "set_detail_sample_max_error", "get_detail_sample_max_error");
	ADD_GROUP("Filters", "filter_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "filter_low_hanging_obstacles"), "set_filter_low_hanging_obstacles", "get_filter_low_hanging_obstacles");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "filter_ledge_spans"), "set_filter_ledge_spans", "get_filter_ledge_spans");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "filter_walkable_low_height_spans"), "set_filter_walkable_low_height_spans", "get_filter_walkable_low_height_spans");
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "filter_baking_aabb"), "set_filter_baking_aabb", "get_filter_baking_aabb");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "filter_baking_aabb_offset"), "set_filter_baking_aabb_offset", "get_filter_baking_aabb_offset");

	BIND_ENUM_VALUE(SAMPLE_PARTITION_WATERSHED);
	BIND_ENUM_VALUE(SAMPLE_PARTITION_MONOTONE);
	BIND_ENUM_VALUE(SAMPLE_PARTITION_LAYERS);
	BIND_ENUM_VALUE(SAMPLE_PARTITION_MAX);

	BIND_ENUM_VALUE(PARSED_GEOMETRY_MESH_INSTANCES);
	BIND_ENUM_VALUE(PARSED_GEOMETRY_STATIC_COLLIDERS);
	BIND_ENUM_VALUE(PARSED_GEOMETRY_BOTH);
	BIND_ENUM_VALUE(PARSED_GEOMETRY_MAX);

	BIND_ENUM_VALUE(SOURCE_GEOMETRY_ROOT_NODE_CHILDREN);
	BIND_ENUM_VALUE(SOURCE_GEOMETRY_GROUPS_WITH_CHILDREN);
	BIND_ENUM_VALUE(SOURCE_GEOMETRY_GROUPS_EXPLICIT);
	BIND_ENUM_VALUE(SOURCE_GEOMETRY_MAX);
}

void NavigationMesh::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "geometry_collision_mask") {
		if (parsed_geometry_type == PARSED_GEOMETRY_MESH_INSTANCES) {
			in_property.usage = PROPERTY_USAGE_NONE;
			return;
		}
	} else if (in_property.name == "geometry_source_group_name") {
		if (source_geometry_mode == SOURCE_GEOMETRY_ROOT_NODE_CHILDREN) {
			in_property.usage = PROPERTY_USAGE_NONE;
			return;
		}
	}
}
