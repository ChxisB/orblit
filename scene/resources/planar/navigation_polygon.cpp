/**************************************************************************/
/*  navigation_polygon.cpp                                                */

#include "navigation_polygon.h"

#include "core/math/geometry_planar.h"
#include "core/object/class_registry.h"
#include "core/os/mutex.h"

#include <plugins/misc/polypartition.h>

#ifdef DEBUG_ENABLED
Rect2 NavigationPolygon::_edit_get_rect() const {
	RWLockRead read_lock(rwlock);
	if (rect_cache_dirty) {
		item_rect = Rect2();
		bool first = true;

		for (int i = 0; i < outlines.size(); i++) {
			const Vector<Vector2> &outline = outlines[i];
			const int outline_size = outline.size();
			if (outline_size < 3) {
				continue;
			}
			const Vector2 *p = outline.ptr();
			for (int j = 0; j < outline_size; j++) {
				if (first) {
					item_rect = Rect2(p[j], Vector2(0, 0));
					first = false;
				} else {
					item_rect.expand_to(p[j]);
				}
			}
		}

		rect_cache_dirty = false;
	}
	return item_rect;
}

bool NavigationPolygon::_edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const {
	RWLockRead read_lock(rwlock);
	for (int i = 0; i < outlines.size(); i++) {
		const Vector<Vector2> &outline = outlines[i];
		const int outline_size = outline.size();
		if (outline_size < 3) {
			continue;
		}
		if (Geometry2D::is_point_in_polygon(in_point, Variant(outline))) {
			return true;
		}
	}
	return false;
}
#endif // DEBUG_ENABLED

void NavigationPolygon::set_vertices(const Vector<Vector2> &in_vertices) {
	RWLockWrite write_lock(rwlock);
	{
		MutexLock lock(navigation_mesh_generation);
		navigation_mesh.unref();
	}
	vertices = in_vertices;
	rect_cache_dirty = true;
}

const Vector<Vector2> &NavigationPolygon::get_vertices() const {
	RWLockRead read_lock(rwlock);
	return vertices;
}

void NavigationPolygon::_set_polygons(const TypedArray<Vector<int32_t>> &in_array) {
	RWLockWrite write_lock(rwlock);
	{
		MutexLock lock(navigation_mesh_generation);
		navigation_mesh.unref();
	}
	polygons.resize(in_array.size());
	for (int i = 0; i < in_array.size(); i++) {
		polygons.write[i] = in_array[i];
	}
}

TypedArray<Vector<int32_t>> NavigationPolygon::_get_polygons() const {
	RWLockRead read_lock(rwlock);
	TypedArray<Vector<int32_t>> ret;
	ret.resize(polygons.size());
	for (int i = 0; i < ret.size(); i++) {
		ret[i] = polygons[i];
	}

	return ret;
}

void NavigationPolygon::_set_outlines(const TypedArray<Vector<Vector2>> &in_array) {
	RWLockWrite write_lock(rwlock);
	outlines.resize(in_array.size());
	for (int i = 0; i < in_array.size(); i++) {
		outlines.write[i] = in_array[i];
	}
	rect_cache_dirty = true;
}

TypedArray<Vector<Vector2>> NavigationPolygon::_get_outlines() const {
	RWLockRead read_lock(rwlock);
	TypedArray<Vector<Vector2>> ret;
	ret.resize(outlines.size());
	for (int i = 0; i < ret.size(); i++) {
		ret[i] = outlines[i];
	}

	return ret;
}

void NavigationPolygon::add_polygon(const Vector<int> &in_polygon) {
	RWLockWrite write_lock(rwlock);
	polygons.push_back(in_polygon);
	{
		MutexLock lock(navigation_mesh_generation);
		navigation_mesh.unref();
	}
}

void NavigationPolygon::add_outline_at_index(const Vector<Vector2> &in_outline, int in_index) {
	RWLockWrite write_lock(rwlock);
	outlines.insert(in_index, in_outline);
	rect_cache_dirty = true;
}

int NavigationPolygon::get_polygon_count() const {
	RWLockRead read_lock(rwlock);
	return polygons.size();
}

