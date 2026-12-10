/**************************************************************************/
/*  shape_spatial.h                                                            */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/containers/rid.h"
#include "core/math/geometry_spatial.h"
#include "core/variant/variant.h"
#include "systems/physics_spatial/physics_system_spatial_enums.h"

class OrblitShape3D;

class OrblitShapeOwner3D {
public:
	virtual void _shape_changed() = 0;
	virtual void remove_shape(OrblitShape3D *in_shape) = 0;

	virtual ~OrblitShapeOwner3D() {}
};

class OrblitShape3D {
	RID self;
	AABB aabb;
	bool configured = false;
	real_t custom_bias = 0.0;

	HashMap<OrblitShapeOwner3D *, int> owners;

protected:
	void configure(const AABB &in_aabb_arg);

public:
	enum FeatureType {
		FEATURE_POINT,
		FEATURE_EDGE,
		FEATURE_FACE,
		FEATURE_CIRCLE,
	};

	virtual real_t get_volume() const { return aabb.get_volume(); }

	_FORCE_INLINE_ void set_self(const RID &in_self) { self = in_self; }
	_FORCE_INLINE_ RID get_self() const { return self; }

	virtual PS3DE::ShapeType get_type() const = 0;

	_FORCE_INLINE_ const AABB &get_aabb() const { return aabb; }
	_FORCE_INLINE_ bool is_configured() const { return configured; }

	virtual bool is_concave() const { return false; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const = 0;
	virtual Vector3 get_support(const Vector3 &in_normal) const;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const = 0;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const = 0;
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_point, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const = 0;
	virtual bool intersect_point(const Vector3 &in_point) const = 0;
	virtual Vector3 get_moment_of_inertia(real_t in_mass) const = 0;

	virtual void set_data(const Variant &in_data_arg) = 0;
	virtual Variant get_data() const = 0;

	_FORCE_INLINE_ void set_custom_bias(real_t in_bias) { custom_bias = in_bias; }
	_FORCE_INLINE_ real_t get_custom_bias() const { return custom_bias; }

	void add_owner(OrblitShapeOwner3D *in_owner);
	void remove_owner(OrblitShapeOwner3D *in_owner);
	bool is_owner(OrblitShapeOwner3D *in_owner) const;
	const HashMap<OrblitShapeOwner3D *, int> &get_owners() const;

	OrblitShape3D() {}
	virtual ~OrblitShape3D();
};

class OrblitConcaveShape3D : public OrblitShape3D {
public:
	virtual bool is_concave() const override { return true; }
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override { out_amount = 0; }

	// Returns true to stop the query.
	typedef bool (*QueryCallback)(void *in_userdata, OrblitShape3D *in_convex);

	virtual void cull(const AABB &in_local_aabb, QueryCallback in_callback, void *in_userdata, bool in_invert_backface_collision) const = 0;

	OrblitConcaveShape3D() {}
};

class OrblitWorldBoundaryShape3D : public OrblitShape3D {
	Plane plane;

	void _setup(const Plane &in_plane);

public:
	Plane get_plane() const;

	virtual real_t get_volume() const override { return Math::INF; }
	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_WORLD_BOUNDARY; }
	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override { out_amount = 0; }

	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;
	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitWorldBoundaryShape3D();
};

class OrblitSeparationRayShape3D : public OrblitShape3D {
	real_t length = 1.0;
	bool slide_on_slope = false;

	void _setup(real_t in_length_arg, bool in_slide_on_slope);

public:
	real_t get_length() const;
	bool get_slide_on_slope() const;

	virtual real_t get_volume() const override { return 0.0; }
	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_SEPARATION_RAY; }
	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override;

	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitSeparationRayShape3D();
};

class OrblitSphereShape3D : public OrblitShape3D {
	real_t radius = 0.0;

	void _setup(real_t in_radius);

public:
	real_t get_radius() const;

	virtual real_t get_volume() const override { return 4.0 / 3.0 * Math::PI * radius * radius * radius; }

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_SPHERE; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override;
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitSphereShape3D();
};

class OrblitBoxShape3D : public OrblitShape3D {
	Vector3 half_extents;
	void _setup(const Vector3 &in_half_extents);

public:
	_FORCE_INLINE_ Vector3 get_half_extents() const { return half_extents; }
	virtual real_t get_volume() const override { return 8 * half_extents.x * half_extents.y * half_extents.z; }

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_BOX; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override;
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitBoxShape3D();
};

class OrblitCapsuleShape3D : public OrblitShape3D {
	real_t height = 0.0;
	real_t radius = 0.0;

