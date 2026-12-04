/**************************************************************************/
/*  primitive_meshes.cpp                                                  */

#include "primitive_meshes.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/main_loop.h"
#include "scene/resources/spatial/surface_builder.h"
#include "scene/resources/theme.h"
#include "scene/theme/theme_db.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_enums.h"

#define PADDING_REF_SIZE 1024.0

namespace {

// Capsules, boxes and prisms unwrap their uv onto a sheet divided into thirds.
constexpr float ONE_THIRD = 1.0 / 3.0;
constexpr float TWO_THIRDS = 2.0 / 3.0;

// The smallest box that holds every point. The caller passes at least one point.
AABB bounds_of_points(const Vector<Vector3> &in_points) {
	const Vector3 *data = in_points.ptr();
	AABB bounds(data[0], Vector3());
	for (int i = 1; i < in_points.size(); i++) {
		bounds.expand_to(data[i]);
	}
	return bounds;
}

// Points every face the other way. Negating the normals alone would leave the
// triangles wound for the old side, so two vertices of each triangle swap too.
void flip_surface_faces(Array &io_arrays) {
	Vector<Vector3> normals = io_arrays[RenderingSystemEnums::ARRAY_NORMAL];
	Vector<int> indices = io_arrays[RenderingSystemEnums::ARRAY_INDEX];
	if (normals.is_empty() || indices.is_empty()) {
		return;
	}

	Vector3 *normal_data = normals.ptrw();
	for (int i = 0; i < normals.size(); i++) {
		normal_data[i] = -normal_data[i];
	}

	int *index_data = indices.ptrw();
	for (int i = 0; i + 1 < indices.size(); i += 3) {
		SWAP(index_data[i], index_data[i + 1]);
	}

	io_arrays[RenderingSystemEnums::ARRAY_NORMAL] = normals;
	io_arrays[RenderingSystemEnums::ARRAY_INDEX] = indices;
}

// Generators that know their shape write a uv2 of their own. For the rest, the
// uv is scaled so that the right and bottom edges keep room for padding, which
// is all that can be done without knowing the geometry.
void fill_missing_uv2(Array &io_arrays, const Vector2 &in_scale) {
	const Vector<Vector2> uv = io_arrays[RenderingSystemEnums::ARRAY_TEX_UV];
	Vector<Vector2> uv2 = io_arrays[RenderingSystemEnums::ARRAY_TEX_UV2];

	if (uv.size() > 0 && uv2.is_empty()) {
		uv2.resize(uv.size());
		Vector2 *uv2_data = uv2.ptrw();
		for (int i = 0; i < uv.size(); i++) {
			uv2_data[i] = uv[i] * in_scale;
		}
	}
	io_arrays[RenderingSystemEnums::ARRAY_TEX_UV2] = uv2;
}

// The lightmap size hint counts whole texels, so the fraction is dropped.
Size2i to_whole_texels(double in_width, double in_height) {
	return Size2i(static_cast<int>(in_width), static_cast<int>(in_height));
}

} // namespace

void PrimitiveMesh::_update() const {
	Array arrays;
	if (ORBLIT_VIRTUAL_CALL(_create_mesh_array, arrays)) {
		RETURN_IF_MSG(arrays.size() != RenderingSystemEnums::ARRAY_MAX, "_create_mesh_array must return an array of Mesh.ARRAY_MAX elements.");
	} else {
		arrays.resize(RenderingSystemEnums::ARRAY_MAX);
		_create_mesh_array(arrays);
	}

	const Vector<Vector3> points = arrays[RenderingSystemEnums::ARRAY_VERTEX];
	RETURN_IF_MSG(points.is_empty(), "_create_mesh_array must return at least a vertex array.");

	aabb = bounds_of_points(points);
	if (flip_faces) {
		flip_surface_faces(arrays);
	}
	if (add_uv2) {
		fill_missing_uv2(arrays, get_uv2_scale());
	}

	const Vector<int> indices = arrays[RenderingSystemEnums::ARRAY_INDEX];
	array_len = points.size();
	index_array_len = indices.size();

	// The surface is replaced as a whole, so nothing of the old one survives.
	RenderingSystem::get_singleton()->mesh_clear(mesh);
	RenderingSystem::get_singleton()->mesh_add_surface_from_arrays(mesh, (RenderingSystemEnums::PrimitiveType)primitive_type, arrays);
	RenderingSystem::get_singleton()->mesh_surface_set_material(mesh, 0, material.is_null() ? RID() : material->get_rid());

	pending_request = false;

	clear_cache();

	const_cast<PrimitiveMesh *>(this)->emit_changed();
}

void PrimitiveMesh::request_update() {
	if (pending_request) {
		return;
	}
	_update();
}

int PrimitiveMesh::get_surface_count() const {
	if (pending_request) {
		_update();
	}
	return 1;
}

int PrimitiveMesh::surface_get_array_len(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, 1, -1);
	if (pending_request) {
		_update();
	}

	return array_len;
}

int PrimitiveMesh::surface_get_array_index_len(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, 1, -1);
	if (pending_request) {
		_update();
	}

	return index_array_len;
}

Array PrimitiveMesh::surface_get_arrays(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, 1, Array());
	if (pending_request) {
		_update();
	}

	return RenderingSystem::get_singleton()->mesh_surface_get_arrays(mesh, 0);
}

Dictionary PrimitiveMesh::surface_get_lods(int in_surface) const {
	return Dictionary(); //not really supported
}

TypedArray<Array> PrimitiveMesh::surface_get_blend_shape_arrays(int in_surface) const {
	return TypedArray<Array>(); //not really supported
}

BitField<Mesh::ArrayFormat> PrimitiveMesh::surface_get_format(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, 1, 0);

	uint64_t mesh_format = RenderingSystemEnums::ARRAY_FORMAT_VERTEX | RenderingSystemEnums::ARRAY_FORMAT_NORMAL | RenderingSystemEnums::ARRAY_FORMAT_TANGENT | RenderingSystemEnums::ARRAY_FORMAT_TEX_UV | RenderingSystemEnums::ARRAY_FORMAT_INDEX;
	if (add_uv2) {
		mesh_format |= RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2;
	}

	return mesh_format;
}

Mesh::PrimitiveType PrimitiveMesh::surface_get_primitive_type(int in_idx_arg) const {
	return primitive_type;
}

void PrimitiveMesh::surface_set_material(int in_idx_arg, const Ref<Material> &in_material) {
	RETURN_IF_BAD_INDEX(in_idx_arg, 1);

	set_material(in_material);
}

Ref<Material> PrimitiveMesh::surface_get_material(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, 1, nullptr);

	return material;
}

int PrimitiveMesh::get_blend_shape_count() const {
	return 0;
}

StringName PrimitiveMesh::get_blend_shape_name(int in_index) const {
	return StringName();
}

void PrimitiveMesh::set_blend_shape_name(int in_index, const StringName &in_name_arg) {
}

AABB PrimitiveMesh::get_aabb() const {
	if (pending_request) {
		_update();
	}

	return aabb;
}

RID PrimitiveMesh::get_rid() const {
	if (pending_request) {
		_update();
	}
	return mesh;
}

void PrimitiveMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &PrimitiveMesh::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &PrimitiveMesh::get_material);

	ClassRegistry::bind_method(D_METHOD("get_mesh_arrays"), &PrimitiveMesh::get_mesh_arrays);

	ClassRegistry::bind_method(D_METHOD("set_custom_aabb", "aabb"), &PrimitiveMesh::set_custom_aabb);
	ClassRegistry::bind_method(D_METHOD("get_custom_aabb"), &PrimitiveMesh::get_custom_aabb);

	ClassRegistry::bind_method(D_METHOD("set_flip_faces", "flip_faces"), &PrimitiveMesh::set_flip_faces);
	ClassRegistry::bind_method(D_METHOD("get_flip_faces"), &PrimitiveMesh::get_flip_faces);

	ClassRegistry::bind_method(D_METHOD("set_add_uv2", "add_uv2"), &PrimitiveMesh::set_add_uv2);
	ClassRegistry::bind_method(D_METHOD("get_add_uv2"), &PrimitiveMesh::get_add_uv2);

	ClassRegistry::bind_method(D_METHOD("set_uv2_padding", "uv2_padding"), &PrimitiveMesh::set_uv2_padding);
	ClassRegistry::bind_method(D_METHOD("get_uv2_padding"), &PrimitiveMesh::get_uv2_padding);

	ClassRegistry::bind_method(D_METHOD("request_update"), &PrimitiveMesh::request_update);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "custom_aabb", PROPERTY_HINT_NONE, "suffix:m"), "set_custom_aabb", "get_custom_aabb");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_faces"), "set_flip_faces", "get_flip_faces");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "add_uv2"), "set_add_uv2", "get_add_uv2");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "uv2_padding", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_uv2_padding", "get_uv2_padding");

	ORBLIT_VIRTUAL_BIND(_create_mesh_array);
}

void PrimitiveMesh::set_material(const Ref<Material> &in_material) {
	if (in_material == material) {
		return;
	}
	material = in_material;
	if (!pending_request) {
		// just apply it, else it'll happen when _update is called.
		RenderingSystem::get_singleton()->mesh_surface_set_material(mesh, 0, material.is_null() ? RID() : material->get_rid());
		notify_property_list_changed();
		emit_changed();
	}
}

Ref<Material> PrimitiveMesh::get_material() const {
	return material;
}

Array PrimitiveMesh::get_mesh_arrays() const {
	return surface_get_arrays(0);
}

void PrimitiveMesh::set_custom_aabb(const AABB &in_custom) {
	if (in_custom.is_equal_approx(custom_aabb)) {
		return;
	}
	custom_aabb = in_custom;
	RS::get_singleton()->mesh_set_custom_aabb(mesh, custom_aabb);
	emit_changed();
}

AABB PrimitiveMesh::get_custom_aabb() const {
	return custom_aabb;
}

void PrimitiveMesh::set_flip_faces(bool in_enable) {
	if (in_enable == flip_faces) {
		return;
	}
	flip_faces = in_enable;
	request_update();
}

bool PrimitiveMesh::get_flip_faces() const {
	return flip_faces;
}

void PrimitiveMesh::set_add_uv2(bool in_enable) {
	if (in_enable == add_uv2) {
		return;
	}
	add_uv2 = in_enable;
	_update_lightmap_size();
	request_update();
}

void PrimitiveMesh::set_uv2_padding(float in_padding_arg) {
	if (Math::is_equal_approx(in_padding_arg, uv2_padding)) {
		return;
	}
	uv2_padding = in_padding_arg;
	_update_lightmap_size();
	request_update();
}

Vector2 PrimitiveMesh::get_uv2_scale(Vector2 in_margin_scale) const {
	Vector2 uv2_scale;
	Vector2 lightmap_size = get_lightmap_size_hint();

	// Calculate it as a margin, if no lightmap size hint is given we assume "PADDING_REF_SIZE" as our texture size.
	uv2_scale.x = in_margin_scale.x * uv2_padding / (lightmap_size.x == 0.0 ? PADDING_REF_SIZE : lightmap_size.x);
	uv2_scale.y = in_margin_scale.y * uv2_padding / (lightmap_size.y == 0.0 ? PADDING_REF_SIZE : lightmap_size.y);

	// Inverse it to turn our margin into a scale
	uv2_scale = Vector2(1.0, 1.0) - uv2_scale;

	return uv2_scale;
}

float PrimitiveMesh::get_lightmap_texel_size() const {
	return texel_size;
}

void PrimitiveMesh::_on_settings_changed() {
	float new_texel_size = float(GET_PROJECT_SETTING("rendering/lightmapping/primitive_meshes/texel_size"));
	if (new_texel_size <= 0.0) {
		new_texel_size = 0.2;
	}
	if (texel_size == new_texel_size) {
		return;
	}

	texel_size = new_texel_size;
	_update_lightmap_size();
	request_update();
}

PrimitiveMesh::PrimitiveMesh() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	mesh = RenderingSystem::get_singleton()->mesh_create();

	RETURN_IF_NULL(ProjectSettings::get_singleton());
	texel_size = float(GET_PROJECT_SETTING_CACHED(float, "rendering/lightmapping/primitive_meshes/texel_size"));
	if (texel_size <= 0.0) {
		texel_size = 0.2;
	}
	ProjectSettings *project_settings = ProjectSettings::get_singleton();
	project_settings->connect("settings_changed", member_callable(this, &PrimitiveMesh::_on_settings_changed));
}

PrimitiveMesh::~PrimitiveMesh() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(mesh);

	RETURN_IF_NULL(ProjectSettings::get_singleton());
	ProjectSettings *project_settings = ProjectSettings::get_singleton();
	project_settings->disconnect("settings_changed", member_callable(this, &PrimitiveMesh::_on_settings_changed));
}

void CapsuleMesh::_update_lightmap_size() {
	if (!get_add_uv2()) {
		return;
	}
	const float padding = get_uv2_padding();
	const float quarter_arc = radius * Math::PI * 0.5; // The length of the 90 degree bend of one dome.
	const float sheet_height = quarter_arc * 2 + (height - 2.0 * radius);
	set_lightmap_size_hint(to_whole_texels(MAX(1.0, 4.0 * quarter_arc / texel_size) + padding, MAX(1.0, sheet_height / texel_size) + padding));
}

void CapsuleMesh::_create_mesh_array(Array &in_arr) const {
	bool _add_uv2 = get_add_uv2();
	float _uv2_padding = get_uv2_padding() * texel_size;

	create_mesh_array(in_arr, radius, height, radial_segments, rings, _add_uv2, _uv2_padding);
}

namespace {

// A capsule is a dome, a barrel and a dome stacked from top to bottom. The uv
// sheet gives each section a third of its height. The uv2 sheet sizes them by
// their real length instead.
struct CapsuleLayout {
	float radius;
	float height;
	int rings;
	int radial_segments;
	float sheet_h; // Share of the uv2 width the unwrapped circle covers.
	float dome_v; // Share of the uv2 height of one dome.
	float barrel_v; // Share of the uv2 height of the barrel.

