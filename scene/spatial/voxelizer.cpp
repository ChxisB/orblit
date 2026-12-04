/**************************************************************************/
/*  voxelizer.cpp                                                         */

#include "voxelizer.h"

#include "core/config/project_settings.h"
#include "core/io/image.h"
#include "core/math/geometry_spatial.h"
#include "scene/resources/material.h"
#include "scene/resources/texture.h"

static AABB get_octant(const AABB &in_aabb, int in_octant) {
	AABB octant = in_aabb;
	octant.size *= 0.5;
	for (int axis = 0; axis < 3; axis++) {
		if (in_octant & (1 << axis)) {
			octant.position[axis] += octant.size[axis];
		}
	}
	return octant;
}

static bool touches(const AABB &in_aabb, const Vector3 *in_vertices) {
	const Vector3 half = in_aabb.size * 0.5;
	return Geometry3D::triangle_box_overlap(in_aabb.position + half, half, in_vertices);
}

void Voxelizer::Sample::add(const Sample &in_other) {
	albedo += in_other.albedo;
	emission += in_other.emission;
	normal += in_other.normal;
	alpha += in_other.alpha;
}

void Voxelizer::Sample::scale(float in_factor) {
	albedo *= in_factor;
	emission *= in_factor;
	normal *= in_factor;
	alpha *= in_factor;
}

void Voxelizer::Face::interpolate(const Vector3 &in_point, Vector2 &r_uv, Vector3 &r_normal) const {
	// A corner takes its own values exactly, and a face with no area has nothing to blend.
	for (int i = 0; i < 3; i++) {
		if (in_point.is_equal_approx(vertices[i])) {
			r_uv = uvs[i];
			r_normal = normals[i];
			return;
		}
	}

	const Vector3 v0 = vertices[1] - vertices[0];
	const Vector3 v1 = vertices[2] - vertices[0];
	const Vector3 v2 = in_point - vertices[0];
	const real_t d00 = v0.dot(v0);
	const real_t d01 = v0.dot(v1);
	const real_t d11 = v1.dot(v1);
	const real_t d20 = v2.dot(v0);
	const real_t d21 = v2.dot(v1);
	const real_t denominator = d00 * d11 - d01 * d01;
	if (denominator == 0) {
		r_uv = uvs[0];
		r_normal = normals[0];
		return;
	}
	const real_t v = (d11 * d20 - d01 * d21) / denominator;
	const real_t w = (d00 * d21 - d01 * d20) / denominator;
	const real_t u = 1.0f - v - w;

	r_uv = uvs[0] * u + uvs[1] * v + uvs[2] * w;
	r_normal = (normals[0] * u + normals[1] * v + normals[2] * w).normalized();
}

bool Voxelizer::Progress::advance() {
	current++;
	return report == nullptr || (current & 2047) != 1 || !report(current, total);
}

// The face's color, light and normal at one point, weighted as one whole sample.
Voxelizer::Sample Voxelizer::_sample_point(const Face &in_face, const Vector3 &in_point) {
	Vector2 uv;
	Sample sample;
	in_face.interpolate(in_point, uv, sample.normal);
	if (sample.normal == Vector3()) { // The mesh may carry no normals.
		sample.normal = in_face.plane.normal;
	}
	const int x = CLAMP(int(Math::fposmod(uv.x, (real_t)1.0) * TEXTURE_SIZE), 0, TEXTURE_SIZE - 1);
	const int y = CLAMP(int(Math::fposmod(uv.y, (real_t)1.0) * TEXTURE_SIZE), 0, TEXTURE_SIZE - 1);
	const int texel = y * TEXTURE_SIZE + x;
	sample.albedo = in_face.material->albedo[texel];
	sample.emission = in_face.material->emission[texel];
	sample.alpha = 1.0;
	return sample;
}

