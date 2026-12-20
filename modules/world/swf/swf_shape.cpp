/**************************************************************************/
/*  swf_shape.cpp                                                         */

#include "swf_shape.h"

#include "core/containers/rb_map.h"
#include "core/math/geometry_planar.h"

namespace {

// A curve is cut into this many straight pieces. shortcut: a fixed count, so a clip scaled up a
// lot shows corners; pick the count from the size on screen if that matters.
constexpr int CURVE_STEPS = 8;
// A path of lines or fills with more edges than this is not a drawing.
constexpr int MAX_EDGES = 1 << 20;
constexpr int MAX_COORDINATE = 1 << 28;

// Positions are in twips (1/20 pixel) until the shape is built, so shared corners compare exactly.
struct Edge {
	Vector2i from;
	Vector2i control;
	Vector2i to;
	bool curved = false;

	[[nodiscard]] Edge reversed() const { return { to, control, from, curved }; }
};

struct LineStyle {
	Color color;
	real_t width = 1.0;
};

struct Path {
	int line = -1;
	Vector<Edge> edges;
};

Point2 to_pixels(const Vector2i &in_point) {
	return Point2(in_point.x, in_point.y) / SwfReader::TWIP;
}

// Adds the points of an edge after its start point.
void append_points(const Edge &in_edge, Vector<Point2> &out_points_arg) {
	if (in_edge.curved) {
		const Point2 from = to_pixels(in_edge.from);
		const Point2 control = to_pixels(in_edge.control);
		const Point2 to = to_pixels(in_edge.to);
		for (int i = 1; i < CURVE_STEPS; i++) {
			const real_t t = real_t(i) / CURVE_STEPS;
			const real_t u = 1.0 - t;
			out_points_arg.push_back(from * (u * u) + control * (2.0 * u * t) + to * (t * t));
		}
	}
	out_points_arg.push_back(to_pixels(in_edge.to));
}

// Takes entries off the back until one is still free, so a point with many edges is read once.
int next_unused(HashMap<Vector2i, Vector<int>> &out_starts, const Vector<uint8_t> &in_used, const Vector2i &in_point) {
	Vector<int> *candidates = out_starts.getptr(in_point);
	while (candidates && !candidates->is_empty()) {
		const int index = candidates->get(candidates->size() - 1);
		candidates->resize(candidates->size() - 1);
		if (!in_used[index]) {
			return index;
		}
	}
	return -1;
}

// Joins edges into closed outlines. An outline that does not close is filled as if it did.
Vector<Vector<Point2>> chain_loops(const Vector<Edge> &in_edges) {
	HashMap<Vector2i, Vector<int>> starts;
	for (int i = in_edges.size() - 1; i >= 0; i--) {
		starts[in_edges[i].from].push_back(i);
	}
	Vector<uint8_t> used;
	used.resize(in_edges.size());
	used.fill(0);

	Vector<Vector<Point2>> loops;
	for (int first = 0; first < in_edges.size(); first++) {
		if (used[first]) {
			continue;
		}
		Vector<Point2> loop;
		loop.push_back(to_pixels(in_edges[first].from));
		int current = first;
		while (current >= 0) {
			used.write[current] = 1;
			append_points(in_edges[current], loop);
			if (in_edges[current].to == in_edges[first].from) {
				break;
			}
			current = next_unused(starts, used, in_edges[current].to);
		}
		if (loop.size() > 1 && loop[0] == loop[loop.size() - 1]) {
			loop.resize(loop.size() - 1);
		}
		loops.push_back(loop);
	}
	return loops;
}

real_t signed_area(const Vector<Point2> &in_loop) {
	real_t twice = 0.0;
	// MSVC reports a possible modulo by zero for a wrapped index, so keep the last point.
	Point2 previous = in_loop.is_empty() ? Point2() : in_loop[in_loop.size() - 1];
	for (const Point2 &point : in_loop) {
		twice += previous.cross(point);
		previous = point;
	}
	return twice / 2.0;
}

// Outlines that wind like the largest one are the fill. The others are holes in it.
void triangulate(const Vector<Vector<Point2>> &in_loops, SwfFill &out_fill) {
	real_t largest = 0.0;
	for (const Vector<Point2> &loop : in_loops) {
		const real_t area = signed_area(loop);
		if (Math::abs(area) > Math::abs(largest)) {
			largest = area;
		}
	}
	Vector<Vector<Point2>> outlines;
	Vector<Vector<Point2>> holes;
	for (const Vector<Point2> &loop : in_loops) {
		const real_t area = signed_area(loop);
		if (loop.size() < 3 || Math::is_zero_approx(area)) {
			continue;
		}
		((area > 0) == (largest > 0) ? outlines : holes).push_back(loop);
	}
	if (outlines.is_empty()) {
		return;
	}
	for (const Vector<Point2> &piece : Geometry2D::decompose_many_polygons_in_convex(outlines, holes)) {
		const int base = out_fill.points.size();
		out_fill.points.append_array(piece);
		for (int i = 1; i < piece.size() - 1; i++) {
			out_fill.indices.push_back(base);
			out_fill.indices.push_back(base + i);
			out_fill.indices.push_back(base + i + 1);
		}
	}
}

class ShapeBuilder {
	SwfReader &reader;
	const int version;

