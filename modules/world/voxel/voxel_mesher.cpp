/**************************************************************************/
/*  voxel_mesher.cpp                                                      */

#include "voxel_mesher.h"

#include "core/containers/hashfuncs.h"

// Corners of a cell number x as bit 0, y as bit 1 and z as bit 2. The first four edges run
// along x, the next four along y and the last four along z.
static constexpr int EDGES[12][2] = {
	{ 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 },
	{ 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 },
	{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }
};

static Vector3 corner_position(int in_corner) {
	return Vector3(in_corner & 1, (in_corner >> 1) & 1, (in_corner >> 2) & 1);
}

Vector3 VoxelMesher::jitter_offset(const Vector3i &in_cell) {
	uint32_t h = hash_murmur3_one_32(uint32_t(in_cell.x));
	h = hash_murmur3_one_32(uint32_t(in_cell.y), h);
	h = hash_murmur3_one_32(uint32_t(in_cell.z), h);
	Vector3 offset;
	for (int axis = 0; axis < 3; axis++) {
		h = hash_fmix32(h + 0x9E3779B9u);
		// The top 24 bits fill a float exactly, so the result is in [-0.5, 0.5).
		offset[axis] = float(h >> 8) / float(1 << 24) - 0.5f;
	}
	return offset;
}

void VoxelMesher::add_cell_vertex(int in_x_arg, int in_y_arg, int in_z) {
	int16_t corners[8];
	int solid = 0;
	for (int i = 0; i < 8; i++) {
		corners[i] = sample(in_x_arg + (i & 1), in_y_arg + ((i >> 1) & 1), in_z + ((i >> 2) & 1));
		solid += corners[i] < 0 ? 1 : 0;
	}
	if (solid == 0 || solid == 8) {
		return;
	}
	Vector3 sum;
	int crossings = 0;
	Vector3 gradient;
	for (int e = 0; e < 12; e++) {
		const int16_t from = corners[EDGES[e][0]];
		const int16_t to = corners[EDGES[e][1]];
		gradient[e / 4] += to - from;
		if ((from < 0) != (to < 0)) {
			const float t = float(from) / float(from - to);
			sum += corner_position(EDGES[e][0]).lerp(corner_position(EDGES[e][1]), t);
			crossings++;
		}
	}
	// The padded grid starts one sample before the chunk.
	const Vector3 cell(in_x_arg - 1, in_y_arg - 1, in_z - 1);
	Vector3 position = (cell + sum / float(crossings)) * scale;
	if (style.jitter != 0.0f) {
		position += jitter_offset(style.cell_origin + Vector3i(in_x_arg - 1, in_y_arg - 1, in_z - 1)) * (style.jitter * scale);
	}
	cell_vertex[cell_index(in_x_arg, in_y_arg, in_z)] = output.vertices.size();
	output.vertices.push_back(position);
	output.normals.push_back(gradient.length_squared() > 0.0f ? gradient.normalized() : Vector3(0, 1, 0));
}

void VoxelMesher::add_corner_quads(int in_x_arg, int in_y_arg, int in_z) {
	const int16_t here = sample(in_x_arg, in_y_arg, in_z);
	const int at[3] = { in_x_arg, in_y_arg, in_z };
	for (int axis = 0; axis < 3; axis++) {
		int next[3] = { in_x_arg, in_y_arg, in_z };
		next[axis]++;
		const int16_t there = sample(next[0], next[1], next[2]);
		if ((here < 0) == (there < 0)) {
			continue;
		}
		// The four cells around the edge differ in the two other axes, which are taken in turn so
		// that u cross v points along the edge.
		const int u = (axis + 1) % 3;
		const int v = (axis + 2) % 3;
		int32_t quad[4];
		for (int i = 0; i < 4; i++) {
			int cell[3] = { at[0], at[1], at[2] };
			cell[u] -= 1 - (i & 1);
			cell[v] -= 1 - (i >> 1);
			quad[i] = cell_vertex[cell_index(cell[0], cell[1], cell[2])];
		}
		const bool outward_along_axis = here < 0;
		const int32_t order[6] = { quad[0], quad[1], quad[3], quad[0], quad[3], quad[2] };
		for (int i = 0; i < 6; i += 3) {
			output.indices.push_back(order[i]);
			output.indices.push_back(order[i + (outward_along_axis ? 2 : 1)]);
			output.indices.push_back(order[i + (outward_along_axis ? 1 : 2)]);
		}
	}
}

void VoxelMesher::add_skirt_vertex(int32_t in_vertex, float in_depth) {
	if (skirt_vertex[in_vertex] >= 0) {
		return;
	}
	skirt_vertex[in_vertex] = output.vertices.size();
	output.vertices.push_back(output.vertices[in_vertex] - output.normals[in_vertex] * in_depth);
	output.normals.push_back(output.normals[in_vertex]);
}