	CapsuleLayout(float in_radius, float in_height, int in_rings, int in_radial_segments, float in_uv2_padding) :
			radius(in_radius),
			height(in_height),
			rings(in_rings),
			radial_segments(in_radial_segments) {
		const float circle_width = 2.0 * radius * Math::PI;
		sheet_h = circle_width / (circle_width + in_uv2_padding);
		const float dome_length = radius * Math::PI * 0.5; // A quarter of the circle.
		const float total_length = dome_length * 2 + (height - 2.0 * radius) + in_uv2_padding;
		dome_v = dome_length / total_length;
		barrel_v = (height - 2.0 * radius) / total_length;
	}
};

// The capsule winds the other way round to the circle table. The closing point
// keeps the table's exact zero so it still lands on the seam.
LocalVector<CirclePoint> make_capsule_circle(int in_segments) {
	LocalVector<CirclePoint> circle = make_unit_circle(in_segments);
	for (int i = 0; i < in_segments; i++) {
		circle[i].x = -circle[i].x;
	}
	return circle;
}

void add_capsule_top_dome(SurfaceBuilder &out_surface, const LocalVector<CirclePoint> &in_circle, const CapsuleLayout &in_layout) {
	int upper_row = 0;
	for (int j = 0; j <= in_layout.rings + 1; j++) {
		const int lower_row = out_surface.vertex_count();
		float v = j;
		v /= (in_layout.rings + 1);

		// The last ring is the equator. Its sine and cosine are set by hand to stay exact.
		const bool is_equator = j == in_layout.rings + 1;
		const float w = is_equator ? 1.0f : static_cast<float>(Math::sin(0.5 * Math::PI * v));
		const float y = is_equator ? 0.0f : static_cast<float>(Math::cos(0.5 * Math::PI * v));

		for (const CirclePoint &point : in_circle) {
			const Vector3 unit_position(point.x * w, y, -point.z * w);
			out_surface.add_vertex(unit_position * in_layout.radius + Vector3(0.0, 0.5 * in_layout.height - in_layout.radius, 0.0), unit_position, Vector3(-point.z, 0.0, -point.x), Vector2(point.fraction, v * ONE_THIRD));
			if (out_surface.has_uv2()) {
				out_surface.add_uv2(Vector2(point.fraction * in_layout.sheet_h, v * in_layout.dome_v));
			}
		}

		if (j > 0) {
			out_surface.add_row_strip(upper_row, lower_row, in_layout.radial_segments);
		}
		upper_row = lower_row;
	}
}

void add_capsule_barrel(SurfaceBuilder &out_surface, const LocalVector<CirclePoint> &in_circle, const CapsuleLayout &in_layout) {
	int upper_row = 0;
	for (int j = 0; j <= in_layout.rings + 1; j++) {
		const int lower_row = out_surface.vertex_count();
		float v = j;
		v /= (in_layout.rings + 1);

		float y = (in_layout.height - 2.0 * in_layout.radius) * v;
		y = (0.5 * in_layout.height - in_layout.radius) - y;

		for (const CirclePoint &point : in_circle) {
			out_surface.add_vertex(Vector3(point.x * in_layout.radius, y, -point.z * in_layout.radius), Vector3(point.x, 0.0, -point.z), Vector3(-point.z, 0.0, -point.x), Vector2(point.fraction, ONE_THIRD + (v * ONE_THIRD)));
			if (out_surface.has_uv2()) {
				out_surface.add_uv2(Vector2(point.fraction * in_layout.sheet_h, in_layout.dome_v + (v * in_layout.barrel_v)));
			}
		}

		if (j > 0) {
			out_surface.add_row_strip(upper_row, lower_row, in_layout.radial_segments);
		}
		upper_row = lower_row;
	}
}

void add_capsule_bottom_dome(SurfaceBuilder &out_surface, const LocalVector<CirclePoint> &in_circle, const CapsuleLayout &in_layout) {
	int upper_row = 0;
	for (int j = 0; j <= in_layout.rings + 1; j++) {
		const int lower_row = out_surface.vertex_count();
		float v = j;
		v /= (in_layout.rings + 1);

		// The last ring is the south pole. Its sine and cosine are set by hand to stay exact.
		const bool is_pole = j == in_layout.rings + 1;
		const float w = is_pole ? 0.0f : static_cast<float>(Math::cos(0.5 * Math::PI * v));
		const float y = is_pole ? -1.0f : static_cast<float>(-Math::sin(0.5 * Math::PI * v));

		for (const CirclePoint &point : in_circle) {
			const Vector3 unit_position(point.x * w, y, -point.z * w);
			out_surface.add_vertex(unit_position * in_layout.radius + Vector3(0.0, -0.5 * in_layout.height + in_layout.radius, 0.0), unit_position, Vector3(-point.z, 0.0, -point.x), Vector2(point.fraction, TWO_THIRDS + v * ONE_THIRD));
			if (out_surface.has_uv2()) {
				out_surface.add_uv2(Vector2(point.fraction * in_layout.sheet_h, in_layout.dome_v + in_layout.barrel_v + v * in_layout.dome_v));
			}
		}

		if (j > 0) {
			out_surface.add_row_strip(upper_row, lower_row, in_layout.radial_segments);
		}
		upper_row = lower_row;
	}
}

} // namespace

void CapsuleMesh::create_mesh_array(Array &in_arr, const float radius, const float height, const int radial_segments, const int rings, bool in_add_uv2, const float in_uv2_padding) {
	const CapsuleLayout layout(radius, height, rings, radial_segments, in_uv2_padding);
	SurfaceBuilder surface((rings + 2) * (radial_segments + 1) * 3, (rings + 1) * radial_segments * 6 * 3, in_add_uv2 ? SurfaceExtras::UV2 : SurfaceExtras::NONE);
	const LocalVector<CirclePoint> circle = make_capsule_circle(radial_segments);

	add_capsule_top_dome(surface, circle, layout);
	add_capsule_barrel(surface, circle, layout);
	add_capsule_bottom_dome(surface, circle, layout);

	surface.write_arrays(in_arr);
}

void CapsuleMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &CapsuleMesh::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &CapsuleMesh::get_radius);
	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &CapsuleMesh::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &CapsuleMesh::get_height);

	ClassRegistry::bind_method(D_METHOD("set_radial_segments", "segments"), &CapsuleMesh::set_radial_segments);
	ClassRegistry::bind_method(D_METHOD("get_radial_segments"), &CapsuleMesh::get_radial_segments);
	ClassRegistry::bind_method(D_METHOD("set_rings", "rings"), &CapsuleMesh::set_rings);
	ClassRegistry::bind_method(D_METHOD("get_rings"), &CapsuleMesh::get_rings);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.001,100.0,0.001,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0.001,100.0,0.001,or_greater,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "radial_segments", PROPERTY_HINT_RANGE, "1,100,1,or_greater"), "set_radial_segments", "get_radial_segments");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rings", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_rings", "get_rings");

	ADD_LINKED_PROPERTY("radius", "height");
	ADD_LINKED_PROPERTY("height", "radius");
}

void CapsuleMesh::set_radius(const float in_radius) {
	if (Math::is_equal_approx(radius, in_radius)) {
		return;
	}

	radius = in_radius;
	if (radius > height * 0.5) {
		height = radius * 2.0;
	}
	_update_lightmap_size();
	request_update();
}

float CapsuleMesh::get_radius() const {
	return radius;
}

void CapsuleMesh::set_height(const float in_height_arg) {
	if (Math::is_equal_approx(height, in_height_arg)) {
		return;
	}

	height = in_height_arg;
	if (radius > height * 0.5) {
		radius = height * 0.5;
	}
	_update_lightmap_size();
	request_update();
}

float CapsuleMesh::get_height() const {
	return height;
}

void CapsuleMesh::set_radial_segments(const int in_segments) {
	if (radial_segments == in_segments) {
		return;
	}

	radial_segments = in_segments > 4 ? in_segments : 4;
	request_update();
}

int CapsuleMesh::get_radial_segments() const {
	return radial_segments;
}

void CapsuleMesh::set_rings(const int in_rings) {
	if (rings == in_rings) {
		return;
	}

	RETURN_IF(in_rings < 0);
	rings = in_rings;
	request_update();
}

int CapsuleMesh::get_rings() const {
	return rings;
}

void BoxMesh::_update_lightmap_size() {
	if (!get_add_uv2()) {
		return;
	}
	const float padding = get_uv2_padding();
	const float sheet_width = (size.x + size.z) / texel_size;
	const float sheet_height = (size.y + size.y + MAX(size.x, size.z)) / texel_size;
	set_lightmap_size_hint(to_whole_texels(MAX(1.0, sheet_width) + 2.0 * padding, MAX(1.0, sheet_height) + 3.0 * padding));
}

void BoxMesh::_create_mesh_array(Array &in_arr) const {
	// Note about padding, with our box each face of the box faces a different direction so we want a seam
	// around every face. We thus add our padding to the right and bottom of each face.
	// With 3 faces along the width and 2 along the height of the texture we need to adjust our scale
	// accordingly.
	bool _add_uv2 = get_add_uv2();
	float _uv2_padding = get_uv2_padding() * texel_size;

	BoxMesh::create_mesh_array(in_arr, size, subdivide_w, subdivide_h, subdivide_d, _add_uv2, _uv2_padding);
}

namespace {

// How many cuts a box or prism has along each axis. Zero cuts leave one cell per face.
struct SubdivisionCounts {
	int width;
	int height;
	int depth;
};

// One direction across a face. It starts at a corner and is cut into
// divisions + 1 equal cells.
struct GridAxis {
	float start;
	float length;
	int divisions;

	// Takes real_t values, which are doubles in a double precision build.
	GridAxis(float in_start, float in_length, int in_divisions) :
			start(in_start),
			length(in_length),
			divisions(in_divisions) {}
};

// Where a grid cell sits on the face and on the two uv sheets. The uv2 values run
// from 0 to 1 over the face, the uv values over the share of the sheet it owns.
struct GridCell {
	int row;
	float row_position;
	float column_position;
	float u;
	float v;
	float u2;
	float v2;
};

// Visits the cells of a grid row by row, left to right. After every row but the
// first it calls in_join_rows(upper_row, lower_row), where each argument is the
// index of the first vertex of that row.
template <typename AddCell, typename JoinRows>
void walk_grid(SurfaceBuilder &out_surface, const GridAxis &in_rows, const GridAxis &in_columns, AddCell in_add_cell, JoinRows in_join_rows) {
	float row_position = in_rows.start;
	int upper_row = 0;
	for (int j = 0; j <= in_rows.divisions + 1; j++) {
		const int lower_row = out_surface.vertex_count();
		float v = j;
		float v2 = v / (in_rows.divisions + 1.0);
		v /= (2.0 * (in_rows.divisions + 1.0));

		float column_position = in_columns.start;
		for (int i = 0; i <= in_columns.divisions + 1; i++) {
			float u = i;
			float u2 = u / (in_columns.divisions + 1.0);
			u /= (3.0 * (in_columns.divisions + 1.0));

			in_add_cell(GridCell{ j, row_position, column_position, u, v, u2, v2 });
			column_position += in_columns.length / (in_columns.divisions + 1.0);
		}

		if (j > 0) {
			in_join_rows(upper_row, lower_row);
		}
		row_position += in_rows.length / (in_rows.divisions + 1.0);
		upper_row = lower_row;
	}
}

// Two opposite faces of a box share one grid, because they differ only in
// position and direction. The callback adds both vertices of a cell. The rows are
// joined into two strips, one per face.
template <typename AddFaces>
void add_face_pair_grid(SurfaceBuilder &out_surface, const GridAxis &in_rows, const GridAxis &in_columns, AddFaces in_add_faces) {
	walk_grid(out_surface, in_rows, in_columns, in_add_faces, [&](int in_upper_row, int in_lower_row) {
		out_surface.add_paired_row_strip(in_upper_row, in_lower_row, in_columns.divisions + 1);
	});
}

// A single face. The callback adds one vertex per cell.
template <typename AddVertex>
void add_face_grid(SurfaceBuilder &out_surface, const GridAxis &in_rows, const GridAxis &in_columns, AddVertex in_add_vertex) {
	walk_grid(out_surface, in_rows, in_columns, in_add_vertex, [&](int in_upper_row, int in_lower_row) {
		out_surface.add_row_strip(in_upper_row, in_lower_row, in_columns.divisions + 1);
	});
}

// The six faces are unwrapped onto a sheet three faces wide and two high. The
// uv2 sheet is narrower, so it has its own sizes for the same faces.
struct BoxLayout {
	Vector3 size;
	Vector3 start_pos;
	SubdivisionCounts cuts;
	float width_h;
	float depth_h;
	float second_column_h; // Where the second column of faces starts on the uv2 sheet.
	float width_v;
	float height_v;
	float depth_v;
	float second_row_v;
	float third_row_v;

	BoxLayout(const Vector3 &in_size, const SubdivisionCounts &in_cuts, float in_uv2_padding) :
			size(in_size),
			start_pos(in_size * -0.5),
			cuts(in_cuts) {
		// The faces fit best when the height is the longest side.
		const float total_h = (size.x + size.z + (2.0 * in_uv2_padding));
		const float padding_h = in_uv2_padding / total_h;
		width_h = size.x / total_h;
		depth_h = size.z / total_h;
		second_column_h = width_h + padding_h;

		const float total_v = (size.y + size.y + MAX(size.x, size.z) + (3.0 * in_uv2_padding));
		const float padding_v = in_uv2_padding / total_v;
		width_v = size.x / total_v;
		height_v = size.y / total_v;
		depth_v = size.z / total_v;
		second_row_v = height_v + padding_v;
		third_row_v = (height_v + padding_v) * 2.0;
	}
};

void add_box_front_and_back(SurfaceBuilder &out_surface, const BoxLayout &in_layout) {
	const GridAxis rows(in_layout.start_pos.y, in_layout.size.y, in_layout.cuts.height);
	const GridAxis columns(in_layout.start_pos.x, in_layout.size.x, in_layout.cuts.width);
	add_face_pair_grid(out_surface, rows, columns, [&](const GridCell &in_cell) {
		// The uv2 row fraction counts width cells, not height cells. A box with
		// different subdivisions in the two directions keeps the lightmap layout it has always had.
		const float v2 = static_cast<float>(in_cell.row) / (in_layout.cuts.width + 1.0);

		out_surface.add_vertex(Vector3(in_cell.column_position, -in_cell.row_position, -in_layout.start_pos.z), Vector3(0.0, 0.0, 1.0), Vector3(1.0, 0.0, 0.0), Vector2(in_cell.u, in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_cell.u2 * in_layout.width_h, v2 * in_layout.height_v));
		}
		out_surface.add_vertex(Vector3(-in_cell.column_position, -in_cell.row_position, in_layout.start_pos.z), Vector3(0.0, 0.0, -1.0), Vector3(-1.0, 0.0, 0.0), Vector2(TWO_THIRDS + in_cell.u, in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_cell.u2 * in_layout.width_h, in_layout.second_row_v + (v2 * in_layout.height_v)));
		}
	});
}

void add_box_right_and_left(SurfaceBuilder &out_surface, const BoxLayout &in_layout) {
	const GridAxis rows(in_layout.start_pos.y, in_layout.size.y, in_layout.cuts.height);
	const GridAxis columns(in_layout.start_pos.z, in_layout.size.z, in_layout.cuts.depth);
	add_face_pair_grid(out_surface, rows, columns, [&](const GridCell &in_cell) {
		out_surface.add_vertex(Vector3(-in_layout.start_pos.x, -in_cell.row_position, -in_cell.column_position), Vector3(1.0, 0.0, 0.0), Vector3(0.0, 0.0, -1.0), Vector2(ONE_THIRD + in_cell.u, in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_layout.second_column_h + (in_cell.u2 * in_layout.depth_h), in_cell.v2 * in_layout.height_v));
		}
		out_surface.add_vertex(Vector3(in_layout.start_pos.x, -in_cell.row_position, in_cell.column_position), Vector3(-1.0, 0.0, 0.0), Vector3(0.0, 0.0, 1.0), Vector2(in_cell.u, 0.5 + in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_layout.second_column_h + (in_cell.u2 * in_layout.depth_h), in_layout.second_row_v + (in_cell.v2 * in_layout.height_v)));
		}
	});
}

void add_box_top_and_bottom(SurfaceBuilder &out_surface, const BoxLayout &in_layout) {
	const GridAxis rows(in_layout.start_pos.z, in_layout.size.z, in_layout.cuts.depth);
	const GridAxis columns(in_layout.start_pos.x, in_layout.size.x, in_layout.cuts.width);
	add_face_pair_grid(out_surface, rows, columns, [&](const GridCell &in_cell) {
		out_surface.add_vertex(Vector3(-in_cell.column_position, -in_layout.start_pos.y, -in_cell.row_position), Vector3(0.0, 1.0, 0.0), Vector3(-1.0, 0.0, 0.0), Vector2(ONE_THIRD + in_cell.u, 0.5 + in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_cell.u2 * in_layout.width_h, in_layout.third_row_v + (in_cell.v2 * in_layout.depth_v)));
		}
		out_surface.add_vertex(Vector3(in_cell.column_position, in_layout.start_pos.y, -in_cell.row_position), Vector3(0.0, -1.0, 0.0), Vector3(1.0, 0.0, 0.0), Vector2(TWO_THIRDS + in_cell.u, 0.5 + in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_layout.second_column_h + (in_cell.u2 * in_layout.depth_h), in_layout.third_row_v + (in_cell.v2 * in_layout.width_v)));
		}
	});
}

} // namespace