Vector<int> NavigationPolygon::get_polygon(int in_idx_arg) {
	RWLockRead read_lock(rwlock);
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, polygons.size(), Vector<int>());
	return polygons[in_idx_arg];
}

void NavigationPolygon::clear_polygons() {
	RWLockWrite write_lock(rwlock);
	polygons.clear();
	{
		MutexLock lock(navigation_mesh_generation);
		navigation_mesh.unref();
	}
}

void NavigationPolygon::clear() {
	RWLockWrite write_lock(rwlock);
	polygons.clear();
	vertices.clear();
	{
		MutexLock lock(navigation_mesh_generation);
		navigation_mesh.unref();
	}
}

void NavigationPolygon::set_data(const Vector<Vector2> &in_vertices, const Vector<Vector<int>> &in_polygons) {
	RWLockWrite write_lock(rwlock);
	vertices = in_vertices;
	polygons = in_polygons;
	{
		MutexLock lock(navigation_mesh_generation);
		navigation_mesh.unref();
	}
}

void NavigationPolygon::set_data(const Vector<Vector2> &in_vertices, const Vector<Vector<int>> &in_polygons, const Vector<Vector<Vector2>> &in_outlines) {
	RWLockWrite write_lock(rwlock);
	vertices = in_vertices;
	polygons = in_polygons;
	outlines = in_outlines;
	rect_cache_dirty = true;
	{
		MutexLock lock(navigation_mesh_generation);
		navigation_mesh.unref();
	}
}

void NavigationPolygon::get_data(Vector<Vector2> &out_vertices, Vector<Vector<int>> &out_polygons_arg) {
	RWLockRead read_lock(rwlock);
	out_vertices = vertices;
	out_polygons_arg = polygons;
}

void NavigationPolygon::get_data(Vector<Vector2> &out_vertices, Vector<Vector<int>> &out_polygons_arg, Vector<Vector<Vector2>> &out_outlines) {
	RWLockRead read_lock(rwlock);
	out_vertices = vertices;
	out_polygons_arg = polygons;
	out_outlines = outlines;
}

Ref<NavigationMesh> NavigationPolygon::get_navigation_mesh() {
	MutexLock lock(navigation_mesh_generation);

	if (navigation_mesh.is_null()) {
		navigation_mesh.instantiate();
		Vector<Vector3> verts;
		Vector<Vector<int>> polys;
		{
			verts.resize(get_vertices().size());
			Vector3 *w = verts.ptrw();

			const Vector2 *r = get_vertices().ptr();

			for (int i(0); i < get_vertices().size(); i++) {
				w[i] = Vector3(r[i].x, 0.0, r[i].y);
			}
		}

		for (int i(0); i < get_polygon_count(); i++) {
			polys.push_back(get_polygon(i));
		}

		navigation_mesh->set_data(verts, polys);
		navigation_mesh->set_cell_size(cell_size); // Needed to not fail the cell size check on the server
	}

	return navigation_mesh;
}

void NavigationPolygon::set_outlines(const Vector<Vector<Vector2>> &in_outlines) {
	RWLockWrite write_lock(rwlock);
	outlines = in_outlines;
	rect_cache_dirty = true;
}

Vector<Vector<Vector2>> NavigationPolygon::get_outlines() const {
	RWLockRead read_lock(rwlock);
	return outlines;
}

void NavigationPolygon::set_polygons(const Vector<Vector<int>> &in_polygons) {
	RWLockWrite write_lock(rwlock);
	polygons = in_polygons;
	{
		MutexLock lock(navigation_mesh_generation);
		navigation_mesh.unref();
	}
}

Vector<Vector<int>> NavigationPolygon::get_polygons() const {
	RWLockRead read_lock(rwlock);
	return polygons;
}

void NavigationPolygon::add_outline(const Vector<Vector2> &in_outline) {
	RWLockWrite write_lock(rwlock);
	outlines.push_back(in_outline);
	rect_cache_dirty = true;
}