	void _setup(real_t in_height_arg, real_t in_radius);

public:
	_FORCE_INLINE_ real_t get_height() const { return height; }
	_FORCE_INLINE_ real_t get_radius() const { return radius; }

	virtual real_t get_volume() const override { return 4.0 / 3.0 * Math::PI * radius * radius * radius + (height - radius * 2.0) * Math::PI * radius * radius; }

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_CAPSULE; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override;
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitCapsuleShape3D();
};

class OrblitCylinderShape3D : public OrblitShape3D {
	real_t height = 0.0;
	real_t radius = 0.0;

	void _setup(real_t in_height_arg, real_t in_radius);

public:
	_FORCE_INLINE_ real_t get_height() const { return height; }
	_FORCE_INLINE_ real_t get_radius() const { return radius; }

	virtual real_t get_volume() const override { return height * Math::PI * radius * radius; }

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_CYLINDER; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override;
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitCylinderShape3D();
};

struct OrblitConvexPolygonShape3D : public OrblitShape3D {
	Geometry3D::MeshData mesh;
	LocalVector<int> extreme_vertices;
	LocalVector<LocalVector<int>> vertex_neighbors;

	void _setup(const Vector<Vector3> &in_vertices);

public:
	const Geometry3D::MeshData &get_mesh() const { return mesh; }

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_CONVEX_POLYGON; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override;
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitConvexPolygonShape3D();
};

struct _Volume_BVH;
struct OrblitFaceShape3D;

// Tells a real edge, where a surface bends away or folds back, from a seam. A concave bend or a nearly flat one is a
// seam. The project settings can turn the removal off, then every edge is real.
struct OrblitSeamRule3D {
	bool enabled = true;
	real_t flat_cos = 1.0; // The cosine of the angle under which a bend is flat.

	[[nodiscard]] static OrblitSeamRule3D from_settings();
	[[nodiscard]] bool is_real_edge(const Vector3 &in_normal_a, const Vector3 &in_normal_b, const Vector3 &in_on_edge, const Vector3 &in_far_b) const;
};

struct OrblitConcavePolygonShape3D : public OrblitConcaveShape3D {
	// always a trimesh

	struct Face {
		Vector3 normal;
		int indices[3] = {};
		// Bit i is set when edge i, from vertex i to vertex i + 1, is real. Bit 3 + i is set when vertex i is real.
		// A clear bit is a seam of a flat surface that no body can catch on.
		uint8_t active_features = 0b111111;
	};

	Vector<Face> faces;
	Vector<Vector3> vertices;

	struct BVH {
		AABB aabb;
		int left = 0;
		int right = 0;

		int face_index = 0;
	};

	Vector<BVH> bvh;

	struct _CullParams {
		AABB aabb;
		QueryCallback callback = nullptr;
		void *userdata = nullptr;
		const Face *faces = nullptr;
		const Vector3 *vertices = nullptr;
		const BVH *bvh = nullptr;
		OrblitFaceShape3D *face = nullptr;
	};

	struct _SegmentCullParams {
		Vector3 from;
		Vector3 to;
		Vector3 dir;
		const Face *faces = nullptr;
		const Vector3 *vertices = nullptr;
		const BVH *bvh = nullptr;
		OrblitFaceShape3D *face = nullptr;

		Vector3 result;
		Vector3 normal;
		int face_index = -1;
		real_t min_d = 1e20;
		int collisions = 0;
	};

	bool backface_collision = false;

	void _cull_segment(int in_idx_arg, _SegmentCullParams *in_params) const;
	bool _cull(int in_idx_arg, _CullParams *in_params) const;

	void _fill_bvh(_Volume_BVH *in_bvh_tree, BVH *in_bvh_array, int &in_idx_arg);

	void _setup(const Vector<Vector3> &in_faces, bool in_backface_collision);
	void _find_seams();
	void _find_seam_corners();

public:
	Vector<Vector3> get_faces() const;

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_CONCAVE_POLYGON; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;

	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;

	virtual void cull(const AABB &in_local_aabb, QueryCallback in_callback, void *in_userdata, bool in_invert_backface_collision) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitConcavePolygonShape3D();
};

struct OrblitHeightMapShape3D : public OrblitConcaveShape3D {
	Vector<real_t> heights;
	int width = 0;
	int depth = 0;
	Vector3 local_origin;

	// Accelerator.
	struct Range {
		real_t min = 0.0;
		real_t max = 0.0;
	};
	LocalVector<Range> bounds_grid;
	int bounds_grid_width = 0;
	int bounds_grid_depth = 0;

	static const int BOUNDS_CHUNK_SIZE = 16;