// Averages the face over columns that cross the cell along the axis it is most square to.
Voxelizer::Sample Voxelizer::_sample_cell(const Face &in_face, const AABB &in_aabb) {
	const int axis = in_face.axis;
	const Face3 triangle(in_face.vertices[0], in_face.vertices[1], in_face.vertices[2]);

	Vector3 depth;
	depth[axis] = in_aabb.size[axis];
	Vector3 step_u;
	step_u[(axis + 1) % 3] = in_aabb.size[(axis + 1) % 3] / real_t(SCAN_COLUMNS);
	Vector3 step_v;
	step_v[(axis + 2) % 3] = in_aabb.size[(axis + 2) % 3] / real_t(SCAN_COLUMNS);

	Sample total;
	for (int i = 0; i < SCAN_COLUMNS * SCAN_COLUMNS; i++) {
		const Vector3 from = in_aabb.position + real_t(i / SCAN_COLUMNS) * step_u + real_t(i % SCAN_COLUMNS) * step_v;
		if (!touches(AABB(from, from + step_u + step_v + depth - from), in_face.vertices)) {
			continue;
		}

		// The ray reaches a cell's depth past each end, to avoid missing the plane.
		Vector3 ray_from = from + (step_u + step_v) * 0.5 - depth;
		Vector3 ray_to = ray_from + depth * 2;
		if (in_face.plane.normal.dot(ray_from - ray_to) < 0) {
			SWAP(ray_from, ray_to);
		}
		Vector3 hit;
		if (!in_face.plane.intersects_segment(ray_from, ray_to, &hit)) {
			const bool from_is_nearer = Math::abs(in_face.plane.distance_to(ray_from)) < Math::abs(in_face.plane.distance_to(ray_to));
			hit = in_face.plane.project(from_is_nearer ? ray_from : ray_to);
		}
		total.add(_sample_point(in_face, triangle.get_closest_point_to(hit)));
	}

	// A face that slips between every column is read once, near the middle of the cell.
	if (total.alpha == 0) {
		total = _sample_point(in_face, triangle.get_closest_point_to(in_aabb.get_center()));
	}
	total.scale(1.0 / (SCAN_COLUMNS * SCAN_COLUMNS));
	return total;
}

uint32_t Voxelizer::_ensure_child(uint32_t in_parent, int in_octant, const Vector3i &in_position) {
	if (cells[in_parent].children[in_octant] == CHILD_EMPTY) {
		Cell child;
		child.level = cells[in_parent].level + 1;
		child.x = in_position.x;
		child.y = in_position.y;
		child.z = in_position.z;
		cells[in_parent].children[in_octant] = cells.size();
		cells.push_back(child);
	}
	return cells[in_parent].children[in_octant];
}

// Walks down the octree to every leaf the face touches, creating cells on the way.
void Voxelizer::_plot_face(uint32_t in_cell, const Vector3i &in_position, const Face &in_face, const AABB &in_aabb) {
	const int level = cells[in_cell].level;
	if (level == cell_subdiv) {
		cells[in_cell].value.add(_sample_cell(in_face, in_aabb));
		return;
	}

	const int half = (1 << cell_subdiv) >> (level + 1);
	for (int octant = 0; octant < 8; octant++) {
		const Vector3i position = in_position + Vector3i(octant & 1, (octant >> 1) & 1, (octant >> 2) & 1) * half;
		if (position.x >= axis_cell_size[0] || position.y >= axis_cell_size[1] || position.z >= axis_cell_size[2]) {
			continue;
		}
		const AABB aabb = get_octant(in_aabb, octant);
		if (touches(aabb, in_face.vertices)) {
			_plot_face(_ensure_child(in_cell, octant, position / half), position, in_face, aabb);
		}
	}
}

