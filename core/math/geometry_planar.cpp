/**************************************************************************/
/*  geometry_planar.cpp                                                       */

#include "geometry_planar.h"

#include "core/math/math_funcs_binary.h"

ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Walloc-zero")
#include <plugins/clipper2/include/clipper2/clipper.h>
ORBLIT_GCC_WARNING_POP
#include <plugins/misc/polypartition.h>

const int clipper_precision = 5; // Based on CMP_EPSILON.

namespace {

// The top edge of what is packed so far, as flat steps from left to right.
class Skyline {
public:
	struct Step {
		int x;
		int y;
		int width;
	};

	// Where a rect would rest, and the space it would seal off under itself.
	struct Spot {
		int first = -1;
		int y = INT32_MAX;
		int64_t waste = INT64_MAX;

		[[nodiscard]] bool beats(const Spot &in_other) const {
			return y != in_other.y ? y < in_other.y : waste < in_other.waste;
		}
	};

	explicit Skyline(const Size2i &in_size) :
			size(in_size) {
		steps.push_back({ 0, 0, in_size.width });
	}

	// The lowest place that fits, then the one that wastes least, then the leftmost.
	[[nodiscard]] Spot find(const Size2i &in_rect) const {
		Spot best;
		const int ceiling = size.height - in_rect.height;
		for (int i = 0; i < steps.size() && steps[i].x + in_rect.width <= size.width; i++) {
			const int limit = MIN(best.y, ceiling);
			const Spot spot = _rest_at(i, in_rect.width, limit);
			if (spot.y <= ceiling && spot.beats(best)) {
				best = spot;
			}
		}
		return best;
	}

	/// Raises the outline over a rect placed at in_spot and returns its left edge.
	int place(const Spot &in_spot, const Size2i &in_rect) {
		const int first = in_spot.first;
		const Step top = { steps[first].x, in_spot.y + in_rect.height, in_rect.width };
		_replace(first, _cover(first, top.x + top.width), top);
		// Joining steps of one height keeps the search short.
		_level(first);
		if (first > 0) {
			_level(first - 1);
		}
		return top.x;
	}

private:
	Vector<Step> steps;
	Size2i size;

	// The resting place of a rect whose left edge is that of step in_first.
	// Measuring stops once it is higher than in_limit.
	Spot _rest_at(int in_first, int in_width, int in_limit) const {
		const int right = steps[in_first].x + in_width;
		int y = 0;
		int64_t under = 0;
		for (int i = in_first; i < steps.size() && steps[i].x < right && y <= in_limit; i++) {
			const int overlap = MIN(steps[i].x + steps[i].width, right) - steps[i].x;
			y = MAX(y, steps[i].y);
			under += int64_t(overlap) * steps[i].y;
		}
		return { in_first, y, int64_t(in_width) * y - under };
	}

	// Trims the step the right edge falls inside, and returns its index. The
	// steps from in_first up to it are fully covered.
	int _cover(int in_first, int in_right) {
		int end = in_first;
		while (end < steps.size() && steps[end].x + steps[end].width <= in_right) {
			end++;
		}
		if (end < steps.size()) {
			Step &tail = steps.write[end];
			tail.width -= in_right - tail.x;
			tail.x = in_right;
		}
		return end;
	}

	// Puts one step where those from in_first to in_end were.
	void _replace(int in_first, int in_end, const Step &in_step) {
		if (in_end == in_first) {
			steps.insert(in_first, in_step);
			return;
		}
		Step *all = steps.ptrw();
		all[in_first] = in_step;
		const int gone = in_end - in_first - 1;
		if (gone > 0) {
			memmove(all + in_first + 1, all + in_end, (steps.size() - in_end) * sizeof(Step));
			steps.resize(steps.size() - gone);
		}
	}

	void _level(int in_at) {
		if (in_at + 1 < steps.size() && steps[in_at].y == steps[in_at + 1].y) {
			steps.write[in_at].width += steps[in_at + 1].width;
			steps.remove_at(in_at + 1);
		}
	}
};

struct Waiting {
	Size2i size;
	int index;

