/**************************************************************************/
/*  tree_mesh_spatial.cpp                                                 */

#include "tree_mesh_spatial.h"

#include "core/math/random_pcg.h"
#include "core/object/class_registry.h"

namespace {

// The most branches one tree grows. Lowering the levels keeps a tree under it.
constexpr int MAX_TREE_BRANCHES = 4096;
// How far along its parent a branch can start. The lower part stays bare.
constexpr float BRANCH_START = 0.35f;
constexpr float LEAF_START = 0.3f;
constexpr float CHILD_RADIUS_RATIO = 0.6f;
// A branch shorter than this has not grown enough to draw.
constexpr float MIN_BRANCH_LENGTH = 0.001f;
constexpr float GOLDEN_ANGLE = 2.3999632f;
// How hard wobble and droop turn a branch over its whole length.
constexpr float BEND = 2.0f;
constexpr float FLAT_EPSILON = 1e-6f;

struct TreeBranch {
	Vector<Vector3> points;
	Vector<float> radii;
};

struct TreeLeaf {
	Vector3 position;
	Vector3 right;
	Vector3 forward;
	float size = 0.0f;
};

struct GrownTree {
	Vector<TreeBranch> branches;
	Vector<TreeLeaf> leaves;
};

// Where a fraction along a branch is, and which way the branch runs there.
struct BranchSample {
	Vector3 position;
	Vector3 direction;
};

BranchSample sample_branch(const TreeBranch &p_branch, float p_t) {
	const int last = p_branch.points.size() - 1;
	const float at = CLAMP(p_t, 0.0f, 1.0f) * last;
	const int index = MIN(int(at), last - 1);
	const Vector3 from = p_branch.points[index];
	const Vector3 to = p_branch.points[index + 1];
	return { from.lerp(to, at - index), (to - from).normalized() };
}

// The axis tipped over by the pitch, then turned around itself by the azimuth.
Vector3 turn_axis(const Vector3 &p_axis, float p_azimuth, float p_pitch) {
	const Vector3 u = p_axis.get_any_perpendicular().normalized();
	const Vector3 v = p_axis.cross(u);
	return p_axis * Math::cos(p_pitch) + (u * Math::cos(p_azimuth) + v * Math::sin(p_azimuth)) * Math::sin(p_pitch);
}

// Three draws in a fixed order. Passing them as arguments would let each compiler pick its own order,
// and one seed would grow a different tree on each compiler.
Vector3 random_offset(RandomPCG &r_rng) {
	Vector3 offset;
	offset.x = r_rng.randf() * 2.0f - 1.0f;
	offset.y = r_rng.randf() * 2.0f - 1.0f;
	offset.z = r_rng.randf() * 2.0f - 1.0f;
	return offset;
}

int branch_total(int p_levels, int p_per_level) {
	int total = 0;
	int row = 1;
	for (int level = 0; level <= p_levels; level++) {
		total += row;
		row *= p_per_level;
	}
	return total;
}

int fit_levels(int p_levels, int p_per_level) {
	int levels = p_levels;
	while (levels > 0 && branch_total(levels, p_per_level) > MAX_TREE_BRANCHES) {
		levels--;
	}
	return levels;
}

// Grows the branches of a tree from its shape. Every branch has its own random stream, seeded by
// its parent, so dropping one that has not grown yet never changes the others.
class TreeGrower {
	struct Spec {
		Vector3 origin;
		Vector3 direction;
		float length = 0.0f;
		float radius = 0.0f;
		int level = 0;
		uint32_t seed = 0;
	};

	const TreeShape &shape;
	const int levels;
	GrownTree tree;

	// The trunk grows first, then each level of branches, then the leaves. Each gets an equal share
	// of the growth range and reaches full size at the end of its share.
	float stage_scale(int p_stage) const {
		return CLAMP(shape.growth * (levels + 2) - p_stage, 0.0f, 1.0f);
	}

	TreeBranch trace(const Spec &p_spec, float p_scale, RandomPCG &r_rng) const {
		const int segments = shape.length_segments;
		const float step = p_spec.length * p_scale / segments;
		// Branches sag. The trunk stays upright.
		const Vector3 sag(0.0f, p_spec.level == 0 ? 0.0f : -shape.droop, 0.0f);
		TreeBranch branch;
		Vector3 point = p_spec.origin;
		Vector3 direction = p_spec.direction;
		for (int i = 0; i <= segments; i++) {
			branch.points.push_back(point);
			branch.radii.push_back(p_spec.radius * p_scale * Math::lerp(1.0f, shape.taper, float(i) / segments));
			const Vector3 jitter = random_offset(r_rng);
			direction = (direction + (jitter * shape.wobble + sag) * (BEND / segments)).normalized();
			point += direction * step;
		}
		return branch;
	}

