/**************************************************************************/
/*  mesh.cpp                                                              */

#include "mesh.h"

#include "core/math/convex_hull.h"
#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#include "scene/resources/spatial/convex_polygon_shape_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

void MeshConvexDecompositionSettings::set_max_concavity(real_t in_max_concavity) {
	max_concavity = CLAMP(in_max_concavity, 0.001, 1.0);
}

real_t MeshConvexDecompositionSettings::get_max_concavity() const {
	return max_concavity;
}

void MeshConvexDecompositionSettings::set_symmetry_planes_clipping_bias(real_t in_symmetry_planes_clipping_bias) {
	symmetry_planes_clipping_bias = CLAMP(in_symmetry_planes_clipping_bias, 0.0, 1.0);
}

real_t MeshConvexDecompositionSettings::get_symmetry_planes_clipping_bias() const {
	return symmetry_planes_clipping_bias;
}

void MeshConvexDecompositionSettings::set_revolution_axes_clipping_bias(real_t in_revolution_axes_clipping_bias) {
	revolution_axes_clipping_bias = CLAMP(in_revolution_axes_clipping_bias, 0.0, 1.0);
}

real_t MeshConvexDecompositionSettings::get_revolution_axes_clipping_bias() const {
	return revolution_axes_clipping_bias;
}

void MeshConvexDecompositionSettings::set_min_volume_per_convex_hull(real_t in_min_volume_per_convex_hull) {
	min_volume_per_convex_hull = CLAMP(in_min_volume_per_convex_hull, 0.0001, 0.01);
}

real_t MeshConvexDecompositionSettings::get_min_volume_per_convex_hull() const {
	return min_volume_per_convex_hull;
}

void MeshConvexDecompositionSettings::set_resolution(uint32_t in_resolution) {
	resolution = CLAMP(in_resolution, 10'000u, 100'000u);
}

uint32_t MeshConvexDecompositionSettings::get_resolution() const {
	return resolution;
}

void MeshConvexDecompositionSettings::set_max_num_vertices_per_convex_hull(uint32_t in_max_num_vertices_per_convex_hull) {
	max_num_vertices_per_convex_hull = CLAMP(in_max_num_vertices_per_convex_hull, 4u, 1024u);
}

uint32_t MeshConvexDecompositionSettings::get_max_num_vertices_per_convex_hull() const {
	return max_num_vertices_per_convex_hull;
}

void MeshConvexDecompositionSettings::set_plane_downsampling(uint32_t in_plane_downsampling) {
	plane_downsampling = CLAMP(in_plane_downsampling, 1u, 16u);
}

uint32_t MeshConvexDecompositionSettings::get_plane_downsampling() const {
	return plane_downsampling;
}

void MeshConvexDecompositionSettings::set_convex_hull_downsampling(uint32_t in_convex_hull_downsampling) {
	convex_hull_downsampling = CLAMP(in_convex_hull_downsampling, 1u, 16u);
}

uint32_t MeshConvexDecompositionSettings::get_convex_hull_downsampling() const {
	return convex_hull_downsampling;
}

void MeshConvexDecompositionSettings::set_normalize_mesh(bool in_normalize_mesh) {
	normalize_mesh = in_normalize_mesh;
}

bool MeshConvexDecompositionSettings::get_normalize_mesh() const {
	return normalize_mesh;
}

void MeshConvexDecompositionSettings::set_mode(Mode in_mode) {
	mode = in_mode;
}

MeshConvexDecompositionSettings::Mode MeshConvexDecompositionSettings::get_mode() const {
	return mode;
}

void MeshConvexDecompositionSettings::set_convex_hull_approximation(bool in_convex_hull_approximation) {
	convex_hull_approximation = in_convex_hull_approximation;
}

bool MeshConvexDecompositionSettings::get_convex_hull_approximation() const {
	return convex_hull_approximation;
}

void MeshConvexDecompositionSettings::set_max_convex_hulls(uint32_t in_max_convex_hulls) {
	max_convex_hulls = CLAMP(in_max_convex_hulls, 1u, 32u);
}

uint32_t MeshConvexDecompositionSettings::get_max_convex_hulls() const {
	return max_convex_hulls;
}

