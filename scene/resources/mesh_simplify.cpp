/**************************************************************************/
/*  mesh_simplify.cpp                                                     */

#include "core/containers/local_vector.h"
#include "core/error/error_macros.h"
#include "scene/resources/mesh_tools.h"

#include <cfloat>
#include <cmath>
#include <cstring>
#include <memory>
#include <utility>

// Edge collapse driven by quadric error metrics, after Garland and Heckbert, "Surface Simplification Using Quadric Error Metrics"
// (1997) and "Simplifying Surfaces with Color and Texture using Quadric Error Metrics" (1998).
// A collapse moves one vertex onto a neighbor. The cost is the mean squared distance from the moved vertex to the planes of the
// triangles around both, plus the squared change of each attribute against the attribute's gradient on those triangles.
// A quadric stores that sum as a polynomial, and is kept relative to the vertex that owns it, so its terms stay small.
namespace MeshTools {

namespace simplify_detail {

constexpr uint32_t NONE = UINT32_MAX;
// A queue entry with this target removes a whole component instead of collapsing an edge.
constexpr uint32_t PRUNE_TARGET = 0x7FFFFFFF;
// Set on the target of an entry when the other direction of its edge was already refused.
constexpr uint32_t LAST_TRY = 0x80000000;
// Entries sort into buckets by the top bits of their cost as a float, so costs within one percent of each other share a bucket.
constexpr uint32_t BUCKET_SHIFT = 16;
constexpr uint32_t MAX_BUCKETS = 0x8000;
constexpr uint32_t MAX_ATTRIBUTES = 32;
// A position that holds more attribute sets than this never moves, so a collapse can pair them in a table of fixed size.
constexpr uint32_t MAX_WEDGES = 16;
// A collapse may turn a triangle only so far: the cosine of the angle between its old and new normal stays above this.
constexpr float MIN_NORMAL_COSINE = 0.2f;
// An attribute of weight 1 counts like a move of this fraction of the mesh extent for each unit the attribute changes. Callers
// pass weights near 1 for unit vectors and colors, and this keeps the shape of the mesh ahead of its shading.
constexpr float ATTRIBUTE_UNIT = 0.03f;
// With SIMPLIFY_REGULARIZE the squared length of the edge adds to the cost, times this.
constexpr float REGULARIZE_WEIGHT = 0.1f;
// Quadric layout: a symmetric 3x3 matrix, a vector, a constant and the area, then four floats for each attribute, then the value
// of each attribute at the wedge that owns the quadric, so that pricing a collapse reads one record for each wedge.
constexpr uint32_t QUADRIC_MATRIX = 0;
constexpr uint32_t QUADRIC_VECTOR = 6;
constexpr uint32_t QUADRIC_CONSTANT = 9;
constexpr uint32_t QUADRIC_AREA = 10;
constexpr uint32_t QUADRIC_ATTRIBUTES = 11;

// A hint only. The run loop is bound by cache misses on a mesh far larger than the cache.
inline void prefetch(const void *in_address) {
#if defined(__GNUC__) || defined(__clang__)
	__builtin_prefetch(in_address);
#else
	(void)in_address;
#endif
}

struct V3 final {
	float x;
	float y;
	float z;
};

inline V3 sub(const V3 &in_a_arg, const V3 &in_b_arg) {
	return { in_a_arg.x - in_b_arg.x, in_a_arg.y - in_b_arg.y, in_a_arg.z - in_b_arg.z };
}

inline float dot3(const V3 &in_a_arg, const V3 &in_b_arg) {
	return in_a_arg.x * in_b_arg.x + in_a_arg.y * in_b_arg.y + in_a_arg.z * in_b_arg.z;
}

inline V3 cross3(const V3 &in_a_arg, const V3 &in_b_arg) {
	return { in_a_arg.y * in_b_arg.z - in_a_arg.z * in_b_arg.y, in_a_arg.z * in_b_arg.x - in_a_arg.x * in_b_arg.z, in_a_arg.x * in_b_arg.y - in_a_arg.y * in_b_arg.x };
}

// Adds weight * v * v^T to the six numbers of a quadric's matrix.
inline void add_outer_product(float *out_matrix, const V3 &in_v_arg, float in_weight) {
	out_matrix[0] += in_weight * in_v_arg.x * in_v_arg.x;
	out_matrix[1] += in_weight * in_v_arg.x * in_v_arg.y;
	out_matrix[2] += in_weight * in_v_arg.x * in_v_arg.z;
	out_matrix[3] += in_weight * in_v_arg.y * in_v_arg.y;
	out_matrix[4] += in_weight * in_v_arg.y * in_v_arg.z;
	out_matrix[5] += in_weight * in_v_arg.z * in_v_arg.z;
}

// Widens the box (three lowest values, then three highest) to hold the point.
inline void grow_box(float *out_box, const V3 &in_point) {
	const float values[3] = { in_point.x, in_point.y, in_point.z };
	for (uint32_t axis = 0; axis < 3; axis++) {
		out_box[axis] = MIN(values[axis], out_box[axis]);
		out_box[3 + axis] = values[axis] > out_box[3 + axis] ? values[axis] : out_box[3 + axis];
	}
}

// Walks to the root and halves the path on the way. Classes come from the mesh, so the walk skips the bounds check.
inline uint32_t find_root(LocalVector<uint32_t> &out_parent, uint32_t in_class) {
	uint32_t *parent = out_parent.ptr();
	while (parent[in_class] != in_class) {
		parent[in_class] = parent[parent[in_class]];
		in_class = parent[in_class];
	}
	return in_class;
}

struct QueueEntry final {
	float cost;
	uint32_t from;
	uint32_t to;
	// The sum of the versions of both ends when the entry was made. A version only grows, so a changed sum means a changed end.
	uint32_t stamp;
	// The next entry of the same bucket, or of the free list once the entry is taken.
	uint32_t next = NONE;
};

// What one visit to a position reads, in half a cache line.
struct ClassState final {
	float position[3] = {};
	uint32_t head = NONE;
	uint32_t faces = 0;
	uint32_t version = 0;
	uint32_t first_wedge = 0;
	// shortcut: stops counting at 65535 wedges, so a collapse onto such a position prices only the first 65535, when real meshes hold that many.
	uint16_t wedge_count = 0;
	uint8_t locked = 0;
};

struct Corner final {
	uint32_t wedge = 0;
	uint32_t cls = 0;
	uint32_t next = NONE;
	uint32_t prev = NONE;
};

// Longest side of the box around the vertices, and the box's lowest corner.
float measure_box(const float *in_positions, uint32_t in_count, float *out_origin) {
	float high[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
	for (int axis = 0; axis < 3; axis++) {
		out_origin[axis] = FLT_MAX;
	}
	for (uint32_t i = 0; i < in_count; i++) {
		for (int axis = 0; axis < 3; axis++) {
			const float value = in_positions[i * 3 + axis];
			out_origin[axis] = value < out_origin[axis] ? value : out_origin[axis];
			high[axis] = value > high[axis] ? value : high[axis];
		}
	}
	float side = 0.0f;
	for (int axis = 0; axis < 3; axis++) {
		side = high[axis] - out_origin[axis] > side ? high[axis] - out_origin[axis] : side;
	}
	return side > 0.0f && side <= FLT_MAX ? side : 1.0f;
}

// How many faces apart is_scattered looks, and how many bits of a position the order along the curve keeps, for each axis.
constexpr uint32_t SCATTER_STRIDE = 8;
constexpr uint32_t CELL_BITS = 10;
constexpr uint32_t CELL_MAX = (1u << CELL_BITS) - 1;

bool shares_vertex(const uint32_t *in_face_a, const uint32_t *in_face_b) {
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			if (in_face_a[i] == in_face_b[j]) {
				return true;
			}
		}
	}
	return false;
}

// True when most faces that follow each other in the list do not touch. Every collapse of such a mesh then reads memory far apart,
// and the run costs two to three times as much as on the same mesh in order.
bool is_scattered(Span<uint32_t> in_indices_arg) {
	const uint32_t face_count = in_indices_arg.size() / 3;
	uint32_t sampled = 0;
	uint32_t touching = 0;
	for (uint32_t f = 0; f + 1 < face_count; f += SCATTER_STRIDE) {
		touching += shares_vertex(in_indices_arg.ptr() + uint64_t(f) * 3, in_indices_arg.ptr() + uint64_t(f + 1) * 3) ? 1 : 0;
		sampled++;
	}
	return touching * 2 < sampled;
}

// Spreads the low ten bits of in_value to every third bit.
inline uint64_t spread_bits(uint64_t in_value) {
	in_value = (in_value | in_value << 16) & 0x030000FF;
	in_value = (in_value | in_value << 8) & 0x0300F00F;
	in_value = (in_value | in_value << 4) & 0x030C30C3;
	return (in_value | in_value << 2) & 0x09249249;
}

// Sorts in_keys by the CELL_BITS * 3 bits above the low 32, with a pass of CELL_BITS bits at a time. Returns the sorted array, which
// is in_keys or in_spare.
uint64_t *sort_by_cell(uint64_t *in_keys, uint64_t *in_spare, uint32_t in_count) {
	for (uint32_t shift = 32; shift < 32 + 3 * CELL_BITS; shift += CELL_BITS) {
		uint32_t start[CELL_MAX + 2] = {};
		for (uint32_t i = 0; i < in_count; i++) {
			start[((in_keys[i] >> shift) & CELL_MAX) + 1]++;
		}
		for (uint32_t cell = 0; cell <= CELL_MAX; cell++) {
			start[cell + 1] += start[cell];
		}
		for (uint32_t i = 0; i < in_count; i++) {
			in_spare[start[(in_keys[i] >> shift) & CELL_MAX]++] = in_keys[i];
		}
		std::swap(in_keys, in_spare);
	}
	return in_keys;
}

// Lists the faces in the order of their first vertex along a Z-order curve, so faces that touch sit close together in memory.
void sort_faces_in_space(const SimplifyMesh &in_mesh, LocalVector<uint32_t> &out_indices) {
	const uint32_t face_count = in_mesh.indices.size() / 3;
	float origin[3];
	const float to_cell = float(CELL_MAX) / measure_box(in_mesh.positions, in_mesh.vertex_count, origin);
	LocalVector<uint64_t> keys;
	LocalVector<uint64_t> spare;
	keys.resize(face_count);
	spare.resize(face_count);
	for (uint32_t f = 0; f < face_count; f++) {
		const float *position = in_mesh.positions + uint64_t(in_mesh.indices[f * 3]) * 3;
		uint64_t key = 0;
		for (int axis = 0; axis < 3; axis++) {
			// A NaN fails both tests and lands in cell 0.
			const float cell = (position[axis] - origin[axis]) * to_cell;
			key |= spread_bits(cell > 0.0f ? (cell < float(CELL_MAX) ? uint32_t(cell) : CELL_MAX) : 0) << axis;
		}
		keys[f] = key << 32 | f;
	}
	const uint64_t *sorted = sort_by_cell(keys.ptr(), spare.ptr(), face_count);
	out_indices.resize(in_mesh.indices.size());
	for (uint32_t f = 0; f < face_count; f++) {
		const uint32_t *face = in_mesh.indices.ptr() + uint64_t(uint32_t(sorted[f])) * 3;
		for (uint32_t k = 0; k < 3; k++) {
			out_indices[f * 3 + k] = face[k];
		}
	}
}

// The attribute count of a simplifier whose loops read it at run time.
constexpr uint32_t ANY_ATTRIBUTES = UINT32_MAX;

// N is the number of attributes with a weight, or ANY_ATTRIBUTES. A fixed count lets the compiler unroll the attribute loops.
template <uint32_t N>
class Simplifier final : public MeshSimplifier {
	uint32_t options = 0;
	uint32_t goal = 0;
	float limit = 0.0f;
	uint32_t face_count = 0;
	uint32_t class_count = 0;
	uint32_t alive_indices = 0;
	uint32_t collapse_count = 0;
	uint32_t refused_count = 0;
	float worst_cost = 0.0f;