Vector<Color> Voxelizer::_get_bake_texture(const Ref<Image> &in_image, const Color &in_color_mul, const Color &in_color_add) {
	Vector<Color> texels;
	texels.resize(TEXTURE_SIZE * TEXTURE_SIZE);
	if (in_image.is_null() || in_image->is_empty()) {
		texels.fill(in_color_add);
		return texels;
	}
	Ref<Image> image = in_image->duplicate();
	if (image->is_compressed()) {
		image->decompress();
	}
	image->convert(Image::FORMAT_RGBA8);
	image->resize(TEXTURE_SIZE, TEXTURE_SIZE, Image::INTERPOLATE_CUBIC);

	const Vector<uint8_t> bytes = image->get_data();
	const uint8_t *r = bytes.ptr();
	Color *w = texels.ptrw();
	for (int i = 0; i < texels.size(); i++) {
		const Color source = Color(r[i * 4 + 0] / 255.0, r[i * 4 + 1] / 255.0, r[i * 4 + 2] / 255.0, r[i * 4 + 3] / 255.0).srgb_to_linear();
		w[i].r = source.r * in_color_mul.r + in_color_add.r;
		w[i].g = source.g * in_color_mul.g + in_color_add.g;
		w[i].b = source.b * in_color_mul.b + in_color_add.b;
		w[i].a = source.a;
	}
	return texels;
}

Vector<Color> Voxelizer::_bake_albedo(const Ref<BaseMaterial3D> &in_material) {
	if (in_material.is_null()) {
		return _get_bake_texture(Ref<Image>(), Color(0, 0, 0), Color(1, 1, 1));
	}
	const Color color = in_material->get_albedo().srgb_to_linear();
	const Ref<Texture2D> texture = in_material->get_texture(BaseMaterial3D::TEXTURE_ALBEDO);
	const Ref<Image> image = texture.is_valid() ? texture->get_image() : Ref<Image>();
	// No texture, or one with nothing to read, bakes as the plain color.
	if (image.is_null() || image->is_empty()) {
		return _get_bake_texture(Ref<Image>(), Color(1, 1, 1), color);
	}
	return _get_bake_texture(image, color, Color(0, 0, 0));
}

Vector<Color> Voxelizer::_bake_emission(const Ref<BaseMaterial3D> &in_material) const {
	if (in_material.is_null() || !in_material->get_feature(BaseMaterial3D::FEATURE_EMISSION)) {
		return _get_bake_texture(Ref<Image>(), Color(0, 0, 0), Color(0, 0, 0));
	}
	float energy = in_material->get_emission_energy_multiplier() * exposure_normalization;
	if (GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units")) {
		energy *= in_material->get_emission_intensity();
	}
	const Color color = in_material->get_emission().srgb_to_linear() * energy;

	Ref<Image> image;
	const Ref<Texture2D> texture = in_material->get_texture(BaseMaterial3D::TEXTURE_EMISSION);
	if (texture.is_valid()) {
		image = texture->get_image();
	}
	if (in_material->get_emission_operator() == BaseMaterial3D::EMISSION_OP_ADD) {
		return _get_bake_texture(image, Color(1, 1, 1) * energy, color);
	}
	return _get_bake_texture(image, color, Color(0, 0, 0));
}

// Reading textures this way is approximate, and copes poorly with some compressed formats.
const Voxelizer::MaterialCache &Voxelizer::_get_material_cache(const Ref<Material> &in_material) {
	// Any other kind of material reads the same as having none.
	const Ref<BaseMaterial3D> base = in_material;
	const Ref<Material> key = base;
	HashMap<Ref<Material>, MaterialCache>::Iterator found = material_cache.find(key);
	if (!found) {
		MaterialCache cache;
		cache.albedo = _bake_albedo(base);
		cache.emission = _bake_emission(base);
		found = material_cache.insert(key, cache);
	}
	return found->value;
}