	Vector<Color> fill_colors;
	Vector<LineStyle> line_styles;
	// The first style of the current style set. A new set starts a fresh numbering.
	int fill_base = 0;
	int line_base = 0;
	int fill_bits = 0;
	int line_bits = 0;

	Vector2i position;
	int fill_0 = -1;
	int fill_1 = -1;
	int line = -1;
	int edge_count = 0;

	// Keyed by style so the fills draw in the order of their styles.
	RBMap<int, Vector<Edge>> fill_edges;
	Vector<Path> paths;

	Color _read_fill_style() {
		const uint8_t type = reader.u8();
		const bool alpha = version >= 3;
		if (type == 0x00) {
			return reader.rgb(alpha);
		}
		if (type == 0x10 || type == 0x12 || type == 0x13) {
			return _read_gradient(type, alpha);
		}
		if (type >= 0x40 && type <= 0x43) {
			reader.u16();
			(void)reader.matrix(); // Skip the bitmap matrix. Bitmap fills draw clear.
			return Color(0, 0, 0, 0);
		}
		reader.fail();
		return Color();
	}

	Color _read_gradient(uint8_t in_type_arg, bool in_alpha) {
		(void)reader.matrix(); // Skip the gradient matrix. The fill is the mean color.
		const int count = reader.u8() & 0x0f;
		Color sum(0, 0, 0, 0);
		for (int i = 0; i < count && reader.ok(); i++) {
			reader.u8();
			sum += reader.rgb(in_alpha);
		}
		if (in_type_arg == 0x13) {
			reader.u16();
		}
		return count > 0 ? sum / count : sum;
	}

	void _read_fill_styles() {
		int count = reader.u8();
		if (count == 0xFF && version >= 2) {
			count = reader.u16();
		}
		for (int i = 0; i < count && reader.ok(); i++) {
			fill_colors.push_back(_read_fill_style());
		}
	}

	LineStyle _read_line_style() {
		LineStyle style;
		style.width = reader.u16() / SwfReader::TWIP;
		if (version < 4) {
			style.color = reader.rgb(version >= 3);
			return style;
		}
		const uint8_t flags = reader.u8();
		reader.u8();
		if (((flags >> 4) & 3) == 2) {
			reader.u16();
		}
		style.color = (flags & 0x08) ? _read_fill_style() : reader.rgb(true);
		return style;
	}

	void _read_line_styles() {
		int count = reader.u8();
		if (count == 0xFF && version >= 2) {
			count = reader.u16();
		}
		for (int i = 0; i < count && reader.ok(); i++) {
			line_styles.push_back(_read_line_style());
		}
	}

	void _read_style_set() {
		fill_base = fill_colors.size();
		line_base = line_styles.size();
		_read_fill_styles();
		_read_line_styles();
		reader.align();
		fill_bits = reader.bits(4);
		line_bits = reader.bits(4);
	}

	static int _absolute(int in_raw, int in_base) { return in_raw == 0 ? -1 : in_base + in_raw - 1; }

	// A delta is at most 17 bits, so a position inside this range cannot overflow when one is added.
	void _check_range(const Vector2i &in_point) {
		if (Math::abs(in_point.x) > MAX_COORDINATE || Math::abs(in_point.y) > MAX_COORDINATE) {
			reader.fail();
		}
	}