void BoxMesh::create_mesh_array(Array &in_arr, Vector3 size, int subdivide_w, int subdivide_h, int subdivide_d, bool in_add_uv2, const float in_uv2_padding) {
	const BoxLayout layout(size, { subdivide_w, subdivide_h, subdivide_d }, in_uv2_padding);
	SurfaceBuilder surface((subdivide_h + 2) * (subdivide_w + 2) * 6, (subdivide_h + 1) * (subdivide_w + 1) * 6 * 6, in_add_uv2 ? SurfaceExtras::UV2 : SurfaceExtras::NONE);

	add_box_front_and_back(surface, layout);
	add_box_right_and_left(surface, layout);
	add_box_top_and_bottom(surface, layout);

	surface.write_arrays(in_arr);
}

void BoxMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &BoxMesh::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &BoxMesh::get_size);

	ClassRegistry::bind_method(D_METHOD("set_subdivide_width", "subdivide"), &BoxMesh::set_subdivide_width);
	ClassRegistry::bind_method(D_METHOD("get_subdivide_width"), &BoxMesh::get_subdivide_width);
	ClassRegistry::bind_method(D_METHOD("set_subdivide_height", "divisions"), &BoxMesh::set_subdivide_height);
	ClassRegistry::bind_method(D_METHOD("get_subdivide_height"), &BoxMesh::get_subdivide_height);
	ClassRegistry::bind_method(D_METHOD("set_subdivide_depth", "divisions"), &BoxMesh::set_subdivide_depth);
	ClassRegistry::bind_method(D_METHOD("get_subdivide_depth"), &BoxMesh::get_subdivide_depth);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivide_width", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_subdivide_width", "get_subdivide_width");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivide_height", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_subdivide_height", "get_subdivide_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivide_depth", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_subdivide_depth", "get_subdivide_depth");
}

void BoxMesh::set_size(const Vector3 &in_size_arg) {
	if (in_size_arg.is_equal_approx(size)) {
		return;
	}

	size = in_size_arg;
	_update_lightmap_size();
	request_update();
}

Vector3 BoxMesh::get_size() const {
	return size;
}

void BoxMesh::set_subdivide_width(const int in_divisions) {
	if (in_divisions == subdivide_w) {
		return;
	}

	subdivide_w = in_divisions > 0 ? in_divisions : 0;
	request_update();
}

int BoxMesh::get_subdivide_width() const {
	return subdivide_w;
}

void BoxMesh::set_subdivide_height(const int in_divisions) {
	if (in_divisions == subdivide_h) {
		return;
	}

	subdivide_h = in_divisions > 0 ? in_divisions : 0;
	request_update();
}

int BoxMesh::get_subdivide_height() const {
	return subdivide_h;
}

void BoxMesh::set_subdivide_depth(const int in_divisions) {
	if (in_divisions == subdivide_d) {
		return;
	}

	subdivide_d = in_divisions > 0 ? in_divisions : 0;
	request_update();
}

int BoxMesh::get_subdivide_depth() const {
	return subdivide_d;
}

void CylinderMesh::_update_lightmap_size() {
	if (!get_add_uv2()) {
		return;
	}
	const float padding = get_uv2_padding();
	const float top_circumference = top_radius * Math::PI * 2.0;
	const float bottom_circumference = bottom_radius * Math::PI * 2.0;

	float sheet_width = MAX(top_circumference, bottom_circumference) / texel_size + padding;
	// The caps sit side by side, so padding larger than their diameter can make them the wider part.
	sheet_width = MAX(sheet_width, (((top_radius + bottom_radius) / texel_size) + padding) * 2.0);

	const float sheet_height = ((height + (MAX(top_radius, bottom_radius) * 2.0)) / texel_size) + (2.0 * padding);
	set_lightmap_size_hint(to_whole_texels(MAX(1.0, sheet_width), MAX(1.0, sheet_height)));
}

void CylinderMesh::_create_mesh_array(Array &in_arr) const {
	bool _add_uv2 = get_add_uv2();
	float _uv2_padding = get_uv2_padding() * texel_size;

	create_mesh_array(in_arr, top_radius, bottom_radius, height, radial_segments, rings, cap_top, cap_bottom, _add_uv2, _uv2_padding);
}

namespace {

// The shape of a cylinder plus the uv2 sheet it is unwrapped onto. The sheet holds
// the side as one strip with the top disc and the bottom disc below it. Sizes on
// the sheet are fractions of its width (_h) and height (_v).
struct CylinderLayout {
	float top_radius;
	float bottom_radius;
	float height;
	int rings;
	int radial_segments;

	// The side strip is as wide as the circle it wraps around, so it is a trapezoid.
	float top_circle_h;
	float bottom_circle_h;
	float side_center_h;
	float side_height_v;

	// Each disc is drawn with its own radius as half its width and height.
	float top_disc_h;
	float top_disc_v;
	float bottom_disc_h;
	float bottom_disc_v;
	float bottom_disc_center_h;
	float disc_center_v;

	CylinderLayout(float in_top_radius, float in_bottom_radius, float in_height, int in_rings, int in_radial_segments, float in_uv2_padding) :
			top_radius(in_top_radius),
			bottom_radius(in_bottom_radius),
			height(in_height),
			rings(in_rings),
			radial_segments(in_radial_segments) {
		const float top_circumference = top_radius * Math::PI * 2.0;
		const float bottom_circumference = bottom_radius * Math::PI * 2.0;
		const float vertical_length = height + MAX(2.0 * top_radius, 2.0 * bottom_radius) + (2.0 * in_uv2_padding);
		side_height_v = height / vertical_length;
		const float padding_v = in_uv2_padding / vertical_length;

		const float horizontal_length = MAX(MAX(2.0 * (top_radius + bottom_radius + in_uv2_padding), top_circumference + in_uv2_padding), bottom_circumference + in_uv2_padding);
		side_center_h = 0.5 * (horizontal_length - in_uv2_padding) / horizontal_length;
		top_circle_h = top_circumference / horizontal_length;
		bottom_circle_h = bottom_circumference / horizontal_length;
		const float padding_h = in_uv2_padding / horizontal_length;

		top_disc_h = top_radius / horizontal_length;
		top_disc_v = top_radius / vertical_length;
		bottom_disc_h = bottom_radius / horizontal_length;
		bottom_disc_v = bottom_radius / vertical_length;
		bottom_disc_center_h = top_disc_h + top_disc_h + padding_h + bottom_disc_h;
		disc_center_v = side_height_v + padding_v + MAX(top_disc_v, bottom_disc_v);
	}
};

void add_cylinder_side(SurfaceBuilder &out_surface, const LocalVector<CirclePoint> &in_circle, const CylinderLayout &in_layout) {
	// A flat cylinder has no slope to divide by. Its side normals stay horizontal.
	const real_t side_normal_y = Math::is_zero_approx(in_layout.height) ? 0 : (in_layout.bottom_radius - in_layout.top_radius) / in_layout.height;

	int upper_row = 0;
	for (int j = 0; j <= in_layout.rings + 1; j++) {
		const int lower_row = out_surface.vertex_count();
		float v = j;
		v /= (in_layout.rings + 1);

		const float radius = in_layout.top_radius + ((in_layout.bottom_radius - in_layout.top_radius) * v);
		const float radius_h = in_layout.top_circle_h + ((in_layout.bottom_circle_h - in_layout.top_circle_h) * v);
		float y = in_layout.height * v;
		y = (in_layout.height * 0.5) - y;

		for (const CirclePoint &point : in_circle) {
			out_surface.add_vertex(Vector3(point.x * radius, y, point.z * radius), Vector3(point.x, side_normal_y, point.z).normalized(), Vector3(point.z, 0.0, -point.x), Vector2(point.fraction, v * 0.5));
			if (out_surface.has_uv2()) {
				out_surface.add_uv2(Vector2(in_layout.side_center_h + (point.fraction - 0.5) * radius_h, v * in_layout.side_height_v));
			}
		}

		if (j > 0) {
			out_surface.add_row_strip(upper_row, lower_row, in_layout.radial_segments);
		}
		upper_row = lower_row;
	}
}

// The cap is a fan of triangles around a center vertex. The rim vertices are not
// shared with the side because the cap has its own normal and uvs.
void add_cylinder_top_cap(SurfaceBuilder &out_surface, const LocalVector<CirclePoint> &in_circle, const CylinderLayout &in_layout) {
	const float y = in_layout.height * 0.5;
	const Vector3 normal(0.0, 1.0, 0.0);
	const Vector3 tangent(1.0, 0.0, 0.0);

	const int center = out_surface.vertex_count();
	out_surface.add_vertex(Vector3(0.0, y, 0.0), normal, tangent, Vector2(0.25, 0.75));
	if (out_surface.has_uv2()) {
		out_surface.add_uv2(Vector2(in_layout.top_disc_h, in_layout.disc_center_v));
	}

	for (const CirclePoint &point : in_circle) {
		const int rim = out_surface.vertex_count();
		const float u = ((point.x + 1.0) * 0.25);
		const float v = 0.5 + ((point.z + 1.0) * 0.25);
		out_surface.add_vertex(Vector3(point.x * in_layout.top_radius, y, point.z * in_layout.top_radius), normal, tangent, Vector2(u, v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_layout.top_disc_h + (point.x * in_layout.top_disc_h), in_layout.disc_center_v + (point.z * in_layout.top_disc_v)));
		}
		// The first rim vertex has no neighbor yet to form a triangle with.
		if (rim > center + 1) {
			out_surface.add_triangle(center, rim, rim - 1);
		}
	}
}

// Mirrors the top cap. Its triangles wind the other way so that it faces down.
void add_cylinder_bottom_cap(SurfaceBuilder &out_surface, const LocalVector<CirclePoint> &in_circle, const CylinderLayout &in_layout) {
	const float y = in_layout.height * -0.5;
	const Vector3 normal(0.0, -1.0, 0.0);
	const Vector3 tangent(1.0, 0.0, 0.0);

	const int center = out_surface.vertex_count();
	out_surface.add_vertex(Vector3(0.0, y, 0.0), normal, tangent, Vector2(0.75, 0.75));
	if (out_surface.has_uv2()) {
		out_surface.add_uv2(Vector2(in_layout.bottom_disc_center_h, in_layout.disc_center_v));
	}

	for (const CirclePoint &point : in_circle) {
		const int rim = out_surface.vertex_count();
		const float u = 0.5 + ((point.x + 1.0) * 0.25);
		const float v = 1.0 - ((point.z + 1.0) * 0.25);
		out_surface.add_vertex(Vector3(point.x * in_layout.bottom_radius, y, point.z * in_layout.bottom_radius), normal, tangent, Vector2(u, v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_layout.bottom_disc_center_h + (point.x * in_layout.bottom_disc_h), in_layout.disc_center_v - (point.z * in_layout.bottom_disc_v)));
		}
		if (rim > center + 1) {
			out_surface.add_triangle(center, rim - 1, rim);
		}
	}
}

} // namespace

void CylinderMesh::create_mesh_array(Array &in_arr, float top_radius, float bottom_radius, float height, int radial_segments, int rings, bool cap_top, bool cap_bottom, bool in_add_uv2, const float in_uv2_padding) {
	const CylinderLayout layout(top_radius, bottom_radius, height, rings, radial_segments, in_uv2_padding);
	SurfaceBuilder surface((rings + 2) * (radial_segments + 1) + 4 + 2 * radial_segments, (rings + 1) * radial_segments * 6 + 6 * radial_segments, in_add_uv2 ? SurfaceExtras::UV2 : SurfaceExtras::NONE);
	const LocalVector<CirclePoint> circle = make_unit_circle(radial_segments);

	add_cylinder_side(surface, circle, layout);
	if (cap_top && top_radius > 0.0) {
		add_cylinder_top_cap(surface, circle, layout);
	}
	if (cap_bottom && bottom_radius > 0.0) {
		add_cylinder_bottom_cap(surface, circle, layout);
	}

	surface.write_arrays(in_arr);
}

void CylinderMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_top_radius", "radius"), &CylinderMesh::set_top_radius);
	ClassRegistry::bind_method(D_METHOD("get_top_radius"), &CylinderMesh::get_top_radius);
	ClassRegistry::bind_method(D_METHOD("set_bottom_radius", "radius"), &CylinderMesh::set_bottom_radius);
	ClassRegistry::bind_method(D_METHOD("get_bottom_radius"), &CylinderMesh::get_bottom_radius);
	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &CylinderMesh::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &CylinderMesh::get_height);

	ClassRegistry::bind_method(D_METHOD("set_radial_segments", "segments"), &CylinderMesh::set_radial_segments);
	ClassRegistry::bind_method(D_METHOD("get_radial_segments"), &CylinderMesh::get_radial_segments);
	ClassRegistry::bind_method(D_METHOD("set_rings", "rings"), &CylinderMesh::set_rings);
	ClassRegistry::bind_method(D_METHOD("get_rings"), &CylinderMesh::get_rings);

	ClassRegistry::bind_method(D_METHOD("set_cap_top", "cap_top"), &CylinderMesh::set_cap_top);
	ClassRegistry::bind_method(D_METHOD("is_cap_top"), &CylinderMesh::is_cap_top);

	ClassRegistry::bind_method(D_METHOD("set_cap_bottom", "cap_bottom"), &CylinderMesh::set_cap_bottom);
	ClassRegistry::bind_method(D_METHOD("is_cap_bottom"), &CylinderMesh::is_cap_bottom);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "top_radius", PROPERTY_HINT_RANGE, "0,100,0.001,or_greater,suffix:m"), "set_top_radius", "get_top_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bottom_radius", PROPERTY_HINT_RANGE, "0,100,0.001,or_greater,suffix:m"), "set_bottom_radius", "get_bottom_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0.001,100,0.001,or_greater,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "radial_segments", PROPERTY_HINT_RANGE, "1,100,1,or_greater"), "set_radial_segments", "get_radial_segments");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rings", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_rings", "get_rings");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cap_top"), "set_cap_top", "is_cap_top");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cap_bottom"), "set_cap_bottom", "is_cap_bottom");
}

void CylinderMesh::set_top_radius(const float in_radius) {
	if (Math::is_equal_approx(in_radius, top_radius)) {
		return;
	}

	top_radius = in_radius;
	_update_lightmap_size();
	request_update();
}

float CylinderMesh::get_top_radius() const {
	return top_radius;
}

void CylinderMesh::set_bottom_radius(const float in_radius) {
	if (Math::is_equal_approx(in_radius, bottom_radius)) {
		return;
	}

	bottom_radius = in_radius;
	_update_lightmap_size();
	request_update();
}

float CylinderMesh::get_bottom_radius() const {
	return bottom_radius;
}

void CylinderMesh::set_height(const float in_height_arg) {
	if (Math::is_equal_approx(in_height_arg, height)) {
		return;
	}

	height = in_height_arg;
	_update_lightmap_size();
	request_update();
}

float CylinderMesh::get_height() const {
	return height;
}

void CylinderMesh::set_radial_segments(const int in_segments) {
	if (in_segments == radial_segments) {
		return;
	}

	radial_segments = in_segments > 4 ? in_segments : 4;
	request_update();
}

int CylinderMesh::get_radial_segments() const {
	return radial_segments;
}

void CylinderMesh::set_rings(const int in_rings) {
	if (in_rings == rings) {
		return;
	}

	RETURN_IF(in_rings < 0);
	rings = in_rings;
	request_update();
}

int CylinderMesh::get_rings() const {
	return rings;
}

void CylinderMesh::set_cap_top(bool in_cap_top) {
	if (in_cap_top == cap_top) {
		return;
	}

	cap_top = in_cap_top;
	request_update();
}

bool CylinderMesh::is_cap_top() const {
	return cap_top;
}

void CylinderMesh::set_cap_bottom(bool in_cap_bottom) {
	if (in_cap_bottom == cap_bottom) {
		return;
	}

	cap_bottom = in_cap_bottom;
	request_update();
}

bool CylinderMesh::is_cap_bottom() const {
	return cap_bottom;
}

void PlaneMesh::_update_lightmap_size() {
	if (!get_add_uv2()) {
		return;
	}
	const float padding = get_uv2_padding();
	set_lightmap_size_hint(to_whole_texels(MAX(1.0, (size.x / texel_size) + padding), MAX(1.0, (size.y / texel_size) + padding)));
}