	// Tall first, then wide, so the outline stays low and even.
	bool operator<(const Waiting &in_other) const {
		if (size.height != in_other.size.height) {
			return size.height > in_other.size.height;
		}
		return size.width != in_other.size.width ? size.width > in_other.size.width : index < in_other.index;
	}
};

} // namespace

void Geometry2D::merge_many_polygons(const Vector<Vector<Vector2>> &in_polygons, Vector<Vector<Vector2>> &out_out_polygons, Vector<Vector<Vector2>> &out_out_holes) {
	using namespace Clipper2Lib;

	PathsD subjects;
	for (const Vector<Vector2> &polygon : in_polygons) {
		PathD path(polygon.size());
		for (int i = 0; i < polygon.size(); i++) {
			const Vector2 &point = polygon[i];
			path[i] = PointD(point.x, point.y);
		}
		subjects.push_back(path);
	}

	PathsD solution = Union(subjects, FillRule::NonZero);
	solution = SimplifyPaths(solution, 0.01);

	out_out_polygons.clear();
	out_out_holes.clear();
	for (PathsD::size_type i = 0; i < solution.size(); ++i) {
		PathD &path = solution[i];

		Vector<Point2> output_polygon;
		output_polygon.resize(path.size());
		for (PathsD::size_type j = 0; j < path.size(); ++j) {
			output_polygon.set(j, Vector2(static_cast<real_t>(path[j].x), static_cast<real_t>(path[j].y)));
		}
		if (IsPositive(path)) {
			out_out_polygons.push_back(output_polygon);
		} else {
			out_out_holes.push_back(output_polygon);
		}
	}
}

Vector<Vector<Vector2>> Geometry2D::decompose_many_polygons_in_convex(const Vector<Vector<Point2>> &in_polygons, const Vector<Vector<Point2>> &in_holes) {
	Vector<Vector<Vector2>> decomp;
	List<TPPLPoly> in_poly, out_poly;

	for (const Vector<Vector2> &polygon : in_polygons) {
		TPPLPoly inp;
		inp.Init(polygon.size());
		for (int i = 0; i < polygon.size(); i++) {
			inp.GetPoint(i) = polygon[i];
		}
		inp.SetOrientation(TPPL_ORIENTATION_CCW);
		in_poly.push_back(inp);
	}
	for (const Vector<Vector2> &polygon : in_holes) {
		TPPLPoly inp;
		inp.Init(polygon.size());
		for (int i = 0; i < polygon.size(); i++) {
			inp.GetPoint(i) = polygon[i];
		}
		inp.SetOrientation(TPPL_ORIENTATION_CW);
		inp.SetHole(true);
		in_poly.push_back(inp);
	}
	TPPLPartition tpart;
	if (tpart.ConvexPartition_HM(&in_poly, &out_poly) == 0) { // Failed.
		PRINT_ERROR("Convex decomposing failed!");
		return decomp;
	}

	decomp.resize(out_poly.size());
	int idx = 0;
	for (TPPLPoly &tp : out_poly) {
		decomp.write[idx].resize(tp.GetNumPoints());

		for (int64_t i = 0; i < tp.GetNumPoints(); i++) {
			decomp.write[idx].write[i] = tp.GetPoint(i);
		}

		idx++;
	}

	return decomp;
}

Vector<Vector<Vector2>> Geometry2D::decompose_polygon_in_convex(const Vector<Point2> &in_polygon) {
	return Geometry2D::decompose_many_polygons_in_convex({ in_polygon }, {});
}

struct _AtlasWorkRect {
	Size2i s;
	Point2i p;
	int idx = 0;
	_FORCE_INLINE_ bool operator<(const _AtlasWorkRect &in_r_arg) const { return s.width > in_r_arg.s.width; }
};

struct _AtlasWorkRectResult {
	Vector<_AtlasWorkRect> result;
	int max_w = 0;
	int max_h = 0;
};