	// Children sit along the upper part of the parent and turn by the golden angle, so they spread
	// round it without a table.
	void add_children(const Spec &p_parent, const TreeBranch &p_branch, RandomPCG &r_rng) {
		const int count = shape.branches_per_level;
		for (int i = 0; i < count; i++) {
			const float t = Math::lerp(BRANCH_START, 1.0f, (i + r_rng.randf()) / count);
			const float azimuth = i * GOLDEN_ANGLE + r_rng.randf() * 0.6f;
			const float pitch = Math::deg_to_rad(shape.spread) * (0.7f + 0.6f * r_rng.randf());
			const BranchSample at = sample_branch(p_branch, t);
			Spec child;
			child.origin = at.position;
			child.direction = turn_axis(at.direction, azimuth, pitch);
			child.length = p_parent.length * shape.branch_length_ratio;
			child.radius = p_parent.radius * Math::lerp(1.0f, shape.taper, t) * CHILD_RADIUS_RATIO;
			child.level = p_parent.level + 1;
			child.seed = r_rng.rand();
			grow_branch(child);
		}
	}

	void add_leaves(const TreeBranch &p_branch, RandomPCG &r_rng) {
		const float scale = stage_scale(levels + 1);
		if (!shape.leaves_enabled || scale <= 0.0f) {
			return;
		}
		const int count = shape.leaves_per_branch;
		for (int i = 0; i < count; i++) {
			const BranchSample at = sample_branch(p_branch, Math::lerp(LEAF_START, 1.0f, (i + r_rng.randf()) / count));
			TreeLeaf leaf;
			leaf.position = at.position;
			leaf.forward = at.direction;
			leaf.right = turn_axis(at.direction, r_rng.randf() * float(Math::TAU), float(Math::PI) * 0.5f);
			leaf.size = shape.leaf_size * scale;
			tree.leaves.push_back(leaf);
		}
	}

	void grow_branch(const Spec &p_spec) {
		const float scale = stage_scale(p_spec.level);
		if (p_spec.length * scale < MIN_BRANCH_LENGTH) {
			return;
		}
		RandomPCG rng(p_spec.seed);
		const TreeBranch branch = trace(p_spec, scale, rng);
		tree.branches.push_back(branch);
		if (p_spec.level < levels) {
			add_children(p_spec, branch, rng);
		} else {
			add_leaves(branch, rng);
		}
	}

public:
	explicit TreeGrower(const TreeShape &p_shape) :
			shape(p_shape), levels(fit_levels(p_shape.branch_levels, p_shape.branches_per_level)) {}

	GrownTree grow() {
		Spec trunk;
		trunk.direction = Vector3(0.0f, 1.0f, 0.0f);
		trunk.length = shape.trunk_height;
		trunk.radius = shape.trunk_radius;
		trunk.seed = uint32_t(shape.seed);
		grow_branch(trunk);
		return tree;
	}
};

// Arrays for one surface. Sized once, then filled through write pointers.
class MeshBuffers {
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedVector2Array uvs;
	PackedInt32Array indices;
	Vector3 *vertex_out;
	Vector3 *normal_out;
	Vector2 *uv_out;
	int32_t *index_out;
	int vertex_count = 0;
	int index_count = 0;

public:
	MeshBuffers(int p_vertices, int p_indices) {
		vertices.resize(p_vertices);
		normals.resize(p_vertices);
		uvs.resize(p_vertices);
		indices.resize(p_indices);
		vertex_out = vertices.ptrw();
		normal_out = normals.ptrw();
		uv_out = uvs.ptrw();
		index_out = indices.ptrw();
	}

	int get_vertex_count() const { return vertex_count; }

	void add_vertex(const Vector3 &p_position, const Vector3 &p_normal, const Vector2 &p_uv) {
		vertex_out[vertex_count] = p_position;
		normal_out[vertex_count] = p_normal;
		uv_out[vertex_count] = p_uv;
		vertex_count++;
	}

	void add_triangle(int p_a, int p_b, int p_c) {
		index_out[index_count++] = p_a;
		index_out[index_count++] = p_b;
		index_out[index_count++] = p_c;
	}