void PlaneMesh::_create_mesh_array(Array &in_arr) const {
	// A plane has no uv2 stream here. PrimitiveMesh builds one when it is asked for.
	const double columns = subdivide_w + 1.0;
	const double rows = subdivide_d + 1.0;
	SurfaceBuilder surface((subdivide_d + 2) * (subdivide_w + 2), (subdivide_d + 1) * (subdivide_w + 1) * 6, SurfaceExtras::NONE);

	Vector3 normal(0.0, 1.0, 0.0);
	if (orientation == FACE_X) {
		normal = Vector3(1.0, 0.0, 0.0);
	} else if (orientation == FACE_Z) {
		normal = Vector3(0.0, 0.0, 1.0);
	}
	const Vector3 tangent = orientation == FACE_X ? Vector3(0.0, 0.0, -1.0) : Vector3(1.0, 0.0, 0.0);

	const Size2 start_pos = size * -0.5;
	float z = start_pos.y;
	int upper_row = 0;
	for (int j = 0; j <= subdivide_d + 1; j++) {
		const int lower_row = surface.vertex_count();
		float x = start_pos.x;
		for (int i = 0; i <= subdivide_w + 1; i++) {
			float u = i;
			float v = j;
			u /= columns;
			v /= rows;

			Vector3 position;
			switch (orientation) {
				case FACE_X:
					position = Vector3(0.0, z, x);
					break;
				case FACE_Z:
					position = Vector3(-x, z, 0.0);
					break;
				default:
					position = Vector3(-x, 0.0, -z);
					break;
			}
			// Flipping the uv keeps the plane facing the same way as a QuadMesh.
			surface.add_vertex(position + center_offset, normal, tangent, Vector2(1.0 - u, 1.0 - v));
			x += size.x / columns;
		}

		if (j > 0) {
			surface.add_row_strip(upper_row, lower_row, subdivide_w + 1);
		}
		z += size.y / rows;
		upper_row = lower_row;
	}

	surface.write_arrays(in_arr);
}

void PlaneMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &PlaneMesh::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &PlaneMesh::get_size);

	ClassRegistry::bind_method(D_METHOD("set_subdivide_width", "subdivide"), &PlaneMesh::set_subdivide_width);
	ClassRegistry::bind_method(D_METHOD("get_subdivide_width"), &PlaneMesh::get_subdivide_width);
	ClassRegistry::bind_method(D_METHOD("set_subdivide_depth", "subdivide"), &PlaneMesh::set_subdivide_depth);
	ClassRegistry::bind_method(D_METHOD("get_subdivide_depth"), &PlaneMesh::get_subdivide_depth);

	ClassRegistry::bind_method(D_METHOD("set_center_offset", "offset"), &PlaneMesh::set_center_offset);
	ClassRegistry::bind_method(D_METHOD("get_center_offset"), &PlaneMesh::get_center_offset);

	ClassRegistry::bind_method(D_METHOD("set_orientation", "orientation"), &PlaneMesh::set_orientation);
	ClassRegistry::bind_method(D_METHOD("get_orientation"), &PlaneMesh::get_orientation);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivide_width", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_subdivide_width", "get_subdivide_width");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivide_depth", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_subdivide_depth", "get_subdivide_depth");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "center_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_center_offset", "get_center_offset");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "orientation", PROPERTY_HINT_ENUM, "Face X,Face Y,Face Z"), "set_orientation", "get_orientation");

	BIND_ENUM_VALUE(FACE_X)
	BIND_ENUM_VALUE(FACE_Y)
	BIND_ENUM_VALUE(FACE_Z)
}

void PlaneMesh::set_size(const Size2 &in_size_arg) {
	if (in_size_arg == size) {
		return;
	}
	size = in_size_arg;
	_update_lightmap_size();
	request_update();
}

Size2 PlaneMesh::get_size() const {
	return size;
}

void PlaneMesh::set_subdivide_width(const int in_divisions) {
	if (in_divisions == subdivide_w || (subdivide_w == 0 && in_divisions < 0)) {
		return;
	}
	subdivide_w = in_divisions > 0 ? in_divisions : 0;
	request_update();
}

int PlaneMesh::get_subdivide_width() const {
	return subdivide_w;
}

void PlaneMesh::set_subdivide_depth(const int in_divisions) {
	if (in_divisions == subdivide_d || (subdivide_d == 0 && in_divisions < 0)) {
		return;
	}
	subdivide_d = in_divisions > 0 ? in_divisions : 0;
	request_update();
}

int PlaneMesh::get_subdivide_depth() const {
	return subdivide_d;
}

void PlaneMesh::set_center_offset(const Vector3 in_offset_arg) {
	if (in_offset_arg.is_equal_approx(center_offset)) {
		return;
	}
	center_offset = in_offset_arg;
	request_update();
}

Vector3 PlaneMesh::get_center_offset() const {
	return center_offset;
}

void PlaneMesh::set_orientation(const Orientation in_orientation) {
	if (in_orientation == orientation) {
		return;
	}
	orientation = in_orientation;
	request_update();
}

PlaneMesh::Orientation PlaneMesh::get_orientation() const {
	return orientation;
}

void PrismMesh::_update_lightmap_size() {
	if (!get_add_uv2()) {
		return;
	}
	// Leaning the apex sideways does not change the surface area, so it stays out of the hint.
	// The two triangle faces could share sheet space, but that needs a new uv layout and new tangents.
	const float padding = get_uv2_padding();
	const float sheet_width = (size.x + size.z) / texel_size;
	const float sheet_height = (size.y + size.y + size.z) / texel_size;
	set_lightmap_size_hint(to_whole_texels(MAX(1.0, sheet_width) + 2.0 * padding, MAX(1.0, sheet_height) + 3.0 * padding));
}

namespace {

// The prism is a triangle extruded along the depth. It uses the same sheet of
// thirds as the box. The triangle faces are front and back, the two slanted
// sides are right and left, and the bottom is flat.
struct PrismLayout {
	Vector3 size;
	Vector3 start_pos;
	float left_to_right;
	SubdivisionCounts cuts;
	float width_h;
	float depth_h;
	float second_column_h; // Where the second column of faces starts on the uv2 sheet.
	float height_v;
	float depth_v;
	float second_row_v;
	float third_row_v;

	PrismLayout(const Vector3 &in_size, float in_left_to_right, const SubdivisionCounts &in_cuts, float in_uv2_padding) :
			size(in_size),
			start_pos(in_size * -0.5),
			left_to_right(in_left_to_right),
			cuts(in_cuts) {
		const float total_h = size.x + size.z + (2.0 * in_uv2_padding);
		const float padding_h = in_uv2_padding / total_h;
		width_h = size.x / total_h;
		depth_h = size.z / total_h;
		second_column_h = width_h + padding_h;

		const float total_v = (size.y + size.y + size.z) + (3.0 * in_uv2_padding);
		const float padding_v = in_uv2_padding / total_v;
		height_v = size.y / total_v;
		depth_v = size.z / total_v;
		second_row_v = height_v + padding_v;
		third_row_v = (height_v + padding_v) * 2.0;
	}
};

// Adds one row of both triangle faces. Row 0 is the apex, where every point of
// a face lands on one spot. The last row is the base.
void add_prism_triangle_row(SurfaceBuilder &out_surface, const PrismLayout &in_layout, int in_row, float in_y) {
	const SubdivisionCounts &cuts = in_layout.cuts;
	const Vector3 &size = in_layout.size;
	const float lean = in_layout.left_to_right;

	const float scale = in_row / (cuts.height + 1.0);
	const float row_width = size.x * scale;
	const float start_x = in_layout.start_pos.x + (1.0 - scale) * size.x * lean;
	const float front_u_offset = (1.0 - scale) * ONE_THIRD * lean;
	const float back_u_offset = (1.0 - scale) * ONE_THIRD * (1.0 - lean);

	float v = in_row;
	const float v2 = scale;
	v /= 2.0 * (cuts.height + 1.0);

	float x = 0.0;
	for (int i = 0; i <= cuts.width + 1; i++) {
		float u = i;
		const float u2 = i / (cuts.width + 1.0);
		u /= (3.0 * (cuts.width + 1.0));
		u *= scale;

		// The front sits at -start_pos.z, which is the positive depth.
		out_surface.add_vertex(Vector3(start_x + x, -in_y, -in_layout.start_pos.z), Vector3(0.0, 0.0, 1.0), Vector3(1.0, 0.0, 0.0), Vector2(front_u_offset + u, v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(u2 * scale * in_layout.width_h, v2 * in_layout.height_v));
		}
		out_surface.add_vertex(Vector3(start_x + row_width - x, -in_y, in_layout.start_pos.z), Vector3(0.0, 0.0, -1.0), Vector3(-1.0, 0.0, 0.0), Vector2(TWO_THIRDS + back_u_offset + u, v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(u2 * scale * in_layout.width_h, in_layout.second_row_v + (v2 * in_layout.height_v)));
		}

		x += scale * size.x / (cuts.width + 1.0);
	}
}

// The apex row has no width, so its cells join the next row with one triangle
// each instead of a quad.
void add_prism_apex_strip(SurfaceBuilder &out_surface, int in_apex_row, int in_next_row, int in_columns) {
	for (int i = 1; i <= in_columns; i++) {
		const int offset = i * 2;
		out_surface.add_triangle(in_apex_row + offset, in_next_row + offset, in_next_row + offset - 2);
		out_surface.add_triangle(in_apex_row + offset + 1, in_next_row + offset + 1, in_next_row + offset - 1);
	}
}

void add_prism_front_and_back(SurfaceBuilder &out_surface, const PrismLayout &in_layout) {
	const int columns = in_layout.cuts.width + 1;
	float y = in_layout.start_pos.y;
	int upper_row = 0;
	for (int j = 0; j <= in_layout.cuts.height + 1; j++) {
		const int lower_row = out_surface.vertex_count();
		add_prism_triangle_row(out_surface, in_layout, j, y);

		if (j == 1) {
			add_prism_apex_strip(out_surface, upper_row, lower_row, columns);
		} else if (j > 1) {
			out_surface.add_paired_row_strip(upper_row, lower_row, columns);
		}
		y += in_layout.size.y / (in_layout.cuts.height + 1.0);
		upper_row = lower_row;
	}
}

void add_prism_right_and_left(SurfaceBuilder &out_surface, const PrismLayout &in_layout) {
	const Vector3 &size = in_layout.size;
	const float lean = in_layout.left_to_right;
	const Vector3 normal_left = Vector3(-size.y, size.x * lean, 0.0).normalized();
	const Vector3 normal_right = Vector3(size.y, size.x * (1.0 - lean), 0.0).normalized();

	const GridAxis rows(in_layout.start_pos.y, size.y, in_layout.cuts.height);
	const GridAxis columns(in_layout.start_pos.z, size.z, in_layout.cuts.depth);
	add_face_pair_grid(out_surface, rows, columns, [&](const GridCell &in_cell) {
		// The v2 value of a cell is its row fraction, which is how far up the slope it is.
		const float left = in_layout.start_pos.x + (size.x * (1.0 - in_cell.v2) * lean);
		const float right = left + (size.x * in_cell.v2);

		out_surface.add_vertex(Vector3(right, -in_cell.row_position, -in_cell.column_position), normal_right, Vector3(0.0, 0.0, -1.0), Vector2(ONE_THIRD + in_cell.u, in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_layout.second_column_h + (in_cell.u2 * in_layout.depth_h), in_cell.v2 * in_layout.height_v));
		}
		out_surface.add_vertex(Vector3(left, -in_cell.row_position, in_cell.column_position), normal_left, Vector3(0.0, 0.0, 1.0), Vector2(in_cell.u, 0.5 + in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_layout.second_column_h + (in_cell.u2 * in_layout.depth_h), in_layout.second_row_v + (in_cell.v2 * in_layout.height_v)));
		}
	});
}

void add_prism_bottom(SurfaceBuilder &out_surface, const PrismLayout &in_layout) {
	const GridAxis rows(in_layout.start_pos.z, in_layout.size.z, in_layout.cuts.depth);
	const GridAxis columns(in_layout.start_pos.x, in_layout.size.x, in_layout.cuts.width);
	add_face_grid(out_surface, rows, columns, [&](const GridCell &in_cell) {
		out_surface.add_vertex(Vector3(in_cell.column_position, in_layout.start_pos.y, -in_cell.row_position), Vector3(0.0, -1.0, 0.0), Vector3(1.0, 0.0, 0.0), Vector2(TWO_THIRDS + in_cell.u, 0.5 + in_cell.v));
		if (out_surface.has_uv2()) {
			out_surface.add_uv2(Vector2(in_cell.u2 * in_layout.width_h, in_layout.third_row_v + (in_cell.v2 * in_layout.depth_v)));
		}
	});
}

} // namespace

void PrismMesh::_create_mesh_array(Array &in_arr) const {
	const SubdivisionCounts cuts = { subdivide_w, subdivide_h, subdivide_d };
	const PrismLayout layout(size, left_to_right, cuts, get_uv2_padding() * texel_size);

	const int vertex_estimate = (cuts.height + 2) * (cuts.width + 2) * 2 + (cuts.height + 2) * (cuts.depth + 2) * 2 + (cuts.depth + 2) * (cuts.width + 2);
	const int index_estimate = (cuts.height + 1) * (cuts.width + 1) * 12 + (cuts.width + 1) * 6 + (cuts.height + 1) * (cuts.depth + 1) * 12 + (cuts.depth + 1) * (cuts.width + 1) * 6;
	SurfaceBuilder surface(vertex_estimate, index_estimate, get_add_uv2() ? SurfaceExtras::UV2 : SurfaceExtras::NONE);

	add_prism_front_and_back(surface, layout);
	add_prism_right_and_left(surface, layout);
	add_prism_bottom(surface, layout);

	surface.write_arrays(in_arr);
}

void PrismMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_left_to_right", "left_to_right"), &PrismMesh::set_left_to_right);
	ClassRegistry::bind_method(D_METHOD("get_left_to_right"), &PrismMesh::get_left_to_right);

	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &PrismMesh::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &PrismMesh::get_size);

	ClassRegistry::bind_method(D_METHOD("set_subdivide_width", "segments"), &PrismMesh::set_subdivide_width);
	ClassRegistry::bind_method(D_METHOD("get_subdivide_width"), &PrismMesh::get_subdivide_width);
	ClassRegistry::bind_method(D_METHOD("set_subdivide_height", "segments"), &PrismMesh::set_subdivide_height);
	ClassRegistry::bind_method(D_METHOD("get_subdivide_height"), &PrismMesh::get_subdivide_height);
	ClassRegistry::bind_method(D_METHOD("set_subdivide_depth", "segments"), &PrismMesh::set_subdivide_depth);
	ClassRegistry::bind_method(D_METHOD("get_subdivide_depth"), &PrismMesh::get_subdivide_depth);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "left_to_right", PROPERTY_HINT_RANGE, "-2.0,2.0,0.1"), "set_left_to_right", "get_left_to_right");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivide_width", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_subdivide_width", "get_subdivide_width");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivide_height", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_subdivide_height", "get_subdivide_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivide_depth", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_subdivide_depth", "get_subdivide_depth");
}

void PrismMesh::set_left_to_right(const float in_left_to_right) {
	if (Math::is_equal_approx(in_left_to_right, left_to_right)) {
		return;
	}
	left_to_right = in_left_to_right;
	request_update();
}

float PrismMesh::get_left_to_right() const {
	return left_to_right;
}

void PrismMesh::set_size(const Vector3 &in_size_arg) {
	if (in_size_arg.is_equal_approx(size)) {
		return;
	}
	size = in_size_arg;
	_update_lightmap_size();
	request_update();
}

Vector3 PrismMesh::get_size() const {
	return size;
}