void MeshConvexDecompositionSettings::set_project_hull_vertices(bool in_project_hull_vertices) {
	project_hull_vertices = in_project_hull_vertices;
}

bool MeshConvexDecompositionSettings::get_project_hull_vertices() const {
	return project_hull_vertices;
}

void MeshConvexDecompositionSettings::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_max_concavity", "max_concavity"), &MeshConvexDecompositionSettings::set_max_concavity);
	ClassRegistry::bind_method(D_METHOD("get_max_concavity"), &MeshConvexDecompositionSettings::get_max_concavity);

	ClassRegistry::bind_method(D_METHOD("set_symmetry_planes_clipping_bias", "symmetry_planes_clipping_bias"), &MeshConvexDecompositionSettings::set_symmetry_planes_clipping_bias);
	ClassRegistry::bind_method(D_METHOD("get_symmetry_planes_clipping_bias"), &MeshConvexDecompositionSettings::get_symmetry_planes_clipping_bias);

	ClassRegistry::bind_method(D_METHOD("set_revolution_axes_clipping_bias", "revolution_axes_clipping_bias"), &MeshConvexDecompositionSettings::set_revolution_axes_clipping_bias);
	ClassRegistry::bind_method(D_METHOD("get_revolution_axes_clipping_bias"), &MeshConvexDecompositionSettings::get_revolution_axes_clipping_bias);

	ClassRegistry::bind_method(D_METHOD("set_min_volume_per_convex_hull", "min_volume_per_convex_hull"), &MeshConvexDecompositionSettings::set_min_volume_per_convex_hull);
	ClassRegistry::bind_method(D_METHOD("get_min_volume_per_convex_hull"), &MeshConvexDecompositionSettings::get_min_volume_per_convex_hull);

	ClassRegistry::bind_method(D_METHOD("set_resolution", "min_volume_per_convex_hull"), &MeshConvexDecompositionSettings::set_resolution);
	ClassRegistry::bind_method(D_METHOD("get_resolution"), &MeshConvexDecompositionSettings::get_resolution);

	ClassRegistry::bind_method(D_METHOD("set_max_num_vertices_per_convex_hull", "max_num_vertices_per_convex_hull"), &MeshConvexDecompositionSettings::set_max_num_vertices_per_convex_hull);
	ClassRegistry::bind_method(D_METHOD("get_max_num_vertices_per_convex_hull"), &MeshConvexDecompositionSettings::get_max_num_vertices_per_convex_hull);

	ClassRegistry::bind_method(D_METHOD("set_plane_downsampling", "plane_downsampling"), &MeshConvexDecompositionSettings::set_plane_downsampling);
	ClassRegistry::bind_method(D_METHOD("get_plane_downsampling"), &MeshConvexDecompositionSettings::get_plane_downsampling);

	ClassRegistry::bind_method(D_METHOD("set_convex_hull_downsampling", "convex_hull_downsampling"), &MeshConvexDecompositionSettings::set_convex_hull_downsampling);
	ClassRegistry::bind_method(D_METHOD("get_convex_hull_downsampling"), &MeshConvexDecompositionSettings::get_convex_hull_downsampling);

	ClassRegistry::bind_method(D_METHOD("set_normalize_mesh", "normalize_mesh"), &MeshConvexDecompositionSettings::set_normalize_mesh);
	ClassRegistry::bind_method(D_METHOD("get_normalize_mesh"), &MeshConvexDecompositionSettings::get_normalize_mesh);

	ClassRegistry::bind_method(D_METHOD("set_mode", "mode"), &MeshConvexDecompositionSettings::set_mode);
	ClassRegistry::bind_method(D_METHOD("get_mode"), &MeshConvexDecompositionSettings::get_mode);

	ClassRegistry::bind_method(D_METHOD("set_convex_hull_approximation", "convex_hull_approximation"), &MeshConvexDecompositionSettings::set_convex_hull_approximation);
	ClassRegistry::bind_method(D_METHOD("get_convex_hull_approximation"), &MeshConvexDecompositionSettings::get_convex_hull_approximation);

	ClassRegistry::bind_method(D_METHOD("set_max_convex_hulls", "max_convex_hulls"), &MeshConvexDecompositionSettings::set_max_convex_hulls);
	ClassRegistry::bind_method(D_METHOD("get_max_convex_hulls"), &MeshConvexDecompositionSettings::get_max_convex_hulls);

	ClassRegistry::bind_method(D_METHOD("set_project_hull_vertices", "project_hull_vertices"), &MeshConvexDecompositionSettings::set_project_hull_vertices);
	ClassRegistry::bind_method(D_METHOD("get_project_hull_vertices"), &MeshConvexDecompositionSettings::get_project_hull_vertices);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_concavity", PROPERTY_HINT_RANGE, "0.001,1.0,0.001"), "set_max_concavity", "get_max_concavity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "symmetry_planes_clipping_bias", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), "set_symmetry_planes_clipping_bias", "get_symmetry_planes_clipping_bias");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "revolution_axes_clipping_bias", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), "set_revolution_axes_clipping_bias", "get_revolution_axes_clipping_bias");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_volume_per_convex_hull", PROPERTY_HINT_RANGE, "0.0001,0.01,0.0001"), "set_min_volume_per_convex_hull", "get_min_volume_per_convex_hull");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "resolution"), "set_resolution", "get_resolution");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_num_vertices_per_convex_hull"), "set_max_num_vertices_per_convex_hull", "get_max_num_vertices_per_convex_hull");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "plane_downsampling", PROPERTY_HINT_RANGE, "1,16,1"), "set_plane_downsampling", "get_plane_downsampling");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "convex_hull_downsampling", PROPERTY_HINT_RANGE, "1,16,1"), "set_convex_hull_downsampling", "get_convex_hull_downsampling");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "normalize_mesh"), "set_normalize_mesh", "get_normalize_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_ENUM, "Voxel,Tetrahedron"), "set_mode", "get_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "convex_hull_approximation"), "set_convex_hull_approximation", "get_convex_hull_approximation");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_convex_hulls"), "set_max_convex_hulls", "get_max_convex_hulls");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "project_hull_vertices"), "set_project_hull_vertices", "get_project_hull_vertices");

	BIND_ENUM_VALUE(CONVEX_DECOMPOSITION_MODE_VOXEL);
	BIND_ENUM_VALUE(CONVEX_DECOMPOSITION_MODE_TETRAHEDRON);
}