	Array to_arrays() const {
		Array arrays;
		arrays.resize(Mesh::ARRAY_MAX);
		arrays[Mesh::ARRAY_VERTEX] = vertices;
		arrays[Mesh::ARRAY_NORMAL] = normals;
		arrays[Mesh::ARRAY_TEX_UV] = uvs;
		arrays[Mesh::ARRAY_INDEX] = indices;
		return arrays;
	}
};

Vector3 ring_direction(const Vector<Vector3> &p_points, int p_ring) {
	const int last = p_points.size() - 1;
	return (p_points[MIN(p_ring + 1, last)] - p_points[MAX(p_ring - 1, 0)]).normalized();
}

// The ring's first axis, carried from the ring before. Projecting it flat keeps a bend from twisting
// the tube.
Vector3 carry_axis(const Vector3 &p_axis, const Vector3 &p_direction) {
	const Vector3 flat = p_axis - p_direction * p_axis.dot(p_direction);
	return flat.length_squared() > FLAT_EPSILON ? flat.normalized() : p_direction.get_any_perpendicular().normalized();
}

// shortcut: normals are the flat radial direction and ignore the taper slope, fine at a gentle taper,
// tilt them along the branch by the change in radius when a steep taper shows.
void add_rings(MeshBuffers &r_buffers, const TreeBranch &p_branch, int p_radial) {
	Vector3 axis;
	float distance = 0.0f;
	for (int ring = 0; ring < p_branch.points.size(); ring++) {
		const Vector3 direction = ring_direction(p_branch.points, ring);
		axis = ring == 0 ? direction.get_any_perpendicular().normalized() : carry_axis(axis, direction);
		const Vector3 cross = direction.cross(axis);
		if (ring > 0) {
			distance += p_branch.points[ring].distance_to(p_branch.points[ring - 1]);
		}
		for (int i = 0; i <= p_radial; i++) {
			const float angle = float(Math::TAU) * i / p_radial;
			const Vector3 out = axis * Math::cos(angle) + cross * Math::sin(angle);
			r_buffers.add_vertex(p_branch.points[ring] + out * p_branch.radii[ring], out, Vector2(float(i) / p_radial, distance));
		}
	}
}

// Joins each ring to the next. The first ring of the branch starts at p_first.
void join_rings(MeshBuffers &r_buffers, int p_first, int p_rings, int p_radial) {
	const int stride = p_radial + 1;
	for (int ring = 0; ring + 1 < p_rings; ring++) {
		for (int i = 0; i < p_radial; i++) {
			const int a = p_first + ring * stride + i;
			const int c = a + stride;
			r_buffers.add_triangle(a, c, a + 1);
			r_buffers.add_triangle(a + 1, c, c + 1);
		}
	}
}

Array trunk_arrays(const GrownTree &p_tree, int p_radial) {
	int rings = 0;
	for (const TreeBranch &branch : p_tree.branches) {
		rings += branch.points.size();
	}
	const int stride = p_radial + 1;
	const int vertices = rings * stride;
	const int quads = (rings - p_tree.branches.size()) * p_radial;
	MeshBuffers buffers(vertices, quads * 6);
	for (const TreeBranch &branch : p_tree.branches) {
		const int first = buffers.get_vertex_count();
		add_rings(buffers, branch, p_radial);
		join_rings(buffers, first, branch.points.size(), p_radial);
	}
	return buffers.to_arrays();
}

// One quad a leaf, standing out from the branch to one side. A material draws both faces.
Array leaf_arrays(const GrownTree &p_tree) {
	MeshBuffers buffers(p_tree.leaves.size() * 4, p_tree.leaves.size() * 6);
	for (const TreeLeaf &leaf : p_tree.leaves) {
		const Vector3 right = leaf.right * (leaf.size * 0.5f);
		const Vector3 forward = leaf.forward * (leaf.size * 0.5f);
		const Vector3 center = leaf.position + right;
		const Vector3 normal = leaf.right.cross(leaf.forward);
		const int first = buffers.get_vertex_count();
		buffers.add_vertex(center - right - forward, normal, Vector2(0, 0));
		buffers.add_vertex(center + right - forward, normal, Vector2(1, 0));
		buffers.add_vertex(center + right + forward, normal, Vector2(1, 1));
		buffers.add_vertex(center - right + forward, normal, Vector2(0, 1));
		buffers.add_triangle(first, first + 2, first + 1);
		buffers.add_triangle(first, first + 3, first + 2);
	}
	return buffers.to_arrays();
}

} // namespace