void PrismMesh::set_subdivide_width(const int in_divisions) {
	if (in_divisions == subdivide_w || (in_divisions < 0 && subdivide_w == 0)) {
		return;
	}
	subdivide_w = in_divisions > 0 ? in_divisions : 0;
	request_update();
}

int PrismMesh::get_subdivide_width() const {
	return subdivide_w;
}

void PrismMesh::set_subdivide_height(const int in_divisions) {
	if (in_divisions == subdivide_h || (in_divisions < 0 && subdivide_h == 0)) {
		return;
	}
	subdivide_h = in_divisions > 0 ? in_divisions : 0;
	request_update();
}

int PrismMesh::get_subdivide_height() const {
	return subdivide_h;
}

void PrismMesh::set_subdivide_depth(const int in_divisions) {
	if (in_divisions == subdivide_d || (in_divisions < 0 && subdivide_d == 0)) {
		return;
	}
	subdivide_d = in_divisions > 0 ? in_divisions : 0;
	request_update();
}

int PrismMesh::get_subdivide_depth() const {
	return subdivide_d;
}

void SphereMesh::_update_lightmap_size() {
	if (!get_add_uv2()) {
		return;
	}
	const float padding = get_uv2_padding();
	const float circumference = radius * Math::TAU;
	// The height of a hemisphere is its radius. The height of a whole sphere is its diameter.
	const float arc_length = (is_hemisphere ? 1.0 : 0.5) * height * Math::PI;
	set_lightmap_size_hint(to_whole_texels(MAX(1.0, (circumference / texel_size) + padding), MAX(1.0, (arc_length / texel_size) + padding)));
}

void SphereMesh::_create_mesh_array(Array &in_arr) const {
	bool _add_uv2 = get_add_uv2();
	float _uv2_padding = get_uv2_padding() * texel_size;

	create_mesh_array(in_arr, radius, height, radial_segments, rings, is_hemisphere, _add_uv2, _uv2_padding);
}

void SphereMesh::create_mesh_array(Array &in_arr, float radius, float height, int radial_segments, int rings, bool is_hemisphere, bool in_add_uv2, const float in_uv2_padding) {
	// A sphere with no radius collapses to a point. A unit radius here keeps the normals finite.
	const float safe_radius = Math::is_zero_approx(radius) ? 1.0f : radius;
	// How far the shape is stretched along the vertical axis. A full sphere spans two radii of height.
	const float scale = height / safe_radius * (is_hemisphere ? 1.0 : 0.5);

	// The uv2 island is a strip as wide as the equator and as tall as the arc from pole to pole.
	const float circumference = radius * Math::TAU;
	const float horizontal_length = circumference + in_uv2_padding;
	const float center_h = 0.5 * circumference / horizontal_length;
	const float height_v = scale * Math::PI / ((scale * Math::PI) + in_uv2_padding / safe_radius);

	SurfaceBuilder surface((rings + 2) * (radial_segments + 1), (rings + 1) * radial_segments * 6, in_add_uv2 ? SurfaceExtras::UV2 : SurfaceExtras::NONE);
	const LocalVector<CirclePoint> circle = make_unit_circle(radial_segments);

	int upper_row = 0;
	for (int j = 0; j <= rings + 1; j++) {
		const int lower_row = surface.vertex_count();
		float v = j;
		v /= (rings + 1);

		// The last row is the south pole, set by hand because sin(PI) is not exactly zero.
		const bool is_pole = j == rings + 1;
		const float w = is_pole ? 0.0f : static_cast<float>(Math::sin(Math::PI * v));
		const float y = is_pole ? -1.0f : static_cast<float>(Math::cos(Math::PI * v));

		for (int i = 0; i <= radial_segments; i++) {
			const float x = circle[i].x;
			const float z = circle[i].z;
			const float u = circle[i].fraction;

			Vector3 position;
			Vector3 normal;
			if (is_hemisphere && y < 0.0) {
				// The lower half of a hemisphere is flattened into its flat base.
				position = Vector3(x * radius * w, 0.0, z * radius * w);
				normal = Vector3(0.0, -1.0, 0.0);
			} else {
				position = Vector3(x * w, y * scale, z * w) * radius;
				normal = Vector3(x * w * scale, y, z * w * scale).normalized();
			}
			surface.add_vertex(position, normal, Vector3(z, 0.0, -x), Vector2(u, v));
			if (in_add_uv2) {
				const float width_at_row = w * 2.0 * center_h;
				surface.add_uv2(Vector2(center_h + ((u - 0.5) * width_at_row), v * height_v));
			}
		}

		if (j > 0) {
			surface.add_row_strip(upper_row, lower_row, radial_segments);
		}
		upper_row = lower_row;
	}

	surface.write_arrays(in_arr);
}

void SphereMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &SphereMesh::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &SphereMesh::get_radius);
	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &SphereMesh::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &SphereMesh::get_height);

	ClassRegistry::bind_method(D_METHOD("set_radial_segments", "radial_segments"), &SphereMesh::set_radial_segments);
	ClassRegistry::bind_method(D_METHOD("get_radial_segments"), &SphereMesh::get_radial_segments);
	ClassRegistry::bind_method(D_METHOD("set_rings", "rings"), &SphereMesh::set_rings);
	ClassRegistry::bind_method(D_METHOD("get_rings"), &SphereMesh::get_rings);

	ClassRegistry::bind_method(D_METHOD("set_is_hemisphere", "is_hemisphere"), &SphereMesh::set_is_hemisphere);
	ClassRegistry::bind_method(D_METHOD("get_is_hemisphere"), &SphereMesh::get_is_hemisphere);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.001,100.0,0.001,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0.001,100.0,0.001,or_greater,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "radial_segments", PROPERTY_HINT_RANGE, "1,100,1,or_greater"), "set_radial_segments", "get_radial_segments");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rings", PROPERTY_HINT_RANGE, "1,100,1,or_greater"), "set_rings", "get_rings");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "is_hemisphere"), "set_is_hemisphere", "get_is_hemisphere");
}

void SphereMesh::set_radius(const float in_radius) {
	if (Math::is_equal_approx(in_radius, radius)) {
		return;
	}
	radius = in_radius;
	_update_lightmap_size();
	request_update();
}

float SphereMesh::get_radius() const {
	return radius;
}

void SphereMesh::set_height(const float in_height_arg) {
	if (Math::is_equal_approx(height, in_height_arg)) {
		return;
	}
	height = in_height_arg;
	_update_lightmap_size();
	request_update();
}

float SphereMesh::get_height() const {
	return height;
}

void SphereMesh::set_radial_segments(const int in_radial_segments) {
	if (in_radial_segments == radial_segments || (radial_segments == 4 && in_radial_segments < 4)) {
		return;
	}
	radial_segments = in_radial_segments > 4 ? in_radial_segments : 4;
	request_update();
}

int SphereMesh::get_radial_segments() const {
	return radial_segments;
}

void SphereMesh::set_rings(const int in_rings) {
	if (in_rings == rings) {
		return;
	}
	RETURN_IF(in_rings < 1);
	rings = in_rings;
	request_update();
}

int SphereMesh::get_rings() const {
	return rings;
}

void SphereMesh::set_is_hemisphere(const bool in_is_hemisphere) {
	if (in_is_hemisphere == is_hemisphere) {
		return;
	}
	is_hemisphere = in_is_hemisphere;
	_update_lightmap_size();
	request_update();
}

bool SphereMesh::get_is_hemisphere() const {
	return is_hemisphere;
}

namespace {

// A torus is a tube bent into a ring. Its two radii say where the tube starts
// and ends, measured from the middle of the ring.
struct TorusRadii {
	float inner;
	float outer;
	float tube; // Half the distance between the two.

	TorusRadii(float in_radius_a, float in_radius_b) :
			inner(in_radius_a < in_radius_b ? in_radius_a : in_radius_b),
			outer(in_radius_a < in_radius_b ? in_radius_b : in_radius_a),
			tube((outer - inner) * 0.5) {}
};

// One point on the circle that is swept around the ring. Every ring has the same
// circle, so these values are worked out once and reused for each ring.
struct TubePoint {
	float fraction; // How far round the circle the point is, from 0 to 1.
	Vector2 normal; // Direction away from the tube center. x is across the ring, y is up.
	Vector2 placement; // Where the point sits: x is its distance from the ring axis, y its height.
	float sheet_offset; // Left edge of this point's row on the uv2 sheet.
	float sheet_span; // Width of this point's row on the uv2 sheet.
};

// The uv2 sheet is as wide as the longest ring around the outside of the torus.
// Points on the inside have a shorter ring, so their row is narrower and centered.
struct TorusSheet {
	float widest_row;
	float width_drop; // How much narrower the innermost row is than the widest.
	float height_v;

	TorusSheet(const TorusRadii &in_radii, float in_uv2_padding) {
		const float horizontal_total = in_radii.outer * Math::TAU + in_uv2_padding;
		widest_row = in_radii.outer * Math::TAU / horizontal_total;
		width_drop = (in_radii.outer - in_radii.inner) * Math::TAU / horizontal_total;
		height_v = in_radii.tube * Math::TAU / (in_radii.tube * Math::TAU + in_uv2_padding);
	}
};

LocalVector<TubePoint> make_tube_profile(const TorusRadii &in_radii, const TorusSheet &in_sheet, int in_segments) {
	LocalVector<TubePoint> profile;
	profile.reserve(in_segments + 1);
	for (int j = 0; j <= in_segments; j++) {
		TubePoint point;
		point.fraction = float(j) / in_segments;
		const float angle = point.fraction * Math::TAU;

		// The last point repeats the first exactly, so the seam has no gap.
		point.normal = (j == in_segments) ? Vector2(-1.0, 0.0) : Vector2(-Math::cos(angle), Math::sin(angle));
		point.placement = point.normal * in_radii.tube + Vector2(in_radii.inner + in_radii.tube, 0);

		const float row_start = 0.5 * (1.0 - point.normal.x) * in_sheet.width_drop;
		point.sheet_span = in_sheet.widest_row - row_start;
		point.sheet_offset = row_start * 0.5;
		profile.push_back(point);
	}
	return profile;
}

// Rings are joined with two triangles per cell. The diagonal runs the opposite
// way to a box quad, so this keeps its own index order.
void add_torus_strip(SurfaceBuilder &out_surface, int in_previous_ring, int in_this_ring, int in_segments) {
	for (int j = 1; j <= in_segments; j++) {
		out_surface.add_triangle(in_this_ring + j - 1, in_previous_ring + j, in_previous_ring + j - 1);
		out_surface.add_triangle(in_this_ring + j - 1, in_this_ring + j, in_previous_ring + j);
	}
}

} // namespace

void TorusMesh::_update_lightmap_size() {
	if (!get_add_uv2()) {
		return;
	}
	const TorusRadii radii(inner_radius, outer_radius);
	const float padding = get_uv2_padding();

	const float sheet_width = radii.outer * Math::TAU;
	const float sheet_height = radii.tube * Math::TAU;
	set_lightmap_size_hint(to_whole_texels(MAX(1.0, (sheet_width / texel_size) + padding), MAX(1.0, (sheet_height / texel_size) + padding)));
}

void TorusMesh::_create_mesh_array(Array &in_arr) const {
	RETURN_IF_MSG(inner_radius == outer_radius, "Inner radius and outer radius cannot be the same.");

	const TorusRadii radii(inner_radius, outer_radius);
	const TorusSheet sheet(radii, get_uv2_padding() * texel_size);
	const LocalVector<TubePoint> profile = make_tube_profile(radii, sheet, ring_segments);
	SurfaceBuilder surface((rings + 1) * (ring_segments + 1), rings * ring_segments * 6, get_add_uv2() ? SurfaceExtras::UV2 : SurfaceExtras::NONE);

	for (int i = 0; i <= rings; i++) {
		const float ring_fraction = float(i) / rings;
		const float ring_angle = ring_fraction * Math::TAU;
		// The last ring repeats the first exactly, so the seam has no gap.
		const Vector2 ring_direction = (i == rings) ? Vector2(0.0, -1.0) : Vector2(-Math::sin(ring_angle), -Math::cos(ring_angle));
		const Vector3 tangent(ring_direction.y, 0.0, -ring_direction.x);

		for (const TubePoint &point : profile) {
			surface.add_vertex(Vector3(ring_direction.x * point.placement.x, point.placement.y, ring_direction.y * point.placement.x),
					Vector3(ring_direction.x * point.normal.x, point.normal.y, ring_direction.y * point.normal.x),
					tangent, Vector2(ring_fraction, point.fraction));
			if (surface.has_uv2()) {
				surface.add_uv2(Vector2(point.sheet_offset + ring_fraction * point.sheet_span, point.fraction * sheet.height_v));
			}
		}
		if (i > 0) {
			add_torus_strip(surface, (i - 1) * (ring_segments + 1), i * (ring_segments + 1), ring_segments);
		}
	}

	surface.write_arrays(in_arr);
}

void TorusMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_inner_radius", "radius"), &TorusMesh::set_inner_radius);
	ClassRegistry::bind_method(D_METHOD("get_inner_radius"), &TorusMesh::get_inner_radius);

	ClassRegistry::bind_method(D_METHOD("set_outer_radius", "radius"), &TorusMesh::set_outer_radius);
	ClassRegistry::bind_method(D_METHOD("get_outer_radius"), &TorusMesh::get_outer_radius);

	ClassRegistry::bind_method(D_METHOD("set_rings", "rings"), &TorusMesh::set_rings);
	ClassRegistry::bind_method(D_METHOD("get_rings"), &TorusMesh::get_rings);

	ClassRegistry::bind_method(D_METHOD("set_ring_segments", "rings"), &TorusMesh::set_ring_segments);
	ClassRegistry::bind_method(D_METHOD("get_ring_segments"), &TorusMesh::get_ring_segments);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "inner_radius", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp"), "set_inner_radius", "get_inner_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "outer_radius", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp"), "set_outer_radius", "get_outer_radius");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rings", PROPERTY_HINT_RANGE, "3,128,1,or_greater"), "set_rings", "get_rings");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ring_segments", PROPERTY_HINT_RANGE, "3,64,1,or_greater"), "set_ring_segments", "get_ring_segments");
}

void TorusMesh::set_inner_radius(const float in_inner_radius) {
	if (Math::is_equal_approx(in_inner_radius, inner_radius)) {
		return;
	}
	inner_radius = in_inner_radius;
	_update_lightmap_size();
	request_update();
}

float TorusMesh::get_inner_radius() const {
	return inner_radius;
}

void TorusMesh::set_outer_radius(const float in_outer_radius) {
	if (Math::is_equal_approx(in_outer_radius, outer_radius)) {
		return;
	}
	outer_radius = in_outer_radius;
	_update_lightmap_size();
	request_update();
}

float TorusMesh::get_outer_radius() const {
	return outer_radius;
}

void TorusMesh::set_rings(const int in_rings) {
	if (in_rings == rings) {
		return;
	}
	RETURN_IF(in_rings < 3);
	rings = in_rings;
	request_update();
}

int TorusMesh::get_rings() const {
	return rings;
}

void TorusMesh::set_ring_segments(const int in_ring_segments) {
	if (in_ring_segments == ring_segments) {
		return;
	}
	RETURN_IF(in_ring_segments < 3);
	ring_segments = in_ring_segments;
	request_update();
}

int TorusMesh::get_ring_segments() const {
	return ring_segments;
}

void PointMesh::_create_mesh_array(Array &in_arr) const {
	Vector<Vector3> faces;
	faces.resize(1);
	faces.set(0, Vector3(0.0, 0.0, 0.0));

	in_arr[RenderingSystemEnums::ARRAY_VERTEX] = faces;
}

PointMesh::PointMesh() {
	primitive_type = PRIMITIVE_POINTS;
}
// TUBE TRAIL

void TubeTrailMesh::set_radius(const float in_radius) {
	if (Math::is_equal_approx(in_radius, radius)) {
		return;
	}
	radius = in_radius;
	request_update();
}
float TubeTrailMesh::get_radius() const {
	return radius;
}

