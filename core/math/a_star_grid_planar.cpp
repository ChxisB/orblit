/**************************************************************************/
/*  a_star_grid_planar.cpp                                                    */

#include "a_star_grid_planar.h"

#include "core/object/class_registry.h"
#include "core/variant/typed_array.h"

static real_t heuristic_euclidean(const Vector2i &in_from, const Vector2i &in_to) {
	real_t dx = (real_t)Math::abs(in_to.x - in_from.x);
	real_t dy = (real_t)Math::abs(in_to.y - in_from.y);
	return (real_t)Math::sqrt(dx * dx + dy * dy);
}

static real_t heuristic_manhattan(const Vector2i &in_from, const Vector2i &in_to) {
	real_t dx = (real_t)Math::abs(in_to.x - in_from.x);
	real_t dy = (real_t)Math::abs(in_to.y - in_from.y);
	return dx + dy;
}

static real_t heuristic_octile(const Vector2i &in_from, const Vector2i &in_to) {
	real_t dx = (real_t)Math::abs(in_to.x - in_from.x);
	real_t dy = (real_t)Math::abs(in_to.y - in_from.y);
	real_t F = Math::SQRT2 - 1;
	return (dx < dy) ? F * dx + dy : F * dy + dx;
}

static real_t heuristic_chebyshev(const Vector2i &in_from, const Vector2i &in_to) {
	real_t dx = (real_t)Math::abs(in_to.x - in_from.x);
	real_t dy = (real_t)Math::abs(in_to.y - in_from.y);
	return MAX(dx, dy);
}

static real_t (*heuristics[AStarGrid2D::HEURISTIC_MAX])(const Vector2i &, const Vector2i &) = { heuristic_euclidean, heuristic_manhattan, heuristic_octile, heuristic_chebyshev };

void AStarGrid2D::set_region(const Rect2i &in_region_arg) {
	RETURN_IF(in_region_arg.size.x < 0 || in_region_arg.size.y < 0);
	if (in_region_arg != region) {
		region = in_region_arg;
		dirty = true;
	}
}

Rect2i AStarGrid2D::get_region() const {
	return region;
}

void AStarGrid2D::set_offset(const Vector2 &in_offset_arg) {
	if (!offset.is_equal_approx(in_offset_arg)) {
		offset = in_offset_arg;
		dirty = true;
	}
}

Vector2 AStarGrid2D::get_offset() const {
	return offset;
}

void AStarGrid2D::set_cell_size(const Size2 &in_cell_size) {
	if (!cell_size.is_equal_approx(in_cell_size)) {
		cell_size = in_cell_size;
		dirty = true;
	}
}

Size2 AStarGrid2D::get_cell_size() const {
	return cell_size;
}

void AStarGrid2D::set_cell_shape(CellShape in_cell_shape) {
	if (cell_shape == in_cell_shape) {
		return;
	}

	RETURN_IF_BAD_INDEX(in_cell_shape, CellShape::CELL_SHAPE_MAX);
	cell_shape = in_cell_shape;
	dirty = true;
}

AStarGrid2D::CellShape AStarGrid2D::get_cell_shape() const {
	return cell_shape;
}

void AStarGrid2D::update() {
	if (!dirty) {
		return;
	}

	points.clear();
	solid_mask.clear();

	const int32_t end_x = region.get_end().x;
	const int32_t end_y = region.get_end().y;
	const Vector2 half_cell_size = cell_size / 2;
	for (int32_t x = region.position.x; x < end_x + 2; x++) {
		solid_mask.push_back(true);
	}

	for (int32_t y = region.position.y; y < end_y; y++) {
		LocalVector<Point> line;
		solid_mask.push_back(true);
		for (int32_t x = region.position.x; x < end_x; x++) {
			Vector2 v = offset;
			switch (cell_shape) {
				case CELL_SHAPE_ISOMETRIC_RIGHT:
					v += half_cell_size + Vector2(x + y, y - x) * half_cell_size;
					break;
				case CELL_SHAPE_ISOMETRIC_DOWN:
					v += half_cell_size + Vector2(x - y, x + y) * half_cell_size;
					break;
				case CELL_SHAPE_SQUARE:
					v += Vector2(x, y) * cell_size;
					break;
				default:
					break;
			}
			line.push_back(Point(Vector2i(x, y), v));
			solid_mask.push_back(false);
		}
		solid_mask.push_back(true);
		points.push_back(std::move(line));
	}

	for (int32_t x = region.position.x; x < end_x + 2; x++) {
		solid_mask.push_back(true);
	}

	dirty = false;
}