#ifndef PHYSICS_SPATIAL_DISABLED
Mesh::ConvexDecompositionFunc Mesh::convex_decomposition_function = nullptr;
#endif // PHYSICS_SPATIAL_DISABLED

// A mesh written in a script or an extension answers these. One that does not
// reports nothing.
int Mesh::get_surface_count() const {
	int result = 0;
	ORBLIT_VIRTUAL_CALL(_get_surface_count, result);
	return result;
}

int Mesh::surface_get_array_len(int in_idx_arg) const {
	int result = 0;
	ORBLIT_VIRTUAL_CALL(_surface_get_array_len, in_idx_arg, result);
	return result;
}

int Mesh::surface_get_array_index_len(int in_idx_arg) const {
	int result = 0;
	ORBLIT_VIRTUAL_CALL(_surface_get_array_index_len, in_idx_arg, result);
	return result;
}

Array Mesh::surface_get_arrays(int in_surface) const {
	Array result;
	ORBLIT_VIRTUAL_CALL(_surface_get_arrays, in_surface, result);
	return result;
}

TypedArray<Array> Mesh::surface_get_blend_shape_arrays(int in_surface) const {
	TypedArray<Array> result;
	ORBLIT_VIRTUAL_CALL(_surface_get_blend_shape_arrays, in_surface, result);
	return result;
}

Dictionary Mesh::surface_get_lods(int in_surface) const {
	Dictionary result;
	ORBLIT_VIRTUAL_CALL(_surface_get_lods, in_surface, result);
	return result;
}

BitField<Mesh::ArrayFormat> Mesh::surface_get_format(int in_idx_arg) const {
	uint32_t result = 0;
	ORBLIT_VIRTUAL_CALL(_surface_get_format, in_idx_arg, result);
	return result;
}

Mesh::PrimitiveType Mesh::surface_get_primitive_type(int in_idx_arg) const {
	uint32_t result = PRIMITIVE_MAX;
	ORBLIT_VIRTUAL_CALL(_surface_get_primitive_type, in_idx_arg, result);
	return (Mesh::PrimitiveType)result;
}