	const float *attributes = nullptr;
	uint32_t attribute_stride = 0;
	uint32_t attribute_count = 0;
	uint32_t slots[MAX_ATTRIBUTES];
	float weights_squared[MAX_ATTRIBUTES];
	uint32_t quadric_stride = QUADRIC_ATTRIBUTES;
	uint32_t attribute_offset = QUADRIC_ATTRIBUTES;

	// A class is a position. A wedge is a class with one set of attributes, and the wedges of a class are consecutive.
	LocalVector<ClassState> classes;
	LocalVector<uint32_t> wedge_class;
	LocalVector<uint32_t> wedge_vertex;
	LocalVector<float> quadrics;

	// Three corners for each face, each naming a wedge. A class lists the corners that use it.
	LocalVector<Corner> corners;
	LocalVector<uint8_t> face_alive;

	LocalVector<QueueEntry> queue;
	LocalVector<uint32_t> bucket_head;
	uint32_t lowest_bucket = 0;
	uint32_t queued_count = 0;
	uint32_t free_entry = NONE;
	// The first call prices every edge. Later calls take what the queue still holds.
	bool queue_built = false;

	// Marks neighbors while one collapse is checked. It holds no mesh state.
	mutable LocalVector<uint32_t> marks;
	mutable uint32_t mark_token = 0;
	// The mark that has_valid_link left on the neighbors of the position it checked, which share no face with the other end.
	mutable uint32_t link_token = 0;

	// A piece of the mesh shares no vertex with another. Each class has a parent on the way to the root that stands for its piece.
	LocalVector<uint32_t> piece_parent;
	LocalVector<uint32_t> piece_of_root;
	LocalVector<float> component_cost;
	// The live faces of each piece, listed when the first piece is removed.
	LocalVector<uint32_t> component_start;
	LocalVector<uint32_t> component_faces;

	// Hands out a mark value that no entry of marks holds, and the value after it.
	uint32_t take_marks() const {
		if (mark_token > UINT32_MAX - 4) {
			for (uint32_t i = 0; i < marks.size(); i++) {
				marks[i] = 0;
			}
			mark_token = 0;
		}
		mark_token += 2;
		return mark_token - 1;
	}
	// Every index here comes from the mesh the constructor built, so the hot paths skip the bounds check of LocalVector.
	ClassState &get_state(uint32_t in_class) { return classes.ptr()[in_class]; }
	const ClassState &get_state(uint32_t in_class) const { return classes.ptr()[in_class]; }
	Corner &get_corner(uint32_t in_corner) { return corners.ptr()[in_corner]; }
	const Corner &get_corner(uint32_t in_corner) const { return corners.ptr()[in_corner]; }
	uint32_t get_corner_class(uint32_t in_corner) const { return get_corner(in_corner).cls; }
	uint32_t get_next_corner(uint32_t in_corner) const { return in_corner % 3 == 2 ? in_corner - 2 : in_corner + 1; }
	uint32_t get_prev_corner(uint32_t in_corner) const { return in_corner % 3 == 0 ? in_corner + 2 : in_corner - 1; }
	V3 get_position(uint32_t in_class) const {
		const float *position = get_state(in_class).position;
		return { position[0], position[1], position[2] };
	}
	uint32_t get_dim() const { return N == ANY_ATTRIBUTES ? attribute_count : N; }
	float get_attribute(uint32_t in_wedge, uint32_t in_slot) const { return get_quadric(in_wedge)[attribute_offset + in_slot]; }
	const float *get_quadric(uint32_t in_wedge) const { return quadrics.ptr() + uint64_t(in_wedge) * quadric_stride; }
	float *get_quadric(uint32_t in_wedge) { return quadrics.ptr() + uint64_t(in_wedge) * quadric_stride; }