bool AStarGrid2D::is_in_bounds(int32_t in_x_arg, int32_t in_y_arg) const {
	return region.has_point(Vector2i(in_x_arg, in_y_arg));
}

bool AStarGrid2D::is_in_boundsv(const Vector2i &in_id_arg) const {
	return region.has_point(in_id_arg);
}

bool AStarGrid2D::is_dirty() const {
	return dirty;
}

void AStarGrid2D::set_jumping_enabled(bool in_enabled) {
	jumping_enabled = in_enabled;
}

bool AStarGrid2D::is_jumping_enabled() const {
	return jumping_enabled;
}

void AStarGrid2D::set_diagonal_mode(DiagonalMode in_diagonal_mode) {
	RETURN_IF_BAD_INDEX((int)in_diagonal_mode, (int)DIAGONAL_MODE_MAX);
	diagonal_mode = in_diagonal_mode;
}

AStarGrid2D::DiagonalMode AStarGrid2D::get_diagonal_mode() const {
	return diagonal_mode;
}

void AStarGrid2D::set_default_compute_heuristic(Heuristic in_heuristic) {
	RETURN_IF_BAD_INDEX((int)in_heuristic, (int)HEURISTIC_MAX);
	default_compute_heuristic = in_heuristic;
}

AStarGrid2D::Heuristic AStarGrid2D::get_default_compute_heuristic() const {
	return default_compute_heuristic;
}

void AStarGrid2D::set_default_estimate_heuristic(Heuristic in_heuristic) {
	RETURN_IF_BAD_INDEX((int)in_heuristic, (int)HEURISTIC_MAX);
	default_estimate_heuristic = in_heuristic;
}

AStarGrid2D::Heuristic AStarGrid2D::get_default_estimate_heuristic() const {
	return default_estimate_heuristic;
}

void AStarGrid2D::set_point_solid(const Vector2i &in_id_arg, bool in_solid) {
	RETURN_IF_MSG(dirty, "Grid is not initialized. Call the update method.");
	RETURN_IF_MSG(!is_in_boundsv(in_id_arg), vformat("Can't set if point is disabled. Point %s out of bounds %s.", in_id_arg, region));
	_set_solid_unchecked(in_id_arg, in_solid);
}

bool AStarGrid2D::is_point_solid(const Vector2i &in_id_arg) const {
	RETURN_VALUE_IF_MSG(dirty, false, "Grid is not initialized. Call the update method.");
	RETURN_VALUE_IF_MSG(!is_in_boundsv(in_id_arg), false, vformat("Can't get if point is disabled. Point %s out of bounds %s.", in_id_arg, region));
	return _get_solid_unchecked(in_id_arg);
}

void AStarGrid2D::set_point_weight_scale(const Vector2i &in_id_arg, real_t in_weight_scale) {
	RETURN_IF_MSG(dirty, "Grid is not initialized. Call the update method.");
	RETURN_IF_MSG(!is_in_boundsv(in_id_arg), vformat("Can't set point's weight scale. Point %s out of bounds %s.", in_id_arg, region));
	RETURN_IF_MSG(in_weight_scale < 0.0, vformat("Can't set point's weight scale less than 0.0: %f.", in_weight_scale));
	_get_point_unchecked(in_id_arg)->weight_scale = in_weight_scale;
}

real_t AStarGrid2D::get_point_weight_scale(const Vector2i &in_id_arg) const {
	RETURN_VALUE_IF_MSG(dirty, 0, "Grid is not initialized. Call the update method.");
	RETURN_VALUE_IF_MSG(!is_in_boundsv(in_id_arg), 0, vformat("Can't get point's weight scale. Point %s out of bounds %s.", in_id_arg, region));
	return _get_point_unchecked(in_id_arg)->weight_scale;
}

