/**************************************************************************/
/*  tree_mesh_spatial.cpp                                                 */

#include "tree_mesh_spatial.h"

#include "core/math/geometry_spatial.h"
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
	int level = 0;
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
	// The deepest branch level that grew. Those branches are the twigs.
	int depth = 0;
};

// Where a fraction along a branch is, and which way the branch runs there.
struct BranchSample {
	Vector3 position;
	Vector3 direction;
};

BranchSample sample_branch(const TreeBranch &in_branch, float in_t) {
	const int last = in_branch.points.size() - 1;
	const float at = CLAMP(in_t, 0.0f, 1.0f) * last;
	const int index = MIN(int(at), last - 1);
	const Vector3 from = in_branch.points[index];
	const Vector3 to = in_branch.points[index + 1];
	return { from.lerp(to, at - index), (to - from).normalized() };
}

// The axis tipped over by the pitch, then turned around itself by the azimuth.
Vector3 turn_axis(const Vector3 &in_axis, float in_azimuth, float in_pitch) {
	const Vector3 u = in_axis.get_any_perpendicular().normalized();
	const Vector3 v = in_axis.cross(u);
	return in_axis * Math::cos(in_pitch) + (u * Math::cos(in_azimuth) + v * Math::sin(in_azimuth)) * Math::sin(in_pitch);
}

// Three draws in a fixed order. Passing them as arguments would let each compiler pick its own order,
// and one seed would grow a different tree on each compiler.
Vector3 random_offset(RandomPCG &out_rng) {
	Vector3 offset;
	offset.x = out_rng.randf() * 2.0f - 1.0f;
	offset.y = out_rng.randf() * 2.0f - 1.0f;
	offset.z = out_rng.randf() * 2.0f - 1.0f;
	return offset;
}

int branch_total(int in_levels, int in_per_level) {
	int total = 0;
	int row = 1;
	for (int level = 0; level <= in_levels; level++) {
		total += row;
		row *= in_per_level;
	}
	return total;
}