	void set_up_attributes(const SimplifyMesh &in_mesh);
	void build_classes(const SimplifyMesh &in_mesh, LocalVector<uint32_t> &out_wedge_of);
	void build_wedges(const uint32_t *in_class_of, uint32_t in_vertex_count, LocalVector<uint32_t> &out_wedge_of);
	void group_vertices(const uint32_t *in_class_of, uint32_t in_vertex_count, LocalVector<uint32_t> &out_first, LocalVector<uint32_t> &out_order) const;
	bool has_equal_attributes(uint32_t in_vertex_a, uint32_t in_vertex_b) const;
	uint32_t find_wedge(uint32_t in_first_wedge, uint32_t in_vertex) const;
	void build_faces(Span<uint32_t> in_indices_arg, const LocalVector<uint32_t> &in_wedge_of);
	void build_quadrics();
	void add_face_quadric(uint32_t in_face);
	void lock_open_classes();
	void join_pieces();
	void label_components();
	uint32_t find_component(uint32_t in_class);
	void price_components();
	void list_component_faces();
	void build_components();

	float get_shifted_error(const float *in_quadric, const V3 &in_shift, const float *in_delta_arg) const;
	void add_shifted(float *out_to, const float *in_from, const V3 &in_shift, const float *in_delta_arg) const;
	bool pair_wedges(uint32_t in_from, uint32_t in_to, uint32_t *out_target) const;
	bool get_collapse_cost(uint32_t in_from, uint32_t in_to, float &out_cost) const;
	bool get_entry(uint32_t in_a_arg, uint32_t in_b_arg, QueueEntry &out_entry) const;
	void get_entries(uint32_t in_class, LocalVector<QueueEntry> &out_entries) const;
	bool has_flip(uint32_t in_from, uint32_t in_to) const;
	bool has_valid_link(uint32_t in_from, uint32_t in_to) const;

	void unlink_corner(uint32_t in_corner, uint32_t in_class);
	void kill_face(uint32_t in_face, uint32_t in_drained);
	void collapse(uint32_t in_from, uint32_t in_to, const uint32_t *in_target);
	void collapse_if_valid(const QueueEntry &in_entry);
	void push_new_edges_of(uint32_t in_class);
	void prune_component(uint32_t in_component);