int Voxelizer::get_bake_steps(Ref<Mesh> &in_mesh) const {
	int total = 0;
	for (int i = 0; i < in_mesh->get_surface_count(); i++) {
		if (in_mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const Array arrays = in_mesh->surface_get_arrays(i);
		const Vector<Vector3> vertices = arrays[Mesh::ARRAY_VERTEX];
		const Vector<int> index = arrays[Mesh::ARRAY_INDEX];
		total += (index.is_empty() ? vertices.size() : index.size()) / 3;
	}
	return total;
}

bool Voxelizer::_plot_surface(const Array &in_arrays, const Transform3D &in_xform, const MaterialCache &in_material, Progress &io_progress) {
	const Vector<Vector3> vertices = in_arrays[Mesh::ARRAY_VERTEX];
	const Vector<Vector3> normals = in_arrays[Mesh::ARRAY_NORMAL];
	const Vector<Vector2> uvs = in_arrays[Mesh::ARRAY_TEX_UV];
	const Vector<int> index = in_arrays[Mesh::ARRAY_INDEX];
	const Basis normal_xform = in_xform.basis.inverse().transposed();
	const int face_count = (index.is_empty() ? vertices.size() : index.size()) / 3;

	for (int i = 0; i < face_count; i++) {
		if (!io_progress.advance()) {
			return false;
		}
		Face face;
		face.material = &in_material;
		for (int k = 0; k < 3; k++) {
			const int corner = index.is_empty() ? i * 3 + k : index[i * 3 + k];
			face.vertices[k] = in_xform.xform(vertices[corner]);
			if (!uvs.is_empty()) {
				face.uvs[k] = uvs[corner];
			}
			if (!normals.is_empty()) {
				face.normals[k] = normal_xform.xform(normals[corner]).normalized();
			}
		}
		if (!touches(original_bounds, face.vertices)) {
			continue;
		}
		face.plane = Plane(face.vertices[0], face.vertices[1], face.vertices[2]);
		face.axis = face.plane.normal.abs().max_axis_index();
		_plot_face(0, Vector3i(), face, po2_bounds);
	}
	return true;
}

Voxelizer::BakeResult Voxelizer::plot_mesh(const Transform3D &in_xform, Ref<Mesh> &in_mesh, const Vector<Ref<Material>> &in_materials, const Ref<Material> &in_override_material, BakeStepFunc in_bake_step_function) {
	RETURN_VALUE_IF_MSG(!in_xform.is_finite(), BAKE_RESULT_INVALID_PARAMETER, "Invalid mesh bake transform.");

	Progress progress;
	progress.report = in_bake_step_function;
	progress.total = get_bake_steps(in_mesh);

	for (int i = 0; i < in_mesh->get_surface_count(); i++) {
		if (in_mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		Ref<Material> material = in_override_material;
		if (material.is_null() && i < in_materials.size()) {
			material = in_materials[i];
		}
		if (material.is_null()) {
			material = in_mesh->surface_get_material(i);
		}
		if (!_plot_surface(in_mesh->surface_get_arrays(i), in_xform, _get_material_cache(material), progress)) {
			return BAKE_RESULT_CANCELLED;
		}
	}
	return BAKE_RESULT_OK;
}

// Orders cells by level first, as the compute passes work one level at a time, and by Z least.
void Voxelizer::_sort() {
	struct CellKey {
		uint64_t order = 0;
		uint32_t index = 0;

		bool operator<(const CellKey &in_other) const { return order < in_other.order; }
	};

	LocalVector<CellKey> keys;
	keys.resize(cells.size());
	for (uint32_t i = 0; i < cells.size(); i++) {
		const Cell &cell = cells[i];
		keys[i].order = uint64_t(cell.level) << 48 | uint64_t(cell.x) << 32 | uint64_t(cell.y) << 16 | uint64_t(cell.z);
		keys[i].index = i;
	}
	keys.sort();

	LocalVector<uint32_t> moved_to;
	moved_to.resize(cells.size());
	for (uint32_t i = 0; i < cells.size(); i++) {
		moved_to[keys[i].index] = i;
	}

	LocalVector<Cell> ordered;
	ordered.resize(cells.size());
	for (uint32_t i = 0; i < cells.size(); i++) {
		ordered[i] = cells[keys[i].index];
		for (uint32_t &child : ordered[i].children) {
			if (child != CHILD_EMPTY) {
				child = moved_to[child];
			}
		}
	}
	cells = ordered;
	sorted = true;
}

// Turns leaf sums into averages, and gives every parent the coverage of its children.
void Voxelizer::_fixup_plot(uint32_t in_cell) {
	Cell &cell = cells[in_cell];
	Sample &value = cell.value;
	if (cell.level == cell_subdiv) {
		leaf_voxel_count++;
		value.albedo /= value.alpha;
		value.emission /= value.alpha;
		value.normal /= value.alpha;
		// Normals that nearly cancel out point nowhere in particular.
		if (value.normal.length() < 0.01f) {
			value.normal = Vector3();
		} else {
			value.normal.normalize();
		}
		value.alpha = 1.0;
		return;
	}

	float coverage = 0;
	for (const uint32_t child : cell.children) {
		if (child != CHILD_EMPTY) {
			_fixup_plot(child);
			coverage += cells[child].value.alpha;
		}
	}
	value = Sample();
	value.alpha = coverage / 8.0;
}

void Voxelizer::begin_bake(int in_subdiv, const AABB &in_bounds, float in_exposure_normalization) {
	sorted = false;
	original_bounds = in_bounds;
	cell_subdiv = in_subdiv;
	exposure_normalization = in_exposure_normalization;
	cells.clear();
	cells.resize(1);
	material_cache.clear();
	leaf_voxel_count = 0;

	// The octree is a cube as wide as the longest side. A shorter side uses only the cells it needs.
	const int longest_axis = in_bounds.get_longest_axis_index();
	const real_t side = in_bounds.size[longest_axis];
	po2_bounds = in_bounds;
	for (int i = 0; i < 3; i++) {
		int count = 1 << cell_subdiv;
		for (real_t length = side; count > 1 && length / 2.0 >= in_bounds.size[i]; length /= 2.0) {
			count >>= 1;
		}
		axis_cell_size[i] = count;
		po2_bounds.size[i] = side;
	}

	Transform3D to_bounds;
	to_bounds.basis.scale(Vector3(side, side, side));
	to_bounds.origin = po2_bounds.position;

	const int resolution = axis_cell_size[longest_axis];
	Transform3D to_grid;
	to_grid.basis.scale(Vector3(resolution, resolution, resolution));

	to_cell_space = to_grid * to_bounds.affine_inverse();
}

void Voxelizer::end_bake() {
	if (!sorted) {
		_sort();
	}
	_fixup_plot(0);
}

int Voxelizer::get_voxel_gi_octree_depth() const {
	return cell_subdiv;
}

Vector3i Voxelizer::get_voxel_gi_octree_size() const {
	return Vector3i(axis_cell_size[0], axis_cell_size[1], axis_cell_size[2]);
}

int Voxelizer::get_voxel_gi_cell_count() const {
	return cells.size();
}

// Eight child indices for each cell.
Vector<uint8_t> Voxelizer::get_voxel_gi_octree_cells() const {
	Vector<uint8_t> data;
	data.resize(sizeof(uint32_t) * 8 * cells.size());
	uint8_t *w = data.ptrw();
	for (uint32_t i = 0; i < cells.size(); i++) {
		memcpy(w + i * sizeof(cells[i].children), cells[i].children, sizeof(cells[i].children));
	}
	return data;
}

static uint32_t pack_unorm8(float in_value) {
	return uint32_t(CLAMP(in_value * 255.0, 0, 255));
}

static uint32_t pack_snorm8(real_t in_value) {
	return uint8_t(int8_t(CLAMP(in_value * 127.0, -128, 127)));
}

// Four words for each cell: position, color with coverage, light as RGBE9995 and normal.
Vector<uint8_t> Voxelizer::get_voxel_gi_data_cells() const {
	Vector<uint8_t> data;
	data.resize(sizeof(uint32_t) * 4 * cells.size());
	uint32_t *words = reinterpret_cast<uint32_t *>(data.ptrw());
	for (uint32_t i = 0; i < cells.size(); i++) {
		const Cell &cell = cells[i];
		const Color &albedo = cell.value.albedo;
		const Vector3 normal = cell.value.normal.normalized();
		words[i * 4 + 0] = uint32_t(cell.x) | uint32_t(cell.y) << 11 | uint32_t(cell.z) << 21;
		words[i * 4 + 1] = pack_unorm8(albedo.r) | pack_unorm8(albedo.g) << 8 | pack_unorm8(albedo.b) << 16 | pack_unorm8(cell.value.alpha) << 24;
		words[i * 4 + 2] = cell.value.emission.to_rgbe9995();
		words[i * 4 + 3] = pack_snorm8(normal.x) | pack_snorm8(normal.y) << 8 | pack_snorm8(normal.z) << 16;
	}
	return data;
}

// There is always one more level than there are subdivisions.
Vector<int> Voxelizer::get_voxel_gi_level_cell_count() const {
	Vector<int> counts;
	counts.resize(cell_subdiv + 1);
	counts.fill(0);
	int *w = counts.ptrw();
	for (const Cell &cell : cells) {
		w[cell.level]++;
	}
	return counts;
}

namespace {

constexpr float FAR_AWAY = 1e20f;

// Squared distance transform along one line, as laid out at https://prideout.net/blog/distance_fields/
struct LineTransform {
	LocalVector<float> distances;
	LocalVector<int> parabolas;
	LocalVector<float> borders;

	void run(float *io_values, uint32_t in_stride, int in_count) {
		distances.resize(in_count);
		parabolas.resize(in_count);
		borders.resize(in_count + 1);
		const auto meet = [&](int in_q, int in_p) -> float {
			return ((io_values[in_q * in_stride] + in_q * in_q) - (io_values[in_p * in_stride] + in_p * in_p)) / (2 * in_q - 2 * in_p);
		};

		int k = 0;
		parabolas[0] = 0;
		borders[0] = -FAR_AWAY;
		borders[1] = FAR_AWAY;
		for (int q = 1; q < in_count; q++) {
			float start = meet(q, parabolas[k]);
			while (start <= borders[k]) {
				k--;
				start = meet(q, parabolas[k]);
			}
			k++;
			parabolas[k] = q;
			borders[k] = start;
			borders[k + 1] = FAR_AWAY;
		}

		k = 0;
		for (int q = 0; q < in_count; q++) {
			while (borders[k + 1] < q) {
				k++;
			}
			const int offset = q - parabolas[k];
			distances[q] = offset * offset + io_values[parabolas[k] * in_stride];
		}
		for (int i = 0; i < in_count; i++) {
			io_values[i * in_stride] = distances[i];
		}
	}
};

} // namespace

// Distance from every voxel to the nearest solid one, a byte each, with zero for solid.
Voxelizer::BakeResult Voxelizer::get_sdf_3d_image(Vector<uint8_t> &r_image, BakeStepFunc in_bake_step_function) const {
	const Vector3i size = get_voxel_gi_octree_size();
	const uint32_t row = size.x;
	const uint32_t slice = row * size.y;

	LocalVector<float> field;
	field.resize(slice * size.z);
	for (float &value : field) {
		value = FAR_AWAY;
	}
	for (const Cell &cell : cells) {
		if (cell.level == cell_subdiv) {
			field[cell.x + cell.y * row + cell.z * slice] = 0;
		}
	}

	// One pass along each axis, over every line that runs that way.
	struct Pass {
		int outer_count;
		int inner_count;
		uint32_t outer_stride;
		uint32_t inner_stride;
		uint32_t line_stride;
		int line_length;
	};
	const Pass passes[] = {
		{ size.x, size.y, 1, row, slice, size.z },
		{ size.x, size.z, 1, slice, row, size.y },
		{ size.y, size.z, row, slice, 1, size.x },
	};

	LineTransform line;
	const int total = size.x * 2 + size.y;
	int current = 0;
	for (const Pass &pass : passes) {
		for (int i = 0; i < pass.outer_count; i++, current++) {
			if (in_bake_step_function && in_bake_step_function(current, total)) {
				return BAKE_RESULT_CANCELLED;
			}
			for (int j = 0; j < pass.inner_count; j++) {
				line.run(&field[i * pass.outer_stride + j * pass.inner_stride], pass.line_stride, pass.line_length);
			}
		}
	}

	r_image.resize(field.size());
	uint8_t *w = r_image.ptrw();
	for (uint32_t i = 0; i < field.size(); i++) {
		const uint32_t distance = uint32_t(Math::sqrt(field[i]));
		w[i] = distance == 0 ? 0 : MIN(distance, 254u) + 1;
	}
	return BAKE_RESULT_OK;
}

// A cube from -1 to 1, unshaded and colored by its instance.
static Ref<ArrayMesh> make_debug_cube() {
	static constexpr int CORNERS[] = { 0, 1, 2, 2, 3, 0 };
	Vector<Vector3> vertices;
	for (int side = 0; side < 6; side++) {
		Vector3 quad[4];
		for (int j = 0; j < 4; j++) {
			real_t v[3] = { 1.0, real_t(1 - 2 * ((j >> 1) & 1)), 0.0 };
			v[2] = v[1] * (1 - 2 * (j & 1));
			// The far three sides mirror the near three, wound the other way.
			for (int k = 0; k < 3; k++) {
				quad[side < 3 ? j : 3 - j][(side + k) % 3] = side < 3 ? v[k] : -v[k];
			}
		}
		for (const int corner : CORNERS) {
			vertices.push_back(quad[corner]);
		}
	}
	Vector<Color> colors;
	colors.resize(vertices.size());
	colors.fill(Color(1, 1, 1, 1));

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_COLOR] = colors;

	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_flag(StandardMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
	material->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	material->set_albedo(Color(1, 1, 1, 1));

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	mesh->surface_set_material(0, material);
	return mesh;
}

// One cube for each leaf, in the color that was baked into it.
void Voxelizer::_place_debug_cubes(uint32_t in_cell, const AABB &in_aabb, const Ref<MultiMesh> &in_multimesh, int &io_count) const {
	const Cell &cell = cells[in_cell];
	if (cell.level == cell_subdiv) {
		Transform3D xform;
		xform.basis.scale(in_aabb.size * 0.5);
		xform.origin = in_aabb.get_center();
		const Color &albedo = cell.value.albedo;
		in_multimesh->set_instance_transform(io_count, xform);
		in_multimesh->set_instance_color(io_count, Color(albedo.r, albedo.g, albedo.b));
		io_count++;
		return;
	}
	for (int octant = 0; octant < 8; octant++) {
		if (cell.children[octant] != CHILD_EMPTY) {
			_place_debug_cubes(cell.children[octant], get_octant(in_aabb, octant), in_multimesh, io_count);
		}
	}
}

Ref<MultiMesh> Voxelizer::create_debug_multimesh() const {
	Ref<MultiMesh> multimesh;
	multimesh.instantiate();
	multimesh->set_transform_format(MultiMesh::TRANSFORM_3D);
	multimesh->set_use_colors(true);
	multimesh->set_instance_count(leaf_voxel_count);
	multimesh->set_mesh(make_debug_cube());

	int count = 0;
	_place_debug_cubes(0, po2_bounds, multimesh, count);
	return multimesh;
}

Transform3D Voxelizer::get_to_cell_space_xform() const {
	return to_cell_space;
}