void AStarGrid2D::fill_solid_region(const Rect2i &in_region_arg, bool in_solid) {
	RETURN_IF_MSG(dirty, "Grid is not initialized. Call the update method.");

	const Rect2i safe_region = in_region_arg.intersection(region);
	const int32_t end_x = safe_region.get_end().x;
	const int32_t end_y = safe_region.get_end().y;

	for (int32_t y = safe_region.position.y; y < end_y; y++) {
		for (int32_t x = safe_region.position.x; x < end_x; x++) {
			_set_solid_unchecked(x, y, in_solid);
		}
	}
}

void AStarGrid2D::fill_weight_scale_region(const Rect2i &in_region_arg, real_t in_weight_scale) {
	RETURN_IF_MSG(dirty, "Grid is not initialized. Call the update method.");
	RETURN_IF_MSG(in_weight_scale < 0.0, vformat("Can't set point's weight scale less than 0.0: %f.", in_weight_scale));

	const Rect2i safe_region = in_region_arg.intersection(region);
	const int32_t end_x = safe_region.get_end().x;
	const int32_t end_y = safe_region.get_end().y;

	for (int32_t y = safe_region.position.y; y < end_y; y++) {
		for (int32_t x = safe_region.position.x; x < end_x; x++) {
			_get_point_unchecked(x, y)->weight_scale = in_weight_scale;
		}
	}
}

AStarGrid2D::Point *AStarGrid2D::_jump(Point *in_from, Point *in_to) {
	int32_t from_x = in_from->id.x;
	int32_t from_y = in_from->id.y;

	int32_t to_x = in_to->id.x;
	int32_t to_y = in_to->id.y;

	int32_t dx = to_x - from_x;
	int32_t dy = to_y - from_y;

	if (diagonal_mode == DIAGONAL_MODE_ALWAYS || diagonal_mode == DIAGONAL_MODE_AT_LEAST_ONE_WALKABLE) {
		if (dx == 0 || dy == 0) {
			return _forced_successor(to_x, to_y, dx, dy);
		}

		while (_is_walkable(to_x, to_y) && (diagonal_mode == DIAGONAL_MODE_ALWAYS || _is_walkable(to_x, to_y - dy) || _is_walkable(to_x - dx, to_y))) {
			if (end->id.x == to_x && end->id.y == to_y) {
				return end;
			}

			if ((_is_walkable(to_x - dx, to_y + dy) && !_is_walkable(to_x - dx, to_y)) || (_is_walkable(to_x + dx, to_y - dy) && !_is_walkable(to_x, to_y - dy))) {
				return _get_point_unchecked(to_x, to_y);
			}

			if (_forced_successor(to_x + dx, to_y, dx, 0) != nullptr || _forced_successor(to_x, to_y + dy, 0, dy) != nullptr) {
				return _get_point_unchecked(to_x, to_y);
			}

			to_x += dx;
			to_y += dy;
		}

	} else if (diagonal_mode == DIAGONAL_MODE_ONLY_IF_NO_OBSTACLES) {
		if (dx == 0 || dy == 0) {
			return _forced_successor(from_x, from_y, dx, dy, true);
		}

		while (_is_walkable(to_x, to_y) && _is_walkable(to_x, to_y - dy) && _is_walkable(to_x - dx, to_y)) {
			if (end->id.x == to_x && end->id.y == to_y) {
				return end;
			}

			if ((_is_walkable(to_x + dx, to_y + dy) && !_is_walkable(to_x, to_y + dy)) || !_is_walkable(to_x + dx, to_y)) {
				return _get_point_unchecked(to_x, to_y);
			}

			if (_forced_successor(to_x, to_y, dx, 0) != nullptr || _forced_successor(to_x, to_y, 0, dy) != nullptr) {
				return _get_point_unchecked(to_x, to_y);
			}

			to_x += dx;
			to_y += dy;
		}

	} else { // DIAGONAL_MODE_NEVER
		if (dy == 0) {
			return _forced_successor(from_x, from_y, dx, 0, true);
		}

		while (_is_walkable(to_x, to_y)) {
			if (end->id.x == to_x && end->id.y == to_y) {
				return end;
			}

			if ((_is_walkable(to_x - 1, to_y) && !_is_walkable(to_x - 1, to_y - dy)) || (_is_walkable(to_x + 1, to_y) && !_is_walkable(to_x + 1, to_y - dy))) {
				return _get_point_unchecked(to_x, to_y);
			}

			if (_forced_successor(to_x, to_y, 1, 0, true) != nullptr || _forced_successor(to_x, to_y, -1, 0, true) != nullptr) {
				return _get_point_unchecked(to_x, to_y);
			}

			to_y += dy;
		}
	}

	return nullptr;
}