	uint32_t get_bucket(float in_cost) const;
	void queue_push(const QueueEntry &in_entry);
	void queue_fill(const LocalVector<QueueEntry> &in_entries);
	QueueEntry queue_pop();
	void prefetch_following(const QueueEntry &in_entry) const;
	void build_queue();
	bool run_queue();

public:
	Simplifier(const SimplifyMesh &in_mesh, uint32_t in_options, float in_error_arg);
	void simplify_to(uint32_t in_index_count) override;
	uint32_t write(uint32_t *out_indices) const override;
	float get_error() const override { return std::sqrt(worst_cost); }
};

template <uint32_t N>
void Simplifier<N>::set_up_attributes(const SimplifyMesh &in_mesh) {
	attributes = in_mesh.attributes;
	attribute_stride = in_mesh.attribute_weights.size();
	for (uint32_t i = 0; i < attribute_stride; i++) {
		const float weight = in_mesh.attribute_weights[i];
		if (weight > 0.0f) {
			slots[attribute_count] = i;
			weights_squared[attribute_count] = weight * weight * ATTRIBUTE_UNIT * ATTRIBUTE_UNIT;
			attribute_count++;
		}
	}
	ASSERT_IN_DEV_BUILD(N == ANY_ATTRIBUTES || attribute_count == N);
	attribute_offset = QUADRIC_ATTRIBUTES + 4 * get_dim();
	quadric_stride = attribute_offset + get_dim();
}

template <uint32_t N>
void Simplifier<N>::build_classes(const SimplifyMesh &in_mesh, LocalVector<uint32_t> &out_wedge_of) {
	const uint32_t vertex_count = in_mesh.vertex_count;
	LocalVector<uint32_t> class_of;
	class_of.resize(vertex_count);
	class_count = generate_vertex_remap(class_of.ptr(), in_mesh.indices, Span<uint8_t>(reinterpret_cast<const uint8_t *>(in_mesh.positions), uint64_t(vertex_count) * 3 * sizeof(float)), 3 * sizeof(float));

	float origin[3];
	const float scale = measure_box(in_mesh.positions, vertex_count, origin);
	classes.resize(class_count);
	LocalVector<uint32_t> class_vertex;
	class_vertex.resize_initialized(class_count);
	for (uint32_t c = 0; c < class_count; c++) {
		class_vertex[c] = NONE;
		classes[c] = ClassState();
	}
	for (uint32_t v = 0; v < vertex_count; v++) {
		const uint32_t c = class_of[v];
		if (c == UNUSED_VERTEX || class_vertex[c] != NONE) {
			continue;
		}
		class_vertex[c] = v;
		for (int axis = 0; axis < 3; axis++) {
			classes[c].position[axis] = (in_mesh.positions[v * 3 + axis] - origin[axis]) / scale;
		}
	}

	if (get_dim() > 0) {
		build_wedges(class_of.ptr(), vertex_count, out_wedge_of);
		return;
	}
	wedge_class.resize(class_count);
	for (uint32_t c = 0; c < class_count; c++) {
		wedge_class[c] = c;
		classes[c].first_wedge = c;
		classes[c].wedge_count = 1;
	}
	wedge_vertex = std::move(class_vertex);
	out_wedge_of = std::move(class_of);
}

// Lists the used vertices by class. Class c owns out_order from out_first[c] up to out_first[c + 1].
template <uint32_t N>
void Simplifier<N>::group_vertices(const uint32_t *in_class_of, uint32_t in_vertex_count, LocalVector<uint32_t> &out_first, LocalVector<uint32_t> &out_order) const {
	out_first.resize_initialized(class_count + 1);
	for (uint32_t v = 0; v < in_vertex_count; v++) {
		if (in_class_of[v] != UNUSED_VERTEX) {
			out_first[in_class_of[v] + 1]++;
		}
	}
	for (uint32_t c = 0; c < class_count; c++) {
		out_first[c + 1] += out_first[c];
	}
	out_order.resize(out_first[class_count]);
	LocalVector<uint32_t> cursor(out_first);
	for (uint32_t v = 0; v < in_vertex_count; v++) {
		if (in_class_of[v] != UNUSED_VERTEX) {
			out_order[cursor[in_class_of[v]]++] = v;
		}
	}
}

template <uint32_t N>
bool Simplifier<N>::has_equal_attributes(uint32_t in_vertex_a, uint32_t in_vertex_b) const {
	for (uint32_t k = 0; k < get_dim(); k++) {
		if (attributes[uint64_t(in_vertex_a) * attribute_stride + slots[k]] != attributes[uint64_t(in_vertex_b) * attribute_stride + slots[k]]) {
			return false;
		}
	}
	return true;
}

// Returns the wedge from in_first_wedge on that holds the same attributes as the vertex, or NONE.
template <uint32_t N>
uint32_t Simplifier<N>::find_wedge(uint32_t in_first_wedge, uint32_t in_vertex) const {
	for (uint32_t w = in_first_wedge; w < wedge_class.size(); w++) {
		if (has_equal_attributes(wedge_vertex[w], in_vertex)) {
			return w;
		}
	}
	return NONE;
}

// Vertices at one position with equal attributes are one wedge. The wedges of a class get consecutive ids.
template <uint32_t N>
void Simplifier<N>::build_wedges(const uint32_t *in_class_of, uint32_t in_vertex_count, LocalVector<uint32_t> &out_wedge_of) {
	LocalVector<uint32_t> first;
	LocalVector<uint32_t> order;
	group_vertices(in_class_of, in_vertex_count, first, order);

	out_wedge_of.resize(in_vertex_count);
	for (uint32_t c = 0; c < class_count; c++) {
		const uint32_t first_wedge = wedge_class.size();
		for (uint32_t i = first[c]; i < first[c + 1]; i++) {
			const uint32_t v = order[i];
			uint32_t found = find_wedge(first_wedge, v);
			if (found == NONE) {
				found = wedge_class.size();
				wedge_class.push_back(c);
				wedge_vertex.push_back(v);
			}
			out_wedge_of[v] = found;
		}
		classes[c].first_wedge = first_wedge;
		classes[c].wedge_count = uint16_t(MIN(uint32_t(wedge_class.size()) - first_wedge, uint32_t(UINT16_MAX)));
	}
}

template <uint32_t N>
void Simplifier<N>::build_faces(Span<uint32_t> in_indices_arg, const LocalVector<uint32_t> &in_wedge_of) {
	corners.resize(in_indices_arg.size());
	face_alive.resize_initialized(face_count);
	for (uint32_t i = 0; i < in_indices_arg.size(); i++) {
		Corner &corner = get_corner(i);
		corner = Corner();
		corner.wedge = in_wedge_of[in_indices_arg[i]];
		corner.cls = wedge_class[corner.wedge];
	}
	for (uint32_t f = 0; f < face_count; f++) {
		const uint32_t a = get_corner_class(f * 3);
		const uint32_t b = get_corner_class(f * 3 + 1);
		const uint32_t c = get_corner_class(f * 3 + 2);
		if (a == b || b == c || a == c) {
			continue;
		}
		face_alive[f] = 1;
		alive_indices += 3;
		for (uint32_t k = 0; k < 3; k++) {
			const uint32_t corner = f * 3 + k;
			ClassState &state = get_state(get_corner_class(corner));
			get_corner(corner).next = state.head;
			if (state.head != NONE) {
				get_corner(state.head).prev = corner;
			}
			state.head = corner;
			state.faces++;
		}
	}
}

template <uint32_t N>
void Simplifier<N>::add_face_quadric(uint32_t in_face) {
	const uint32_t wedges[3] = { get_corner(in_face * 3).wedge, get_corner(in_face * 3 + 1).wedge, get_corner(in_face * 3 + 2).wedge };
	const V3 origin = get_position(get_corner_class(in_face * 3));
	const V3 e1 = sub(get_position(get_corner_class(in_face * 3 + 1)), origin);
	const V3 e2 = sub(get_position(get_corner_class(in_face * 3 + 2)), origin);
	const V3 normal = cross3(e1, e2);
	const float length_squared = dot3(normal, normal);
	if (!(length_squared > 0.0f)) {
		return;
	}
	const float length = std::sqrt(length_squared);
	const float area = length * 0.5f;
	const V3 unit = { normal.x / length, normal.y / length, normal.z / length };

	// A face plane passes through each corner's own origin, so it adds nothing to the vector and constant terms.
	float matrix[6] = {};
	add_outer_product(matrix, unit, area);
	const V3 across1 = cross3(e2, normal);
	const V3 across2 = cross3(normal, e1);
	float gradients[3 * MAX_ATTRIBUTES];
	for (uint32_t k = 0; k < get_dim(); k++) {
		const float d1 = get_attribute(wedges[1], k) - get_attribute(wedges[0], k);
		const float d2 = get_attribute(wedges[2], k) - get_attribute(wedges[0], k);
		// The attribute changes by d1 along e1 and d2 along e2, and stays constant along the normal.
		const V3 g = { (d1 * across1.x + d2 * across2.x) / length_squared, (d1 * across1.y + d2 * across2.y) / length_squared, (d1 * across1.z + d2 * across2.z) / length_squared };
		const float weight = area * weights_squared[k];
		add_outer_product(matrix, g, weight);
		gradients[3 * k] = weight * g.x;
		gradients[3 * k + 1] = weight * g.y;
		gradients[3 * k + 2] = weight * g.z;
	}
	for (uint32_t corner = 0; corner < 3; corner++) {
		float *quadric = get_quadric(wedges[corner]);
		for (uint32_t i = 0; i < 6; i++) {
			quadric[QUADRIC_MATRIX + i] += matrix[i];
		}
		quadric[QUADRIC_AREA] += area;
		for (uint32_t k = 0; k < get_dim(); k++) {
			for (uint32_t i = 0; i < 3; i++) {
				quadric[QUADRIC_ATTRIBUTES + 4 * k + i] += gradients[3 * k + i];
			}
		}
	}
}

template <uint32_t N>
void Simplifier<N>::build_quadrics() {
	quadrics.resize_initialized(uint64_t(wedge_class.size()) * quadric_stride);
	for (uint32_t w = 0; w < wedge_class.size(); w++) {
		for (uint32_t k = 0; k < get_dim(); k++) {
			get_quadric(w)[attribute_offset + k] = attributes[uint64_t(wedge_vertex[w]) * attribute_stride + slots[k]];
		}
	}
	for (uint32_t f = 0; f < face_count; f++) {
		if (face_alive[f]) {
			add_face_quadric(f);
		}
	}
}

// A position never moves when a neighbor joins it by a number of faces other than two, or by two faces of opposite winding
// that turn the wrong way. That covers open edges, edges shared by many faces, and a position with too many wedges.
template <uint32_t N>
void Simplifier<N>::lock_open_classes() {
	// The low half counts the faces that leave a position toward a neighbor, the high half the faces that arrive from it.
	LocalVector<uint32_t> tally;
	tally.resize_initialized(class_count);
	// The neighbors one position touches, in the order of its faces: each face adds the class after and the class before.
	LocalVector<uint32_t> after;
	LocalVector<uint32_t> before;
	after.resize(64);
	before.resize(64);
	for (uint32_t c = 0; c < class_count; c++) {
		ClassState &state = get_state(c);
		uint32_t count = 0;
		for (uint32_t corner = state.head; corner != NONE; corner = get_corner(corner).next) {
			if (count == after.size()) {
				after.resize(count * 2);
				before.resize(count * 2);
			}
			after.ptr()[count] = get_corner_class(get_next_corner(corner));
			before.ptr()[count] = get_corner_class(get_prev_corner(corner));
			tally.ptr()[after.ptr()[count]] += 1;
			tally.ptr()[before.ptr()[count]] += 0x10000;
			count++;
		}
		// Every neighbor after the position is also before it once, so checking those covers the neighbors before it.
		bool open = state.wedge_count > MAX_WEDGES;
		for (uint32_t i = 0; i < count; i++) {
			open = open || tally.ptr()[after.ptr()[i]] != 0x10001;
			tally.ptr()[after.ptr()[i]] = 0;
		}
		for (uint32_t i = 0; i < count; i++) {
			tally.ptr()[before.ptr()[i]] = 0;
		}
		state.locked = open;
	}
}

// The mean squared error of the quadric at the shifted point, which is also the quadric's constant once it moves to that point.
template <uint32_t N>
float Simplifier<N>::get_shifted_error(const float *in_quadric, const V3 &in_shift, const float *in_delta_arg) const {
	const float *m = in_quadric + QUADRIC_MATRIX;
	const float *b = in_quadric + QUADRIC_VECTOR;
	const V3 ms = { m[0] * in_shift.x + m[1] * in_shift.y + m[2] * in_shift.z, m[1] * in_shift.x + m[3] * in_shift.y + m[4] * in_shift.z, m[2] * in_shift.x + m[4] * in_shift.y + m[5] * in_shift.z };
	float error = in_quadric[QUADRIC_CONSTANT] + 2.0f * (b[0] * in_shift.x + b[1] * in_shift.y + b[2] * in_shift.z) + dot3(in_shift, ms);
	for (uint32_t k = 0; k < get_dim(); k++) {
		const float *g = in_quadric + QUADRIC_ATTRIBUTES + 4 * k;
		const float gs = g[0] * in_shift.x + g[1] * in_shift.y + g[2] * in_shift.z;
		error += in_delta_arg[k] * (2.0f * g[3] - 2.0f * gs + weights_squared[k] * in_quadric[QUADRIC_AREA] * in_delta_arg[k]);
	}
	return error;
}

// Adds in_from to out_to after moving its origin by the shift and the attribute change.
template <uint32_t N>
void Simplifier<N>::add_shifted(float *out_to, const float *in_from, const V3 &in_shift, const float *in_delta_arg) const {
	const float *m = in_from + QUADRIC_MATRIX;
	out_to[QUADRIC_CONSTANT] += get_shifted_error(in_from, in_shift, in_delta_arg);
	out_to[QUADRIC_VECTOR] += in_from[QUADRIC_VECTOR] + m[0] * in_shift.x + m[1] * in_shift.y + m[2] * in_shift.z;
	out_to[QUADRIC_VECTOR + 1] += in_from[QUADRIC_VECTOR + 1] + m[1] * in_shift.x + m[3] * in_shift.y + m[4] * in_shift.z;
	out_to[QUADRIC_VECTOR + 2] += in_from[QUADRIC_VECTOR + 2] + m[2] * in_shift.x + m[4] * in_shift.y + m[5] * in_shift.z;
	for (uint32_t k = 0; k < get_dim(); k++) {
		const float *g = in_from + QUADRIC_ATTRIBUTES + 4 * k;
		for (uint32_t i = 0; i < 3; i++) {
			out_to[QUADRIC_VECTOR + i] -= in_delta_arg[k] * g[i];
		}
		out_to[QUADRIC_ATTRIBUTES + 4 * k + 3] += g[3] - (g[0] * in_shift.x + g[1] * in_shift.y + g[2] * in_shift.z) + weights_squared[k] * in_from[QUADRIC_AREA] * in_delta_arg[k];
	}
	for (uint32_t i = 0; i < 6; i++) {
		out_to[QUADRIC_MATRIX + i] += m[i];
	}
	out_to[QUADRIC_AREA] += in_from[QUADRIC_AREA];
	for (uint32_t k = 0; k < get_dim(); k++) {
		for (uint32_t i = 0; i < 3; i++) {
			out_to[QUADRIC_ATTRIBUTES + 4 * k + i] += in_from[QUADRIC_ATTRIBUTES + 4 * k + i];
		}
	}
}

// Finds the wedge of in_to that each wedge of in_from joins, from the faces the two share. Fails when a wedge has no such face
// or two faces disagree, because then the attributes around the edge do not line up.
template <uint32_t N>
bool Simplifier<N>::pair_wedges(uint32_t in_from, uint32_t in_to, uint32_t *out_target) const {
	const ClassState &from = get_state(in_from);
	const uint32_t first = from.first_wedge;
	const uint32_t count = from.wedge_count;
	if (count == 1 && get_state(in_to).wedge_count == 1) {
		out_target[0] = get_state(in_to).first_wedge;
		return true;
	}
	for (uint32_t i = 0; i < count; i++) {
		out_target[i] = NONE;
	}
	for (uint32_t corner = get_state(in_from).head; corner != NONE; corner = get_corner(corner).next) {
		const uint32_t next = get_next_corner(corner);
		const uint32_t prev = get_prev_corner(corner);
		const uint32_t other = get_corner_class(next) == in_to ? next : (get_corner_class(prev) == in_to ? prev : NONE);
		if (other == NONE) {
			continue;
		}
		uint32_t &target = out_target[get_corner(corner).wedge - first];
		if (target != NONE && target != get_corner(other).wedge) {
			return false;
		}
		target = get_corner(other).wedge;
	}
	for (uint32_t i = 0; i < count; i++) {
		if (out_target[i] == NONE) {
			return false;
		}
	}
	return true;
}

template <uint32_t N>
bool Simplifier<N>::get_collapse_cost(uint32_t in_from, uint32_t in_to, float &out_cost) const {
	uint32_t target[MAX_WEDGES];
	if (!pair_wedges(in_from, in_to, target)) {
		return false;
	}
	const V3 shift = sub(get_position(in_to), get_position(in_from));
	float error = 0.0f;
	float area = 0.0f;
	float delta[MAX_ATTRIBUTES];
	const ClassState &from = get_state(in_from);
	const ClassState &to = get_state(in_to);
	const uint32_t first = from.first_wedge;
	for (uint32_t i = 0; i < from.wedge_count; i++) {
		for (uint32_t k = 0; k < get_dim(); k++) {
			delta[k] = get_attribute(target[i], k) - get_attribute(first + i, k);
		}
		error += get_shifted_error(get_quadric(first + i), shift, delta);
		area += get_quadric(first + i)[QUADRIC_AREA];
	}
	for (uint32_t w = to.first_wedge; w < to.first_wedge + to.wedge_count; w++) {
		error += get_quadric(w)[QUADRIC_CONSTANT];
		area += get_quadric(w)[QUADRIC_AREA];
	}
	float cost = area > 0.0f && error > 0.0f ? error / area : 0.0f;
	if (options & SIMPLIFY_REGULARIZE) {
		cost += REGULARIZE_WEIGHT * dot3(shift, shift);
	}
	out_cost = cost;
	return cost <= limit;
}

// Makes the entry for the cheaper direction of an edge. Fails when neither direction can collapse within the limit.
template <uint32_t N>
bool Simplifier<N>::get_entry(uint32_t in_a_arg, uint32_t in_b_arg, QueueEntry &out_entry) const {
	float cost_ab = 0.0f;
	float cost_ba = 0.0f;
	const bool ab = !get_state(in_a_arg).locked && get_collapse_cost(in_a_arg, in_b_arg, cost_ab);
	const bool ba = !get_state(in_b_arg).locked && get_collapse_cost(in_b_arg, in_a_arg, cost_ba);
	if (!ab && !ba) {
		return false;
	}
	const bool forward = ab && (!ba || cost_ab <= cost_ba);
	out_entry = { forward ? cost_ab : cost_ba, forward ? in_a_arg : in_b_arg, forward ? in_b_arg : in_a_arg, get_state(in_a_arg).version + get_state(in_b_arg).version };
	return true;
}

// True when moving in_from onto in_to turns a face around in_from too far, or folds it over.
template <uint32_t N>
bool Simplifier<N>::has_flip(uint32_t in_from, uint32_t in_to) const {
	const V3 from = get_position(in_from);
	const V3 to = get_position(in_to);
	for (uint32_t corner = get_state(in_from).head; corner != NONE; corner = get_corner(corner).next) {
		const uint32_t a = get_corner_class(get_next_corner(corner));
		const uint32_t b = get_corner_class(get_prev_corner(corner));
		if (a == in_to || b == in_to) {
			continue;
		}
		const V3 pa = get_position(a);
		const V3 pb = get_position(b);
		// The neighbors' quadrics are priced next if this collapse goes through.
		prefetch(get_quadric(get_state(a).first_wedge));
		prefetch(get_quadric(get_state(b).first_wedge));
		const V3 before = cross3(sub(pa, from), sub(pb, from));
		const V3 after = cross3(sub(pa, to), sub(pb, to));
		// The cosine of the turn is below the limit, compared without the square root.
		const float along = dot3(before, after);
		if (along < 0.0f || along * along < MIN_NORMAL_COSINE * MIN_NORMAL_COSINE * dot3(before, before) * dot3(after, after)) {
			return true;
		}
	}
	return false;
}

// The collapse may not join two corners of the surface that only touch: in_from and in_to may share only the two vertices
// opposite their edge. A closed fan of three triangles on each side would also leave two copies of one triangle.
template <uint32_t N>
bool Simplifier<N>::has_valid_link(uint32_t in_from, uint32_t in_to) const {
	if (get_state(in_from).faces == 3 && get_state(in_to).faces == 3) {
		return false;
	}
	const uint32_t near = take_marks();
	link_token = near;
	const uint32_t counted = near + 1;
	for (uint32_t corner = get_state(in_from).head; corner != NONE; corner = get_corner(corner).next) {
		marks.ptr()[get_corner_class(get_next_corner(corner))] = near;
		marks.ptr()[get_corner_class(get_prev_corner(corner))] = near;
	}
	uint32_t shared_faces = 0;
	uint32_t shared_vertices = 0;
	for (uint32_t corner = get_state(in_to).head; corner != NONE; corner = get_corner(corner).next) {
		const uint32_t a = get_corner_class(get_next_corner(corner));
		const uint32_t b = get_corner_class(get_prev_corner(corner));
		shared_faces += (a == in_from || b == in_from) ? 1 : 0;
		for (const uint32_t x : { a, b }) {
			if (x != in_from && marks.ptr()[x] == near) {
				marks.ptr()[x] = counted;
				shared_vertices++;
			}
		}
	}
	return shared_faces == 2 && shared_vertices == 2;
}

template <uint32_t N>
void Simplifier<N>::unlink_corner(uint32_t in_corner, uint32_t in_class) {
	const uint32_t prev = get_corner(in_corner).prev;
	const uint32_t next = get_corner(in_corner).next;
	if (prev != NONE) {
		get_corner(prev).next = next;
	} else {
		get_state(in_class).head = next;
	}
	if (next != NONE) {
		get_corner(next).prev = prev;
	}
}

// The corner list of in_drained is being walked by the caller, who keeps it in order, so its corner stays where it is.
template <uint32_t N>
void Simplifier<N>::kill_face(uint32_t in_face, uint32_t in_drained) {
	for (uint32_t k = 0; k < 3; k++) {
		const uint32_t cls = get_corner_class(in_face * 3 + k);
		if (cls != in_drained) {
			unlink_corner(in_face * 3 + k, cls);
		}
		get_state(cls).faces--;
	}
	face_alive[in_face] = 0;
	alive_indices -= 3;
}

template <uint32_t N>
void Simplifier<N>::collapse(uint32_t in_from, uint32_t in_to, const uint32_t *in_target) {
	ClassState &from = get_state(in_from);
	ClassState &to = get_state(in_to);
	const uint32_t first = from.first_wedge;
	const V3 shift = sub(get_position(in_to), get_position(in_from));
	float delta[MAX_ATTRIBUTES];
	for (uint32_t i = 0; i < from.wedge_count; i++) {
		for (uint32_t k = 0; k < get_dim(); k++) {
			delta[k] = get_attribute(in_target[i], k) - get_attribute(first + i, k);
		}
		add_shifted(get_quadric(in_target[i]), get_quadric(first + i), shift, delta);
	}

	uint32_t corner = from.head;
	while (corner != NONE) {
		Corner &entry = get_corner(corner);
		const uint32_t next = entry.next;
		const uint32_t face = corner / 3;
		const uint32_t a = get_corner_class(get_next_corner(corner));
		const uint32_t b = get_corner_class(get_prev_corner(corner));
		if (a == in_to || b == in_to) {
			kill_face(face, in_from);
		} else {
			entry.wedge = in_target[entry.wedge - first];
			entry.cls = in_to;
			entry.next = to.head;
			entry.prev = NONE;
			if (to.head != NONE) {
				get_corner(to.head).prev = corner;
			}
			to.head = corner;
			to.faces++;
		}
		corner = next;
	}
	from.head = NONE;
	from.faces = 0;
	from.version++;
	to.version++;
	collapse_count++;
}

// Collapses an edge from the queue if it still holds. Otherwise tries the other direction once, at that direction's own cost.
template <uint32_t N>
void Simplifier<N>::collapse_if_valid(const QueueEntry &in_entry) {
	const uint32_t from = in_entry.from;
	const uint32_t to = in_entry.to & ~LAST_TRY;
	uint32_t target[MAX_WEDGES];
	if (!has_flip(from, to) && has_valid_link(from, to) && pair_wedges(from, to, target)) {
		const V3 shift = sub(get_position(to), get_position(from));
		const float regularize = (options & SIMPLIFY_REGULARIZE) ? REGULARIZE_WEIGHT * dot3(shift, shift) : 0.0f;
		worst_cost = in_entry.cost - regularize > worst_cost ? in_entry.cost - regularize : worst_cost;
		collapse(from, to, target);
		push_new_edges_of(to);
		return;
	}
	refused_count++;
	float cost = 0.0f;
	if (!(in_entry.to & LAST_TRY) && !get_state(to).locked && get_collapse_cost(to, from, cost)) {
		queue_push({ cost, to, from | LAST_TRY, get_state(from).version + get_state(to).version });
	}
}

// Queues the edges that the last collapse made. Its older edges keep their entries, which are priced again when they come up.
template <uint32_t N>
void Simplifier<N>::push_new_edges_of(uint32_t in_class) {
	for (uint32_t corner = get_state(in_class).head; corner != NONE; corner = get_corner(corner).next) {
		for (const uint32_t x : { get_corner_class(get_next_corner(corner)), get_corner_class(get_prev_corner(corner)) }) {
			QueueEntry entry;
			if (marks.ptr()[x] == link_token && get_entry(in_class, x, entry)) {
				queue_push(entry);
			}
			if (marks.ptr()[x] == link_token) {
				marks.ptr()[x] = link_token + 1;
			}
		}
	}
}

template <uint32_t N>
void Simplifier<N>::prune_component(uint32_t in_component) {
	if (component_start.is_empty()) {
		list_component_faces();
	}
	for (uint32_t i = component_start[in_component]; i < component_start[in_component + 1]; i++) {
		if (face_alive[component_faces[i]]) {
			kill_face(component_faces[i], NONE);
		}
	}
}

template <uint32_t N>
uint32_t Simplifier<N>::get_bucket(float in_cost) const {
	uint32_t bits;
	memcpy(&bits, &in_cost, sizeof(bits));
	return MIN(bits >> BUCKET_SHIFT, uint32_t(bucket_head.size() - 1));
}

template <uint32_t N>
void Simplifier<N>::queue_push(const QueueEntry &in_entry) {
	const uint32_t bucket = get_bucket(in_entry.cost);
	uint32_t slot = free_entry;
	if (slot == NONE) {
		slot = queue.size();
		queue.push_back(in_entry);
	} else {
		free_entry = queue.ptr()[slot].next;
		queue.ptr()[slot] = in_entry;
	}
	queue.ptr()[slot].next = bucket_head.ptr()[bucket];
	bucket_head.ptr()[bucket] = slot;
	lowest_bucket = MIN(lowest_bucket, bucket);
	queued_count++;
}

// Fills an empty queue with entries laid out in pop order, so that the first pops read memory in a line. Only the buckets
// between the cheapest and the dearest entry are counted, which is a small part of all buckets.
template <uint32_t N>
void Simplifier<N>::queue_fill(const LocalVector<QueueEntry> &in_entries) {
	if (in_entries.is_empty()) {
		return;
	}
	const QueueEntry *entries = in_entries.ptr();
	const uint32_t entry_count = in_entries.size();
	uint32_t low = UINT32_MAX;
	uint32_t high = 0;
	for (uint32_t i = 0; i < entry_count; i++) {
		const uint32_t bucket = get_bucket(entries[i].cost);
		low = MIN(low, bucket);
		high = MAX(high, bucket);
	}
	const uint32_t span = high - low + 1;
	LocalVector<uint32_t> start;
	start.resize_initialized(span + 1);
	uint32_t *starts = start.ptr();
	for (uint32_t i = 0; i < entry_count; i++) {
		starts[get_bucket(entries[i].cost) - low + 1]++;
	}
	for (uint32_t b = 0; b < span; b++) {
		starts[b + 1] += starts[b];
	}
	queue.resize(entry_count);
	QueueEntry *ordered = queue.ptr();
	LocalVector<uint32_t> cursor(start);
	uint32_t *cursors = cursor.ptr();
	for (uint32_t i = 0; i < entry_count; i++) {
		const uint32_t b = get_bucket(entries[i].cost) - low;
		const uint32_t slot = cursors[b]++;
		ordered[slot] = entries[i];
		ordered[slot].next = slot + 1 < starts[b + 1] ? slot + 1 : NONE;
	}
	for (uint32_t b = 0; b < span; b++) {
		if (starts[b] != starts[b + 1]) {
			bucket_head.ptr()[low + b] = starts[b];
		}
	}
	lowest_bucket = MIN(lowest_bucket, low);
	queued_count = entry_count;
}

template <uint32_t N>
QueueEntry Simplifier<N>::queue_pop() {
	while (bucket_head.ptr()[lowest_bucket] == NONE) {
		lowest_bucket++;
	}
	const uint32_t slot = bucket_head.ptr()[lowest_bucket];
	const QueueEntry entry = queue.ptr()[slot];
	bucket_head.ptr()[lowest_bucket] = entry.next;
	queue.ptr()[slot].next = free_entry;
	free_entry = slot;
	queued_count--;
	return entry;
}

// Joins the three classes of each face, so that the classes of one piece end up under one root.
template <uint32_t N>
void Simplifier<N>::join_pieces() {
	piece_parent.resize(class_count);
	for (uint32_t c = 0; c < class_count; c++) {
		piece_parent[c] = c;
	}
	for (uint32_t f = 0; f < face_count; f++) {
		if (face_alive[f]) {
			const uint32_t root = find_root(piece_parent, get_corner_class(f * 3));
			piece_parent.ptr()[find_root(piece_parent, get_corner_class(f * 3 + 1))] = root;
			piece_parent.ptr()[find_root(piece_parent, get_corner_class(f * 3 + 2))] = root;
		}
	}
}

template <uint32_t N>
uint32_t Simplifier<N>::find_component(uint32_t in_class) {
	return piece_of_root[find_root(piece_parent, in_class)];
}

// Numbers the pieces in the order of their first class, and sizes component_cost to match.
template <uint32_t N>
void Simplifier<N>::label_components() {
	piece_of_root.resize(class_count);
	for (uint32_t c = 0; c < class_count; c++) {
		piece_of_root[c] = NONE;
	}
	uint32_t component_count = 0;
	for (uint32_t c = 0; c < class_count; c++) {
		if (get_state(c).faces == 0) {
			continue;
		}
		uint32_t &component = piece_of_root[find_root(piece_parent, c)];
		if (component == NONE) {
			component = component_count++;
		}
	}
	component_cost.resize(component_count);
}

// Prices each piece at the square of its longest side.
template <uint32_t N>
void Simplifier<N>::price_components() {
	const uint32_t component_count = component_cost.size();
	LocalVector<float> boxes;
	boxes.resize(component_count * 6);
	for (uint32_t c = 0; c < component_count; c++) {
		for (uint32_t axis = 0; axis < 3; axis++) {
			boxes[c * 6 + axis] = FLT_MAX;
			boxes[c * 6 + 3 + axis] = -FLT_MAX;
		}
	}
	for (uint32_t c = 0; c < class_count; c++) {
		if (get_state(c).faces != 0) {
			grow_box(boxes.ptr() + find_component(c) * 6, get_position(c));
		}
	}
	for (uint32_t c = 0; c < component_count; c++) {
		float side = 0.0f;
		for (uint32_t axis = 0; axis < 3; axis++) {
			const float extent = boxes[c * 6 + 3 + axis] - boxes[c * 6 + axis];
			side = extent > side ? extent : side;
		}
		component_cost[c] = side * side;
	}
}

// Lists the live faces of each piece, so a removal can find them. A collapse joins two classes of one piece, so a live face
// keeps the piece it started in.
template <uint32_t N>
void Simplifier<N>::list_component_faces() {
	const uint32_t component_count = component_cost.size();
	component_start.resize_initialized(component_count + 1);
	for (uint32_t f = 0; f < face_count; f++) {
		if (face_alive[f]) {
			component_start[find_component(get_corner_class(f * 3)) + 1]++;
		}
	}
	for (uint32_t c = 0; c < component_count; c++) {
		component_start[c + 1] += component_start[c];
	}
	component_faces.resize(component_start[component_count]);
	LocalVector<uint32_t> cursor(component_start);
	for (uint32_t f = 0; f < face_count; f++) {
		if (face_alive[f]) {
			component_faces[cursor[find_component(get_corner_class(f * 3))]++] = f;
		}
	}
}

template <uint32_t N>
void Simplifier<N>::build_components() {
	join_pieces();
	label_components();
	price_components();
}

// Prices each edge that leaves the class toward a class with a higher number, so that each edge is priced once.
template <uint32_t N>
void Simplifier<N>::get_entries(uint32_t in_class, LocalVector<QueueEntry> &out_entries) const {
	const uint32_t seen = take_marks();
	for (uint32_t corner = get_state(in_class).head; corner != NONE; corner = get_corner(corner).next) {
		for (const uint32_t x : { get_corner_class(get_next_corner(corner)), get_corner_class(get_prev_corner(corner)) }) {
			QueueEntry entry;
			if (x > in_class && marks.ptr()[x] != seen && get_entry(in_class, x, entry)) {
				out_entries.push_back(entry);
			}
			marks.ptr()[x] = seen;
		}
	}
}

template <uint32_t N>
void Simplifier<N>::build_queue() {
	queue.clear();
	free_entry = NONE;
	queued_count = 0;
	lowest_bucket = bucket_head.size() - 1;
	for (uint32_t i = 0; i < bucket_head.size(); i++) {
		bucket_head[i] = NONE;
	}
	refused_count = 0;
	LocalVector<QueueEntry> entries;
	// A closed mesh has three edges for every two faces.
	entries.reserve(uint64_t(face_count) * 3 / 2);
	for (uint32_t a = 0; a < class_count; a++) {
		if (get_state(a).faces != 0) {
			get_entries(a, entries);
		}
	}
	queue_fill(entries);
	if (options & SIMPLIFY_PRUNE) {
		for (uint32_t c = 0; c < component_cost.size(); c++) {
			if (component_cost[c] <= limit) {
				queue_push({ component_cost[c], c, PRUNE_TARGET, 0 });
			}
		}
	}
}

// Starts loading what the next two entries of the bucket will read, so the loads overlap the work on the entry in hand.
// A prune entry names a component, not two classes, so it has nothing to load.
template <uint32_t N>
void Simplifier<N>::prefetch_following(const QueueEntry &in_entry) const {
	if (in_entry.next == NONE) {
		return;
	}
	const QueueEntry &near_entry = queue.ptr()[in_entry.next];
	if (near_entry.to != PRUNE_TARGET) {
		const ClassState &from = get_state(near_entry.from);
		const ClassState &to = get_state(near_entry.to & ~LAST_TRY);
		if (from.head != NONE) {
			prefetch(&get_corner(from.head));
		}
		if (to.head != NONE) {
			prefetch(&get_corner(to.head));
		}
	}
	if (near_entry.next != NONE) {
		const QueueEntry &far_entry = queue.ptr()[near_entry.next];
		if (far_entry.to != PRUNE_TARGET) {
			prefetch(&get_state(far_entry.from));
			prefetch(&get_state(far_entry.to & ~LAST_TRY));
		}
	}
}

// Takes entries from the queue, cheapest first. Returns true when the goal is met, and false when the queue runs out.
template <uint32_t N>
bool Simplifier<N>::run_queue() {
	while (queued_count > 0) {
		if (alive_indices <= goal) {
			return true;
		}
		const QueueEntry entry = queue_pop();
		prefetch_following(entry);
		if (entry.to == PRUNE_TARGET) {
			prune_component(entry.from);
			worst_cost = entry.cost > worst_cost ? entry.cost : worst_cost;
			continue;
		}
		const uint32_t to = entry.to & ~LAST_TRY;
		if (entry.stamp != get_state(entry.from).version + get_state(to).version) {
			QueueEntry fresh;
			if (get_state(entry.from).faces != 0 && get_state(to).faces != 0 && get_entry(entry.from, to, fresh)) {
				queue_push(fresh);
			}
			continue;
		}
		if (get_state(entry.from).faces == 0 || get_state(to).faces == 0) {
			continue;
		}
		collapse_if_valid(entry);
	}
	return alive_indices <= goal;
}

template <uint32_t N>
void Simplifier<N>::simplify_to(uint32_t in_index_count) {
	goal = in_index_count;
	for (;;) {
		if (!queue_built) {
			build_queue();
			queue_built = true;
		}
		const uint32_t before = collapse_count;
		if (run_queue()) {
			return;
		}
		// Edges refused for their surroundings may pass once the collapses around them are made.
		if (collapse_count == before || refused_count == 0) {
			return;
		}
		queue_built = false;
	}
}

template <uint32_t N>
Simplifier<N>::Simplifier(const SimplifyMesh &in_mesh, uint32_t in_options, float in_error_arg) :
		options(in_options),
		limit(in_error_arg * in_error_arg),
		face_count(in_mesh.indices.size() / 3) {
	set_up_attributes(in_mesh);
	// Class and corner numbers follow the order of the faces, and the run loop moves between neighbors.
	LocalVector<uint32_t> ordered;
	SimplifyMesh mesh = in_mesh;
	if (is_scattered(in_mesh.indices)) {
		sort_faces_in_space(in_mesh, ordered);
		mesh.indices = Span<uint32_t>(ordered.ptr(), ordered.size());
	}
	LocalVector<uint32_t> wedge_of;
	build_classes(mesh, wedge_of);
	build_faces(mesh.indices, wedge_of);
	build_quadrics();
	lock_open_classes();
	marks.resize_initialized(class_count);
	uint32_t limit_bits;
	memcpy(&limit_bits, &limit, sizeof(limit_bits));
	bucket_head.resize(MIN((limit_bits >> BUCKET_SHIFT) + 1, MAX_BUCKETS));
	if (options & SIMPLIFY_PRUNE) {
		build_components();
	}
}

template <uint32_t N>
uint32_t Simplifier<N>::write(uint32_t *out_indices) const {
	uint32_t count = 0;
	for (uint32_t f = 0; f < face_count; f++) {
		if (face_alive[f]) {
			for (uint32_t k = 0; k < 3; k++) {
				out_indices[count++] = wedge_vertex[get_corner(f * 3 + k).wedge];
			}
		}
	}
	return count;
}

bool is_valid_mesh(const SimplifyMesh &in_mesh) {
	if (in_mesh.indices.size() % 3 != 0 || in_mesh.attribute_weights.size() > MAX_ATTRIBUTES) {
		return false;
	}
	if (in_mesh.indices.size() > 0 && in_mesh.positions == nullptr) {
		return false;
	}
	for (uint64_t i = 0; i < in_mesh.indices.size(); i++) {
		if (in_mesh.indices[i] >= in_mesh.vertex_count) {
			return false;
		}
	}
	for (uint64_t i = 0; i < in_mesh.attribute_weights.size(); i++) {
		if (in_mesh.attribute_weights[i] > 0.0f && in_mesh.attributes == nullptr) {
			return false;
		}
	}
	return true;
}

// Stands in for a mesh that cannot be simplified, so a caller needs no second path for it.
class InertSimplifier final : public MeshSimplifier {
	LocalVector<uint32_t> indices;

public:
	explicit InertSimplifier(Span<uint32_t> in_indices_arg) {
		indices.resize(in_indices_arg.size());
		for (uint32_t i = 0; i < indices.size(); i++) {
			indices[i] = in_indices_arg[i];
		}
	}
	void simplify_to(uint32_t) override {}
	uint32_t write(uint32_t *out_indices) const override {
		for (uint32_t i = 0; i < indices.size(); i++) {
			out_indices[i] = indices[i];
		}
		return indices.size();
	}
	float get_error() const override { return 0.0f; }
};

uint32_t count_attributes(const SimplifyMesh &in_mesh) {
	uint32_t count = 0;
	for (uint64_t i = 0; i < in_mesh.attribute_weights.size(); i++) {
		count += in_mesh.attribute_weights[i] > 0.0f ? 1 : 0;
	}
	return count;
}

} // namespace simplify_detail

