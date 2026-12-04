/**************************************************************************/
/*  shape_planar.h                                                            */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/rid.h"
#include "core/math/rect2.h"
#include "core/math/transform_planar.h"
#include "systems/physics_planar/physics_system_planar_enums.h"

class OrblitShape2D;

class OrblitShapeOwner2D {
public:
	virtual void _shape_changed() = 0;
	virtual void remove_shape(OrblitShape2D *in_shape) = 0;

	virtual ~OrblitShapeOwner2D() {}
};

class OrblitShape2D {
	RID self;
	Rect2 aabb;
	bool configured = false;
	real_t custom_bias = 0.0;

	HashMap<OrblitShapeOwner2D *, int> owners;

protected:
	const double segment_is_valid_support_threshold = 0.99998;
	const double segment_is_valid_support_threshold_lower =
			Math::sqrt(1.0 - segment_is_valid_support_threshold * segment_is_valid_support_threshold);

	void configure(const Rect2 &in_aabb_arg);

public:
	_FORCE_INLINE_ void set_self(const RID &in_self) { self = in_self; }
	_FORCE_INLINE_ RID get_self() const { return self; }

	virtual PS2DE::ShapeType get_type() const = 0;

	_FORCE_INLINE_ Rect2 get_aabb() const { return aabb; }
	_FORCE_INLINE_ bool is_configured() const { return configured; }

	virtual bool allows_one_way_collision() const { return true; }

	virtual bool is_concave() const { return false; }

