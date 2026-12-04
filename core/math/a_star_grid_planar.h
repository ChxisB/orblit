/**************************************************************************/
/*  a_star_grid_planar.h                                                      */

#pragma once

#include "core/containers/local_vector.h"
#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"

class AStarGrid2D : public RefCounted {
	ORBLIT_CLASS(AStarGrid2D, RefCounted);

public:
	enum DiagonalMode {
		DIAGONAL_MODE_ALWAYS,
		DIAGONAL_MODE_NEVER,
		DIAGONAL_MODE_AT_LEAST_ONE_WALKABLE,
		DIAGONAL_MODE_ONLY_IF_NO_OBSTACLES,
		DIAGONAL_MODE_MAX,
	};

	enum Heuristic {
		HEURISTIC_EUCLIDEAN,
		HEURISTIC_MANHATTAN,
		HEURISTIC_OCTILE,
		HEURISTIC_CHEBYSHEV,
		HEURISTIC_MAX,
	};

	enum CellShape {
		CELL_SHAPE_SQUARE,
		CELL_SHAPE_ISOMETRIC_RIGHT,
		CELL_SHAPE_ISOMETRIC_DOWN,
		CELL_SHAPE_MAX,
	};

private:
	Rect2i region;
	Vector2 offset;
	Size2 cell_size = Size2(1, 1);
	bool dirty = false;
	CellShape cell_shape = CELL_SHAPE_SQUARE;

	bool jumping_enabled = false;
	DiagonalMode diagonal_mode = DIAGONAL_MODE_ALWAYS;
	Heuristic default_compute_heuristic = HEURISTIC_EUCLIDEAN;
	Heuristic default_estimate_heuristic = HEURISTIC_EUCLIDEAN;

	struct Point {
		Vector2i id;

		Vector2 pos;
		real_t weight_scale = 1.0;

		// Used for pathfinding.
		Point *prev_point = nullptr;
		real_t g_score = 0;
		real_t f_score = 0;
		uint64_t open_pass = 0;
		uint64_t closed_pass = 0;

		// Used for getting last_closest_point.
		real_t abs_g_score = 0;
		real_t abs_f_score = 0;

		Point() {}

		Point(const Vector2i &in_id_arg, const Vector2 &in_pos_arg) :
				id(in_id_arg), pos(in_pos_arg) {}
	};

	struct SortPoints {
		_FORCE_INLINE_ bool operator()(const Point *in_left_arg, const Point *in_right_arg) const { // Returns true when the Point A is worse than Point B.
			if (in_left_arg->f_score > in_right_arg->f_score) {
				return true;
			} else if (in_left_arg->f_score < in_right_arg->f_score) {
				return false;
			} else {
				return in_left_arg->g_score < in_right_arg->g_score; // If the f_costs are the same then prioritize the points that are further away from the start.
			}
		}
	};

	LocalVector<bool> solid_mask;
	LocalVector<LocalVector<Point>> points;
	Point *end = nullptr;
	Point *last_closest_point = nullptr;

	uint64_t pass = 1;

private: // Internal routines.
	_FORCE_INLINE_ size_t _to_mask_index(int32_t in_x_arg, int32_t in_y_arg) const {
		return ((in_y_arg - region.position.y + 1) * (region.size.x + 2)) + in_x_arg - region.position.x + 1;
	}

	_FORCE_INLINE_ bool _is_walkable(int32_t in_x_arg, int32_t in_y_arg) const {
		return !solid_mask[_to_mask_index(in_x_arg, in_y_arg)];
	}

	_FORCE_INLINE_ Point *_get_point(int32_t in_x_arg, int32_t in_y_arg) {
		if (region.has_point(Vector2i(in_x_arg, in_y_arg))) {
			return &points[in_y_arg - region.position.y][in_x_arg - region.position.x];
		}
		return nullptr;
	}

	_FORCE_INLINE_ void _set_solid_unchecked(int32_t in_x_arg, int32_t in_y_arg, bool in_solid) {
		solid_mask[_to_mask_index(in_x_arg, in_y_arg)] = in_solid;
	}