AStarGrid2D::Point *AStarGrid2D::_forced_successor(int32_t in_x_arg, int32_t in_y_arg, int32_t in_dx, int32_t in_dy, bool in_inclusive) {
	// Remembering previous results can improve performance.
	bool l_prev = false, out_prev = false, l = false, r = false;

	int32_t o_x = in_x_arg, o_y = in_y_arg;
	if (in_inclusive) {
		o_x += in_dx;
		o_y += in_dy;
	}

	int32_t l_x = in_x_arg - in_dy, l_y = in_y_arg - in_dx;
	int32_t out_x_arg = in_x_arg + in_dy, out_y_arg = in_y_arg + in_dx;

	while (_is_walkable(o_x, o_y)) {
		if (end->id.x == o_x && end->id.y == o_y) {
			return end;
		}

		l_prev = l || _is_walkable(l_x, l_y);
		out_prev = r || _is_walkable(out_x_arg, out_y_arg);

		l_x += in_dx;
		l_y += in_dy;
		out_x_arg += in_dx;
		out_y_arg += in_dy;

		l = _is_walkable(l_x, l_y);
		r = _is_walkable(out_x_arg, out_y_arg);

		if ((l && !l_prev) || (r && !out_prev)) {
			return _get_point_unchecked(o_x, o_y);
		}

		o_x += in_dx;
		o_y += in_dy;
	}
	return nullptr;
}

void AStarGrid2D::_get_nbors(Point *in_point, LocalVector<Point *> &out_nbors) {
	bool ts0 = false, td0 = false,
		 ts1 = false, td1 = false,
		 ts2 = false, td2 = false,
		 ts3 = false, td3 = false;

	Point *left = nullptr;
	Point *right = nullptr;
	Point *top = nullptr;
	Point *bottom = nullptr;

	Point *top_left = nullptr;
	Point *top_right = nullptr;
	Point *bottom_left = nullptr;
	Point *bottom_right = nullptr;

	{
		bool has_left = false;
		bool has_right = false;

		if (in_point->id.x - 1 >= region.position.x) {
			left = _get_point_unchecked(in_point->id.x - 1, in_point->id.y);
			has_left = true;
		}
		if (in_point->id.x + 1 < region.position.x + region.size.width) {
			right = _get_point_unchecked(in_point->id.x + 1, in_point->id.y);
			has_right = true;
		}
		if (in_point->id.y - 1 >= region.position.y) {
			top = _get_point_unchecked(in_point->id.x, in_point->id.y - 1);
			if (has_left) {
				top_left = _get_point_unchecked(in_point->id.x - 1, in_point->id.y - 1);
			}
			if (has_right) {
				top_right = _get_point_unchecked(in_point->id.x + 1, in_point->id.y - 1);
			}
		}
		if (in_point->id.y + 1 < region.position.y + region.size.height) {
			bottom = _get_point_unchecked(in_point->id.x, in_point->id.y + 1);
			if (has_left) {
				bottom_left = _get_point_unchecked(in_point->id.x - 1, in_point->id.y + 1);
			}
			if (has_right) {
				bottom_right = _get_point_unchecked(in_point->id.x + 1, in_point->id.y + 1);
			}
		}
	}

	if (top && !_get_solid_unchecked(top->id)) {
		out_nbors.push_back(top);
		ts0 = true;
	}
	if (right && !_get_solid_unchecked(right->id)) {
		out_nbors.push_back(right);
		ts1 = true;
	}
	if (bottom && !_get_solid_unchecked(bottom->id)) {
		out_nbors.push_back(bottom);
		ts2 = true;
	}
	if (left && !_get_solid_unchecked(left->id)) {
		out_nbors.push_back(left);
		ts3 = true;
	}

	switch (diagonal_mode) {
		case DIAGONAL_MODE_ALWAYS: {
			td0 = true;
			td1 = true;
			td2 = true;
			td3 = true;
		} break;
		case DIAGONAL_MODE_NEVER: {
		} break;
		case DIAGONAL_MODE_AT_LEAST_ONE_WALKABLE: {
			td0 = ts3 || ts0;
			td1 = ts0 || ts1;
			td2 = ts1 || ts2;
			td3 = ts2 || ts3;
		} break;
		case DIAGONAL_MODE_ONLY_IF_NO_OBSTACLES: {
			td0 = ts3 && ts0;
			td1 = ts0 && ts1;
			td2 = ts1 && ts2;
			td3 = ts2 && ts3;
		} break;
		default:
			break;
	}

	if (td0 && (top_left && !_get_solid_unchecked(top_left->id))) {
		out_nbors.push_back(top_left);
	}
	if (td1 && (top_right && !_get_solid_unchecked(top_right->id))) {
		out_nbors.push_back(top_right);
	}
	if (td2 && (bottom_right && !_get_solid_unchecked(bottom_right->id))) {
		out_nbors.push_back(bottom_right);
	}
	if (td3 && (bottom_left && !_get_solid_unchecked(bottom_left->id))) {
		out_nbors.push_back(bottom_left);
	}
}