void TubeTrailMesh::set_radial_steps(const int in_radial_steps) {
	if (in_radial_steps == radial_steps) {
		return;
	}
	RETURN_IF(in_radial_steps < 3 || in_radial_steps > 128);
	radial_steps = in_radial_steps;
	request_update();
}
int TubeTrailMesh::get_radial_steps() const {
	return radial_steps;
}

void TubeTrailMesh::set_sections(const int in_sections) {
	if (in_sections == sections) {
		return;
	}
	RETURN_IF(in_sections < 2 || in_sections > 128);
	sections = in_sections;
	request_update();
}
int TubeTrailMesh::get_sections() const {
	return sections;
}

void TubeTrailMesh::set_section_length(float in_section_length) {
	if (in_section_length == section_length) {
		return;
	}
	section_length = in_section_length;
	request_update();
}
float TubeTrailMesh::get_section_length() const {
	return section_length;
}

void TubeTrailMesh::set_section_rings(const int in_section_rings) {
	if (in_section_rings == section_rings) {
		return;
	}
	RETURN_IF(in_section_rings < 1 || in_section_rings > 1024);
	section_rings = in_section_rings;
	request_update();
}
int TubeTrailMesh::get_section_rings() const {
	return section_rings;
}

void TubeTrailMesh::set_cap_top(bool in_cap_top) {
	if (in_cap_top == cap_top) {
		return;
	}
	cap_top = in_cap_top;
	request_update();
}

bool TubeTrailMesh::is_cap_top() const {
	return cap_top;
}

void TubeTrailMesh::set_cap_bottom(bool in_cap_bottom) {
	if (in_cap_bottom == cap_bottom) {
		return;
	}
	cap_bottom = in_cap_bottom;
	request_update();
}

bool TubeTrailMesh::is_cap_bottom() const {
	return cap_bottom;
}

void TubeTrailMesh::set_curve(const Ref<Curve> &in_curve) {
	if (curve == in_curve) {
		return;
	}
	if (curve.is_valid()) {
		curve->disconnect_changed(member_callable(this, &TubeTrailMesh::_curve_changed));
	}
	curve = in_curve;
	if (curve.is_valid()) {
		curve->connect_changed(member_callable(this, &TubeTrailMesh::_curve_changed));
	}
	request_update();
}
Ref<Curve> TubeTrailMesh::get_curve() const {
	return curve;
}

void TubeTrailMesh::_curve_changed() {
	request_update();
}
int TubeTrailMesh::get_builtin_bind_pose_count() const {
	return sections + 1;
}

Transform3D TubeTrailMesh::get_builtin_bind_pose(int in_index) const {
	float depth = section_length * sections;

	Transform3D xform;
	xform.origin.y = depth / 2.0 - section_length * float(in_index);
	xform.origin.y = -xform.origin.y; //bind is an inverse transform, so negate y

	return xform;
}

namespace {

// How wide a trail is at a point along its length, as a fraction of its set
// width. A trail with no curve keeps its width everywhere.
float sample_width_scale(const Ref<Curve> &in_curve, float in_offset) {
	if (in_curve.is_valid() && in_curve->get_point_count() > 0) {
		return in_curve->sample_baked(in_offset);
	}
	return 1.0;
}

struct TubeSpec {
	float radius;
	int sections;
	int section_rings;
	int radial_steps;
	float depth;
	Ref<Curve> curve;
};

// The tube hangs from y = depth / 2 down to y = -depth / 2. Each ring is tied to
// the bone of its section and blends into the next bone, so a skeleton can bend it.
void add_tube_side(SurfaceBuilder &out_surface, const TubeSpec &in_tube, const LocalVector<CirclePoint> &in_circle) {
	const int total_rings = in_tube.section_rings * in_tube.sections;
	int upper_row = 0;
	for (int j = 0; j <= total_rings; j++) {
		const int lower_row = out_surface.vertex_count();
		float v = j;
		v /= total_rings;
		float y = in_tube.depth * v;
		y = (in_tube.depth * 0.5) - y;

		const int bone = j / in_tube.section_rings;
		const int next_bone = MIN(in_tube.sections, bone + 1);
		const float blend = 1.0 - float(j % in_tube.section_rings) / float(in_tube.section_rings);
		const float ring_radius = in_tube.radius * sample_width_scale(in_tube.curve, v);

		for (const CirclePoint &point : in_circle) {
			out_surface.add_vertex(Vector3(point.x * ring_radius, y, point.z * ring_radius), Vector3(point.x, 0, point.z), Vector3(point.z, 0.0, -point.x), Vector2(point.fraction, v * 0.5));
			out_surface.add_skin(bone, next_bone, blend);
		}
		if (j > 0) {
			out_surface.add_row_strip(upper_row, lower_row, in_tube.radial_steps);
		}
		upper_row = lower_row;
	}
}

// A cap with no area is left out, so a curve that pinches the end shut leaves no cap.
void add_tube_top_cap(SurfaceBuilder &out_surface, const TubeSpec &in_tube, const LocalVector<CirclePoint> &in_circle) {
	const float scale = sample_width_scale(in_tube.curve, 0.0);
	const bool has_area = scale > CMP_EPSILON;
	if (!has_area) {
		return;
	}

	const float y = in_tube.depth * 0.5;
	const float rim_radius = in_tube.radius * scale;
	const Vector3 up(0.0, 1.0, 0.0);
	const Vector3 tangent(1.0, 0.0, 0.0);

	const int center = out_surface.vertex_count();
	out_surface.add_vertex(Vector3(0.0, y, 0), up, tangent, Vector2(0.25, 0.75));
	out_surface.add_skin(0, 0, 1.0);

	for (int i = 0; i <= in_tube.radial_steps; i++) {
		const CirclePoint &point = in_circle[i];
		const float u = ((point.x + 1.0) * 0.25);
		const float v = 0.5 + ((point.z + 1.0) * 0.25);
		out_surface.add_vertex(Vector3(point.x * rim_radius, y, point.z * rim_radius), up, tangent, Vector2(u, v));
		out_surface.add_skin(0, 0, 1.0);
		if (i > 0) {
			out_surface.add_triangle(center, out_surface.vertex_count() - 1, out_surface.vertex_count() - 2);
		}
	}
}

// The bottom cap is tied to the last bone, and its fan winds the other way round
// so that it faces down.
void add_tube_bottom_cap(SurfaceBuilder &out_surface, const TubeSpec &in_tube, const LocalVector<CirclePoint> &in_circle) {
	const float scale = sample_width_scale(in_tube.curve, 1.0);
	const bool has_area = scale > CMP_EPSILON;
	if (!has_area) {
		return;
	}

	const float y = in_tube.depth * -0.5;
	const float rim_radius = in_tube.radius * scale;
	const Vector3 down(0.0, -1.0, 0.0);
	const Vector3 tangent(1.0, 0.0, 0.0);

	const int center = out_surface.vertex_count();
	out_surface.add_vertex(Vector3(0.0, y, 0.0), down, tangent, Vector2(0.75, 0.75));
	out_surface.add_skin(in_tube.sections, 0, 1.0);

	for (int i = 0; i <= in_tube.radial_steps; i++) {
		const CirclePoint &point = in_circle[i];
		const float u = 0.5 + ((point.x + 1.0) * 0.25);
		const float v = 1.0 - ((point.z + 1.0) * 0.25);
		out_surface.add_vertex(Vector3(point.x * rim_radius, y, point.z * rim_radius), down, tangent, Vector2(u, v));
		out_surface.add_skin(in_tube.sections, 0, 1.0);
		if (i > 0) {
			out_surface.add_triangle(center, out_surface.vertex_count() - 2, out_surface.vertex_count() - 1);
		}
	}
}

} // namespace

void TubeTrailMesh::_create_mesh_array(Array &in_arr) const {
	const TubeSpec tube = { radius, sections, section_rings, radial_steps, section_length * sections, curve };
	const int total_rings = section_rings * sections;
	const LocalVector<CirclePoint> circle = make_unit_circle(radial_steps);
	SurfaceBuilder surface((total_rings + 1) * (radial_steps + 1) + 4 + radial_steps * 2, total_rings * radial_steps * 6 + radial_steps * 6, SurfaceExtras::SKIN);

	add_tube_side(surface, tube, circle);
	if (cap_top) {
		add_tube_top_cap(surface, tube, circle);
	}
	if (cap_bottom) {
		add_tube_bottom_cap(surface, tube, circle);
	}

	surface.write_arrays(in_arr);
}

void TubeTrailMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &TubeTrailMesh::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &TubeTrailMesh::get_radius);

	ClassRegistry::bind_method(D_METHOD("set_radial_steps", "radial_steps"), &TubeTrailMesh::set_radial_steps);
	ClassRegistry::bind_method(D_METHOD("get_radial_steps"), &TubeTrailMesh::get_radial_steps);

	ClassRegistry::bind_method(D_METHOD("set_sections", "sections"), &TubeTrailMesh::set_sections);
	ClassRegistry::bind_method(D_METHOD("get_sections"), &TubeTrailMesh::get_sections);

	ClassRegistry::bind_method(D_METHOD("set_section_length", "section_length"), &TubeTrailMesh::set_section_length);
	ClassRegistry::bind_method(D_METHOD("get_section_length"), &TubeTrailMesh::get_section_length);

	ClassRegistry::bind_method(D_METHOD("set_section_rings", "section_rings"), &TubeTrailMesh::set_section_rings);
	ClassRegistry::bind_method(D_METHOD("get_section_rings"), &TubeTrailMesh::get_section_rings);

	ClassRegistry::bind_method(D_METHOD("set_cap_top", "cap_top"), &TubeTrailMesh::set_cap_top);
	ClassRegistry::bind_method(D_METHOD("is_cap_top"), &TubeTrailMesh::is_cap_top);

	ClassRegistry::bind_method(D_METHOD("set_cap_bottom", "cap_bottom"), &TubeTrailMesh::set_cap_bottom);
	ClassRegistry::bind_method(D_METHOD("is_cap_bottom"), &TubeTrailMesh::is_cap_bottom);

	ClassRegistry::bind_method(D_METHOD("set_curve", "curve"), &TubeTrailMesh::set_curve);
	ClassRegistry::bind_method(D_METHOD("get_curve"), &TubeTrailMesh::get_curve);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.001,100.0,0.001,or_greater,suffix:m"), "set_radius", "get_radius");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "radial_steps", PROPERTY_HINT_RANGE, "3,128,1"), "set_radial_steps", "get_radial_steps");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sections", PROPERTY_HINT_RANGE, "2,128,1"), "set_sections", "get_sections");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "section_length", PROPERTY_HINT_RANGE, "0.001,1024.0,0.001,or_greater,suffix:m"), "set_section_length", "get_section_length");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "section_rings", PROPERTY_HINT_RANGE, "1,128,1"), "set_section_rings", "get_section_rings");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cap_top"), "set_cap_top", "is_cap_top");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cap_bottom"), "set_cap_bottom", "is_cap_bottom");

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_curve", "get_curve");
}

TubeTrailMesh::TubeTrailMesh() {
}

// RIBBON TRAIL

void RibbonTrailMesh::set_shape(Shape in_shape) {
	if (in_shape == shape) {
		return;
	}
	shape = in_shape;
	request_update();
}
RibbonTrailMesh::Shape RibbonTrailMesh::get_shape() const {
	return shape;
}

void RibbonTrailMesh::set_size(const float in_size_arg) {
	if (Math::is_equal_approx(in_size_arg, size)) {
		return;
	}
	size = in_size_arg;
	request_update();
}
float RibbonTrailMesh::get_size() const {
	return size;
}

void RibbonTrailMesh::set_sections(const int in_sections) {
	if (in_sections == sections) {
		return;
	}
	RETURN_IF(in_sections < 2 || in_sections > 128);
	sections = in_sections;
	request_update();
}
int RibbonTrailMesh::get_sections() const {
	return sections;
}

void RibbonTrailMesh::set_section_length(float in_section_length) {
	if (in_section_length == section_length) {
		return;
	}
	section_length = in_section_length;
	request_update();
}
float RibbonTrailMesh::get_section_length() const {
	return section_length;
}

void RibbonTrailMesh::set_section_segments(const int in_section_segments) {
	if (in_section_segments == section_segments) {
		return;
	}
	RETURN_IF(in_section_segments < 1 || in_section_segments > 1024);
	section_segments = in_section_segments;
	request_update();
}
int RibbonTrailMesh::get_section_segments() const {
	return section_segments;
}

void RibbonTrailMesh::set_curve(const Ref<Curve> &in_curve) {
	if (curve == in_curve) {
		return;
	}
	if (curve.is_valid()) {
		curve->disconnect_changed(member_callable(this, &RibbonTrailMesh::_curve_changed));
	}
	curve = in_curve;
	if (curve.is_valid()) {
		curve->connect_changed(member_callable(this, &RibbonTrailMesh::_curve_changed));
	}
	request_update();
}
Ref<Curve> RibbonTrailMesh::get_curve() const {
	return curve;
}

void RibbonTrailMesh::_curve_changed() {
	request_update();
}
int RibbonTrailMesh::get_builtin_bind_pose_count() const {
	return sections + 1;
}

Transform3D RibbonTrailMesh::get_builtin_bind_pose(int in_index) const {
	float depth = section_length * sections;

	Transform3D xform;
	xform.origin.y = depth / 2.0 - section_length * float(in_index);
	xform.origin.y = -xform.origin.y; //bind is an inverse transform, so negate y

	return xform;
}

namespace {

struct RibbonSpec {
	float size;
	int sections;
	int total_segments;
	int segments_per_section;
	float depth;
	Ref<Curve> curve;
};

// One step down the ribbon. Rows run from y = depth / 2 at the top to
// y = -depth / 2, and blend between the bones of two neighboring sections.
struct RibbonRow {
	float half_width;
	float y;
	float v;
	int bone;
	int next_bone;
	float blend;
};

RibbonRow make_ribbon_row(const RibbonSpec &in_ribbon, int in_index) {
	RibbonRow row;
	row.v = in_index;
	row.v /= in_ribbon.total_segments;

	row.y = in_ribbon.depth * row.v;
	row.y = (in_ribbon.depth * 0.5) - row.y;

	row.bone = in_index / in_ribbon.segments_per_section;
	row.next_bone = MIN(in_ribbon.sections, row.bone + 1);
	row.blend = 1.0 - float(in_index % in_ribbon.segments_per_section) / float(in_ribbon.segments_per_section);

	row.half_width = in_ribbon.size * sample_width_scale(in_ribbon.curve, row.v) * 0.5;
	return row;
}

void add_ribbon_vertex(SurfaceBuilder &out_surface, const Vector3 &in_position, const Vector3 &in_normal, const RibbonRow &in_row, float in_u) {
	out_surface.add_vertex(in_position, in_normal, Vector3(0.0, 1.0, 0.0), Vector2(in_u, in_row.v));
	out_surface.add_skin(in_row.bone, in_row.next_bone, in_row.blend);
}

// A strip that lies in the XY plane and faces along z.
void add_ribbon_blade_across_x(SurfaceBuilder &out_surface, const RibbonRow &in_row) {
	add_ribbon_vertex(out_surface, Vector3(-in_row.half_width, in_row.y, 0), Vector3(0, 0, 1), in_row, 0);
	add_ribbon_vertex(out_surface, Vector3(in_row.half_width, in_row.y, 0), Vector3(0, 0, 1), in_row, 1);
}

// A strip that lies in the YZ plane and faces along x.
void add_ribbon_blade_across_z(SurfaceBuilder &out_surface, const RibbonRow &in_row) {
	add_ribbon_vertex(out_surface, Vector3(0, in_row.y, -in_row.half_width), Vector3(1, 0, 0), in_row, 0);
	add_ribbon_vertex(out_surface, Vector3(0, in_row.y, in_row.half_width), Vector3(1, 0, 0), in_row, 1);
}

} // namespace