std::unique_ptr<MeshSimplifier> create_simplifier(const SimplifyMesh &in_mesh, uint32_t in_options, float in_error_arg) {
	using namespace simplify_detail;
	if (!is_valid_mesh(in_mesh)) {
		PRINT_ERROR("Cannot simplify a mesh whose indices are not whole triangles of its vertices, or whose attributes are missing.");
		return std::make_unique<InertSimplifier>(in_mesh.indices);
	}
	// Meshes without attributes, with normals, and with normals and colors cover almost every caller.
	switch (count_attributes(in_mesh)) {
		case 0:
			return std::make_unique<Simplifier<0>>(in_mesh, in_options, in_error_arg);
		case 3:
			return std::make_unique<Simplifier<3>>(in_mesh, in_options, in_error_arg);
		case 6:
			return std::make_unique<Simplifier<6>>(in_mesh, in_options, in_error_arg);
		default:
			return std::make_unique<Simplifier<ANY_ATTRIBUTES>>(in_mesh, in_options, in_error_arg);
	}
}

uint32_t simplify(uint32_t *out_indices, const SimplifyMesh &in_mesh, const SimplifyTarget &in_target, float *out_error_arg) {
	const std::unique_ptr<MeshSimplifier> simplifier = create_simplifier(in_mesh, in_target.options, in_target.error);
	simplifier->simplify_to(in_target.index_count);
	if (out_error_arg) {
		*out_error_arg = simplifier->get_error();
	}
	return simplifier->write(out_indices);
}

float get_simplify_scale(const float *in_positions, uint32_t in_vertex_count) {
	float origin[3];
	return simplify_detail::measure_box(in_positions, in_vertex_count, origin);
}

} // namespace MeshTools