	void _add_edge(const Edge &in_edge) {
		edge_count++;
		if (fill_0 != fill_1) {
			if (fill_1 >= 0) {
				fill_edges[fill_1].push_back(in_edge);
			}
			if (fill_0 >= 0) {
				fill_edges[fill_0].push_back(in_edge.reversed());
			}
		}
		if (line < 0) {
			return;
		}
		if (paths.is_empty() || paths[paths.size() - 1].line != line || paths[paths.size() - 1].edges[paths[paths.size() - 1].edges.size() - 1].to != in_edge.from) {
			Path path;
			path.line = line;
			paths.push_back(path);
		}
		paths.write[paths.size() - 1].edges.push_back(in_edge);
	}

	void _read_edge(bool in_straight) {
		const int count = reader.bits(4) + 2;
		Edge edge;
		edge.from = position;
		if (in_straight) {
			Vector2i delta;
			if (reader.bits(1)) {
				delta.x = reader.signed_bits(count);
				delta.y = reader.signed_bits(count);
			} else if (reader.bits(1)) {
				delta.y = reader.signed_bits(count);
			} else {
				delta.x = reader.signed_bits(count);
			}
			edge.to = position + delta;
		} else {
			edge.curved = true;
			const int32_t control_x = reader.signed_bits(count);
			const int32_t control_y = reader.signed_bits(count);
			const int32_t anchor_x = reader.signed_bits(count);
			const int32_t anchor_y = reader.signed_bits(count);
			edge.control = position + Vector2i(control_x, control_y);
			edge.to = edge.control + Vector2i(anchor_x, anchor_y);
		}
		_check_range(edge.to);
		position = edge.to;
		_add_edge(edge);
	}

	// The five flags, first bit first: new styles, line, fill 1, fill 0, move.
	void _read_style_change(uint32_t in_flags_arg) {
		if (in_flags_arg & 1) {
			const int count = reader.bits(5);
			const int32_t x = reader.signed_bits(count);
			position = Vector2i(x, reader.signed_bits(count));
			_check_range(position);
		}
		const int raw_fill_0 = (in_flags_arg & 2) ? reader.bits(fill_bits) : -1;
		const int raw_fill_1 = (in_flags_arg & 4) ? reader.bits(fill_bits) : -1;
		const int raw_line = (in_flags_arg & 8) ? reader.bits(line_bits) : -1;
		if (in_flags_arg & 16) {
			_read_style_set();
		}
		fill_0 = raw_fill_0 < 0 ? fill_0 : _absolute(raw_fill_0, fill_base);
		fill_1 = raw_fill_1 < 0 ? fill_1 : _absolute(raw_fill_1, fill_base);
		line = raw_line < 0 ? line : _absolute(raw_line, line_base);
	}

	bool _read_records() {
		while (reader.ok() && edge_count < MAX_EDGES) {
			if (reader.bits(1)) {
				_read_edge(reader.bits(1));
			} else {
				const uint32_t flags = reader.bits(5);
				if (flags == 0) {
					return true;
				}
				_read_style_change(flags);
			}
		}
		return false;
	}

	void _build(SwfShape &out_shape) const {
		for (const KeyValue<int, Vector<Edge>> &entry : fill_edges) {
			if (entry.key >= fill_colors.size() || fill_colors[entry.key].a <= 0.0) {
				continue;
			}
			SwfFill fill;
			fill.color = fill_colors[entry.key];
			triangulate(chain_loops(entry.value), fill);
			if (!fill.indices.is_empty()) {
				out_shape.fills.push_back(fill);
			}
		}
		for (const Path &path : paths) {
			if (path.line >= line_styles.size() || line_styles[path.line].color.a <= 0.0) {
				continue;
			}
			SwfStroke stroke;
			stroke.color = line_styles[path.line].color;
			// A hairline is one pixel wide.
			stroke.width = MAX(line_styles[path.line].width, 1.0);
			stroke.points.push_back(to_pixels(path.edges[0].from));
			for (const Edge &edge : path.edges) {
				append_points(edge, stroke.points);
			}
			out_shape.strokes.push_back(stroke);
		}
	}

public:
	ShapeBuilder(SwfReader &in_reader, int in_version_arg) :
			reader(in_reader), version(in_version_arg) {}

	bool read(SwfShape &out_shape) {
		_read_style_set();
		if (!_read_records()) {
			return false;
		}
		_build(out_shape);
		return true;
	}
};

} // namespace

bool SwfShapeReader::read(SwfReader &out_reader, int in_version_arg, SwfShape &out_shape) {
	ShapeBuilder builder(out_reader, in_version_arg);
	return builder.read(out_shape);
}