void RibbonTrailMesh::_create_mesh_array(Array &in_arr) const {
	const bool is_cross = shape == SHAPE_CROSS;
	const int total_segments = section_segments * sections;
	const RibbonSpec ribbon = { size, sections, total_segments, section_segments, section_length * sections, curve };
	const int blades = is_cross ? 2 : 1;
	SurfaceBuilder surface((total_segments + 1) * 2 * blades, total_segments * 6 * blades, SurfaceExtras::SKIN);

	for (int j = 0; j <= total_segments; j++) {
		const RibbonRow row = make_ribbon_row(ribbon, j);
		add_ribbon_blade_across_x(surface, row);
		if (is_cross) {
			add_ribbon_blade_across_z(surface, row);
		}

		if (j > 0 && is_cross) {
			// Each row adds four vertices, so the rows below start four on.
			const int base = j * 4 - 4;
			surface.add_quad(base, base + 1, base + 4, base + 5);
			surface.add_quad(base + 2, base + 3, base + 6, base + 7);
		} else if (j > 0) {
			const int base = j * 2 - 2;
			surface.add_quad(base, base + 1, base + 2, base + 3);
		}
	}

	surface.write_arrays(in_arr);
}

void RibbonTrailMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &RibbonTrailMesh::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &RibbonTrailMesh::get_size);

	ClassRegistry::bind_method(D_METHOD("set_sections", "sections"), &RibbonTrailMesh::set_sections);
	ClassRegistry::bind_method(D_METHOD("get_sections"), &RibbonTrailMesh::get_sections);

	ClassRegistry::bind_method(D_METHOD("set_section_length", "section_length"), &RibbonTrailMesh::set_section_length);
	ClassRegistry::bind_method(D_METHOD("get_section_length"), &RibbonTrailMesh::get_section_length);

	ClassRegistry::bind_method(D_METHOD("set_section_segments", "section_segments"), &RibbonTrailMesh::set_section_segments);
	ClassRegistry::bind_method(D_METHOD("get_section_segments"), &RibbonTrailMesh::get_section_segments);

	ClassRegistry::bind_method(D_METHOD("set_curve", "curve"), &RibbonTrailMesh::set_curve);
	ClassRegistry::bind_method(D_METHOD("get_curve"), &RibbonTrailMesh::get_curve);

	ClassRegistry::bind_method(D_METHOD("set_shape", "shape"), &RibbonTrailMesh::set_shape);
	ClassRegistry::bind_method(D_METHOD("get_shape"), &RibbonTrailMesh::get_shape);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "shape", PROPERTY_HINT_ENUM, "Flat,Cross"), "set_shape", "get_shape");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "size", PROPERTY_HINT_RANGE, "0.001,100.0,0.001,or_greater,suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sections", PROPERTY_HINT_RANGE, "2,128,1"), "set_sections", "get_sections");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "section_length", PROPERTY_HINT_RANGE, "0.001,1024.0,0.001,or_greater,suffix:m"), "set_section_length", "get_section_length");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "section_segments", PROPERTY_HINT_RANGE, "1,128,1"), "set_section_segments", "get_section_segments");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_curve", "get_curve");

	BIND_ENUM_VALUE(SHAPE_FLAT)
	BIND_ENUM_VALUE(SHAPE_CROSS)
}

RibbonTrailMesh::RibbonTrailMesh() {
}

namespace {

// Where a flattened glyph outline turns into mesh vertices. One writer handles one layout.
class TextSurfaceWriter {
	// The two sides of an edge along a wall. The direction at each end can differ,
	// so a smooth curve gets a smooth normal while a corner stays sharp.
	struct WallEdge {
		Vector2 from;
		Vector2 to;
		Vector2 from_direction;
		Vector2 to_direction;
		// How far along the loop each end is, for the texture's horizontal coordinate.
		real_t from_length = 0.0;
		real_t to_length = 0.0;
	};

	SurfaceBuilder &surface;
	const TextLayout &layout;
	// Front and back faces sit half the depth either side of the glyph's plane.
	const real_t front_z;
	const real_t back_z;
	// The front face takes the top of the texture height, or all of it when there are no walls.
	const real_t front_v_top;

	Vector3 to_surface_position(const GlyphPlacement &in_glyph, const Vector2 &in_point, real_t in_z) const {
		return Vector3(in_point.x + in_glyph.pen.x + in_glyph.shift.x, -in_point.y + in_glyph.pen.y - in_glyph.shift.y, in_z);
	}

	// Spreads one texture over the bounds of the whole text.
	Vector2 to_text_uv(const Vector3 &in_position, real_t in_v_top, real_t in_v_bottom) const {
		return Vector2(
				Math::remap(in_position.x, layout.min_corner.x, layout.max_corner.x, real_t(0.0), real_t(1.0)),
				Math::remap(in_position.y, -layout.max_corner.y, -layout.min_corner.y, in_v_top, in_v_bottom));
	}

	void add_front_triangle(const GlyphPlacement &in_glyph, const Vector2 *in_corners) {
		const int first = surface.vertex_count();
		for (int i = 0; i < 3; i++) {
			const Vector3 position = to_surface_position(in_glyph, in_corners[i], front_z);
			surface.add_vertex(position, Vector3(0.0, 0.0, 1.0), Vector3(1.0, 0.0, 0.0), to_text_uv(position, front_v_top, 0.0));
		}
		surface.add_triangle(first, first + 1, first + 2);
	}

	// The back face winds the other way round so it faces backwards.
	void add_back_triangle(const GlyphPlacement &in_glyph, const Vector2 *in_corners) {
		const int first = surface.vertex_count();
		for (int i = 2; i >= 0; i--) {
			const Vector3 position = to_surface_position(in_glyph, in_corners[i], back_z);
			surface.add_vertex(position, Vector3(0.0, 0.0, -1.0), Vector3(-1.0, 0.0, 0.0), to_text_uv(position, 0.8, 0.4));
		}
		surface.add_triangle(first, first + 1, first + 2);
	}

	void add_wall_quad(const GlyphPlacement &in_glyph, const OutlineLoop &in_loop, const WallEdge &in_edge) {
		const int first = surface.vertex_count();
		const Vector3 positions[4] = {
			to_surface_position(in_glyph, in_edge.from, back_z),
			to_surface_position(in_glyph, in_edge.to, back_z),
			to_surface_position(in_glyph, in_edge.from, front_z),
			to_surface_position(in_glyph, in_edge.to, front_z),
		};
		// Walls share the texture height with the faces: the back face takes 0.4 to 0.8,
		// then the two wall bands follow. Which band is first depends on the loop's winding.
		const real_t lower_v = in_loop.counter_clockwise ? 0.8 : 0.9;
		const real_t upper_v = in_loop.counter_clockwise ? 0.9 : 1.0;
		for (int i = 0; i < 4; i++) {
			const bool at_end = (i % 2) == 1;
			const Vector2 &direction = at_end ? in_edge.to_direction : in_edge.from_direction;
			const real_t along = at_end ? in_edge.to_length : in_edge.from_length;
			const Vector2 uv(Math::remap(along, 0, in_loop.perimeter, real_t(0.0), real_t(1.0)), i < 2 ? lower_v : upper_v);
			surface.add_vertex(positions[i], Vector3(direction.y, direction.x, 0.0), Vector3(direction.x, -direction.y, 0.0), uv);
		}
		surface.add_quad(first, first + 1, first + 2, first + 3);
	}

	void add_wall_around(const GlyphPlacement &in_glyph, const OutlineLoop &in_loop) {
		const int count = in_loop.points.size();
		real_t length = 0.0;
		for (int i = 0; i < count; i++) {
			const OutlinePoint &point = in_loop.points[i];
			const OutlinePoint &previous = in_loop.points[(i == 0) ? count - 1 : i - 1];
			const OutlinePoint &next = in_loop.points[(i + 1 == count) ? 0 : i + 1];

			WallEdge edge;
			edge.from = point.position;
			edge.to = next.position;
			edge.to_direction = (next.position - point.position).normalized();
			// At a corner the wall must not blend with the edge before it.
			edge.from_direction = point.is_corner ? edge.to_direction : (point.position - previous.position).normalized();
			const real_t segment_length = (next.position - point.position).length();
			edge.from_length = length;
			edge.to_length = length + segment_length;
			add_wall_quad(in_glyph, in_loop, edge);
			length += segment_length;
		}
	}

	void add_outline(const GlyphPlacement &in_glyph) {
		const GlyphOutline &outline = *in_glyph.outline;
		for (int i = 0; i < outline.triangles.size(); i += 3) {
			const Vector2 *corners = outline.triangles.ptr() + i;
			add_front_triangle(in_glyph, corners);
			if (layout.has_depth) {
				add_back_triangle(in_glyph, corners);
			}
		}
		if (layout.has_depth) {
			for (const OutlineLoop &loop : outline.loops) {
				add_wall_around(in_glyph, loop);
			}
		}
	}

	// The box a font shows for a character it has no glyph for. It is flat, whatever the depth.
	void add_box(const GlyphPlacement &in_glyph) {
		const Vector2 &pen = in_glyph.pen;
		const Size2 &size = in_glyph.box_size;
		const Vector3 corners[4] = {
			Vector3(pen.x, pen.y, 0.0),
			Vector3(pen.x, size.y + pen.y, 0.0),
			Vector3(size.x + pen.x, size.y + pen.y, 0.0),
			Vector3(size.x + pen.x, pen.y, 0.0),
		};
		const int first = surface.vertex_count();
		for (const Vector3 &corner : corners) {
			surface.add_vertex(corner, Vector3(0.0, 0.0, 1.0), Vector3(1.0, 0.0, 0.0), to_text_uv(corner, front_v_top, 0.0));
		}
		surface.add_triangle(first, first + 1, first + 2);
		surface.add_triangle(first, first + 2, first + 3);
	}

public:
	TextSurfaceWriter(SurfaceBuilder &in_surface, const TextLayout &in_layout, real_t in_depth) :
			surface(in_surface),
			layout(in_layout),
			front_z(in_depth / 2.0),
			back_z(-in_depth / 2.0),
			front_v_top(in_layout.has_depth ? 0.4 : 1.0) {}

	void add_layout() {
		for (const GlyphPlacement &glyph : layout.glyphs) {
			if (glyph.outline != nullptr) {
				add_outline(glyph);
			} else {
				add_box(glyph);
			}
		}
		if (layout.index_count == 0) {
			// A surface with no triangles is an error, so an empty text gets one degenerate triangle.
			surface.add_vertex(Vector3(), Vector3(), Vector3(1.0, 0.0, 0.0), Vector2());
			surface.add_triangle(0, 0, 0);
		}
	}
};

BitField<TextSystem::LineBreakFlag> line_break_flags(TextSystem::AutowrapMode in_mode) {
	switch (in_mode) {
		case TextSystem::AUTOWRAP_WORD_SMART:
			return TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_ADAPTIVE | TextSystem::BREAK_MANDATORY;
		case TextSystem::AUTOWRAP_WORD:
			return TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_MANDATORY;
		case TextSystem::AUTOWRAP_ARBITRARY:
			return TextSystem::BREAK_GRAPHEME_BOUND | TextSystem::BREAK_MANDATORY;
		case TextSystem::AUTOWRAP_OFF:
			break;
	}
	return TextSystem::BREAK_MANDATORY;
}

// How far the first line sits from the text's origin, so the block hangs from the alignment edge.
float block_start_y(VerticalAlignment in_alignment, float in_total_height, real_t in_line_gap) {
	switch (in_alignment) {
		case VERTICAL_ALIGNMENT_CENTER:
			return (in_total_height - in_line_gap) / 2.0;
		case VERTICAL_ALIGNMENT_BOTTOM:
			return in_total_height - in_line_gap;
		case VERTICAL_ALIGNMENT_FILL:
		case VERTICAL_ALIGNMENT_TOP:
			break;
	}
	return 0.0;
}

// A justified line is stretched to its box, so it is centered on the origin like a centered one.
real_t line_start_x(HorizontalAlignment in_alignment, float in_line_width) {
	switch (in_alignment) {
		case HORIZONTAL_ALIGNMENT_FILL:
		case HORIZONTAL_ALIGNMENT_CENTER:
			return -in_line_width / 2.0;
		case HORIZONTAL_ALIGNMENT_RIGHT:
			return -in_line_width;
		case HORIZONTAL_ALIGNMENT_LEFT:
			break;
	}
	return 0.0;
}

} // namespace

const GlyphOutline &TextMesh::_get_outline(const Glyph &in_glyph) const {
	const GlyphOutlineKey key{ in_glyph.font_rid.get_id(), static_cast<uint32_t>(in_glyph.index) };
	const OutlineCache::Iterator cached = outline_cache.find(key);
	if (cached) {
		return cached->value;
	}
	const Dictionary contours = TS->font_get_glyph_contours(in_glyph.font_rid, in_glyph.font_size, in_glyph.index);
	// Entries of the cache never move, so layouts can keep pointers to them.
	return outline_cache.insert(key, build_glyph_outline(contours, curve_step, pixel_size))->value;
}

void TextMesh::_free_lines() const {
	for (const RID &line : lines_rid) {
		TS->free_rid(line);
	}
	lines_rid.clear();
}

void TextMesh::_shape_whole_text(const Ref<Font> &in_font) const {
	TS->shaped_text_clear(text_rid);
	TS->shaped_text_set_direction(text_rid, text_direction);

	const String &lang = language.is_empty() ? _get_locale() : language;
	const String shown_text = uppercase ? TS->string_to_upper(xl_text, lang) : xl_text;
	TS->shaped_text_add_string(text_rid, shown_text, in_font->get_rids(), font_size, in_font->get_opentype_features(), lang);

	TypedArray<Vector3i> bidi_overrides;
	if (st_parser == TextSystem::STRUCTURED_TEXT_CUSTOM) {
		ORBLIT_VIRTUAL_CALL(_structured_text_parser, st_args, shown_text, bidi_overrides);
	} else {
		bidi_overrides = TS->parse_structured_text(st_parser, st_args, shown_text);
	}
	TS->shaped_text_set_bidi_override(text_rid, bidi_overrides);
}

void TextMesh::_refresh_shaped_text(const Ref<Font> &in_font) const {
	// Another system can invalidate the shaped text or one of its lines, and then it is shaped again.
	if (!TS->shaped_text_is_ready(text_rid)) {
		dirty_text = true;
	}
	for (const RID &line : lines_rid) {
		if (!TS->shaped_text_is_ready(line)) {
			dirty_lines = true;
			break;
		}
	}

	if (dirty_text) {
		_shape_whole_text(in_font);
	} else if (dirty_font) {
		const int span_count = TS->shaped_get_span_count(text_rid);
		for (int i = 0; i < span_count; i++) {
			TS->shaped_set_span_update_font(text_rid, i, in_font->get_rids(), font_size, in_font->get_opentype_features());
		}
	}
	if (dirty_text || dirty_font) {
		dirty_text = false;
		dirty_font = false;
		dirty_lines = true;
	}
}

int TextMesh::_count_lines_to_justify() const {
	const int line_count = lines_rid.size();
	if (line_count == 1 && jst_flags.has_flag(TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE)) {
		return line_count;
	}
	if (jst_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE_WITH_VISIBLE_CHARS)) {
		for (int i = line_count - 1; i >= 0; i--) {
			if (TS->shaped_text_has_visible_chars(lines_rid[i])) {
				return i;
			}
		}
	}
	return jst_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE) ? line_count - 1 : line_count;
}