	_FORCE_INLINE_ const Range &_get_bounds_chunk(int in_x_arg, int in_z) const {
		return bounds_grid[(in_z * bounds_grid_width) + in_x_arg];
	}

	_FORCE_INLINE_ real_t _get_height(int in_x_arg, int in_z) const {
		return heights[(in_z * width) + in_x_arg];
	}

	_FORCE_INLINE_ void _get_point(int in_x_arg, int in_z, Vector3 &out_point) const {
		out_point.x = in_x_arg - 0.5 * (width - 1.0);
		out_point.y = _get_height(in_x_arg, in_z);
		out_point.z = in_z - 0.5 * (depth - 1.0);
	}

	void _get_cell(const Vector3 &in_point, int &out_x_arg, int &out_y_arg, int &out_z) const;

	void _build_accelerator();

	// One byte per grid point. Bit 0 is the edge toward +x, bit 1 the edge toward +z, bit 2 the diagonal of the cell
	// at the point and bit 3 the point itself. A set bit is a real feature. A clear bit is a seam of a flat surface.
	Vector<uint8_t> real_features;

	struct Triangle {
		Vector3 vertex[3];
		Vector3 normal;
		bool valid = false;
	};

	// The triangles of one row of cells. Entry x + 1 is the cell at x and entry 0 is the cell off the grid.
	struct CellRow {
		LocalVector<Triangle> lower;
		LocalVector<Triangle> upper;
	};

	[[nodiscard]] Triangle _get_triangle(int in_x_arg, int in_z, bool in_upper) const;
	void _fill_row(int in_z, CellRow &out_row_arg) const;
	[[nodiscard]] uint8_t _get_edge_bits(int in_x_arg, const CellRow &in_row_arg, const CellRow &in_below, const OrblitSeamRule3D &in_rule) const;
	[[nodiscard]] bool _has_real_feature(int in_x_arg, int in_z, uint8_t in_bit) const;
	[[nodiscard]] uint8_t _get_face_features(int in_x_arg, int in_z, bool in_upper) const;
	void _find_seams();

	template <typename ProcessFunction>
	bool _intersect_grid_segment(ProcessFunction &in_process, const Vector3 &in_begin, const Vector3 &in_end_arg, int in_width_arg, int in_depth, const Vector3 &offset, Vector3 &out_point, Vector3 &out_normal) const;

	void _setup(const Vector<real_t> &in_heights, int in_width_arg, int in_depth, real_t in_min_height, real_t in_max_height);

public:
	Vector<real_t> get_heights() const;
	int get_width() const;
	int get_depth() const;

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_HEIGHTMAP; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_point, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;

	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;
	virtual void cull(const AABB &in_local_aabb, QueryCallback in_callback, void *in_userdata, bool in_invert_backface_collision) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	OrblitHeightMapShape3D();
};

//used internally
struct OrblitFaceShape3D : public OrblitShape3D {
	Vector3 normal; //cache
	Vector3 vertex[3];
	uint8_t active_features = 0b111111; // The same bits as the face of the mesh it comes from.
	bool backface_collision = false;
	bool invert_backface_collision = false;

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_CONCAVE_POLYGON; }

	const Vector3 &get_vertex(int in_idx_arg) const { return vertex[in_idx_arg]; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override;
	virtual Vector3 get_support(const Vector3 &in_normal) const override;
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override;
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override;

	virtual void set_data(const Variant &in_data_arg) override {}
	virtual Variant get_data() const override { return Variant(); }

	OrblitFaceShape3D();
};

struct OrblitMotionShape3D : public OrblitShape3D {
	OrblitShape3D *shape = nullptr;
	Vector3 motion;

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_CONVEX_POLYGON; }

	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override {
		Vector3 cast = in_transform.basis.xform(motion);
		real_t mina, maxa;
		real_t minb, maxb;
		Transform3D ofsb = in_transform;
		ofsb.origin += cast;
		shape->project_range(in_normal, in_transform, mina, maxa);
		shape->project_range(in_normal, ofsb, minb, maxb);
		out_min = MIN(mina, minb);
		out_max_arg = MAX(maxa, maxb);
	}

	virtual Vector3 get_support(const Vector3 &in_normal) const override {
		Vector3 support = shape->get_support(in_normal);
		if (in_normal.dot(motion) > 0) {
			support += motion;
		}
		return support;
	}

	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override { out_amount = 0; }
	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override { return false; }
	virtual bool intersect_point(const Vector3 &in_point) const override { return false; }
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override { return in_point; }

	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override { return Vector3(); }

	virtual void set_data(const Variant &in_data_arg) override {}
	virtual Variant get_data() const override { return Variant(); }

	OrblitMotionShape3D() { configure(AABB()); }
};
