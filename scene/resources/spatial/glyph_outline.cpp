/**************************************************************************/
/*  glyph_outline.cpp                                                     */

#include "glyph_outline.h"

#include "core/containers/list.h"
#include "core/error/error_macros.h"
#include "core/variant/variant.h"
#include "systems/text/text_system.h"

#include <plugins/misc/polypartition.h>

namespace {

// A curve is cut into pieces that each cover this share of it. The share follows the
// requested piece length but stays between 1% and 50%, so every curve gets between
// two and a hundred pieces.
constexpr double SMALLEST_CURVE_STEP = 0.01;
constexpr double LARGEST_CURVE_STEP = 0.5;

// What the font hands over for one glyph.
struct FontContours {
	PackedVector3Array points; // x and y position, z is the curve tag.
	PackedInt32Array contour_ends; // The index of the last point of each contour.
	bool winds_counter_clockwise = true;
};

struct FlattenSettings {
	real_t curve_step;
	real_t pixel_size;
};

// The points of one contour. The font stores them in order and treats the list as a closed loop.
struct ContourRange {
	int number; // Only used in messages.
	int first;
	int last;

	int after(int in_index) const { return in_index == last ? first : in_index + 1; }
	int before(int in_index) const { return in_index == first ? last : in_index - 1; }
};

bool outline_has_tag(const Vector3 &in_point, TextSystem::ContourPointTag in_tag) {
	return in_point.z == (real_t)in_tag;
}

Vector2 outline_xy(const Vector3 &in_point) {
	return Vector2(in_point.x, in_point.y);
}

// Cuts the curves of one contour into short straight pieces. A point is on the curve, or it
// controls a conic arc (one control point between two anchors) or a cubic arc (two control
// points between two anchors).
class ContourFlattener {
	const PackedVector3Array &points;
	const ContourRange range;
	const FlattenSettings settings;
	Vector<OutlinePoint> flattened;

	void add_point(const Vector2 &in_font_position, bool in_is_corner) {
		flattened.push_back(OutlinePoint{ in_font_position * settings.pixel_size, in_is_corner });
	}

	// Adds the pieces strictly between the two anchors of an arc. in_point_at maps a
	// share t of the arc, from 0 to 1, to a position.
	template <typename PointAt>
	void add_arc_pieces(const Vector2 &in_start, const Vector2 &in_end, PointAt in_point_at) {
		const real_t step = CLAMP(settings.curve_step / (in_start - in_end).length(), SMALLEST_CURVE_STEP, LARGEST_CURVE_STEP);
		for (real_t t = step; t < 1.0; t += step) {
			add_point(in_point_at(t), false);
		}
	}

	// Finds the anchor a conic arc has on one side of its control point. Two control points
	// in a row imply an anchor halfway between them.
	[[nodiscard]] bool find_conic_anchor(int in_control, int in_neighbor, Vector2 &out_anchor) const {
		const Vector2 control = outline_xy(points[in_control]);
		const Vector2 neighbor = outline_xy(points[in_neighbor]);
		if (outline_has_tag(points[in_neighbor], TextSystem::CONTOUR_CURVE_TAG_OFF_CONIC)) {
			out_anchor = (neighbor + control) / 2.0;
		} else if (outline_has_tag(points[in_neighbor], TextSystem::CONTOUR_CURVE_TAG_ON)) {
			out_anchor = neighbor;
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Invalid conic arc point sequence at %d:%d", range.number, in_control));
		}
		return true;
	}

	[[nodiscard]] bool add_conic_arc(int in_control) {
		Vector2 start;
		Vector2 end;
		if (!find_conic_anchor(in_control, range.before(in_control), start) || !find_conic_anchor(in_control, range.after(in_control), end)) {
			return false;
		}
		const Vector2 control = outline_xy(points[in_control]);
		add_arc_pieces(start, end, [&](real_t in_t) {
			const real_t remaining = (1.0 - in_t);
			const real_t remaining_squared = remaining * remaining;
			const real_t t_squared = in_t * in_t;
			return control + remaining_squared * (start - control) + t_squared * (end - control);
		});
		return true;
	}