int NavigationPolygon::get_outline_count() const {
	RWLockRead read_lock(rwlock);
	return outlines.size();
}

void NavigationPolygon::set_outline(int in_idx_arg, const Vector<Vector2> &in_outline) {
	RWLockWrite write_lock(rwlock);
	RETURN_IF_BAD_INDEX(in_idx_arg, outlines.size());
	outlines.write[in_idx_arg] = in_outline;
	rect_cache_dirty = true;
}

void NavigationPolygon::remove_outline(int in_idx_arg) {
	RWLockWrite write_lock(rwlock);
	RETURN_IF_BAD_INDEX(in_idx_arg, outlines.size());
	outlines.remove_at(in_idx_arg);
	rect_cache_dirty = true;
}

Vector<Vector2> NavigationPolygon::get_outline(int in_idx_arg) const {
	RWLockRead read_lock(rwlock);
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, outlines.size(), Vector<Vector2>());
	return outlines[in_idx_arg];
}

void NavigationPolygon::clear_outlines() {
	RWLockWrite write_lock(rwlock);
	outlines.clear();
	rect_cache_dirty = true;
}

void NavigationPolygon::set_cell_size(real_t in_cell_size) {
	cell_size = in_cell_size;
	get_navigation_mesh()->set_cell_size(cell_size);
}

real_t NavigationPolygon::get_cell_size() const {
	return cell_size;
}

void NavigationPolygon::set_border_size(real_t in_value) {
	RETURN_IF(in_value < 0.0);
	border_size = in_value;
}

real_t NavigationPolygon::get_border_size() const {
	return border_size;
}

void NavigationPolygon::set_sample_partition_type(SamplePartitionType in_value) {
	RETURN_IF_BAD_INDEX(in_value, SAMPLE_PARTITION_MAX);
	partition_type = in_value;
}

NavigationPolygon::SamplePartitionType NavigationPolygon::get_sample_partition_type() const {
	return partition_type;
}

void NavigationPolygon::set_parsed_geometry_type(ParsedGeometryType in_geometry_type) {
	RETURN_IF_BAD_INDEX(in_geometry_type, PARSED_GEOMETRY_MAX);
	parsed_geometry_type = in_geometry_type;
	notify_property_list_changed();
}

NavigationPolygon::ParsedGeometryType NavigationPolygon::get_parsed_geometry_type() const {
	return parsed_geometry_type;
}

void NavigationPolygon::set_parsed_collision_mask(uint32_t in_mask_arg) {
	parsed_collision_mask = in_mask_arg;
}

uint32_t NavigationPolygon::get_parsed_collision_mask() const {
	return parsed_collision_mask;
}

void NavigationPolygon::set_parsed_collision_mask_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	uint32_t mask = get_parsed_collision_mask();
	if (in_value) {
		mask |= 1 << (in_layer_number - 1);
	} else {
		mask &= ~(1 << (in_layer_number - 1));
	}
	set_parsed_collision_mask(mask);
}

bool NavigationPolygon::get_parsed_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_parsed_collision_mask() & (1 << (in_layer_number - 1));
}

void NavigationPolygon::set_source_geometry_mode(SourceGeometryMode in_geometry_mode) {
	RETURN_IF_BAD_INDEX(in_geometry_mode, SOURCE_GEOMETRY_MAX);
	source_geometry_mode = in_geometry_mode;
	notify_property_list_changed();
}

NavigationPolygon::SourceGeometryMode NavigationPolygon::get_source_geometry_mode() const {
	return source_geometry_mode;
}

void NavigationPolygon::set_source_geometry_group_name(const StringName &in_group_name) {
	source_geometry_group_name = in_group_name;
}

StringName NavigationPolygon::get_source_geometry_group_name() const {
	return source_geometry_group_name;
}

void NavigationPolygon::set_agent_radius(real_t in_value) {
	RETURN_IF(in_value < 0);
	agent_radius = in_value;
}

real_t NavigationPolygon::get_agent_radius() const {
	return agent_radius;
}

void NavigationPolygon::set_baking_rect(const Rect2 &in_rect_arg) {
	baking_rect = in_rect_arg;
	emit_changed();
}