void Geometry2D::make_atlas(const Vector<Size2i> &in_rects, Vector<Point2i> &out_result, Size2i &out_size_arg) {
	// Super simple, almost brute force scanline stacking fitter.
	// It's pretty basic for now, but it tries to make sure that the aspect ratio of the
	// resulting atlas is somehow square. This is necessary because video cards have limits
	// on texture size (usually 2048 or 4096), so the squarer a texture, the more the chances
	// that it will work in every hardware.
	// For example, it will prioritize a 1024x1024 atlas (works everywhere) instead of a
	// 256x8192 atlas (won't work anywhere).

	RETURN_IF(in_rects.is_empty());
	for (int i = 0; i < in_rects.size(); i++) {
		RETURN_IF(in_rects[i].width <= 0);
		RETURN_IF(in_rects[i].height <= 0);
	}

	Vector<_AtlasWorkRect> wrects;
	wrects.resize(in_rects.size());
	for (int i = 0; i < in_rects.size(); i++) {
		wrects.write[i].s = in_rects[i];
		wrects.write[i].idx = i;
	}
	wrects.sort();
	int widest = wrects[0].s.width;

	Vector<_AtlasWorkRectResult> results;

	for (int i = 0; i <= 12; i++) {
		int w = 1 << i;
		int max_h = 0;
		int max_w = 0;
		if (w < widest) {
			continue;
		}

		Vector<int> hmax;
		hmax.resize(w);
		for (int j = 0; j < w; j++) {
			hmax.write[j] = 0;
		}

		// Place them.
		int ofs = 0;
		int limit_h = 0;
		for (int j = 0; j < wrects.size(); j++) {
			if (ofs + wrects[j].s.width > w) {
				ofs = 0;
			}

			int from_y = 0;
			for (int k = 0; k < wrects[j].s.width; k++) {
				if (hmax[ofs + k] > from_y) {
					from_y = hmax[ofs + k];
				}
			}

			wrects.write[j].p.x = ofs;
			wrects.write[j].p.y = from_y;
			int end_h = from_y + wrects[j].s.height;
			int end_w = ofs + wrects[j].s.width;
			if (ofs == 0) {
				limit_h = end_h;
			}

			for (int k = 0; k < wrects[j].s.width; k++) {
				hmax.write[ofs + k] = end_h;
			}

			if (end_h > max_h) {
				max_h = end_h;
			}

			if (end_w > max_w) {
				max_w = end_w;
			}

			if (ofs == 0 || end_h > limit_h) { // While h limit not reached, keep stacking.
				ofs += wrects[j].s.width;
			}
		}

		_AtlasWorkRectResult result;
		result.result = wrects;
		result.max_h = max_h;
		result.max_w = max_w;
		results.push_back(result);
	}

	// Find the result with the best aspect ratio.

	int best = -1;
	real_t best_aspect = 1e20;

	for (int i = 0; i < results.size(); i++) {
		real_t h = Math::next_power_of_2((uint32_t)results[i].max_h);
		real_t w = Math::next_power_of_2((uint32_t)results[i].max_w);
		real_t aspect = h > w ? h / w : w / h;
		if (aspect < best_aspect) {
			best = i;
			best_aspect = aspect;
		}
	}

	out_result.resize(in_rects.size());

	for (int i = 0; i < in_rects.size(); i++) {
		out_result.write[results[best].result[i].idx] = results[best].result[i].p;
	}

	out_size_arg = Size2(results[best].max_w, results[best].max_h);
}