	// A cubic arc runs anchor, control, control, anchor. When the point before in_control is
	// not an anchor, in_control is the second control point of an arc that began one point
	// earlier. Otherwise it is the first one and the second is consumed with it.
	[[nodiscard]] bool add_cubic_arc(int &io_control) {
		int first_control = io_control;
		int second_control = range.after(first_control);
		int end_anchor = range.after(second_control);
		int start_anchor = range.before(first_control);
		if (outline_has_tag(points[start_anchor], TextSystem::CONTOUR_CURVE_TAG_ON)) {
			io_control++;
		} else {
			first_control = range.before(first_control);
			second_control = range.before(second_control);
			end_anchor = range.before(end_anchor);
			start_anchor = range.before(start_anchor);
		}

		const int arc[4] = { start_anchor, first_control, second_control, end_anchor };
		const TextSystem::ContourPointTag expected[4] = {
			TextSystem::CONTOUR_CURVE_TAG_ON,
			TextSystem::CONTOUR_CURVE_TAG_OFF_CUBIC,
			TextSystem::CONTOUR_CURVE_TAG_OFF_CUBIC,
			TextSystem::CONTOUR_CURVE_TAG_ON,
		};
		for (int i = 0; i < 4; i++) {
			if (!outline_has_tag(points[arc[i]], expected[i])) {
				RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Invalid cubic arc point sequence at %d:%d", range.number, arc[i]));
			}
		}

		const Vector2 start = outline_xy(points[start_anchor]);
		const Vector2 control1 = outline_xy(points[first_control]);
		const Vector2 control2 = outline_xy(points[second_control]);
		const Vector2 end = outline_xy(points[end_anchor]);
		add_arc_pieces(start, end, [&](real_t in_t) {
			return start.bezier_interpolate(control1, control2, end, in_t);
		});
		return true;
	}

public:
	ContourFlattener(const PackedVector3Array &in_points, const ContourRange &in_range, const FlattenSettings &in_settings) :
			points(in_points), range(in_range), settings(in_settings) {}

	// Prints an error and returns false when the point tags do not form valid arcs.
	[[nodiscard]] bool flatten() {
		for (int i = range.first; i <= range.last; i++) {
			if (outline_has_tag(points[i], TextSystem::CONTOUR_CURVE_TAG_ON)) {
				add_point(outline_xy(points[i]), true);
			} else if (outline_has_tag(points[i], TextSystem::CONTOUR_CURVE_TAG_OFF_CONIC)) {
				if (!add_conic_arc(i)) {
					return false;
				}
			} else if (outline_has_tag(points[i], TextSystem::CONTOUR_CURVE_TAG_OFF_CUBIC)) {
				if (!add_cubic_arc(i)) {
					return false;
				}
			} else {
				RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unknown point tag at %d:%d", range.number, i));
			}
		}
		return true;
	}

	[[nodiscard]] const Vector<OutlinePoint> &get_points() const { return flattened; }
};

FontContours read_font_contours(const Dictionary &in_font_contours) {
	FontContours contours;
	// A font with nothing for the glyph returns an empty dictionary, which is not an error.
	contours.points = in_font_contours.get("points", PackedVector3Array());
	contours.contour_ends = in_font_contours.get("contours", PackedInt32Array());
	contours.winds_counter_clockwise = in_font_contours.get("orientation", true);
	return contours;
}

// Appends one loop per contour that has at least three points. A loop is reversed when the font
// winds outer edges clockwise, so outer edges always reach the triangulation counter-clockwise.
[[nodiscard]] bool flatten_contours(const FontContours &in_font, const FlattenSettings &in_settings, Vector<OutlineLoop> &out_loops) {
	for (int i = 0; i < in_font.contour_ends.size(); i++) {
		const ContourRange range = { i, (i == 0) ? 0 : (in_font.contour_ends[i - 1] + 1), in_font.contour_ends[i] };
		if (range.last >= in_font.points.size()) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Contour %d ends at point %d but the glyph has %d points", i, range.last, in_font.points.size()));
		}

		ContourFlattener flattener(in_font.points, range, in_settings);
		if (!flattener.flatten()) {
			return false;
		}

		OutlineLoop loop;
		loop.points = flattener.get_points();
		if (loop.points.size() < 3) {
			continue; // A lone control point, not a shape.
		}
		if (!in_font.winds_counter_clockwise) {
			loop.points.reverse();
		}
		out_loops.push_back(loop);
	}
	return true;
}