void Mesh::surface_set_material(int in_idx_arg, const Ref<Material> &in_material) {
	ORBLIT_VIRTUAL_CALL(_surface_set_material, in_idx_arg, in_material);
}

Ref<Material> Mesh::surface_get_material(int in_idx_arg) const {
	Ref<Material> result;
	ORBLIT_VIRTUAL_CALL(_surface_get_material, in_idx_arg, result);
	return result;
}

int Mesh::get_blend_shape_count() const {
	int result = 0;
	ORBLIT_VIRTUAL_CALL(_get_blend_shape_count, result);
	return result;
}

StringName Mesh::get_blend_shape_name(int in_index) const {
	StringName result;
	ORBLIT_VIRTUAL_CALL(_get_blend_shape_name, in_index, result);
	return result;
}

void Mesh::set_blend_shape_name(int in_index, const StringName &in_name_arg) {
	ORBLIT_VIRTUAL_CALL(_set_blend_shape_name, in_index, in_name_arg);
}

AABB Mesh::get_aabb() const {
	AABB result;
	ORBLIT_VIRTUAL_CALL(_get_aabb, result);
	return result;
}

// Only triangle lists and strips have faces.
static bool _draws_faces(Mesh::PrimitiveType in_primitive) {
	return in_primitive == Mesh::PRIMITIVE_TRIANGLES || in_primitive == Mesh::PRIMITIVE_TRIANGLE_STRIP;
}

// Whether this many indices or vertices make whole faces.
static bool _makes_faces(Mesh::PrimitiveType in_primitive, int in_length) {
	if (in_primitive == Mesh::PRIMITIVE_TRIANGLES) {
		return in_length != 0 && in_length % 3 == 0;
	}
	return in_length >= 3;
}

// The points in the face list such a surface draws.
static int _face_point_count(Mesh::PrimitiveType in_primitive, int in_length) {
	if (in_primitive == Mesh::PRIMITIVE_TRIANGLES) {
		return in_length;
	}
	return in_length < 3 ? 0 : (in_length - 2) * 3;
}

// The draw order position behind a point of the face list. A list takes them in
// turn. A strip swaps two corners of every other triangle to keep its winding.
static int _corner_behind(Mesh::PrimitiveType in_primitive, int in_point) {
	if (in_primitive == Mesh::PRIMITIVE_TRIANGLES) {
		return in_point;
	}
	const int face = in_point / 3;
	const int corner = in_point % 3;
	if (corner == 0 || face % 2 == 0) {
		return face + corner;
	}
	return face + 3 - corner;
}

int Mesh::_drawn_length(int in_surface) const {
	return (surface_get_format(in_surface) & ARRAY_FORMAT_INDEX) ? surface_get_array_index_len(in_surface) : surface_get_array_len(in_surface);
}

bool Mesh::_write_face_points(int in_surface, PrimitiveType in_primitive, int in_length, const Array &in_arrays, Vector3 *out_points, int &r_written) const {
	const Vector<Vector3> vertices = in_arrays[ARRAY_VERTEX];
	const bool indexed = surface_get_format(in_surface) & ARRAY_FORMAT_INDEX;
	const Vector<int> indices = indexed ? Vector<int>(in_arrays[ARRAY_INDEX]) : Vector<int>();
	const int vertex_count = MIN(surface_get_array_len(in_surface), int(vertices.size()));
	const int point_count = _face_point_count(in_primitive, in_length);
	for (int point = 0; point < point_count; point++) {
		const int corner = _corner_behind(in_primitive, point);
		RETURN_VALUE_IF(indexed && corner >= indices.size(), false);
		const int vertex = indexed ? indices[corner] : corner;
		RETURN_VALUE_IF(vertex < 0 || vertex >= vertex_count, false);
		out_points[r_written++] = vertices[vertex];
	}
	return true;
}