Vector<Vector<Point2>> Geometry2D::_polypaths_do_operation(PolyBooleanOperation in_op, const Vector<Point2> &in_polypath_a, const Vector<Point2> &in_polypath_b, bool in_is_a_open) {
	using namespace Clipper2Lib;

	ClipType op = ClipType::Union;

	switch (in_op) {
		case OPERATION_UNION:
			op = ClipType::Union;
			break;
		case OPERATION_DIFFERENCE:
			op = ClipType::Difference;
			break;
		case OPERATION_INTERSECTION:
			op = ClipType::Intersection;
			break;
		case OPERATION_XOR:
			op = ClipType::Xor;
			break;
	}

	PathD path_a(in_polypath_a.size());
	for (int i = 0; i != in_polypath_a.size(); ++i) {
		path_a[i] = PointD(in_polypath_a[i].x, in_polypath_a[i].y);
	}
	PathD path_b(in_polypath_b.size());
	for (int i = 0; i != in_polypath_b.size(); ++i) {
		path_b[i] = PointD(in_polypath_b[i].x, in_polypath_b[i].y);
	}

	ClipperD clp(clipper_precision); // Scale points up internally to attain the desired precision.
	clp.PreserveCollinear(false); // Remove redundant vertices.
	if (in_is_a_open) {
		clp.AddOpenSubject({ path_a });
	} else {
		clp.AddSubject({ path_a });
	}
	clp.AddClip({ path_b });

	PathsD paths;

	if (in_is_a_open) {
		PolyTreeD tree; // Needed to populate polylines.
		clp.Execute(op, FillRule::EvenOdd, tree, paths);
	} else {
		clp.Execute(op, FillRule::EvenOdd, paths); // Works on closed polygons only.
	}

	Vector<Vector<Point2>> polypaths;
	polypaths.resize(paths.size());
	for (PathsD::size_type i = 0; i < paths.size(); i++) {
		const PathD &path = paths[i];

		Vector<Vector2> polypath;
		polypath.resize(path.size());
		for (PathsD::size_type j = 0; j < path.size(); ++j) {
			polypath.set(j, Point2(static_cast<real_t>(path[j].x), static_cast<real_t>(path[j].y)));
		}
		polypaths.set(i, polypath);
	}
	return polypaths;
}

Vector<Vector<Point2>> Geometry2D::_polypath_offset(const Vector<Point2> &in_polypath, real_t in_delta_arg, PolyJoinType in_join_type, PolyEndType in_end_type) {
	using namespace Clipper2Lib;

	JoinType jt = JoinType::Square;

	switch (in_join_type) {
		case JOIN_SQUARE:
			jt = JoinType::Square;
			break;
		case JOIN_ROUND:
			jt = JoinType::Round;
			break;
		case JOIN_MITER:
			jt = JoinType::Miter;
			break;
	}

	EndType et = EndType::Polygon;

	switch (in_end_type) {
		case END_POLYGON:
			et = EndType::Polygon;
			break;
		case END_JOINED:
			et = EndType::Joined;
			break;
		case END_BUTT:
			et = EndType::Butt;
			break;
		case END_SQUARE:
			et = EndType::Square;
			break;
		case END_ROUND:
			et = EndType::Round;
			break;
	}

	PathD polypath(in_polypath.size());
	for (int i = 0; i != in_polypath.size(); ++i) {
		polypath[i] = PointD(in_polypath[i].x, in_polypath[i].y);
	}

	// Inflate/deflate.
	PathsD paths = InflatePaths({ polypath }, in_delta_arg, jt, et, 2.0, clipper_precision, 0.25);

	Vector<Vector<Point2>> polypaths;
	polypaths.resize(paths.size());
	for (PathsD::size_type i = 0; i < paths.size(); ++i) {
		const PathD &path = paths[i];

		Vector<Vector2> polypath2;
		polypath2.resize(path.size());
		for (PathsD::size_type j = 0; j < path.size(); ++j) {
			polypath2.set(j, Point2(static_cast<real_t>(path[j].x), static_cast<real_t>(path[j].y)));
		}
		polypaths.set(i, polypath2);
	}
	return polypaths;
}

Vector<Vector3i> Geometry2D::partial_pack_rects(const Vector<Vector2i> &in_sizes, const Size2i &in_atlas_size) {
	Vector<Waiting> order;
	order.resize(in_sizes.size());
	for (int i = 0; i < in_sizes.size(); i++) {
		order.write[i] = { in_sizes[i], i };
	}
	order.sort();

	// Each result is a position, and 1 when the rect fitted.
	Vector<Vector3i> ret;
	ret.resize(in_sizes.size());
	Skyline skyline(in_atlas_size);
	for (const Waiting &rect : order) {
		const Skyline::Spot spot = skyline.find(rect.size);
		if (spot.first >= 0) {
			const int x = skyline.place(spot, rect.size);
			ret.write[rect.index] = Vector3i(x, spot.y, 1);
		} else {
			ret.write[rect.index] = Vector3i();
		}
	}
	return ret;
}