// Fills the bounds, the perimeter and the winding of every loop and hands the loops to the
// triangulation as polygons. Clockwise loops are holes.
void measure_loops(GlyphOutline &io_outline, List<TPPLPoly> &out_polygons) {
	OutlineLoop *loops = io_outline.loops.ptrw();
	for (int i = 0; i < io_outline.loops.size(); i++) {
		const Vector<OutlinePoint> &points = loops[i].points;
		const int count = points.size();
		TPPLPoly polygon;
		polygon.Init(count);
		real_t perimeter = 0.0;
		for (int j = 0; j < count; j++) {
			const Vector2 &position = points[j].position;
			const Vector2 &next_position = points[(j + 1 == count) ? 0 : (j + 1)].position;
			io_outline.min_corner = io_outline.min_corner.min(position);
			io_outline.max_corner = io_outline.max_corner.max(position);
			perimeter += (next_position - position).length();
			polygon.GetPoint(j) = position;
		}

		const TPPLOrientation winding = polygon.GetOrientation();
		if (winding == TPPL_ORIENTATION_CW) {
			polygon.SetHole(true);
		}
		out_polygons.push_back(polygon);
		loops[i].perimeter = perimeter;
		loops[i].counter_clockwise = (winding == TPPL_ORIENTATION_CCW);
	}
}

// Splits the polygons into convex parts and those into triangles.
[[nodiscard]] bool triangulate_polygons(List<TPPLPoly> &io_polygons, Vector<Vector2> &out_triangles) {
	TPPLPartition partition;
	List<TPPLPoly> convex_parts;
	if (partition.ConvexPartition_HM(&io_polygons, &convex_parts) == 0) {
		RETURN_VALUE_AFTER_ERROR_MSG(false, "Convex decomposing failed. Make sure the font doesn't contain self-intersecting lines, as these are not supported in TextMesh.");
	}

	List<TPPLPoly> triangles;
	for (TPPLPoly &part : convex_parts) {
		if (partition.Triangulate_OPT(&part, &triangles) == 0) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "Triangulation failed. Make sure the font doesn't contain self-intersecting lines, as these are not supported in TextMesh.");
		}
	}

	for (const TPPLPoly &triangle : triangles) {
		if (triangle.GetNumPoints() != 3) {
			break; // The triangulation only yields triangles. Anything else is not usable.
		}
		for (int i = 0; i < 3; i++) {
			out_triangles.push_back(triangle.GetPoint(i));
		}
	}
	return true;
}

} // namespace

GlyphOutline build_glyph_outline(const Dictionary &in_font_contours, real_t in_curve_step, real_t in_pixel_size) {
	const FontContours font = read_font_contours(in_font_contours);
	GlyphOutline outline;
	if (font.points.size() < 3 || font.contour_ends.is_empty()) {
		return outline; // No full contours, only glyph control points or nothing.
	}

	if (!flatten_contours(font, FlattenSettings{ in_curve_step, in_pixel_size }, outline.loops)) {
		return GlyphOutline();
	}

	List<TPPLPoly> polygons;
	measure_loops(outline, polygons);
	if (!triangulate_polygons(polygons, outline.triangles)) {
		return GlyphOutline();
	}
	return outline;
}

void TextLayout::add_outline(const GlyphOutline &in_outline, const Vector2 &in_pen, const Vector2 &in_shift) {
	glyphs.push_back(GlyphPlacement{ &in_outline, in_pen, in_shift, Size2() });

	// The vertical bounds are kept upside down, as the texture mapping expects them.
	min_corner.x = MIN(in_outline.min_corner.x + in_pen.x + in_shift.x, min_corner.x);
	min_corner.y = MIN(in_outline.min_corner.y - in_pen.y + in_shift.y, min_corner.y);
	max_corner.x = MAX(in_outline.max_corner.x + in_pen.x + in_shift.x, max_corner.x);
	max_corner.y = MAX(in_outline.max_corner.y - in_pen.y + in_shift.y, max_corner.y);

	// Faces take one vertex per triangle corner, and a second face doubles that.
	const int face_vertices = in_outline.triangles.size() * (has_depth ? 2 : 1);
	vertex_count += face_vertices;
	index_count += face_vertices;
	if (has_depth) {
		// A wall is a quad of four vertices and six indices for every point of a loop.
		for (const OutlineLoop &loop : in_outline.loops) {
			vertex_count += loop.points.size() * 4;
			index_count += loop.points.size() * 6;
		}
	}
}

void TextLayout::add_box(const Size2 &in_box_size, const Vector2 &in_pen) {
	glyphs.push_back(GlyphPlacement{ nullptr, in_pen, Vector2(), in_box_size });
	vertex_count += 4;
	index_count += 6;
}