int Mesh::_count_face_points() const {
	int total = 0;
	for (int i = 0; i < get_surface_count(); i++) {
		const PrimitiveType primitive = surface_get_primitive_type(i);
		if (!_draws_faces(primitive)) {
			continue;
		}
		const int length = _drawn_length(i);
		// An empty surface is fine and draws nothing.
		const bool broken = primitive == PRIMITIVE_TRIANGLES ? length % 3 != 0 : length != 0 && length < 3;
		CONTINUE_IF_MSG(broken, vformat("Ignoring surface %d, incorrect %s count: %d (for %s).", i, (surface_get_format(i) & ARRAY_FORMAT_INDEX) ? "index" : "vertex", length, primitive == PRIMITIVE_TRIANGLES ? "PRIMITIVE_TRIANGLES" : "PRIMITIVE_TRIANGLE_STRIP"));
		total += _face_point_count(primitive, length);
	}
	return total;
}

Ref<TriangleMesh> Mesh::generate_triangle_mesh() const {
	if (triangle_mesh.is_valid()) {
		return triangle_mesh;
	}
	const int point_count = _count_face_points();
	if (point_count == 0) {
		return triangle_mesh;
	}

	Vector<Vector3> points;
	points.resize(point_count);
	Vector3 *write = points.ptrw();
	int written = 0;
	for (int i = 0; i < get_surface_count(); i++) {
		const PrimitiveType primitive = surface_get_primitive_type(i);
		if (!_draws_faces(primitive)) {
			continue;
		}
		const int length = _drawn_length(i);
		if (!_makes_faces(primitive, length) || (surface_get_format(i) & ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY)) {
			continue;
		}
		const Array arrays = surface_get_arrays(i);
		RETURN_VALUE_IF(arrays.is_empty(), Ref<TriangleMesh>());
		if (!_write_face_points(i, primitive, length, arrays, write, written)) {
			return Ref<TriangleMesh>();
		}
	}

	triangle_mesh.instantiate();
	triangle_mesh->create(points);
	return triangle_mesh;
}

Ref<TriangleMesh> Mesh::generate_surface_triangle_mesh(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, get_surface_count(), Ref<TriangleMesh>());
	if (surface_triangle_meshes.size() != get_surface_count()) {
		surface_triangle_meshes.resize(get_surface_count());
	}
	if (surface_triangle_meshes[in_surface].is_valid()) {
		return surface_triangle_meshes[in_surface];
	}
	if (surface_get_primitive_type(in_surface) != PRIMITIVE_TRIANGLES) {
		return Ref<TriangleMesh>();
	}

	const int length = _drawn_length(in_surface);
	const Array arrays = surface_get_arrays(in_surface);
	RETURN_VALUE_IF(arrays.is_empty(), Ref<TriangleMesh>());
	Vector<Vector3> points;
	points.resize(length);
	int written = 0;
	if (!_write_face_points(in_surface, PRIMITIVE_TRIANGLES, length, arrays, points.ptrw(), written)) {
		return Ref<TriangleMesh>();
	}

	Ref<TriangleMesh> mesh;
	mesh.instantiate();
	mesh->create(points);
	surface_triangle_meshes.set(in_surface, mesh);
	return mesh;
}

void Mesh::generate_debug_mesh_lines(Vector<Vector3> &out_lines) {
	if (debug_lines.is_empty()) {
		const Ref<TriangleMesh> faces = generate_triangle_mesh();
		if (faces.is_null()) {
			return;
		}
		Vector<int> indices;
		faces->get_indices(&indices);
		const Vector<Vector3> vertices = faces->get_vertices();
		debug_lines.resize(faces->get_triangles().size() * 6);
		Vector3 *lines = debug_lines.ptrw();
		// Each corner starts the edge to the next corner of its triangle.
		for (int i = 0; i < indices.size(); i++) {
			lines[i * 2] = vertices[indices[i]];
			lines[i * 2 + 1] = vertices[indices[i - i % 3 + (i + 1) % 3]];
		}
	}
	out_lines = debug_lines;
}

void Mesh::generate_debug_mesh_indices(Vector<Vector3> &out_points_arg) {
	const Ref<TriangleMesh> faces = generate_triangle_mesh();
	if (faces.is_valid()) {
		out_points_arg = faces->get_vertices();
	}
}

Vector<Vector3> Mesh::_get_faces() const {
	return Variant(get_faces());
}