	_FORCE_INLINE_ void _set_solid_unchecked(const Vector2i &in_id_arg, bool in_solid) {
		solid_mask[_to_mask_index(in_id_arg.x, in_id_arg.y)] = in_solid;
	}

	_FORCE_INLINE_ bool _get_solid_unchecked(const Vector2i &in_id_arg) const {
		return solid_mask[_to_mask_index(in_id_arg.x, in_id_arg.y)];
	}

	_FORCE_INLINE_ Point *_get_point_unchecked(int32_t in_x_arg, int32_t in_y_arg) {
		return &points[in_y_arg - region.position.y][in_x_arg - region.position.x];
	}

	_FORCE_INLINE_ Point *_get_point_unchecked(const Vector2i &in_id_arg) {
		return &points[in_id_arg.y - region.position.y][in_id_arg.x - region.position.x];
	}

	_FORCE_INLINE_ const Point *_get_point_unchecked(const Vector2i &in_id_arg) const {
		return &points[in_id_arg.y - region.position.y][in_id_arg.x - region.position.x];
	}

	void _get_nbors(Point *in_point, LocalVector<Point *> &out_nbors);
	Point *_jump(Point *in_from, Point *in_to);
	bool _solve(Point *in_begin_point, Point *in_end_point, bool in_allow_partial_path);
	Point *_forced_successor(int32_t in_x_arg, int32_t in_y_arg, int32_t in_dx, int32_t in_dy, bool in_inclusive = false);

protected:
	static void register_members();

	virtual real_t _estimate_cost(const Vector2i &in_from_id, const Vector2i &in_end_id);
	virtual real_t _compute_cost(const Vector2i &in_from_id, const Vector2i &in_to_id);

	ORBLIT_VIRTUAL2RC(real_t, _estimate_cost, Vector2i, Vector2i)
	ORBLIT_VIRTUAL2RC(real_t, _compute_cost, Vector2i, Vector2i)

public:
	void set_region(const Rect2i &in_region_arg);
	Rect2i get_region() const;

	void set_offset(const Vector2 &in_offset_arg);
	Vector2 get_offset() const;

	void set_cell_size(const Size2 &in_cell_size);
	Size2 get_cell_size() const;

	void set_cell_shape(CellShape in_cell_shape);
	CellShape get_cell_shape() const;

	void update();

	bool is_in_bounds(int32_t in_x_arg, int32_t in_y_arg) const;
	bool is_in_boundsv(const Vector2i &in_id_arg) const;
	bool is_dirty() const;

	void set_jumping_enabled(bool in_enabled);
	bool is_jumping_enabled() const;

	void set_diagonal_mode(DiagonalMode in_diagonal_mode);
	DiagonalMode get_diagonal_mode() const;

	void set_default_compute_heuristic(Heuristic in_heuristic);
	Heuristic get_default_compute_heuristic() const;

	void set_default_estimate_heuristic(Heuristic in_heuristic);
	Heuristic get_default_estimate_heuristic() const;

	void set_point_solid(const Vector2i &in_id_arg, bool in_solid = true);
	bool is_point_solid(const Vector2i &in_id_arg) const;

	void set_point_weight_scale(const Vector2i &in_id_arg, real_t in_weight_scale);
	real_t get_point_weight_scale(const Vector2i &in_id_arg) const;

	void fill_solid_region(const Rect2i &in_region_arg, bool in_solid = true);
	void fill_weight_scale_region(const Rect2i &in_region_arg, real_t in_weight_scale);

	void clear();

	Vector2 get_point_position(const Vector2i &in_id_arg) const;
	TypedArray<Dictionary> get_point_data_in_region(const Rect2i &in_region_arg) const;
	Vector<Vector2> get_point_path(const Vector2i &in_from, const Vector2i &in_to, bool in_allow_partial_path = false);
	TypedArray<Vector2i> get_id_path(const Vector2i &in_from, const Vector2i &in_to, bool in_allow_partial_path = false);
};

DECLARE_VARIANT_ENUM(AStarGrid2D::DiagonalMode);
DECLARE_VARIANT_ENUM(AStarGrid2D::Heuristic);
DECLARE_VARIANT_ENUM(AStarGrid2D::CellShape)