void TextMesh::_rebuild_lines() const {
	if (!dirty_lines) {
		return;
	}
	_free_lines();

	const PackedInt32Array breaks = TS->shaped_text_get_line_breaks(text_rid, width, 0, line_break_flags(autowrap_mode));
	float widest_line = 0.0;
	for (int i = 0; i < breaks.size(); i += 2) {
		const RID line = TS->shaped_text_substr(text_rid, breaks[i], breaks[i + 1] - breaks[i]);
		widest_line = MAX(widest_line, TS->shaped_text_get_width(line));
		lines_rid.push_back(line);
	}

	if (horizontal_alignment == HORIZONTAL_ALIGNMENT_FILL) {
		// With no width set, lines stretch to the widest one.
		const int justified_count = _count_lines_to_justify();
		for (int i = 0; i < justified_count; i++) {
			TS->shaped_text_fit_to_width(lines_rid[i], (width > 0) ? width : widest_line, jst_flags);
		}
	}
	dirty_lines = false;
}

void TextMesh::_place_line_glyphs(const RID &in_line, Vector2 &io_pen, TextLayout &io_layout) const {
	const Glyph *glyphs = TS->shaped_text_get_glyphs(in_line);
	const int glyph_count = TS->shaped_text_get_glyph_count(in_line);
	for (int i = 0; i < glyph_count; i++) {
		const Glyph &glyph = glyphs[i];
		const real_t advance = glyph.advance * pixel_size;
		if (glyph.index == 0) {
			// Nothing to draw, such as a space. It only moves the pen.
			io_pen.x += advance * glyph.repeat;
			continue;
		}
		if (glyph.font_rid == RID()) {
			const Size2 box_size = TS->get_hex_code_box_size(glyph.font_size, glyph.index) * pixel_size;
			for (int r = 0; r < glyph.repeat; r++) {
				io_layout.add_box(box_size, io_pen);
				io_pen.x += advance;
			}
			continue;
		}
		const GlyphOutline &outline = _get_outline(glyph);
		const Vector2 shift = Vector2(glyph.x_off, glyph.y_off) * pixel_size;
		for (int r = 0; r < glyph.repeat; r++) {
			io_layout.add_outline(outline, io_pen, shift);
			io_pen.x += advance;
		}
	}
}

TextLayout TextMesh::_layout_lines() const {
	TextLayout layout(!Math::is_zero_approx(depth));

	float total_height = 0.0;
	for (const RID &line : lines_rid) {
		total_height += (TS->shaped_text_get_size(line).y + line_spacing) * pixel_size;
	}

	const real_t line_gap = line_spacing * pixel_size;
	Vector2 pen(0, block_start_y(vertical_alignment, total_height, line_gap) + lbl_offset.y * pixel_size);
	for (const RID &line : lines_rid) {
		const float line_width = TS->shaped_text_get_width(line) * pixel_size;
		pen.x = line_start_x(horizontal_alignment, line_width);
		pen.x += lbl_offset.x * pixel_size;
		pen.y -= TS->shaped_text_get_ascent(line) * pixel_size;

		_place_line_glyphs(line, pen, layout);

		pen.y -= (TS->shaped_text_get_descent(line) + line_spacing) * pixel_size;
	}
	return layout;
}

void TextMesh::_create_mesh_array(Array &in_arr) const {
	const Ref<Font> font = _get_font_or_default();
	RETURN_IF(font.is_null());

	if (dirty_cache) {
		outline_cache.clear();
		dirty_cache = false;
	}
	_refresh_shaped_text(font);
	_rebuild_lines();

	const TextLayout layout = _layout_lines();
	SurfaceBuilder surface(layout.vertex_count, layout.index_count, SurfaceExtras::NONE);
	TextSurfaceWriter(surface, layout, depth).add_layout();
	surface.write_arrays(in_arr);
}

void TextMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_horizontal_alignment", "alignment"), &TextMesh::set_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_alignment"), &TextMesh::get_horizontal_alignment);

	ClassRegistry::bind_method(D_METHOD("set_vertical_alignment", "alignment"), &TextMesh::set_vertical_alignment);
	ClassRegistry::bind_method(D_METHOD("get_vertical_alignment"), &TextMesh::get_vertical_alignment);

	ClassRegistry::bind_method(D_METHOD("set_text", "text"), &TextMesh::set_text);
	ClassRegistry::bind_method(D_METHOD("get_text"), &TextMesh::get_text);

	ClassRegistry::bind_method(D_METHOD("set_font", "font"), &TextMesh::set_font);
	ClassRegistry::bind_method(D_METHOD("get_font"), &TextMesh::get_font);

	ClassRegistry::bind_method(D_METHOD("set_font_size", "font_size"), &TextMesh::set_font_size);
	ClassRegistry::bind_method(D_METHOD("get_font_size"), &TextMesh::get_font_size);

	ClassRegistry::bind_method(D_METHOD("set_line_spacing", "line_spacing"), &TextMesh::set_line_spacing);
	ClassRegistry::bind_method(D_METHOD("get_line_spacing"), &TextMesh::get_line_spacing);

	ClassRegistry::bind_method(D_METHOD("set_autowrap_mode", "autowrap_mode"), &TextMesh::set_autowrap_mode);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_mode"), &TextMesh::get_autowrap_mode);

	ClassRegistry::bind_method(D_METHOD("set_justification_flags", "justification_flags"), &TextMesh::set_justification_flags);
	ClassRegistry::bind_method(D_METHOD("get_justification_flags"), &TextMesh::get_justification_flags);

	ClassRegistry::bind_method(D_METHOD("set_depth", "depth"), &TextMesh::set_depth);
	ClassRegistry::bind_method(D_METHOD("get_depth"), &TextMesh::get_depth);

	ClassRegistry::bind_method(D_METHOD("set_width", "width"), &TextMesh::set_width);
	ClassRegistry::bind_method(D_METHOD("get_width"), &TextMesh::get_width);

	ClassRegistry::bind_method(D_METHOD("set_pixel_size", "pixel_size"), &TextMesh::set_pixel_size);
	ClassRegistry::bind_method(D_METHOD("get_pixel_size"), &TextMesh::get_pixel_size);

	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &TextMesh::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &TextMesh::get_offset);

	ClassRegistry::bind_method(D_METHOD("set_curve_step", "curve_step"), &TextMesh::set_curve_step);
	ClassRegistry::bind_method(D_METHOD("get_curve_step"), &TextMesh::get_curve_step);

	ClassRegistry::bind_method(D_METHOD("set_text_direction", "direction"), &TextMesh::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction"), &TextMesh::get_text_direction);

	ClassRegistry::bind_method(D_METHOD("set_language", "language"), &TextMesh::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language"), &TextMesh::get_language);

	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override", "parser"), &TextMesh::set_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override"), &TextMesh::get_structured_text_bidi_override);

	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override_options", "args"), &TextMesh::set_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override_options"), &TextMesh::get_structured_text_bidi_override_options);

	ClassRegistry::bind_method(D_METHOD("set_uppercase", "enable"), &TextMesh::set_uppercase);
	ClassRegistry::bind_method(D_METHOD("is_uppercase"), &TextMesh::is_uppercase);

	ADD_GROUP("Text", "");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text", PROPERTY_HINT_MULTILINE_TEXT, ""), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "font", PROPERTY_HINT_RESOURCE_TYPE, Font::get_static_class_name()), "set_font", "get_font");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "font_size", PROPERTY_HINT_RANGE, "1,256,1,or_greater,suffix:px"), "set_font_size", "get_font_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "horizontal_alignment", PROPERTY_HINT_ENUM, "Left,Center,Right,Fill"), "set_horizontal_alignment", "get_horizontal_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vertical_alignment", PROPERTY_HINT_ENUM, "Top,Center,Bottom"), "set_vertical_alignment", "get_vertical_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "uppercase"), "set_uppercase", "is_uppercase");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "line_spacing", PROPERTY_HINT_NONE, "suffix:px"), "set_line_spacing", "get_line_spacing");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_mode", PROPERTY_HINT_ENUM, "Off,Arbitrary,Word,Word (Smart)"), "set_autowrap_mode", "get_autowrap_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "justification_flags", PROPERTY_HINT_FLAGS, "Kashida Justification:1,Word Justification:2,Justify Only After Last Tab:8,Skip Last Line:32,Skip Last Line With Visible Characters:64,Do Not Skip Single Line:128"), "set_justification_flags", "get_justification_flags");

	ADD_GROUP("Mesh", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pixel_size", PROPERTY_HINT_RANGE, "0.0001,128,0.0001,suffix:m"), "set_pixel_size", "get_pixel_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "curve_step", PROPERTY_HINT_RANGE, "0.1,10,0.1,suffix:px"), "set_curve_step", "get_curve_step");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "depth", PROPERTY_HINT_RANGE, "0.0,100.0,0.001,or_greater,suffix:m"), "set_depth", "get_depth");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width", PROPERTY_HINT_NONE, "suffix:px"), "set_width", "get_width");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:px"), "set_offset", "get_offset");

	ADD_GROUP("BiDi", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_direction", PROPERTY_HINT_ENUM, "Auto,Left-to-Right,Right-to-Left"), "set_text_direction", "get_text_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), "set_language", "get_language");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "structured_text_bidi_override", PROPERTY_HINT_ENUM, "Default,URI,File,Email,List,None,Custom"), "set_structured_text_bidi_override", "get_structured_text_bidi_override");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "structured_text_bidi_override_options"), "set_structured_text_bidi_override_options", "get_structured_text_bidi_override_options");
}

void TextMesh::_notification(int in_what) {
	switch (in_what) {
		case MainLoop::NOTIFICATION_TRANSLATION_CHANGED: {
			// Language update might change the appearance of some characters.
			xl_text = tr(text);
			dirty_text = true;
			request_update();
		} break;
	}
}

TextMesh::TextMesh() {
	primitive_type = PRIMITIVE_TRIANGLES;
	text_rid = TS->create_shaped_text();
}

TextMesh::~TextMesh() {
	_free_lines();
	TS->free_rid(text_rid);
}

void TextMesh::set_horizontal_alignment(HorizontalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	if (horizontal_alignment != in_alignment) {
		if (horizontal_alignment == HORIZONTAL_ALIGNMENT_FILL || in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
			dirty_lines = true;
		}
		horizontal_alignment = in_alignment;
		request_update();
	}
}

HorizontalAlignment TextMesh::get_horizontal_alignment() const {
	return horizontal_alignment;
}

void TextMesh::set_vertical_alignment(VerticalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	if (vertical_alignment != in_alignment) {
		vertical_alignment = in_alignment;
		request_update();
	}
}

VerticalAlignment TextMesh::get_vertical_alignment() const {
	return vertical_alignment;
}

void TextMesh::set_text(const String &in_string_arg) {
	if (text != in_string_arg) {
		text = in_string_arg;
		xl_text = tr(text);
		dirty_text = true;
		request_update();
	}
}

String TextMesh::get_text() const {
	return text;
}

void TextMesh::_font_changed() {
	dirty_font = true;
	dirty_cache = true;
	member_callable(static_cast<PrimitiveMesh *>(this), &PrimitiveMesh::request_update).call_deferred();
}

void TextMesh::set_font(const Ref<Font> &in_font) {
	if (font_override != in_font) {
		const Callable font_changed = member_callable(this, &TextMesh::_font_changed);

		if (font_override.is_valid()) {
			font_override->disconnect_changed(font_changed);
		}
		font_override = in_font;
		dirty_font = true;
		dirty_cache = true;
		if (font_override.is_valid()) {
			font_override->connect_changed(font_changed);
		}
		request_update();
	}
}

Ref<Font> TextMesh::get_font() const {
	return font_override;
}

Ref<Font> TextMesh::_get_font_or_default() const {
	if (font_override.is_valid()) {
		return font_override;
	}

	ThemeDB *theme_db = ThemeDB::get_singleton();
	const StringName font_item = "font";
	Vector<StringName> type_names;
	theme_db->get_native_type_dependencies(get_class_name(), type_names);

	ThemeContext *global_context = theme_db->get_default_theme_context();
	Vector<Ref<Theme>> themes = global_context->get_themes();
	if (Engine::get_singleton()->is_editor_hint()) {
		// In the editor the project's own theme is looked at before the default ones.
		themes.insert(0, theme_db->get_project_theme());
	}

	for (const Ref<Theme> &theme : themes) {
		if (theme.is_null()) {
			continue;
		}
		for (const StringName &type_name : type_names) {
			if (theme->has_font(font_item, type_name)) {
				return theme->get_font(font_item, type_name);
			}
		}
	}
	return global_context->get_fallback_theme()->get_font(font_item, StringName());
}

void TextMesh::set_font_size(int in_size_arg) {
	if (font_size != in_size_arg) {
		font_size = CLAMP(in_size_arg, 1, 127);
		dirty_font = true;
		dirty_cache = true;
		request_update();
	}
}

int TextMesh::get_font_size() const {
	return font_size;
}

void TextMesh::set_line_spacing(float in_line_spacing) {
	if (line_spacing != in_line_spacing) {
		line_spacing = in_line_spacing;
		request_update();
	}
}

float TextMesh::get_line_spacing() const {
	return line_spacing;
}

void TextMesh::set_autowrap_mode(TextSystem::AutowrapMode in_mode) {
	if (autowrap_mode != in_mode) {
		autowrap_mode = in_mode;
		dirty_lines = true;
		request_update();
	}
}

TextSystem::AutowrapMode TextMesh::get_autowrap_mode() const {
	return autowrap_mode;
}

void TextMesh::set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg) {
	if (jst_flags != in_flags_arg) {
		jst_flags = in_flags_arg;
		dirty_lines = true;
		request_update();
	}
}

BitField<TextSystem::JustificationFlag> TextMesh::get_justification_flags() const {
	return jst_flags;
}

void TextMesh::set_depth(real_t in_depth) {
	if (depth != in_depth) {
		depth = MAX(in_depth, 0.0);
		request_update();
	}
}

real_t TextMesh::get_depth() const {
	return depth;
}

void TextMesh::set_width(real_t in_width_arg) {
	if (width != in_width_arg) {
		width = in_width_arg;
		dirty_lines = true;
		request_update();
	}
}

real_t TextMesh::get_width() const {
	return width;
}

void TextMesh::set_pixel_size(real_t in_amount) {
	if (pixel_size != in_amount) {
		pixel_size = CLAMP(in_amount, 0.0001, 128.0);
		dirty_cache = true;
		request_update();
	}
}

real_t TextMesh::get_pixel_size() const {
	return pixel_size;
}

void TextMesh::set_offset(const Point2 &in_offset_arg) {
	if (lbl_offset != in_offset_arg) {
		lbl_offset = in_offset_arg;
		request_update();
	}
}

Point2 TextMesh::get_offset() const {
	return lbl_offset;
}

void TextMesh::set_curve_step(real_t in_step_arg) {
	if (curve_step != in_step_arg) {
		curve_step = CLAMP(in_step_arg, 0.1, 10.0);
		dirty_cache = true;
		request_update();
	}
}

real_t TextMesh::get_curve_step() const {
	return curve_step;
}

void TextMesh::set_text_direction(TextSystem::Direction in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (text_direction != in_text_direction) {
		text_direction = in_text_direction;
		dirty_text = true;
		request_update();
	}
}

TextSystem::Direction TextMesh::get_text_direction() const {
	return text_direction;
}

void TextMesh::set_language(const String &in_language) {
	if (language != in_language) {
		language = in_language;
		dirty_text = true;
		request_update();
	}
}

String TextMesh::get_language() const {
	return language;
}

void TextMesh::set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser) {
	if (st_parser != in_parser) {
		st_parser = in_parser;
		dirty_text = true;
		request_update();
	}
}

TextSystem::StructuredTextParser TextMesh::get_structured_text_bidi_override() const {
	return st_parser;
}

void TextMesh::set_structured_text_bidi_override_options(const Array &in_args) {
	if (st_args != in_args) {
		st_args = Array(in_args);
		dirty_text = true;
		request_update();
	}
}

Array TextMesh::get_structured_text_bidi_override_options() const {
	return Array(st_args);
}

void TextMesh::set_uppercase(bool in_uppercase) {
	if (uppercase != in_uppercase) {
		uppercase = in_uppercase;
		dirty_text = true;
		request_update();
	}
}

bool TextMesh::is_uppercase() const {
	return uppercase;
}