Vector<Face3> Mesh::get_faces() const {
	const Ref<TriangleMesh> faces = generate_triangle_mesh();
	return faces.is_valid() ? faces->get_faces() : Vector<Face3>();
}

Vector<Face3> Mesh::get_surface_faces(int in_surface) const {
	const Ref<TriangleMesh> faces = generate_surface_triangle_mesh(in_surface);
	return faces.is_valid() ? faces->get_faces() : Vector<Face3>();
}

#ifndef PHYSICS_SPATIAL_DISABLED
Ref<ConvexPolygonShape3D> Mesh::create_convex_shape(bool in_clean, bool in_simplify) const {
	if (in_simplify) {
		Ref<MeshConvexDecompositionSettings> settings;
		settings.instantiate();
		settings->set_max_convex_hulls(1);
		settings->set_max_concavity(1.0);
		const Vector<Ref<Shape3D>> hulls = convex_decompose(settings);
		if (hulls.size() == 1) {
			return hulls[0];
		}
		PRINT_ERROR("Convex shape simplification failed, falling back to simpler process.");
	}

	Vector<Vector3> points;
	for (int i = 0; i < get_surface_count(); i++) {
		const Array arrays = surface_get_arrays(i);
		RETURN_VALUE_IF(arrays.is_empty(), Ref<ConvexPolygonShape3D>());
		points.append_array(arrays[ARRAY_VERTEX]);
	}

	if (in_clean) {
		Geometry3D::MeshData hull;
		if (ConvexHullComputer::convex_hull(points, hull) == OK) {
			points = Vector<Vector3>(hull.vertices);
		} else {
			PRINT_ERROR("Convex shape cleaning failed, falling back to simpler process.");
		}
	}

	Ref<ConvexPolygonShape3D> shape;
	shape.instantiate();
	shape->set_points(points);
	return shape;
}

Ref<ConcavePolygonShape3D> Mesh::create_trimesh_shape() const {
	const Vector<Face3> faces = get_faces();
	if (faces.is_empty()) {
		return Ref<ConcavePolygonShape3D>();
	}

	Vector<Vector3> points;
	points.resize(faces.size() * 3);
	Vector3 *write = points.ptrw();
	for (int i = 0; i < faces.size(); i++) {
		for (int corner = 0; corner < 3; corner++) {
			write[i * 3 + corner] = faces[i].vertex[corner];
		}
	}

	Ref<ConcavePolygonShape3D> shape;
	shape.instantiate();
	shape->set_faces(points);
	return shape;
}
#endif // PHYSICS_SPATIAL_DISABLED

void Mesh::set_lightmap_size_hint(const Size2i &in_size_arg) {
	lightmap_size_hint = in_size_arg;
}

Size2i Mesh::get_lightmap_size_hint() const {
	return lightmap_size_hint;
}

Ref<Resource> Mesh::create_placeholder() const {
	Ref<PlaceholderMesh> placeholder;
	placeholder.instantiate();
	placeholder->set_aabb(get_aabb());
	return placeholder;
}

void Mesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_lightmap_size_hint", "size"), &Mesh::set_lightmap_size_hint);
	ClassRegistry::bind_method(D_METHOD("get_lightmap_size_hint"), &Mesh::get_lightmap_size_hint);
	ClassRegistry::bind_method(D_METHOD("get_aabb"), &Mesh::get_aabb);
	ClassRegistry::bind_method(D_METHOD("get_faces"), &Mesh::_get_faces);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "lightmap_size_hint"), "set_lightmap_size_hint", "get_lightmap_size_hint");

	ClassRegistry::bind_method(D_METHOD("get_surface_count"), &Mesh::get_surface_count);
	ClassRegistry::bind_method(D_METHOD("surface_get_arrays", "surf_idx"), &Mesh::surface_get_arrays);
	ClassRegistry::bind_method(D_METHOD("surface_get_blend_shape_arrays", "surf_idx"), &Mesh::surface_get_blend_shape_arrays);
	ClassRegistry::bind_method(D_METHOD("surface_set_material", "surf_idx", "material"), &Mesh::surface_set_material);
	ClassRegistry::bind_method(D_METHOD("surface_get_material", "surf_idx"), &Mesh::surface_get_material);
	ClassRegistry::bind_method(D_METHOD("create_placeholder"), &Mesh::create_placeholder);

	// Every mesh gets these, not only ArrayMesh.
	ClassRegistry::bind_method(D_METHOD("create_outline", "margin"), &Mesh::create_outline);
	ClassRegistry::bind_method(D_METHOD("generate_triangle_mesh"), &Mesh::generate_triangle_mesh);