void TreeMesh3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("build_mesh"), &TreeMesh3D::build_mesh);

	ClassRegistry::bind_method(D_METHOD("set_seed", "seed"), &TreeMesh3D::set_seed);
	ClassRegistry::bind_method(D_METHOD("get_seed"), &TreeMesh3D::get_seed);
	ClassRegistry::bind_method(D_METHOD("set_trunk_height", "height"), &TreeMesh3D::set_trunk_height);
	ClassRegistry::bind_method(D_METHOD("get_trunk_height"), &TreeMesh3D::get_trunk_height);
	ClassRegistry::bind_method(D_METHOD("set_trunk_radius", "radius"), &TreeMesh3D::set_trunk_radius);
	ClassRegistry::bind_method(D_METHOD("get_trunk_radius"), &TreeMesh3D::get_trunk_radius);
	ClassRegistry::bind_method(D_METHOD("set_taper", "taper"), &TreeMesh3D::set_taper);
	ClassRegistry::bind_method(D_METHOD("get_taper"), &TreeMesh3D::get_taper);
	ClassRegistry::bind_method(D_METHOD("set_radial_segments", "segments"), &TreeMesh3D::set_radial_segments);
	ClassRegistry::bind_method(D_METHOD("get_radial_segments"), &TreeMesh3D::get_radial_segments);
	ClassRegistry::bind_method(D_METHOD("set_length_segments", "segments"), &TreeMesh3D::set_length_segments);
	ClassRegistry::bind_method(D_METHOD("get_length_segments"), &TreeMesh3D::get_length_segments);
	ClassRegistry::bind_method(D_METHOD("set_branch_levels", "levels"), &TreeMesh3D::set_branch_levels);
	ClassRegistry::bind_method(D_METHOD("get_branch_levels"), &TreeMesh3D::get_branch_levels);
	ClassRegistry::bind_method(D_METHOD("set_branches_per_level", "count"), &TreeMesh3D::set_branches_per_level);
	ClassRegistry::bind_method(D_METHOD("get_branches_per_level"), &TreeMesh3D::get_branches_per_level);
	ClassRegistry::bind_method(D_METHOD("set_branch_length_ratio", "ratio"), &TreeMesh3D::set_branch_length_ratio);
	ClassRegistry::bind_method(D_METHOD("get_branch_length_ratio"), &TreeMesh3D::get_branch_length_ratio);
	ClassRegistry::bind_method(D_METHOD("set_spread", "degrees"), &TreeMesh3D::set_spread);
	ClassRegistry::bind_method(D_METHOD("get_spread"), &TreeMesh3D::get_spread);
	ClassRegistry::bind_method(D_METHOD("set_droop", "droop"), &TreeMesh3D::set_droop);
	ClassRegistry::bind_method(D_METHOD("get_droop"), &TreeMesh3D::get_droop);
	ClassRegistry::bind_method(D_METHOD("set_wobble", "wobble"), &TreeMesh3D::set_wobble);
	ClassRegistry::bind_method(D_METHOD("get_wobble"), &TreeMesh3D::get_wobble);
	ClassRegistry::bind_method(D_METHOD("set_leaves_enabled", "enabled"), &TreeMesh3D::set_leaves_enabled);
	ClassRegistry::bind_method(D_METHOD("get_leaves_enabled"), &TreeMesh3D::get_leaves_enabled);
	ClassRegistry::bind_method(D_METHOD("set_leaves_per_branch", "count"), &TreeMesh3D::set_leaves_per_branch);
	ClassRegistry::bind_method(D_METHOD("get_leaves_per_branch"), &TreeMesh3D::get_leaves_per_branch);
	ClassRegistry::bind_method(D_METHOD("set_leaf_size", "size"), &TreeMesh3D::set_leaf_size);
	ClassRegistry::bind_method(D_METHOD("get_leaf_size"), &TreeMesh3D::get_leaf_size);
	ClassRegistry::bind_method(D_METHOD("set_growth", "growth"), &TreeMesh3D::set_growth);
	ClassRegistry::bind_method(D_METHOD("get_growth"), &TreeMesh3D::get_growth);
	ClassRegistry::bind_method(D_METHOD("set_trunk_material", "material"), &TreeMesh3D::set_trunk_material);
	ClassRegistry::bind_method(D_METHOD("get_trunk_material"), &TreeMesh3D::get_trunk_material);
	ClassRegistry::bind_method(D_METHOD("set_leaf_material", "material"), &TreeMesh3D::set_leaf_material);
	ClassRegistry::bind_method(D_METHOD("get_leaf_material"), &TreeMesh3D::get_leaf_material);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "growth", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_growth", "get_growth");
	ADD_GROUP("Trunk", "trunk_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "trunk_height", PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater,suffix:m"), "set_trunk_height", "get_trunk_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "trunk_radius", PROPERTY_HINT_RANGE, "0.001,10,0.001,or_greater,suffix:m"), "set_trunk_radius", "get_trunk_radius");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "trunk_material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_trunk_material", "get_trunk_material");
	ADD_GROUP("Branches", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "branch_levels", PROPERTY_HINT_RANGE, "0,4,1"), "set_branch_levels", "get_branch_levels");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "branches_per_level", PROPERTY_HINT_RANGE, "1,12,1"), "set_branches_per_level", "get_branches_per_level");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "branch_length_ratio", PROPERTY_HINT_RANGE, "0.1,1,0.01"), "set_branch_length_ratio", "get_branch_length_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spread", PROPERTY_HINT_RANGE, "0,90,0.1,degrees"), "set_spread", "get_spread");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "droop", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_droop", "get_droop");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wobble", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_wobble", "get_wobble");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "taper", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_taper", "get_taper");
	ADD_GROUP("Detail", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "radial_segments", PROPERTY_HINT_RANGE, "3,32,1"), "set_radial_segments", "get_radial_segments");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "length_segments", PROPERTY_HINT_RANGE, "1,32,1"), "set_length_segments", "get_length_segments");
	ADD_GROUP("Leaves", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "leaves_enabled"), "set_leaves_enabled", "get_leaves_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "leaves_per_branch", PROPERTY_HINT_RANGE, "0,32,1"), "set_leaves_per_branch", "get_leaves_per_branch");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "leaf_size", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater,suffix:m"), "set_leaf_size", "get_leaf_size");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "leaf_material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_leaf_material", "get_leaf_material");
}