bool AStarGrid2D::_solve(Point *in_begin_point, Point *in_end_point, bool in_allow_partial_path) {
	last_closest_point = nullptr;
	pass++;

	if (_get_solid_unchecked(in_begin_point->id)) {
		return false;
	}
	if (in_begin_point == in_end_point) {
		return true;
	}
	if (_get_solid_unchecked(in_end_point->id) && !in_allow_partial_path) {
		return false;
	}

	bool found_route = false;

	LocalVector<Point *> open_list;
	SortArray<Point *, SortPoints> sorter;
	LocalVector<Point *> nbors;

	in_begin_point->g_score = 0;
	in_begin_point->f_score = _estimate_cost(in_begin_point->id, in_end_point->id);
	in_begin_point->abs_g_score = 0;
	in_begin_point->abs_f_score = _estimate_cost(in_begin_point->id, in_end_point->id);
	open_list.push_back(in_begin_point);
	end = in_end_point;

	while (!open_list.is_empty()) {
		Point *p = open_list[0]; // The currently processed point.

		// Find point closer to end_point, or same distance to end_point but closer to begin_point.
		if (last_closest_point == nullptr || last_closest_point->abs_f_score > p->abs_f_score || (last_closest_point->abs_f_score >= p->abs_f_score && last_closest_point->abs_g_score > p->abs_g_score)) {
			last_closest_point = p;
		}

		if (p == in_end_point) {
			found_route = true;
			break;
		}

		sorter.pop_heap(0, open_list.size(), open_list.ptr()); // Remove the current point from the open list.
		open_list.remove_at(open_list.size() - 1);
		p->closed_pass = pass; // Mark the point as closed.

		nbors.clear();
		_get_nbors(p, nbors);

		for (Point *e : nbors) {
			real_t weight_scale = 1.0;

			if (jumping_enabled) {
				// TODO: Make it works with weight_scale.
				e = _jump(p, e);
				if (!e || e->closed_pass == pass) {
					continue;
				}
			} else {
				if (_get_solid_unchecked(e->id) || e->closed_pass == pass) {
					continue;
				}
				weight_scale = e->weight_scale;
			}

			real_t tentative_g_score = p->g_score + _compute_cost(p->id, e->id) * weight_scale;
			bool new_point = false;

			if (e->open_pass != pass) { // The point wasn't inside the open list.
				e->open_pass = pass;
				open_list.push_back(e);
				new_point = true;
			} else if (tentative_g_score >= e->g_score) { // The new path is worse than the previous.
				continue;
			}

			e->prev_point = p;
			e->g_score = tentative_g_score;
			e->f_score = e->g_score + _estimate_cost(e->id, in_end_point->id);

			e->abs_g_score = tentative_g_score;
			e->abs_f_score = e->f_score - e->g_score;

			if (new_point) { // The position of the new points is already known.
				sorter.push_heap(0, open_list.size() - 1, 0, e, open_list.ptr());
			} else {
				sorter.push_heap(0, open_list.find(e), 0, e, open_list.ptr());
			}
		}
	}

	return found_route;
}