#ifndef PHYSICS_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("create_trimesh_shape"), &Mesh::create_trimesh_shape);
	ClassRegistry::bind_method(D_METHOD("create_convex_shape", "clean", "simplify"), &Mesh::create_convex_shape, DEFVAL(true), DEFVAL(false));
#endif

	BIND_ENUM_VALUE(PRIMITIVE_POINTS);
	BIND_ENUM_VALUE(PRIMITIVE_LINES);
	BIND_ENUM_VALUE(PRIMITIVE_LINE_STRIP);
	BIND_ENUM_VALUE(PRIMITIVE_TRIANGLES);
	BIND_ENUM_VALUE(PRIMITIVE_TRIANGLE_STRIP);

	BIND_ENUM_VALUE(ARRAY_VERTEX);
	BIND_ENUM_VALUE(ARRAY_NORMAL);
	BIND_ENUM_VALUE(ARRAY_TANGENT);
	BIND_ENUM_VALUE(ARRAY_COLOR);
	BIND_ENUM_VALUE(ARRAY_TEX_UV);
	BIND_ENUM_VALUE(ARRAY_TEX_UV2);
	BIND_ENUM_VALUE(ARRAY_CUSTOM0);
	BIND_ENUM_VALUE(ARRAY_CUSTOM1);
	BIND_ENUM_VALUE(ARRAY_CUSTOM2);
	BIND_ENUM_VALUE(ARRAY_CUSTOM3);
	BIND_ENUM_VALUE(ARRAY_BONES);
	BIND_ENUM_VALUE(ARRAY_WEIGHTS);
	BIND_ENUM_VALUE(ARRAY_INDEX);
	BIND_ENUM_VALUE(ARRAY_MAX);

	BIND_ENUM_VALUE(ARRAY_CUSTOM_RGBA8_UNORM);
	BIND_ENUM_VALUE(ARRAY_CUSTOM_RGBA8_SNORM);
	BIND_ENUM_VALUE(ARRAY_CUSTOM_RG_HALF);
	BIND_ENUM_VALUE(ARRAY_CUSTOM_RGBA_HALF);
	BIND_ENUM_VALUE(ARRAY_CUSTOM_R_FLOAT);
	BIND_ENUM_VALUE(ARRAY_CUSTOM_RG_FLOAT);
	BIND_ENUM_VALUE(ARRAY_CUSTOM_RGB_FLOAT);
	BIND_ENUM_VALUE(ARRAY_CUSTOM_RGBA_FLOAT);
	BIND_ENUM_VALUE(ARRAY_CUSTOM_MAX);

	BIND_FLAG_VALUE(ARRAY_FORMAT_VERTEX);
	BIND_FLAG_VALUE(ARRAY_FORMAT_NORMAL);
	BIND_FLAG_VALUE(ARRAY_FORMAT_TANGENT);
	BIND_FLAG_VALUE(ARRAY_FORMAT_COLOR);
	BIND_FLAG_VALUE(ARRAY_FORMAT_TEX_UV);
	BIND_FLAG_VALUE(ARRAY_FORMAT_TEX_UV2);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM0);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM1);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM2);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM3);
	BIND_FLAG_VALUE(ARRAY_FORMAT_BONES);
	BIND_FLAG_VALUE(ARRAY_FORMAT_WEIGHTS);
	BIND_FLAG_VALUE(ARRAY_FORMAT_INDEX);

	BIND_FLAG_VALUE(ARRAY_FORMAT_BLEND_SHAPE_MASK);

	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM_BASE);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM_BITS);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM0_SHIFT);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM1_SHIFT);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM2_SHIFT);
	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM3_SHIFT);

	BIND_FLAG_VALUE(ARRAY_FORMAT_CUSTOM_MASK);
	BIND_FLAG_VALUE(ARRAY_COMPRESS_FLAGS_BASE);

	BIND_FLAG_VALUE(ARRAY_FLAG_USE_2D_VERTICES);
	BIND_FLAG_VALUE(ARRAY_FLAG_USE_DYNAMIC_UPDATE);
	BIND_FLAG_VALUE(ARRAY_FLAG_USE_8_BONE_WEIGHTS);
	BIND_FLAG_VALUE(ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY);

	BIND_FLAG_VALUE(ARRAY_FLAG_COMPRESS_ATTRIBUTES);
	BIND_FLAG_VALUE(ARRAY_FLAG_USE_STORAGE_BUFFER);

	BIND_ENUM_VALUE(BLEND_SHAPE_MODE_NORMALIZED);
	BIND_ENUM_VALUE(BLEND_SHAPE_MODE_RELATIVE);

	ORBLIT_VIRTUAL_BIND(_get_surface_count)
	ORBLIT_VIRTUAL_BIND(_surface_get_array_len, "index")
	ORBLIT_VIRTUAL_BIND(_surface_get_array_index_len, "index")
	ORBLIT_VIRTUAL_BIND(_surface_get_arrays, "index")
	ORBLIT_VIRTUAL_BIND(_surface_get_blend_shape_arrays, "index")
	ORBLIT_VIRTUAL_BIND(_surface_get_lods, "index")
	ORBLIT_VIRTUAL_BIND(_surface_get_format, "index")
	ORBLIT_VIRTUAL_BIND(_surface_get_primitive_type, "index")
	ORBLIT_VIRTUAL_BIND(_surface_set_material, "index", "material")
	ORBLIT_VIRTUAL_BIND(_surface_get_material, "index")
	ORBLIT_VIRTUAL_BIND(_get_blend_shape_count)
	ORBLIT_VIRTUAL_BIND(_get_blend_shape_name, "index")
	ORBLIT_VIRTUAL_BIND(_set_blend_shape_name, "index", "name")
	ORBLIT_VIRTUAL_BIND(_get_aabb)
}