	virtual bool contains_point(const Vector2 &in_point) const = 0;

	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const = 0;
	virtual void project_range_castv(const Vector2 &in_cast, const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const = 0;
	virtual Vector2 get_support(const Vector2 &in_normal) const;
	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const = 0;

	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const = 0;
	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const = 0;
	virtual void set_data(const Variant &in_data_arg) = 0;
	virtual Variant get_data() const = 0;

	_FORCE_INLINE_ void set_custom_bias(real_t in_bias) { custom_bias = in_bias; }
	_FORCE_INLINE_ real_t get_custom_bias() const { return custom_bias; }

	void add_owner(OrblitShapeOwner2D *in_owner);
	void remove_owner(OrblitShapeOwner2D *in_owner);
	bool is_owner(OrblitShapeOwner2D *in_owner) const;
	const HashMap<OrblitShapeOwner2D *, int> &get_owners() const;

	_FORCE_INLINE_ void get_supports_transformed_cast(const Vector2 &in_cast, const Vector2 &in_normal, const Transform2D &in_xform, Vector2 *out_supports, int &out_amount) const {
		get_supports(in_xform.basis_xform_inv(in_normal).normalized(), out_supports, out_amount);
		for (int i = 0; i < out_amount; i++) {
			out_supports[i] = in_xform.xform(out_supports[i]);
		}

		if (out_amount == 1) {
			if (Math::abs(in_normal.dot(in_cast.normalized())) < segment_is_valid_support_threshold_lower) {
				//make line because they are parallel
				out_amount = 2;
				out_supports[1] = out_supports[0] + in_cast;
			} else if (in_cast.dot(in_normal) > 0) {
				//normal points towards cast, add cast
				out_supports[0] += in_cast;
			}

		} else {
			if (Math::abs(in_normal.dot(in_cast.normalized())) < segment_is_valid_support_threshold_lower) {
				//optimize line and make it larger because they are parallel
				if ((out_supports[1] - out_supports[0]).dot(in_cast) > 0) {
					//larger towards 1
					out_supports[1] += in_cast;
				} else {
					//larger towards 0
					out_supports[0] += in_cast;
				}
			} else if (in_cast.dot(in_normal) > 0) {
				//normal points towards cast, add cast
				out_supports[0] += in_cast;
				out_supports[1] += in_cast;
			}
		}
	}
	OrblitShape2D() {}
	virtual ~OrblitShape2D();
};

//let the optimizer do the magic
#define DEFAULT_PROJECT_RANGE_CAST \
	virtual void project_range_castv(const Vector2 &in_cast, const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override { \
		project_range_cast(in_cast, in_normal, in_transform, out_min, out_max_arg); \
	} \
	_FORCE_INLINE_ void project_range_cast(const Vector2 &in_cast, const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const { \
		real_t mina, maxa; \
		real_t minb, maxb; \
		Transform2D ofsb = in_transform; \
		ofsb.columns[2] += in_cast; \
		project_range(in_normal, in_transform, mina, maxa); \
		project_range(in_normal, ofsb, minb, maxb); \
		out_min = MIN(mina, minb); \
		out_max_arg = MAX(maxa, maxb); \
	}

class OrblitWorldBoundaryShape2D : public OrblitShape2D {
	Vector2 normal;
	real_t d = 0.0;

public:
	_FORCE_INLINE_ Vector2 get_normal() const { return normal; }
	_FORCE_INLINE_ real_t get_d() const { return d; }

	virtual PS2DE::ShapeType get_type() const override { return PS2DE::SHAPE_WORLD_BOUNDARY; }

	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override { project_range(in_normal, in_transform, out_min, out_max_arg); }
	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const override;

	virtual bool contains_point(const Vector2 &in_point) const override;
	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const override;
	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	_FORCE_INLINE_ void project_range(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		//real large
		out_min = -1e10;
		out_max_arg = 1e10;
	}

	virtual void project_range_castv(const Vector2 &in_cast, const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override {
		project_range_cast(in_cast, in_normal, in_transform, out_min, out_max_arg);
	}

	_FORCE_INLINE_ void project_range_cast(const Vector2 &in_cast, const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		//real large
		out_min = -1e10;
		out_max_arg = 1e10;
	}
};

class OrblitSeparationRayShape2D : public OrblitShape2D {
	real_t length = 0.0;
	bool slide_on_slope = false;

public:
	_FORCE_INLINE_ real_t get_length() const { return length; }
	_FORCE_INLINE_ bool get_slide_on_slope() const { return slide_on_slope; }

	virtual PS2DE::ShapeType get_type() const override { return PS2DE::SHAPE_SEPARATION_RAY; }

	virtual bool allows_one_way_collision() const override { return false; }

	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override { project_range(in_normal, in_transform, out_min, out_max_arg); }
	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const override;

	virtual bool contains_point(const Vector2 &in_point) const override;
	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const override;
	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	_FORCE_INLINE_ void project_range(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		//real large
		out_max_arg = in_normal.dot(in_transform.get_origin());
		out_min = in_normal.dot(in_transform.xform(Vector2(0, length)));
		if (out_max_arg < out_min) {
			SWAP(out_max_arg, out_min);
		}
	}

	DEFAULT_PROJECT_RANGE_CAST

	_FORCE_INLINE_ OrblitSeparationRayShape2D() {}
	_FORCE_INLINE_ OrblitSeparationRayShape2D(real_t in_length_arg) { length = in_length_arg; }
};

class OrblitSegmentShape2D : public OrblitShape2D {
	Vector2 a;
	Vector2 b;
	Vector2 n;

public:
	_FORCE_INLINE_ const Vector2 &get_a() const { return a; }
	_FORCE_INLINE_ const Vector2 &get_b() const { return b; }
	_FORCE_INLINE_ const Vector2 &get_normal() const { return n; }

	virtual PS2DE::ShapeType get_type() const override { return PS2DE::SHAPE_SEGMENT; }

	_FORCE_INLINE_ Vector2 get_xformed_normal(const Transform2D &in_xform) const {
		return (in_xform.xform(b) - in_xform.xform(a)).normalized().orthogonal();
	}
	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override { project_range(in_normal, in_transform, out_min, out_max_arg); }
	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const override;

	virtual bool contains_point(const Vector2 &in_point) const override;
	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const override;
	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	_FORCE_INLINE_ void project_range(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		//real large
		out_max_arg = in_normal.dot(in_transform.xform(a));
		out_min = in_normal.dot(in_transform.xform(b));
		if (out_max_arg < out_min) {
			SWAP(out_max_arg, out_min);
		}
	}

	DEFAULT_PROJECT_RANGE_CAST

	_FORCE_INLINE_ OrblitSegmentShape2D() {}
	_FORCE_INLINE_ OrblitSegmentShape2D(const Vector2 &in_a_arg, const Vector2 &in_b_arg, const Vector2 &in_n) {
		a = in_a_arg;
		b = in_b_arg;
		n = in_n;
	}
};

class OrblitCircleShape2D : public OrblitShape2D {
	real_t radius;

public:
	_FORCE_INLINE_ const real_t &get_radius() const { return radius; }

	virtual PS2DE::ShapeType get_type() const override { return PS2DE::SHAPE_CIRCLE; }

	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override { project_range(in_normal, in_transform, out_min, out_max_arg); }
	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const override;

	virtual bool contains_point(const Vector2 &in_point) const override;
	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const override;
	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	_FORCE_INLINE_ void project_range(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		//real large
		real_t d = in_normal.dot(in_transform.get_origin());

		// figure out scale at point
		Vector2 local_normal = in_transform.basis_xform_inv(in_normal);
		real_t scale = local_normal.length();

		out_min = d - (radius)*scale;
		out_max_arg = d + (radius)*scale;
	}

	DEFAULT_PROJECT_RANGE_CAST
};

class OrblitRectangleShape2D : public OrblitShape2D {
	Vector2 half_extents;

public:
	_FORCE_INLINE_ const Vector2 &get_half_extents() const { return half_extents; }

	virtual PS2DE::ShapeType get_type() const override { return PS2DE::SHAPE_RECTANGLE; }

	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override { project_range(in_normal, in_transform, out_min, out_max_arg); }
	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const override;

	virtual bool contains_point(const Vector2 &in_point) const override;
	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const override;
	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	_FORCE_INLINE_ void project_range(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		// no matter the angle, the box is mirrored anyway
		out_max_arg = -1e20;
		out_min = 1e20;
		for (int i = 0; i < 4; i++) {
			real_t d = in_normal.dot(in_transform.xform(Vector2(((i & 1) * 2 - 1) * half_extents.x, ((i >> 1) * 2 - 1) * half_extents.y)));

			if (d > out_max_arg) {
				out_max_arg = d;
			}
			if (d < out_min) {
				out_min = d;
			}
		}
	}

	_FORCE_INLINE_ Vector2 get_circle_axis(const Transform2D &in_xform, const Transform2D &in_xform_inv, const Vector2 &in_circle) const {
		Vector2 local_v = in_xform_inv.xform(in_circle);

		Vector2 he(
				(local_v.x < 0) ? -half_extents.x : half_extents.x,
				(local_v.y < 0) ? -half_extents.y : half_extents.y);

		return (in_xform.xform(he) - in_circle).normalized();
	}

	_FORCE_INLINE_ Vector2 get_box_axis(const Transform2D &in_xform, const Transform2D &in_xform_inv, const OrblitRectangleShape2D *in_B, const Transform2D &in_B_xform, const Transform2D &in_B_xform_inv) const {
		Vector2 a, b;

		{
			Vector2 local_v = in_xform_inv.xform(in_B_xform.get_origin());

			Vector2 he(
					(local_v.x < 0) ? -half_extents.x : half_extents.x,
					(local_v.y < 0) ? -half_extents.y : half_extents.y);

			a = in_xform.xform(he);
		}
		{
			Vector2 local_v = in_B_xform_inv.xform(in_xform.get_origin());

			Vector2 he(
					(local_v.x < 0) ? -in_B->half_extents.x : in_B->half_extents.x,
					(local_v.y < 0) ? -in_B->half_extents.y : in_B->half_extents.y);

			b = in_B_xform.xform(he);
		}

		return (a - b).normalized();
	}

	DEFAULT_PROJECT_RANGE_CAST
};

class OrblitCapsuleShape2D : public OrblitShape2D {
	real_t radius = 0.0;
	real_t height = 0.0;

public:
	_FORCE_INLINE_ const real_t &get_radius() const { return radius; }
	_FORCE_INLINE_ const real_t &get_height() const { return height; }

	virtual PS2DE::ShapeType get_type() const override { return PS2DE::SHAPE_CAPSULE; }

	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override { project_range(in_normal, in_transform, out_min, out_max_arg); }
	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const override;

	virtual bool contains_point(const Vector2 &in_point) const override;
	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const override;
	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	_FORCE_INLINE_ void project_range(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		// no matter the angle, the box is mirrored anyway
		Vector2 n = in_transform.basis_xform_inv(in_normal).normalized();
		real_t h = height * 0.5 - radius;

		n *= radius;
		n.y += (n.y > 0) ? h : -h;

		out_max_arg = in_normal.dot(in_transform.xform(n));
		out_min = in_normal.dot(in_transform.xform(-n));

		if (out_max_arg < out_min) {
			SWAP(out_max_arg, out_min);
		}

		//RETURN_IF( out_max_arg < out_min );
	}

	DEFAULT_PROJECT_RANGE_CAST
};

class OrblitConvexPolygonShape2D : public OrblitShape2D {
	struct Point {
		Vector2 pos;
		Vector2 normal; //normal to next segment
	};

	Point *points = nullptr;
	int point_count = 0;

public:
	_FORCE_INLINE_ int get_point_count() const { return point_count; }
	_FORCE_INLINE_ const Vector2 &get_point(int in_idx_arg) const { return points[in_idx_arg].pos; }
	_FORCE_INLINE_ const Vector2 &get_segment_normal(int in_idx_arg) const { return points[in_idx_arg].normal; }
	_FORCE_INLINE_ Vector2 get_xformed_segment_normal(const Transform2D &in_xform, int in_idx_arg) const {
		Vector2 a = points[in_idx_arg].pos;
		in_idx_arg++;
		Vector2 b = points[in_idx_arg == point_count ? 0 : in_idx_arg].pos;
		return (in_xform.xform(b) - in_xform.xform(a)).normalized().orthogonal();
	}

	virtual PS2DE::ShapeType get_type() const override { return PS2DE::SHAPE_CONVEX_POLYGON; }

	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override { project_range(in_normal, in_transform, out_min, out_max_arg); }
	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const override;

	virtual bool contains_point(const Vector2 &in_point) const override;
	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const override;
	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const override;

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	_FORCE_INLINE_ void project_range(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		if (!points || point_count <= 0) {
			out_min = out_max_arg = 0;
			return;
		}

		out_min = out_max_arg = in_normal.dot(in_transform.xform(points[0].pos));
		for (int i = 1; i < point_count; i++) {
			real_t d = in_normal.dot(in_transform.xform(points[i].pos));
			if (d > out_max_arg) {
				out_max_arg = d;
			}
			if (d < out_min) {
				out_min = d;
			}
		}
	}

	DEFAULT_PROJECT_RANGE_CAST

	OrblitConvexPolygonShape2D() {}
	~OrblitConvexPolygonShape2D();
};

class OrblitConcaveShape2D : public OrblitShape2D {
public:
	virtual bool is_concave() const override { return true; }

	// Returns true to stop the query.
	typedef bool (*QueryCallback)(void *in_userdata, OrblitShape2D *in_convex);

	virtual void cull(const Rect2 &in_local_aabb, QueryCallback in_callback, void *in_userdata) const = 0;
};

class OrblitConcavePolygonShape2D : public OrblitConcaveShape2D {
	struct Segment {
		int points[2] = {};
	};

	Vector<Segment> segments;
	Vector<Point2> points;

	struct BVH {
		Rect2 aabb;
		int left = 0, right = 0;
	};

	Vector<BVH> bvh;
	int bvh_depth = 0;

	struct BVH_CompareX {
		_FORCE_INLINE_ bool operator()(const BVH &a, const BVH &b) const {
			return (a.aabb.position.x + a.aabb.size.x * 0.5) < (b.aabb.position.x + b.aabb.size.x * 0.5);
		}
	};

	struct BVH_CompareY {
		_FORCE_INLINE_ bool operator()(const BVH &a, const BVH &b) const {
			return (a.aabb.position.y + a.aabb.size.y * 0.5) < (b.aabb.position.y + b.aabb.size.y * 0.5);
		}
	};

	int _generate_bvh(BVH *in_bvh, int in_len_arg, int in_depth);

public:
	virtual PS2DE::ShapeType get_type() const override { return PS2DE::SHAPE_CONCAVE_POLYGON; }

	virtual void project_rangev(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const override {
		out_min = 0;
		out_max_arg = 0;
		RETURN_AFTER_ERROR_MSG("Unsupported call to project_rangev in OrblitConcavePolygonShape2D");
	}

	void project_range(const Vector2 &in_normal, const Transform2D &in_transform, real_t &out_min, real_t &out_max_arg) const {
		out_min = 0;
		out_max_arg = 0;
		RETURN_AFTER_ERROR_MSG("Unsupported call to project_range in OrblitConcavePolygonShape2D");
	}

	virtual void get_supports(const Vector2 &in_normal, Vector2 *out_supports, int &out_amount) const override;

	virtual bool contains_point(const Vector2 &in_point) const override;
	virtual bool intersect_segment(const Vector2 &in_begin, const Vector2 &in_end_arg, Vector2 &out_point, Vector2 &out_normal) const override;

	virtual real_t get_moment_of_inertia(real_t in_mass, const Size2 &in_scale) const override { return 0; }

	virtual void set_data(const Variant &in_data_arg) override;
	virtual Variant get_data() const override;

	virtual void cull(const Rect2 &in_local_aabb, QueryCallback in_callback, void *in_userdata) const override;

	DEFAULT_PROJECT_RANGE_CAST
};

#undef DEFAULT_PROJECT_RANGE_CAST