real_t AStarGrid2D::_estimate_cost(const Vector2i &in_from_id, const Vector2i &in_end_id) {
	real_t scost;
	if (ORBLIT_VIRTUAL_CALL(_estimate_cost, in_from_id, in_end_id, scost)) {
		return scost;
	}
	return heuristics[default_estimate_heuristic](in_from_id, in_end_id);
}

real_t AStarGrid2D::_compute_cost(const Vector2i &in_from_id, const Vector2i &in_to_id) {
	real_t scost;
	if (ORBLIT_VIRTUAL_CALL(_compute_cost, in_from_id, in_to_id, scost)) {
		return scost;
	}
	return heuristics[default_compute_heuristic](in_from_id, in_to_id);
}

void AStarGrid2D::clear() {
	points.clear();
	region = Rect2i();
}

Vector2 AStarGrid2D::get_point_position(const Vector2i &in_id_arg) const {
	RETURN_VALUE_IF_MSG(dirty, Vector2(), "Grid is not initialized. Call the update method.");
	RETURN_VALUE_IF_MSG(!is_in_boundsv(in_id_arg), Vector2(), vformat("Can't get point's position. Point %s out of bounds %s.", in_id_arg, region));
	return _get_point_unchecked(in_id_arg)->pos;
}

TypedArray<Dictionary> AStarGrid2D::get_point_data_in_region(const Rect2i &in_region_arg) const {
	RETURN_VALUE_IF_MSG(dirty, TypedArray<Dictionary>(), "Grid is not initialized. Call the update method.");
	const Rect2i inter_region = region.intersection(in_region_arg);

	const int32_t start_x = inter_region.position.x - region.position.x;
	const int32_t start_y = inter_region.position.y - region.position.y;
	const int32_t end_x = inter_region.get_end().x - region.position.x;
	const int32_t end_y = inter_region.get_end().y - region.position.y;

	TypedArray<Dictionary> data;

	for (int32_t y = start_y; y < end_y; y++) {
		for (int32_t x = start_x; x < end_x; x++) {
			const Point &p = points[y][x];

			Dictionary dict;
			dict["id"] = p.id;
			dict["position"] = p.pos;
			dict["solid"] = _get_solid_unchecked(p.id);
			dict["weight_scale"] = p.weight_scale;
			data.push_back(dict);
		}
	}

	return data;
}

Vector<Vector2> AStarGrid2D::get_point_path(const Vector2i &in_from_id, const Vector2i &in_to_id, bool in_allow_partial_path) {
	RETURN_VALUE_IF_MSG(dirty, Vector<Vector2>(), "Grid is not initialized. Call the update method.");
	RETURN_VALUE_IF_MSG(!is_in_boundsv(in_from_id), Vector<Vector2>(), vformat("Can't get id path. Point %s out of bounds %s.", in_from_id, region));
	RETURN_VALUE_IF_MSG(!is_in_boundsv(in_to_id), Vector<Vector2>(), vformat("Can't get id path. Point %s out of bounds %s.", in_to_id, region));

	Point *begin_point = _get_point(in_from_id.x, in_from_id.y);
	Point *end_point = _get_point(in_to_id.x, in_to_id.y);

	bool found_route = _solve(begin_point, end_point, in_allow_partial_path);
	if (!found_route) {
		if (!in_allow_partial_path || last_closest_point == nullptr) {
			return Vector<Vector2>();
		}

		// Use closest point instead.
		end_point = last_closest_point;
	}

	Point *p = end_point;
	int32_t pc = 1;
	while (p != begin_point) {
		pc++;
		p = p->prev_point;
	}

	Vector<Vector2> path;
	path.resize(pc);

	{
		Vector2 *w = path.ptrw();

		p = end_point;
		int32_t idx = pc - 1;
		while (p != begin_point) {
			w[idx--] = p->pos;
			p = p->prev_point;
		}

		w[0] = p->pos;
	}

	return path;
}