Rect2 NavigationPolygon::get_baking_rect() const {
	return baking_rect;
}

void NavigationPolygon::set_baking_rect_offset(const Vector2 &in_rect_offset) {
	baking_rect_offset = in_rect_offset;
	emit_changed();
}

Vector2 NavigationPolygon::get_baking_rect_offset() const {
	return baking_rect_offset;
}

void NavigationPolygon::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_vertices", "vertices"), &NavigationPolygon::set_vertices);
	ClassRegistry::bind_method(D_METHOD("get_vertices"), &NavigationPolygon::get_vertices);

	ClassRegistry::bind_method(D_METHOD("add_polygon", "polygon"), &NavigationPolygon::add_polygon);
	ClassRegistry::bind_method(D_METHOD("get_polygon_count"), &NavigationPolygon::get_polygon_count);
	ClassRegistry::bind_method(D_METHOD("get_polygon", "idx"), &NavigationPolygon::get_polygon);
	ClassRegistry::bind_method(D_METHOD("clear_polygons"), &NavigationPolygon::clear_polygons);
	ClassRegistry::bind_method(D_METHOD("get_navigation_mesh"), &NavigationPolygon::get_navigation_mesh);

	ClassRegistry::bind_method(D_METHOD("add_outline", "outline"), &NavigationPolygon::add_outline);
	ClassRegistry::bind_method(D_METHOD("add_outline_at_index", "outline", "index"), &NavigationPolygon::add_outline_at_index);
	ClassRegistry::bind_method(D_METHOD("get_outline_count"), &NavigationPolygon::get_outline_count);
	ClassRegistry::bind_method(D_METHOD("set_outline", "idx", "outline"), &NavigationPolygon::set_outline);
	ClassRegistry::bind_method(D_METHOD("get_outline", "idx"), &NavigationPolygon::get_outline);
	ClassRegistry::bind_method(D_METHOD("remove_outline", "idx"), &NavigationPolygon::remove_outline);
	ClassRegistry::bind_method(D_METHOD("clear_outlines"), &NavigationPolygon::clear_outlines);

	ClassRegistry::bind_method(D_METHOD("_set_polygons", "polygons"), &NavigationPolygon::_set_polygons);
	ClassRegistry::bind_method(D_METHOD("_get_polygons"), &NavigationPolygon::_get_polygons);

	ClassRegistry::bind_method(D_METHOD("_set_outlines", "outlines"), &NavigationPolygon::_set_outlines);
	ClassRegistry::bind_method(D_METHOD("_get_outlines"), &NavigationPolygon::_get_outlines);

	ClassRegistry::bind_method(D_METHOD("set_cell_size", "cell_size"), &NavigationPolygon::set_cell_size);
	ClassRegistry::bind_method(D_METHOD("get_cell_size"), &NavigationPolygon::get_cell_size);

	ClassRegistry::bind_method(D_METHOD("set_border_size", "border_size"), &NavigationPolygon::set_border_size);
	ClassRegistry::bind_method(D_METHOD("get_border_size"), &NavigationPolygon::get_border_size);

	ClassRegistry::bind_method(D_METHOD("set_sample_partition_type", "sample_partition_type"), &NavigationPolygon::set_sample_partition_type);
	ClassRegistry::bind_method(D_METHOD("get_sample_partition_type"), &NavigationPolygon::get_sample_partition_type);

	ClassRegistry::bind_method(D_METHOD("set_parsed_geometry_type", "geometry_type"), &NavigationPolygon::set_parsed_geometry_type);
	ClassRegistry::bind_method(D_METHOD("get_parsed_geometry_type"), &NavigationPolygon::get_parsed_geometry_type);

	ClassRegistry::bind_method(D_METHOD("set_parsed_collision_mask", "mask"), &NavigationPolygon::set_parsed_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_parsed_collision_mask"), &NavigationPolygon::get_parsed_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_parsed_collision_mask_value", "layer_number", "value"), &NavigationPolygon::set_parsed_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_parsed_collision_mask_value", "layer_number"), &NavigationPolygon::get_parsed_collision_mask_value);

	ClassRegistry::bind_method(D_METHOD("set_source_geometry_mode", "geometry_mode"), &NavigationPolygon::set_source_geometry_mode);
	ClassRegistry::bind_method(D_METHOD("get_source_geometry_mode"), &NavigationPolygon::get_source_geometry_mode);

	ClassRegistry::bind_method(D_METHOD("set_source_geometry_group_name", "group_name"), &NavigationPolygon::set_source_geometry_group_name);
	ClassRegistry::bind_method(D_METHOD("get_source_geometry_group_name"), &NavigationPolygon::get_source_geometry_group_name);

	ClassRegistry::bind_method(D_METHOD("set_agent_radius", "agent_radius"), &NavigationPolygon::set_agent_radius);
	ClassRegistry::bind_method(D_METHOD("get_agent_radius"), &NavigationPolygon::get_agent_radius);

	ClassRegistry::bind_method(D_METHOD("set_baking_rect", "rect"), &NavigationPolygon::set_baking_rect);
	ClassRegistry::bind_method(D_METHOD("get_baking_rect"), &NavigationPolygon::get_baking_rect);
	ClassRegistry::bind_method(D_METHOD("set_baking_rect_offset", "rect_offset"), &NavigationPolygon::set_baking_rect_offset);
	ClassRegistry::bind_method(D_METHOD("get_baking_rect_offset"), &NavigationPolygon::get_baking_rect_offset);

	ClassRegistry::bind_method(D_METHOD("clear"), &NavigationPolygon::clear);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "vertices", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "set_vertices", "get_vertices");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "polygons", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_polygons", "_get_polygons");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "outlines", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_outlines", "_get_outlines");

	ADD_GROUP("Sampling", "sample_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sample_partition_type", PROPERTY_HINT_ENUM, "Convex Partition,Triangulate"), "set_sample_partition_type", "get_sample_partition_type");
	ADD_GROUP("Geometry", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "parsed_geometry_type", PROPERTY_HINT_ENUM, "Mesh Instances,Static Colliders,Meshes and Static Colliders"), "set_parsed_geometry_type", "get_parsed_geometry_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "parsed_collision_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), "set_parsed_collision_mask", "get_parsed_collision_mask");
	ADD_PROPERTY_DEFAULT("parsed_collision_mask", 0xFFFFFFFF);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "source_geometry_mode", PROPERTY_HINT_ENUM, "Root Entity Children,Group With Children,Group Explicit"), "set_source_geometry_mode", "get_source_geometry_mode");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "source_geometry_group_name"), "set_source_geometry_group_name", "get_source_geometry_group_name");
	ADD_PROPERTY_DEFAULT("source_geometry_group_name", StringName("navigation_polygon_source_geometry_group"));
	ADD_GROUP("Cells", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_size", PROPERTY_HINT_RANGE, "1.0,50.0,1.0,or_greater,suffix:px"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "border_size", PROPERTY_HINT_RANGE, "0.0,500.0,1.0,or_greater,suffix:px"), "set_border_size", "get_border_size");
	ADD_GROUP("Agents", "agent_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "agent_radius", PROPERTY_HINT_RANGE, "0.0,500.0,0.01,or_greater,suffix:px"), "set_agent_radius", "get_agent_radius");
	ADD_GROUP("Filters", "");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "baking_rect"), "set_baking_rect", "get_baking_rect");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "baking_rect_offset"), "set_baking_rect_offset", "get_baking_rect_offset");

	BIND_ENUM_VALUE(SAMPLE_PARTITION_CONVEX_PARTITION);
	BIND_ENUM_VALUE(SAMPLE_PARTITION_TRIANGULATE);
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

void NavigationPolygon::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "parsed_collision_mask") {
		if (parsed_geometry_type == PARSED_GEOMETRY_MESH_INSTANCES) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
		return;
	}

	if (in_property.name == "parsed_source_group_name") {
		if (source_geometry_mode == SOURCE_GEOMETRY_ROOT_NODE_CHILDREN) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}