void VoxelMesher::add_skirt_quad(int32_t in_from, int32_t in_to) {
	// The wall runs the other way along the edge than the surface does, so that the two agree.
	const int32_t from_below = skirt_vertex[in_from];
	const int32_t to_below = skirt_vertex[in_to];
	const int32_t quad[6] = { in_to, in_from, from_below, in_to, from_below, to_below };
	for (const int32_t index : quad) {
		output.indices.push_back(index);
	}
}

void VoxelMesher::add_skirts(float in_depth) {
	const uint32_t count = output.indices.size();
	edges.clear();
	for (uint32_t i = 0; i < count; i += 3) {
		for (uint32_t k = 0; k < 3; k++) {
			edges.insert(edge_key(output.indices[i + k], output.indices[i + (k + 1) % 3]));
		}
	}
	skirt_vertex.resize(output.vertices.size());
	memset(skirt_vertex.ptr(), 0xFF, skirt_vertex.size() * sizeof(int32_t));
	for (uint32_t i = 0; i < count; i += 3) {
		for (uint32_t k = 0; k < 3; k++) {
			const int32_t from = output.indices[i + k];
			const int32_t to = output.indices[i + (k + 1) % 3];
			if (edges.has(edge_key(to, from))) {
				continue;
			}
			add_skirt_vertex(from, in_depth);
			add_skirt_vertex(to, in_depth);
			add_skirt_quad(from, to);
		}
	}
}

void VoxelMesher::flatten(const Output &in_source, Output &out_flat_arg) {
	out_flat_arg.vertices.clear();
	out_flat_arg.normals.clear();
	out_flat_arg.indices.clear();
	out_flat_arg.colors.clear();
	out_flat_arg.surface_index_count = in_source.surface_index_count;
	for (uint32_t i = 0; i < in_source.indices.size(); i += 3) {
		const Vector3 a = in_source.vertices[in_source.indices[i]];
		const Vector3 b = in_source.vertices[in_source.indices[i + 1]];
		const Vector3 c = in_source.vertices[in_source.indices[i + 2]];
		// Clockwise winding, so this is the normal that points out of the face.
		const Vector3 face = (a - c).cross(a - b);
		const Vector3 normal = face.length_squared() > 0.0f ? face.normalized() : in_source.normals[in_source.indices[i]];
		for (const Vector3 &corner : { a, b, c }) {
			out_flat_arg.indices.push_back(out_flat_arg.vertices.size());
			out_flat_arg.vertices.push_back(corner);
			out_flat_arg.normals.push_back(normal);
		}
	}
}

void VoxelMesher::color_faces(Output &out_flat_arg, const VoxelPalette &in_palette, float in_origin_height) {
	out_flat_arg.colors.resize(out_flat_arg.vertices.size());
	for (uint32_t i = 0; i < out_flat_arg.indices.size(); i += 3) {
		const Vector3 a = out_flat_arg.vertices[out_flat_arg.indices[i]];
		const Vector3 b = out_flat_arg.vertices[out_flat_arg.indices[i + 1]];
		const Vector3 c = out_flat_arg.vertices[out_flat_arg.indices[i + 2]];
		const bool skirt = i >= out_flat_arg.surface_index_count;
		const float height = skirt ? MAX(a.y, MAX(b.y, c.y)) : (a.y + b.y + c.y) / 3.0f;
		const Vector3 normal = skirt ? Vector3(0, 1, 0) : out_flat_arg.normals[out_flat_arg.indices[i]];
		const Color color = in_palette.get_color(in_origin_height + height, normal);
		for (uint32_t k = 0; k < 3; k++) {
			out_flat_arg.colors[out_flat_arg.indices[i + k]] = color;
		}
	}
}

const VoxelMesher::Output &VoxelMesher::build(const int16_t *in_padded, float in_voxel_size, float in_skirt_depth, const VoxelMeshStyle &in_style) {
	grid = in_padded;
	scale = in_voxel_size;
	style = in_style;
	output.vertices.clear();
	output.normals.clear();
	output.indices.clear();
	cell_vertex.resize(CELLS * CELLS * CELLS);
	memset(cell_vertex.ptr(), 0xFF, cell_vertex.size() * sizeof(int32_t));
	for (int z = 0; z < CELLS; z++) {
		for (int y = 0; y < CELLS; y++) {
			for (int x = 0; x < CELLS; x++) {
				add_cell_vertex(x, y, z);
			}
		}
	}
	// Corners 1 to 16 are the 16 inside the chunk. Their edges to the next corner belong to it.
	for (int z = 1; z <= VoxelChunk::SIZE; z++) {
		for (int y = 1; y <= VoxelChunk::SIZE; y++) {
			for (int x = 1; x <= VoxelChunk::SIZE; x++) {
				add_corner_quads(x, y, z);
			}
		}
	}
	output.surface_index_count = output.indices.size();
	if (in_skirt_depth > 0.0f) {
		add_skirts(in_skirt_depth);
	}
	if (!in_style.flat) {
		return output;
	}
	flatten(output, flat);
	if (in_style.palette != nullptr) {
		color_faces(flat, *in_style.palette, in_style.cell_origin.y * in_voxel_size);
	}
	return flat;
}