TypedArray<Vector2i> AStarGrid2D::get_id_path(const Vector2i &in_from_id, const Vector2i &in_to_id, bool in_allow_partial_path) {
	RETURN_VALUE_IF_MSG(dirty, TypedArray<Vector2i>(), "Grid is not initialized. Call the update method.");
	RETURN_VALUE_IF_MSG(!is_in_boundsv(in_from_id), TypedArray<Vector2i>(), vformat("Can't get id path. Point %s out of bounds %s.", in_from_id, region));
	RETURN_VALUE_IF_MSG(!is_in_boundsv(in_to_id), TypedArray<Vector2i>(), vformat("Can't get id path. Point %s out of bounds %s.", in_to_id, region));

	Point *begin_point = _get_point(in_from_id.x, in_from_id.y);
	Point *end_point = _get_point(in_to_id.x, in_to_id.y);

	bool found_route = _solve(begin_point, end_point, in_allow_partial_path);
	if (!found_route) {
		if (!in_allow_partial_path || last_closest_point == nullptr) {
			return TypedArray<Vector2i>();
		}

		// Use closest point instead.
		end_point = last_closest_point;
	}

	Point *p = end_point;
	int32_t pc = 1;
	while (p != begin_point) {
		pc++;
		p = p->prev_point;
	}

	TypedArray<Vector2i> path;
	path.resize(pc);

	{
		p = end_point;
		int32_t idx = pc - 1;
		while (p != begin_point) {
			path[idx--] = p->id;
			p = p->prev_point;
		}

		path[0] = p->id;
	}

	return path;
}

