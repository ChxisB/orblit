/**************************************************************************/
/*  editor_atlas_packer.cpp                                               */

#include "editor_atlas_packer.h"

#include "core/math/geometry_planar.h"
#include "core/math/math_funcs_binary.h"
#include "scene/resources/bit_map.h"

// Charts are packed on a grid of square cells. A shape keeps, for each column of its
// grid, the lowest and highest cell it covers.
static constexpr int EMPTY_LOW = 0x7FFFFFFF;
static constexpr int EMPTY_HIGH = -1;

struct ChartShape {
	int chart_index = 0;
	Vector2i origin; // Of the chart's bounds, in pixels.
	Vector<int> lows;
	Vector<int> highs;
	int area = 0;
	bool is_transposed = false;

	// Larger shapes are placed first.
	bool operator<(const ChartShape &in_other) const { return area > in_other.area; }
};

static Rect2i _bounds(const Vector<Vector2> &in_vertices) {
	Rect2i bounds;
	for (int i = 0; i < in_vertices.size(); i++) {
		if (i == 0) {
			bounds.position = in_vertices[i];
		} else {
			bounds.expand_to(in_vertices[i]);
		}
	}
	return bounds;
}

// The cells that the triangles' edges cross.
static Ref<BitMap> _draw_edges(const EditorAtlasPacker::Chart &in_chart, const Rect2i &in_bounds, int in_cell) {
	Ref<BitMap> cells;
	cells.instantiate();
	cells->create((in_bounds.size + Vector2(in_cell - 1, in_cell - 1)) / in_cell);
	const Size2i size = cells->get_size();

	for (const EditorAtlasPacker::Chart::Face &face : in_chart.faces) {
		Vector2i corners[3];
		for (int k = 0; k < 3; k++) {
			Vector2 corner = in_chart.vertices[face.vertex[k]];
			corner -= in_bounds.position;
			corner /= in_cell;
			corners[k] = corner.min(Vector2(size.width - 1, size.height - 1));
		}
		for (int k = 0; k < 3; k++) {
			for (const Point2i &point : Geometry2D::bresenham_line(corners[k], corners[(k + 2) % 3])) {
				cells->set_bitv(point, true);
			}
		}
	}
	return cells;
}

// A cell is covered when an edge crosses it or one of the two cells before it, both ways.
// That leaves a margin of one cell around the chart.
static bool _is_covered(const Ref<BitMap> &in_edges, int in_x, int in_y) {
	const Size2i size = in_edges->get_size();
	for (int x = MAX(in_x - 2, 0); x <= MIN(in_x, size.width - 1); x++) {
		for (int y = MAX(in_y - 2, 0); y <= MIN(in_y, size.height - 1); y++) {
			if (in_edges->get_bit(x, y)) {
				return true;
			}
		}
	}
	return false;
}

static ChartShape _shape_of(const EditorAtlasPacker::Chart &in_chart, int in_index, int in_cell) {
	const Rect2i bounds = _bounds(in_chart.vertices);
	const Ref<BitMap> edges = _draw_edges(in_chart, bounds, in_cell);
	const int width = edges->get_size().width + 2;
	const int height = edges->get_size().height + 2;

	ChartShape shape;
	shape.chart_index = in_index;
	shape.origin = bounds.position;
	shape.area = width * height;
	// A tall chart lies on its side when it is allowed to.
	shape.is_transposed = in_chart.can_transpose && height > width;
	const int columns = shape.is_transposed ? height : width;
	shape.lows.resize(columns);
	shape.lows.fill(EMPTY_LOW);
	shape.highs.resize(columns);
	shape.highs.fill(EMPTY_HIGH);

	for (int x = 0; x < width; x++) {
		for (int y = 0; y < height; y++) {
			if (!_is_covered(edges, x, y)) {
				continue;
			}
			const int column = shape.is_transposed ? y : x;
			const int row = shape.is_transposed ? x : y;
			shape.highs.write[column] = MAX(shape.highs[column], row);
			shape.lows.write[column] = MIN(shape.lows[column], row);
		}
	}
	return shape;
}

// How high the shape comes to rest when its first column is at in_column.
static int _resting_height(const Vector<int> &in_skyline, const ChartShape &in_shape, int in_column) {
	int height = 0;
	for (int i = 0; i < in_shape.lows.size(); i++) {
		if (in_shape.lows[i] != EMPTY_LOW) {
			height = MAX(height, in_skyline[in_column + i] - in_shape.lows[i]);
		}
	}
	return height;
}

// Drops the shapes one by one into a strip in_width cells wide, each at the lowest place,
// and gives their charts an offset. Returns the height used, in cells.
static int _stack(Vector<EditorAtlasPacker::Chart> &io_charts, const Vector<ChartShape> &in_shapes, int in_width, int in_cell) {
	Vector<int> skyline;
	skyline.resize(in_width);
	skyline.fill(0);
	int used = 0;

	for (const ChartShape &shape : in_shapes) {
		int best_height = 0x7FFFFFFF;
		int best_column = -1;
		for (int column = 0; column <= in_width - shape.highs.size(); column++) {
			const int height = _resting_height(skyline, shape, column);
			if (height < best_height) {
				best_height = height;
				best_column = column;
			}
		}

		for (int i = 0; i < shape.highs.size(); i++) {
			if (shape.highs[i] != EMPTY_HIGH) {
				const int top = best_height + shape.highs[i] + 1;
				skyline.write[best_column + i] = top;
				used = MAX(used, top);
			}
		}

		Vector2 origin = shape.origin;
		if (shape.is_transposed) {
			SWAP(origin.x, origin.y);
		}
		// One cell further in, for the margin.
		EditorAtlasPacker::Chart &chart = io_charts.write[shape.chart_index];
		chart.final_offset = Vector2(best_column * in_cell, best_height * in_cell) + Vector2(in_cell, in_cell) - origin;
		chart.transposed = shape.is_transposed;
	}
	return used;
}

void EditorAtlasPacker::chart_pack(Vector<Chart> &io_charts, int &r_width, int &r_height, int in_atlas_max_size, int in_cell_resolution) {
	const int cell = MIN(64, in_cell_resolution);

	Vector<ChartShape> shapes;
	int widest = 0;
	for (int i = 0; i < io_charts.size(); i++) {
		shapes.push_back(_shape_of(io_charts[i], i, cell));
		widest = MAX(widest, shapes[i].highs.size());
	}
	shapes.sort();

	// Starts as narrow as the widest shape, and doubles while the atlas is over twice as
	// tall as it is wide.
	const int max_width = Math::nearest_power_of_2_templated(in_atlas_max_size) / cell;
	int width = Math::nearest_power_of_2_templated(widest);
	int height = _stack(io_charts, shapes, width, cell);
	while (height > width * 2 && width < max_width) {
		width *= 2;
		height = _stack(io_charts, shapes, width, cell);
	}

	r_width = width * cell;
	r_height = height * cell;
}