int fit_levels(int in_levels, int in_per_level) {
	int levels = in_levels;
	while (levels > 0 && branch_total(levels, in_per_level) > MAX_TREE_BRANCHES) {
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
	float stage_scale(int in_stage) const {
		return CLAMP(shape.growth * (levels + 2) - in_stage, 0.0f, 1.0f);
	}

	TreeBranch trace(const Spec &in_spec, float in_scale, RandomPCG &out_rng) const {
		const int segments = shape.length_segments;
		const float step = in_spec.length * in_scale / segments;
		// Branches sag. The trunk stays upright.
		const Vector3 sag(0.0f, in_spec.level == 0 ? 0.0f : -shape.droop, 0.0f);
		TreeBranch branch;
		branch.level = in_spec.level;
		Vector3 point = in_spec.origin;
		Vector3 direction = in_spec.direction;
		for (int i = 0; i <= segments; i++) {
			branch.points.push_back(point);
			branch.radii.push_back(in_spec.radius * in_scale * Math::lerp(1.0f, shape.taper, float(i) / segments));
			const Vector3 jitter = random_offset(out_rng);
			direction = (direction + (jitter * shape.wobble + sag) * (BEND / segments)).normalized();
			point += direction * step;
		}
		return branch;
	}

	// Children sit along the upper part of the parent and turn by the golden angle, so they spread
	// round it without a table.
	void add_children(const Spec &in_parent, const TreeBranch &in_branch, RandomPCG &out_rng) {
		const int count = shape.branches_per_level;
		for (int i = 0; i < count; i++) {
			const float t = Math::lerp(BRANCH_START, 1.0f, (i + out_rng.randf()) / count);
			const float azimuth = i * GOLDEN_ANGLE + out_rng.randf() * 0.6f;
			const float pitch = Math::deg_to_rad(shape.spread) * (0.7f + 0.6f * out_rng.randf());
			const BranchSample at = sample_branch(in_branch, t);
			Spec child;
			child.origin = at.position;
			child.direction = turn_axis(at.direction, azimuth, pitch);
			child.length = in_parent.length * shape.branch_length_ratio;
			child.radius = in_parent.radius * Math::lerp(1.0f, shape.taper, t) * CHILD_RADIUS_RATIO;
			child.level = in_parent.level + 1;
			child.seed = out_rng.rand();
			grow_branch(child);
		}
	}

	void add_leaves(const TreeBranch &in_branch, RandomPCG &out_rng) {
		const float scale = stage_scale(levels + 1);
		if (!shape.leaves_enabled || scale <= 0.0f) {
			return;
		}
		const int count = shape.leaves_per_branch;
		for (int i = 0; i < count; i++) {
			const BranchSample at = sample_branch(in_branch, Math::lerp(LEAF_START, 1.0f, (i + out_rng.randf()) / count));
			TreeLeaf leaf;
			leaf.position = at.position;
			leaf.forward = at.direction;
			leaf.right = turn_axis(at.direction, out_rng.randf() * float(Math::TAU), float(Math::PI) * 0.5f);
			leaf.size = shape.leaf_size * scale;
			tree.leaves.push_back(leaf);
		}
	}

	void grow_branch(const Spec &in_spec) {
		const float scale = stage_scale(in_spec.level);
		if (in_spec.length * scale < MIN_BRANCH_LENGTH) {
			return;
		}
		RandomPCG rng(in_spec.seed);
		const TreeBranch branch = trace(in_spec, scale, rng);
		tree.branches.push_back(branch);
		tree.depth = MAX(tree.depth, in_spec.level);
		if (in_spec.level < levels) {
			add_children(in_spec, branch, rng);
		} else {
			add_leaves(branch, rng);
		}
	}

public:
	explicit TreeGrower(const TreeShape &in_shape) :
			shape(in_shape), levels(fit_levels(in_shape.branch_levels, in_shape.branches_per_level)) {}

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

// Writes triangles into an index array sized for them.
struct Triangles {
	int32_t *out = nullptr;

	void add(int in_a_arg, int in_b_arg, int in_c) {
		*out++ = in_a_arg;
		*out++ = in_b_arg;
		*out++ = in_c;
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
	int vertex_count = 0;

public:
	Triangles triangles;

	MeshBuffers(int in_vertices, int in_indices_arg) {
		vertices.resize(in_vertices);
		normals.resize(in_vertices);
		uvs.resize(in_vertices);
		indices.resize(in_indices_arg);
		vertex_out = vertices.ptrw();
		normal_out = normals.ptrw();
		uv_out = uvs.ptrw();
		triangles.out = indices.ptrw();
	}

	int get_vertex_count() const { return vertex_count; }

	void add_vertex(const Vector3 &in_position, const Vector3 &in_normal, const Vector2 &in_uv) {
		vertex_out[vertex_count] = in_position;
		normal_out[vertex_count] = in_normal;
		uv_out[vertex_count] = in_uv;
		vertex_count++;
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

// One surface of the mesh, with its levels of detail keyed by their error in meters. The renderer
// draws a level once that error is smaller than a pixel.
struct TreeSurface {
	Array arrays;
	Dictionary lods;
};

Vector3 ring_direction(const Vector<Vector3> &in_points_arg, int in_ring) {
	const int last = in_points_arg.size() - 1;
	return (in_points_arg[MIN(in_ring + 1, last)] - in_points_arg[MAX(in_ring - 1, 0)]).normalized();
}

// The ring's first axis, carried from the ring before. Projecting it flat keeps a bend from twisting
// the tube.
Vector3 carry_axis(const Vector3 &in_axis, const Vector3 &in_direction) {
	const Vector3 flat = in_axis - in_direction * in_axis.dot(in_direction);
	return flat.length_squared() > FLAT_EPSILON ? flat.normalized() : in_direction.get_any_perpendicular().normalized();
}

// shortcut: normals are the flat radial direction and ignore the taper slope, fine at a gentle taper,
// tilt them along the branch by the change in radius when a steep taper shows.
void add_rings(MeshBuffers &out_buffers, const TreeBranch &in_branch, int in_radial) {
	Vector3 axis;
	float distance = 0.0f;
	for (int ring = 0; ring < in_branch.points.size(); ring++) {
		const Vector3 direction = ring_direction(in_branch.points, ring);
		axis = ring == 0 ? direction.get_any_perpendicular().normalized() : carry_axis(axis, direction);
		const Vector3 cross = direction.cross(axis);
		if (ring > 0) {
			distance += in_branch.points[ring].distance_to(in_branch.points[ring - 1]);
		}
		for (int i = 0; i <= in_radial; i++) {
			const float angle = float(Math::TAU) * i / in_radial;
			const Vector3 out = axis * Math::cos(angle) + cross * Math::sin(angle);
			out_buffers.add_vertex(in_branch.points[ring] + out * in_branch.radii[ring], out, Vector2(float(i) / in_radial, distance));
		}
	}
}

// How much of the trunk surface a level of detail draws.
struct TubeDetail {
	int sides = 3;
	// The most rings steps along a branch.
	int segments = 1;
	// Branches deeper than this are left out.
	int depth = 0;
};

// Step k of a coarser run over a fine one. It starts and ends where the fine one does.
int coarse_step(int in_k, int in_fine, int in_coarse) {
	return (2 * in_k * in_fine + in_coarse) / (2 * in_coarse);
}

// Joins the rings of one branch, whose first vertex is in_first. Fewer sides or segments than the
// branch has skip vertices, so every level of detail draws from the same ones.
void join_rings(Triangles &out_triangles, int in_first, Vector2i in_fine, Vector2i in_coarse) {
	const int stride = in_fine.x + 1;
	for (int segment = 0; segment < in_coarse.y; segment++) {
		const int low = in_first + coarse_step(segment, in_fine.y, in_coarse.y) * stride;
		const int high = in_first + coarse_step(segment + 1, in_fine.y, in_coarse.y) * stride;
		for (int side = 0; side < in_coarse.x; side++) {
			const int from = coarse_step(side, in_fine.x, in_coarse.x);
			const int to = coarse_step(side + 1, in_fine.x, in_coarse.x);
			out_triangles.add(low + from, high + from, low + to);
			out_triangles.add(low + to, high + from, high + to);
		}
	}
}

PackedInt32Array coarse_trunk(const GrownTree &in_tree_arg, int in_radial, const TubeDetail &in_detail) {
	const int segments = MIN(in_detail.segments, in_tree_arg.branches[0].points.size() - 1);
	int drawn = 0;
	for (const TreeBranch &branch : in_tree_arg.branches) {
		drawn += branch.level <= in_detail.depth ? 1 : 0;
	}
	PackedInt32Array indices;
	indices.resize(drawn * segments * in_detail.sides * 6);
	Triangles triangles{ indices.ptrw() };
	int first = 0;
	for (const TreeBranch &branch : in_tree_arg.branches) {
		if (branch.level <= in_detail.depth) {
			join_rings(triangles, first, Vector2i(in_radial, branch.points.size() - 1), Vector2i(in_detail.sides, segments));
		}
		first += branch.points.size() * (in_radial + 1);
	}
	return indices;
}

// How far the bark of a branch moves when a level of detail skips sides and rings.
float branch_error(const TreeBranch &in_branch, const TubeDetail &in_detail, int in_radial) {
	const int fine = in_branch.points.size() - 1;
	const int coarse = MIN(in_detail.segments, fine);
	// A polygon of fewer sides cuts further inside the round of the branch.
	float error = in_branch.radii[0] * (Math::cos(float(Math::PI) / in_radial) - Math::cos(float(Math::PI) / in_detail.sides));
	for (int segment = 0; segment < coarse; segment++) {
		const int low = coarse_step(segment, fine, coarse);
		const int high = coarse_step(segment + 1, fine, coarse);
		for (int ring = low + 1; ring < high; ring++) {
			const Vector3 point = in_branch.points[ring];
			error = MAX(error, point.distance_to(Geometry3D::get_closest_point_to_segment(point, in_branch.points[low], in_branch.points[high])));
		}
	}
	return error;
}

float trunk_error(const GrownTree &in_tree_arg, const TubeDetail &in_detail, int in_radial) {
	// The renderer refuses a level that costs nothing, so the least one costs a millimeter.
	float error = 0.001f;
	for (const TreeBranch &branch : in_tree_arg.branches) {
		// A branch that is left out costs its thickness.
		error = MAX(error, branch.level <= in_detail.depth ? branch_error(branch, in_detail, in_radial) : 2.0f * branch.radii[0]);
	}
	return error;
}

TreeSurface trunk_surface(const GrownTree &in_tree_arg, int in_radial) {
	int rings = 0;
	for (const TreeBranch &branch : in_tree_arg.branches) {
		rings += branch.points.size();
	}
	const int stride = in_radial + 1;
	const int segments = in_tree_arg.branches[0].points.size() - 1;
	const int full = (rings - in_tree_arg.branches.size()) * in_radial * 6;
	MeshBuffers buffers(rings * stride, full);
	for (const TreeBranch &branch : in_tree_arg.branches) {
		const int first = buffers.get_vertex_count();
		add_rings(buffers, branch, in_radial);
		join_rings(buffers.triangles, first, Vector2i(in_radial, segments), Vector2i(in_radial, segments));
	}

	// Half the sides and rings, then a triangle tube of few rings without the twigs.
	const TubeDetail thin{ MAX(3, in_radial / 2), (segments + 1) / 2, in_tree_arg.depth };
	const TubeDetail bare{ 3, MAX(1, (segments + 2) / 3), MAX(0, in_tree_arg.depth - 1) };
	const PackedInt32Array thin_indices = coarse_trunk(in_tree_arg, in_radial, thin);
	const PackedInt32Array bare_indices = coarse_trunk(in_tree_arg, in_radial, bare);
	const float thin_error = trunk_error(in_tree_arg, thin, in_radial);
	TreeSurface surface{ buffers.to_arrays(), Dictionary() };
	// A level that draws as much as the one before is no level. The renderer refuses one that draws
	// as much as the full surface.
	if (thin_indices.size() < full) {
		surface.lods[thin_error] = thin_indices;
	}
	if (bare_indices.size() < thin_indices.size()) {
		// The farther level must come in after the nearer one.
		surface.lods[MAX(trunk_error(in_tree_arg, bare, in_radial), thin_error * 2.0f)] = bare_indices;
	}
	return surface;
}

// One quad a leaf, standing out from the branch to one side. A material draws both faces.
void add_leaf(MeshBuffers &out_buffers, const TreeLeaf &in_leaf, float in_scale) {
	const Vector3 center = in_leaf.position + in_leaf.right * (in_leaf.size * 0.5f);
	const Vector3 right = in_leaf.right * (in_leaf.size * 0.5f * in_scale);
	const Vector3 forward = in_leaf.forward * (in_leaf.size * 0.5f * in_scale);
	const Vector3 normal = in_leaf.right.cross(in_leaf.forward);
	out_buffers.add_vertex(center - right - forward, normal, Vector2(0, 0));
	out_buffers.add_vertex(center + right - forward, normal, Vector2(1, 0));
	out_buffers.add_vertex(center + right + forward, normal, Vector2(1, 1));
	out_buffers.add_vertex(center - right + forward, normal, Vector2(0, 1));
}

void join_leaf(Triangles &out_triangles, int in_first) {
	out_triangles.add(in_first, in_first + 2, in_first + 1);
	out_triangles.add(in_first, in_first + 3, in_first + 2);
}

// Every in_stride-th leaf, grown so they cover what all the leaves did. Their vertices go after the
// full set, since the full leaves must not grow with them.
// shortcut: the larger cards widen the mesh bounds by up to half a leaf. Set a custom AABB if a tool
// needs tight bounds.
PackedInt32Array coarse_leaves(MeshBuffers &out_buffers, const Vector<TreeLeaf> &in_leaves, int in_stride) {
	const int kept = (in_leaves.size() + in_stride - 1) / in_stride;
	const float scale = Math::sqrt(float(in_leaves.size()) / kept);
	PackedInt32Array indices;
	indices.resize(kept * 6);
	Triangles triangles{ indices.ptrw() };
	for (int i = 0; i < in_leaves.size(); i += in_stride) {
		join_leaf(triangles, out_buffers.get_vertex_count());
		add_leaf(out_buffers, in_leaves[i], scale);
	}
	return indices;
}

// Levels keep every second and every fourth leaf. A stride past the leaves of one twig would strip
// some twigs bare, which shows from afar, so sparse trees get fewer levels.
TreeSurface leaf_surface(const Vector<TreeLeaf> &in_leaves, int in_per_branch) {
	const int count = in_leaves.size();
	const int half = in_per_branch >= 2 ? (count + 1) / 2 : 0;
	const int quarter = in_per_branch >= 4 ? (count + 3) / 4 : 0;
	MeshBuffers buffers((count + half + quarter) * 4, count * 6);
	for (const TreeLeaf &leaf : in_leaves) {
		join_leaf(buffers.triangles, buffers.get_vertex_count());
		add_leaf(buffers, leaf, 1.0f);
	}
	// Every leaf of one tree is the same size. A merged card sits a share of that size away from the
	// leaves it stands for.
	const float leaf_size = in_leaves[0].size;
	Dictionary lods;
	if (half > 0) {
		lods[leaf_size * 0.25f] = coarse_leaves(buffers, in_leaves, 2);
	}
	if (quarter > 0) {
		lods[leaf_size * 0.5f] = coarse_leaves(buffers, in_leaves, 4);
	}
	return TreeSurface{ buffers.to_arrays(), lods };
}

void add_surface(const Ref<ArrayMesh> &in_mesh, const TreeSurface &in_surface, const Ref<Material> &in_material) {
	in_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, in_surface.arrays, TypedArray<Array>(), in_surface.lods);
	in_mesh->surface_set_material(in_mesh->get_surface_count() - 1, in_material);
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
		add_surface(mesh, trunk_surface(tree, shape.radial_segments), trunk_material);
	}
	if (!tree.leaves.is_empty()) {
		add_surface(mesh, leaf_surface(tree.leaves, shape.leaves_per_branch), leaf_material);
	}
	return mesh;
}

void TreeMesh3D::set_seed(int in_seed) {
	shape.seed = in_seed;
	emit_changed();
}

void TreeMesh3D::set_trunk_height(float in_height_arg) {
	shape.trunk_height = MAX(in_height_arg, 0.01f);
	emit_changed();
}

void TreeMesh3D::set_trunk_radius(float in_radius) {
	shape.trunk_radius = MAX(in_radius, 0.001f);
	emit_changed();
}

void TreeMesh3D::set_taper(float in_taper) {
	shape.taper = CLAMP(in_taper, 0.0f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_radial_segments(int in_segments) {
	shape.radial_segments = CLAMP(in_segments, 3, 32);
	emit_changed();
}

void TreeMesh3D::set_length_segments(int in_segments) {
	shape.length_segments = CLAMP(in_segments, 1, 32);
	emit_changed();
}

void TreeMesh3D::set_branch_levels(int in_levels) {
	shape.branch_levels = CLAMP(in_levels, 0, 4);
	emit_changed();
}

void TreeMesh3D::set_branches_per_level(int in_count) {
	shape.branches_per_level = CLAMP(in_count, 1, 12);
	emit_changed();
}

void TreeMesh3D::set_branch_length_ratio(float in_ratio) {
	shape.branch_length_ratio = CLAMP(in_ratio, 0.1f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_spread(float in_degrees) {
	shape.spread = CLAMP(in_degrees, 0.0f, 90.0f);
	emit_changed();
}

void TreeMesh3D::set_droop(float in_droop) {
	shape.droop = CLAMP(in_droop, 0.0f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_wobble(float in_wobble) {
	shape.wobble = CLAMP(in_wobble, 0.0f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_leaves_enabled(bool in_enabled) {
	shape.leaves_enabled = in_enabled;
	emit_changed();
}

void TreeMesh3D::set_leaves_per_branch(int in_count) {
	shape.leaves_per_branch = CLAMP(in_count, 0, 32);
	emit_changed();
}

void TreeMesh3D::set_leaf_size(float in_size_arg) {
	shape.leaf_size = MAX(in_size_arg, 0.01f);
	emit_changed();
}

void TreeMesh3D::set_growth(float in_growth) {
	shape.growth = CLAMP(in_growth, 0.0f, 1.0f);
	emit_changed();
}

void TreeMesh3D::set_trunk_material(const Ref<Material> &in_material) {
	trunk_material = in_material;
	emit_changed();
}

void TreeMesh3D::set_leaf_material(const Ref<Material> &in_material) {
	leaf_material = in_material;
	emit_changed();
}