void AStarGrid2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_region", "region"), &AStarGrid2D::set_region);
	ClassRegistry::bind_method(D_METHOD("get_region"), &AStarGrid2D::get_region);
	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &AStarGrid2D::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &AStarGrid2D::get_offset);
	ClassRegistry::bind_method(D_METHOD("set_cell_size", "cell_size"), &AStarGrid2D::set_cell_size);
	ClassRegistry::bind_method(D_METHOD("get_cell_size"), &AStarGrid2D::get_cell_size);
	ClassRegistry::bind_method(D_METHOD("set_cell_shape", "cell_shape"), &AStarGrid2D::set_cell_shape);
	ClassRegistry::bind_method(D_METHOD("get_cell_shape"), &AStarGrid2D::get_cell_shape);
	ClassRegistry::bind_method(D_METHOD("is_in_bounds", "x", "y"), &AStarGrid2D::is_in_bounds);
	ClassRegistry::bind_method(D_METHOD("is_in_boundsv", "id"), &AStarGrid2D::is_in_boundsv);
	ClassRegistry::bind_method(D_METHOD("is_dirty"), &AStarGrid2D::is_dirty);
	ClassRegistry::bind_method(D_METHOD("update"), &AStarGrid2D::update);
	ClassRegistry::bind_method(D_METHOD("set_jumping_enabled", "enabled"), &AStarGrid2D::set_jumping_enabled);
	ClassRegistry::bind_method(D_METHOD("is_jumping_enabled"), &AStarGrid2D::is_jumping_enabled);
	ClassRegistry::bind_method(D_METHOD("set_diagonal_mode", "mode"), &AStarGrid2D::set_diagonal_mode);
	ClassRegistry::bind_method(D_METHOD("get_diagonal_mode"), &AStarGrid2D::get_diagonal_mode);
	ClassRegistry::bind_method(D_METHOD("set_default_compute_heuristic", "heuristic"), &AStarGrid2D::set_default_compute_heuristic);
	ClassRegistry::bind_method(D_METHOD("get_default_compute_heuristic"), &AStarGrid2D::get_default_compute_heuristic);
	ClassRegistry::bind_method(D_METHOD("set_default_estimate_heuristic", "heuristic"), &AStarGrid2D::set_default_estimate_heuristic);
	ClassRegistry::bind_method(D_METHOD("get_default_estimate_heuristic"), &AStarGrid2D::get_default_estimate_heuristic);
	ClassRegistry::bind_method(D_METHOD("set_point_solid", "id", "solid"), &AStarGrid2D::set_point_solid, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("is_point_solid", "id"), &AStarGrid2D::is_point_solid);
	ClassRegistry::bind_method(D_METHOD("set_point_weight_scale", "id", "weight_scale"), &AStarGrid2D::set_point_weight_scale);
	ClassRegistry::bind_method(D_METHOD("get_point_weight_scale", "id"), &AStarGrid2D::get_point_weight_scale);
	ClassRegistry::bind_method(D_METHOD("fill_solid_region", "region", "solid"), &AStarGrid2D::fill_solid_region, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("fill_weight_scale_region", "region", "weight_scale"), &AStarGrid2D::fill_weight_scale_region);
	ClassRegistry::bind_method(D_METHOD("clear"), &AStarGrid2D::clear);

	ClassRegistry::bind_method(D_METHOD("get_point_position", "id"), &AStarGrid2D::get_point_position);
	ClassRegistry::bind_method(D_METHOD("get_point_data_in_region", "region"), &AStarGrid2D::get_point_data_in_region);
	ClassRegistry::bind_method(D_METHOD("get_point_path", "from_id", "to_id", "allow_partial_path"), &AStarGrid2D::get_point_path, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_id_path", "from_id", "to_id", "allow_partial_path"), &AStarGrid2D::get_id_path, DEFVAL(false));

	ORBLIT_VIRTUAL_BIND(_estimate_cost, "from_id", "end_id")
	ORBLIT_VIRTUAL_BIND(_compute_cost, "from_id", "to_id")

	ADD_PROPERTY(PropertyInfo(Variant::RECT2I, "region"), "set_region", "get_region");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset"), "set_offset", "get_offset");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "cell_size"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cell_shape", PROPERTY_HINT_ENUM, "Square,IsometricRight,IsometricDown"), "set_cell_shape", "get_cell_shape");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "jumping_enabled"), "set_jumping_enabled", "is_jumping_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "default_compute_heuristic", PROPERTY_HINT_ENUM, "Euclidean,Manhattan,Octile,Chebyshev"), "set_default_compute_heuristic", "get_default_compute_heuristic");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "default_estimate_heuristic", PROPERTY_HINT_ENUM, "Euclidean,Manhattan,Octile,Chebyshev"), "set_default_estimate_heuristic", "get_default_estimate_heuristic");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "diagonal_mode", PROPERTY_HINT_ENUM, "Always,Never,At Least One Walkable,Only If No Obstacles"), "set_diagonal_mode", "get_diagonal_mode");

	BIND_ENUM_VALUE(HEURISTIC_EUCLIDEAN);
	BIND_ENUM_VALUE(HEURISTIC_MANHATTAN);
	BIND_ENUM_VALUE(HEURISTIC_OCTILE);
	BIND_ENUM_VALUE(HEURISTIC_CHEBYSHEV);
	BIND_ENUM_VALUE(HEURISTIC_MAX);

	BIND_ENUM_VALUE(DIAGONAL_MODE_ALWAYS);
	BIND_ENUM_VALUE(DIAGONAL_MODE_NEVER);
	BIND_ENUM_VALUE(DIAGONAL_MODE_AT_LEAST_ONE_WALKABLE);
	BIND_ENUM_VALUE(DIAGONAL_MODE_ONLY_IF_NO_OBSTACLES);
	BIND_ENUM_VALUE(DIAGONAL_MODE_MAX);

	BIND_ENUM_VALUE(CELL_SHAPE_SQUARE);
	BIND_ENUM_VALUE(CELL_SHAPE_ISOMETRIC_RIGHT);
	BIND_ENUM_VALUE(CELL_SHAPE_ISOMETRIC_DOWN);
	BIND_ENUM_VALUE(CELL_SHAPE_MAX);
}