Ref<ArrayMesh> TreeMesh3D::build_mesh() const {
	const GrownTree tree = TreeGrower(shape).grow();
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	if (!tree.branches.is_empty()) {
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, trunk_arrays(tree, shape.radial_segments));
		mesh->surface_set_material(mesh->get_surface_count() - 1, trunk_material);
	}
	if (!tree.leaves.is_empty()) {
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, leaf_arrays(tree));
		mesh->surface_set_material(mesh->get_surface_count() - 1, leaf_material);
	}
	return mesh;
}

void TreeMesh3D::set_seed(int p_seed) {
	shape.seed = p_seed;
	emit_changed();
}

void TreeMesh3D::set_trunk_height(float p_height) {
	shape.trunk_height = MAX(p_height, 0.01f);
	emit_changed();
}

void TreeMesh3D::set_trunk_radius(float p_radius) {
	shape.trunk_radius = MAX(p_radius, 0.001f);
	emit_changed();
}

void TreeMesh3D::set_taper(float p_taper) {
	shape.taper = CLAMP(p_taper, 0.0f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_radial_segments(int p_segments) {
	shape.radial_segments = CLAMP(p_segments, 3, 32);
	emit_changed();
}

void TreeMesh3D::set_length_segments(int p_segments) {
	shape.length_segments = CLAMP(p_segments, 1, 32);
	emit_changed();
}

void TreeMesh3D::set_branch_levels(int p_levels) {
	shape.branch_levels = CLAMP(p_levels, 0, 4);
	emit_changed();
}

void TreeMesh3D::set_branches_per_level(int p_count) {
	shape.branches_per_level = CLAMP(p_count, 1, 12);
	emit_changed();
}

void TreeMesh3D::set_branch_length_ratio(float p_ratio) {
	shape.branch_length_ratio = CLAMP(p_ratio, 0.1f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_spread(float p_degrees) {
	shape.spread = CLAMP(p_degrees, 0.0f, 90.0f);
	emit_changed();
}

void TreeMesh3D::set_droop(float p_droop) {
	shape.droop = CLAMP(p_droop, 0.0f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_wobble(float p_wobble) {
	shape.wobble = CLAMP(p_wobble, 0.0f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_leaves_enabled(bool p_enabled) {
	shape.leaves_enabled = p_enabled;
	emit_changed();
}

void TreeMesh3D::set_leaves_per_branch(int p_count) {
	shape.leaves_per_branch = CLAMP(p_count, 0, 32);
	emit_changed();
}

void TreeMesh3D::set_leaf_size(float p_size) {
	shape.leaf_size = MAX(p_size, 0.01f);
	emit_changed();
}

void TreeMesh3D::set_growth(float p_growth) {
	shape.growth = CLAMP(p_growth, 0.0f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_trunk_material(const Ref<Material> &p_material) {
	trunk_material = p_material;
	emit_changed();
}

void TreeMesh3D::set_leaf_material(const Ref<Material> &p_material) {
	leaf_material = p_material;
	emit_changed();
}