void Mesh::clear_cache() const {
	triangle_mesh.unref();
	surface_triangle_meshes.clear();
	debug_lines.clear();
}

#ifndef PHYSICS_SPATIAL_DISABLED
Vector<Ref<Shape3D>> Mesh::convex_decompose(const Ref<MeshConvexDecompositionSettings> &in_settings) const {
	RETURN_VALUE_IF_NULL(convex_decomposition_function, Vector<Ref<Shape3D>>());
	const Ref<TriangleMesh> faces = generate_triangle_mesh();
	RETURN_VALUE_IF(faces.is_null(), Vector<Ref<Shape3D>>());

	const Vector<TriangleMesh::Triangle> &triangles = faces->get_triangles();
	Vector<uint32_t> indices;
	indices.resize(triangles.size() * 3);
	uint32_t *write = indices.ptrw();
	for (int i = 0; i < indices.size(); i++) {
		write[i] = triangles[i / 3].indices[i % 3];
	}

	const Vector<Vector3> &vertices = faces->get_vertices();
	const Vector<Vector<Vector3>> hulls = convex_decomposition_function(reinterpret_cast<const real_t *>(vertices.ptr()), vertices.size(), indices.ptr(), triangles.size(), in_settings, nullptr);

	Vector<Ref<Shape3D>> shapes;
	for (const Vector<Vector3> &hull : hulls) {
		Ref<ConvexPolygonShape3D> shape;
		shape.instantiate();
		shape->set_points(hull);
		shapes.push_back(shape);
	}
	return shapes;
}
#endif // PHYSICS_SPATIAL_DISABLED

int Mesh::get_builtin_bind_pose_count() const {
	return 0;
}

Transform3D Mesh::get_builtin_bind_pose(int in_index) const {
	return Transform3D();
}

Mesh::Mesh() {
}

void PlaceholderMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_aabb", "aabb"), &PlaceholderMesh::set_aabb);
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "aabb", PROPERTY_HINT_NONE, "suffix:m"), "set_aabb", "get_aabb");
}

PlaceholderMesh::PlaceholderMesh() {
	rid = RS::get_singleton()->mesh_create();
}

PlaceholderMesh::~PlaceholderMesh() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(rid);
}
