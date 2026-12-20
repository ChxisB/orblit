/**************************************************************************/
/*  contour_mesh.cpp                                                      */

#include "contour_mesh.h"

#include "contour_edges.h"

#include "core/math/geometry_planar.h"
#include "core/math/math_funcs.h"
#include "scene/resources/curve.h"

using Join = ContourEdges::Join;
using Run = ContourEdges::Run;
using Surface = ContourMesh::Surface;

namespace {

// The widest turn an inner corner trims for. A turn of 180 degrees would
// trim without end.
constexpr float MAX_TRIM_TURN_DEGREES = 175.0f;

// An outer corner reaches no further than this many strip heights from the
// bend. A sharper bend gets a cut corner instead of a long spike.
constexpr float MAX_MITER_HEIGHTS = 2.0f;

// Below this the two normals of a bend are too close to parallel to cross.
constexpr float MIN_MITER_CROSS = 0.001f;

// A cross-section of a strip. Top is the outward side.
struct Station {
	Vector2 top;
	Vector2 bottom;
	// The point of the outline the cross-section is cut at.
	Vector2 center;
	float width = 1.0f;
	// The distance along the run.
	float arc = 0.0f;
	float u = 0.0f;
};

// The part of one segment of a run that falls inside a stretch of the run.
struct Span {
	int index = 0;
	Station start;
	Station end;
};

// How much of each end of a run a corner or a cap takes.
struct Trim {
	float start = 0.0f;
	float end = 0.0f;
};

// The outline read once. Segment k joins vertex k to the next vertex.
struct Frame {
	const ContourMesh::Outline *outline = nullptr;
	int vertex_count = 0;
	int segment_count = 0;
	Vector<Vector2> normals;
	Vector<float> lengths;

	Vector2 get_point(int in_vertex) const { return outline->vertices[in_vertex % vertex_count]; }
	float get_width(int in_vertex) const { return outline->widths[in_vertex % vertex_count]; }
};

Frame make_frame(const ContourMesh::Outline &in_outline) {
	Frame frame;
	frame.outline = &in_outline;
	frame.vertex_count = ContourEdges::get_vertex_count(in_outline.vertices, in_outline.closed);
	frame.segment_count = in_outline.closed ? frame.vertex_count : frame.vertex_count - 1;
	const float orientation = ContourEdges::get_orientation(in_outline.vertices, in_outline.closed);
	for (int i = 0; i < frame.segment_count; i++) {
		const Vector2 span = frame.get_point(i + 1) - frame.get_point(i);
		const float length = span.length();
		const Vector2 direction = length > CMP_EPSILON ? span / length : Vector2();
		frame.lengths.push_back(length);
		frame.normals.push_back(Vector2(direction.y, -direction.x) * orientation);
	}
	return frame;
}

// One run and what it needs to be drawn. A segment of the run is named by its
// position in the run.
struct RunPath {
	const Frame *frame = nullptr;
	Run run;
	Ref<ContourEdgeStyle> style;
	Vector<Ref<Texture2D>> bodies;
	// arcs[i] is the distance along the run to the start of segment i.
	Vector<float> arcs;
	// The height of the first body texture. Zero when the run draws nothing.
	float base_height = 0.0f;
	Trim trim;

	RunPath(const Frame &in_frame_arg, const Run &in_run, const Ref<ContourEdgeStyle> &in_style);

	bool is_drawn() const { return base_height > 0.0f; }
	float get_length() const { return arcs[run.count]; }
	int get_segment(int in_index) const { return (run.first + in_index) % frame->segment_count; }
	bool get_flip(int in_index) const { return frame->outline->flips[get_segment(in_index)] != 0; }
	int get_texture_index(int in_index) const {
		return int(Math::posmod(frame->outline->texture_indices[get_segment(in_index)], bodies.size()));
	}
	// A strip splits into pieces where the texture or the flip changes.
	int get_key(int in_index) const { return get_texture_index(in_index) * 2 + (get_flip(in_index) ? 1 : 0); }

	Vector2 get_normal(int in_index, bool in_at_end) const;
	Station get_station(int in_index, float in_fraction) const;
	Station get_station_at(float in_arc) const;
};

RunPath::RunPath(const Frame &in_frame_arg, const Run &in_run, const Ref<ContourEdgeStyle> &in_style) :
		frame(&in_frame_arg), run(in_run), style(in_style) {
	const TypedArray<Texture2D> textures = style->get_body_textures();
	for (int i = 0; i < textures.size(); i++) {
		bodies.push_back(textures[i]);
	}
	if (!bodies.is_empty() && bodies[0].is_valid()) {
		base_height = bodies[0]->get_height();
	}
	arcs.push_back(0.0f);
	for (int i = 0; i < run.count; i++) {
		arcs.push_back(arcs[i] + frame->lengths[get_segment(i)]);
	}
}

// Inside a run the normal at a vertex is the average of the two segments
// that meet there. At an end it is the normal of the one segment.
// shortcut: no miter scale, so a bend of up to the corner angle thins the
// strip a little. Upgrade when art needs a constant thickness through bends.
Vector2 RunPath::get_normal(int in_index, bool in_at_end) const {
	const Vector2 own = frame->normals[get_segment(in_index)];
	const int neighbor = in_index + (in_at_end ? 1 : -1);
	if ((neighbor < 0 || neighbor >= run.count) && !run.loop) {
		return own;
	}
	return (own + frame->normals[get_segment((neighbor + run.count) % run.count)]).normalized();
}

Station RunPath::get_station(int in_index, float in_fraction) const {
	const int segment = get_segment(in_index);
	const Vector2 normal = get_normal(in_index, false).lerp(get_normal(in_index, true), in_fraction).normalized();
	const Vector2 position = frame->get_point(segment).lerp(frame->get_point(segment + 1), in_fraction);

	Station station;
	station.width = Math::lerp(frame->get_width(segment), frame->get_width(segment + 1), in_fraction);
	const float thickness = base_height * station.width;
	station.center = position;
	station.top = position + normal * (thickness * (0.5f + style->get_offset()));
	station.bottom = position - normal * (thickness * (0.5f - style->get_offset()));
	station.arc = arcs[in_index] + in_fraction * frame->lengths[segment];
	return station;
}

Station RunPath::get_station_at(float in_arc) const {
	int index = 0;
	while (index < run.count - 1 && arcs[index + 1] < in_arc) {
		index++;
	}
	const float length = arcs[index + 1] - arcs[index];
	return get_station(index, length > CMP_EPSILON ? CLAMP((in_arc - arcs[index]) / length, 0.0f, 1.0f) : 0.0f);
}

// The width of a run at one of its ends.
float get_end_width(const RunPath &in_path, bool in_at_end) {
	return in_path.get_station(in_at_end ? in_path.run.count - 1 : 0, in_at_end ? 1.0f : 0.0f).width;
}

// How far the outer edge of a strip stands from the path at one end of a run.
float get_outward(const RunPath &in_path, bool in_at_end) {
	return MAX(in_path.base_height * get_end_width(in_path, in_at_end) * (0.5f + in_path.style->get_offset()), 0.0f);
}

// How far a cap or an inner corner cuts into one end of a run. in_neighbor is
// the run on the other side of that end.
// shortcut: a shallow bend between strips of unequal height trims far, as far
// as the run is long. Upgrade when art needs a step instead.
float get_trim_length(const RunPath &in_path, const RunPath &in_neighbor, bool in_at_end) {
	const Run &run = in_path.run;
	const Join join = in_at_end ? run.end : run.start;
	if (join == ContourEdges::JOIN_CAP) {
		const Ref<Texture2D> cap = in_at_end ? in_path.style->get_cap_end() : in_path.style->get_cap_start();
		return cap.is_valid() ? cap->get_width() * get_end_width(in_path, in_at_end) : 0.0f;
	}
	if (join == ContourEdges::JOIN_INNER) {
		// The outer edges of the two strips cross this far from the bend. Each
		// edge is the line at its own height, so strips of unequal height meet
		// at the top. A crossing past the bend trims nothing.
		const float turn = Math::deg_to_rad(MIN(in_at_end ? run.end_turn_degrees : run.start_turn_degrees, MAX_TRIM_TURN_DEGREES));
		const float own = get_outward(in_path, in_at_end);
		const float other = in_neighbor.is_drawn() ? get_outward(in_neighbor, !in_at_end) : own;
		return MAX(other - own * Math::cos(turn), 0.0f) / MAX(Math::sin(turn), CMP_EPSILON);
	}
	return 0.0f;
}

// Both trims scale down together when they do not fit in the run.
Trim get_trim(const RunPath &in_path, const RunPath &in_previous, const RunPath &in_next) {
	Trim trim;
	if (!in_path.is_drawn() || in_path.run.loop) {
		return trim;
	}
	trim.start = get_trim_length(in_path, in_previous, false);
	trim.end = get_trim_length(in_path, in_next, true);
	const float total = trim.start + trim.end;
	if (total > in_path.get_length()) {
		const float scale = in_path.get_length() / total;
		trim.start *= scale;
		trim.end *= scale;
	}
	return trim;
}

Vector<Span> get_spans(const RunPath &in_path, float in_from, float in_to) {
	Vector<Span> spans;
	for (int i = 0; i < in_path.run.count; i++) {
		const float start = in_path.arcs[i];
		const float length = in_path.arcs[i + 1] - start;
		const float from = MAX(start, in_from);
		const float to = MIN(in_path.arcs[i + 1], in_to);
		if (to - from <= CMP_EPSILON) {
			continue;
		}
		Span span;
		span.index = i;
		span.start = in_path.get_station(i, (from - start) / length);
		span.end = in_path.get_station(i, (to - start) / length);
		spans.push_back(span);
	}
	return spans;
}

// The spans must be in a row, as get_spans returns them.
Vector<Station> get_stations(const Vector<Span> &in_spans) {
	Vector<Station> stations;
	stations.push_back(in_spans[0].start);
	for (const Span &span : in_spans) {
		stations.push_back(span.end);
	}
	return stations;
}

// Spreads u over the stations by distance, from 0 to in_tiles.
void set_u(Vector<Station> &out_stations, float in_tiles) {
	const float start = out_stations[0].arc;
	const float length = out_stations[out_stations.size() - 1].arc - start;
	for (int i = 0; i < out_stations.size(); i++) {
		out_stations.write[i].u = in_tiles * (out_stations[i].arc - start) / length;
	}
}

Surface &get_surface(Vector<Surface> &out_surfaces, const Ref<Texture2D> &in_texture, float in_z_offset) {
	for (int i = 0; i < out_surfaces.size(); i++) {
		if (out_surfaces[i].texture == in_texture && Math::is_equal_approx(out_surfaces[i].z_offset, in_z_offset)) {
			return out_surfaces.write[i];
		}
	}
	Surface surface;
	surface.texture = in_texture;
	surface.z_offset = in_z_offset;
	out_surfaces.push_back(surface);
	return out_surfaces.write[out_surfaces.size() - 1];
}

// Two vertices for each station, top then bottom, and two triangles between
// each pair of stations. The top of the texture is the outward side.
void add_strip(Surface &out_surface, const Vector<Station> &in_stations, bool in_flip) {
	const float v_top = in_flip ? 1.0f : 0.0f;
	for (int i = 0; i < in_stations.size(); i++) {
		const int base = out_surface.vertices.size();
		out_surface.vertices.push_back(in_stations[i].top);
		out_surface.vertices.push_back(in_stations[i].bottom);
		out_surface.uvs.push_back(Vector2(in_stations[i].u, v_top));
		out_surface.uvs.push_back(Vector2(in_stations[i].u, 1.0f - v_top));
		if (i > 0) {
			const int quad[6] = { base - 2, base, base + 1, base - 2, base + 1, base - 1 };
			for (const int index : quad) {
				out_surface.indices.push_back(index);
			}
		}
	}
}

// Draws spans that share a texture and a flip as one strip. A strip spans a
// whole number of tiles, so a loop meets itself and a texture change starts
// on a tile edge.
void add_piece(const RunPath &in_path, const Vector<Span> &in_spans, Vector<Surface> &out_surfaces) {
	const Ref<Texture2D> texture = in_path.bodies[in_path.get_texture_index(in_spans[0].index)];
	if (texture.is_null() || texture->get_width() <= 0) {
		return;
	}
	Vector<Station> stations = get_stations(in_spans);
	float width_sum = 0.0f;
	for (const Station &station : stations) {
		width_sum += station.width;
	}
	// A strip of no width is invisible, and its tile would be too small to repeat.
	if (width_sum <= CMP_EPSILON * stations.size()) {
		return;
	}
	const float tile = texture->get_width() * width_sum / stations.size();
	const float length = stations[stations.size() - 1].arc - stations[0].arc;
	set_u(stations, MAX(1.0f, Math::round(length / tile)));
	add_strip(get_surface(out_surfaces, texture, in_path.style->get_z_offset()), stations, in_path.get_flip(in_spans[0].index));
}

void add_body(const RunPath &in_path, float in_from, float in_to, Vector<Surface> &out_surfaces) {
	const Vector<Span> spans = get_spans(in_path, in_from, in_to);
	int first = 0;
	for (int i = 1; i <= spans.size(); i++) {
		if (i == spans.size() || in_path.get_key(spans[i].index) != in_path.get_key(spans[first].index)) {
			add_piece(in_path, spans.slice(first, i), out_surfaces);
			first = i;
		}
	}
}

// A cap shows its whole texture once, from its start to its end.
void add_cap(const RunPath &in_path, float in_from, float in_to, const Ref<Texture2D> &in_texture, Vector<Surface> &out_surfaces) {
	const Vector<Span> spans = get_spans(in_path, in_from, in_to);
	if (spans.is_empty()) {
		return;
	}
	Vector<Station> stations = get_stations(spans);
	set_u(stations, 1.0f);
	add_strip(get_surface(out_surfaces, in_texture, in_path.style->get_z_offset()), stations, in_path.get_flip(spans[0].index));
}

void add_run(const RunPath &in_path, Vector<Surface> &out_surfaces) {
	if (!in_path.is_drawn()) {
		return;
	}
	const float length = in_path.get_length();
	add_body(in_path, in_path.trim.start, length - in_path.trim.end, out_surfaces);
	if (in_path.run.start == ContourEdges::JOIN_CAP && in_path.trim.start > 0.0f) {
		add_cap(in_path, 0.0f, in_path.trim.start, in_path.style->get_cap_start(), out_surfaces);
	}
	if (in_path.run.end == ContourEdges::JOIN_CAP && in_path.trim.end > 0.0f) {
		add_cap(in_path, length - in_path.trim.end, length, in_path.style->get_cap_end(), out_surfaces);
	}
}

// At an inner corner the two strips meet at the top, so one triangle of the
// quad between their cross-sections has no area.
// shortcut: the texture runs from the first cross-section to the second, so a
// wide inner corner texture stretches. Upgrade when art needs it.
void add_inner_corner(Surface &out_surface, Station in_last, Station in_first, bool in_flip) {
	in_last.u = 0.0f;
	in_first.u = 1.0f;
	Vector<Station> stations;
	stations.push_back(in_last);
	stations.push_back(in_first);
	add_strip(out_surface, stations, in_flip);
}

// Where the outer edges of two strips cross, as an offset from the bend. Each
// edge is the line at its height from the bend along its own normal.
Vector2 get_miter(const Vector2 &in_normal_a, float in_height_a, const Vector2 &in_normal_b, float in_height_b) {
	const float cross = in_normal_a.cross(in_normal_b);
	Vector2 miter = in_normal_a * in_height_a;
	if (Math::abs(cross) > MIN_MITER_CROSS) {
		miter = Vector2(in_height_a * in_normal_b.y - in_height_b * in_normal_a.y, in_normal_a.x * in_height_b - in_normal_b.x * in_height_a) / cross;
	}
	return miter.limit_length(MAX_MITER_HEIGHTS * MAX(Math::abs(in_height_a), Math::abs(in_height_b)));
}

// The square a bend leaves open on its outside. It runs from the end of the
// first strip to where the outer edges cross, to the start of the second strip,
// and back to the bend. The texture is a tile with its outer corner at the top
// right, as seen when the path turns away from the outward side.
// shortcut: a sharp bend clamps the miter, so the outer edges stop meeting
// there. Upgrade when art needs a bevel.
void add_outer_corner(Surface &out_surface, const Station &in_last, const Station &in_first, bool in_flip) {
	const Vector2 normal_a = (in_last.top - in_last.bottom).normalized();
	const Vector2 normal_b = (in_first.top - in_first.bottom).normalized();
	const Vector2 bend = in_last.center;
	const Vector2 miter = bend + get_miter(normal_a, (in_last.top - bend).dot(normal_a), normal_b, (in_first.top - bend).dot(normal_b));
	const float v_top = in_flip ? 1.0f : 0.0f;
	const int base = out_surface.vertices.size();
	const Vector2 corners[4] = { in_last.top, miter, in_first.top, bend };
	const Vector2 uvs[4] = { Vector2(0.0f, v_top), Vector2(1.0f, v_top), Vector2(1.0f, 1.0f - v_top), Vector2(0.0f, 1.0f - v_top) };
	for (int i = 0; i < 4; i++) {
		out_surface.vertices.push_back(corners[i]);
		out_surface.uvs.push_back(uvs[i]);
	}
	const int quad[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
	for (const int index : quad) {
		out_surface.indices.push_back(index);
	}
}

// Fills the gap between the cross-section a run ends on and the one the next
// run starts on.
void add_corner(const RunPath &in_from, const RunPath &in_to, Vector<Surface> &out_surfaces) {
	const bool inner = in_from.run.end == ContourEdges::JOIN_INNER;
	Ref<Texture2D> texture = inner ? in_from.style->get_inner_corner() : in_from.style->get_outer_corner();
	if (texture.is_null()) {
		texture = in_from.bodies[0];
	}
	const Station last = in_from.get_station_at(in_from.get_length() - in_from.trim.end);
	const Station first = in_to.get_station_at(in_to.trim.start);
	Surface &surface = get_surface(out_surfaces, texture, in_from.style->get_z_offset());
	const bool flip = in_from.get_flip(in_from.run.count - 1);
	if (inner) {
		add_inner_corner(surface, last, first, flip);
	} else {
		add_outer_corner(surface, last, first, flip);
	}
}

void add_corners(const Vector<RunPath> &in_paths, Vector<Surface> &out_surfaces) {
	for (int i = 0; i < in_paths.size(); i++) {
		const RunPath &path = in_paths[i];
		const RunPath &next = in_paths[(i + 1) % in_paths.size()];
		if (path.is_drawn() && next.is_drawn() && !path.run.loop && path.run.end != ContourEdges::JOIN_CAP) {
			add_corner(path, next, out_surfaces);
		}
	}
}

// The inside of a closed outline as triangles. The texture maps by position,
// so it tiles at its own size.
void add_fill(const ContourMesh::Outline &in_outline, const Ref<Texture2D> &in_texture, Vector<Surface> &out_surfaces) {
	const int count = ContourEdges::get_vertex_count(in_outline.vertices, in_outline.closed);
	if (!in_outline.closed || count < 3 || in_texture.is_null() || in_texture->get_width() <= 0 || in_texture->get_height() <= 0) {
		return;
	}
	Surface surface;
	surface.vertices = in_outline.vertices.slice(0, count);
	surface.indices = Geometry2D::triangulate_polygon(surface.vertices);
	if (surface.indices.is_empty()) {
		return;
	}
	const Vector2 size = in_texture->get_size();
	for (const Vector2 &vertex : surface.vertices) {
		surface.uvs.push_back(vertex / size);
	}
	surface.texture = in_texture;
	out_surfaces.push_back(surface);
}

// Stable, so surfaces of one depth keep the order they were first used in. A
// shape has a handful of surfaces.
void sort_by_depth(Vector<Surface> &out_surfaces) {
	for (int i = 1; i < out_surfaces.size(); i++) {
		for (int j = i; j > 0 && out_surfaces[j - 1].z_offset > out_surfaces[j].z_offset; j--) {
			SWAP(out_surfaces.write[j - 1], out_surfaces.write[j]);
		}
	}
}

// Builds the outline one segment at a time with one reused curve.
struct OutlineBuilder {
	const ContourPoints &points;
	int max_stages;
	float tolerance;
	Ref<Curve2D> curve;
	ContourMesh::Outline outline;

	OutlineBuilder(const ContourPoints &in_points_arg, int in_max_stages, float in_tolerance) :
			points(in_points_arg), max_stages(in_max_stages), tolerance(in_tolerance) {
		curve.instantiate();
	}

	void add_vertex(const Vector2 &in_position, float in_width_arg, int in_point) {
		outline.vertices.push_back(in_position);
		outline.widths.push_back(in_width_arg);
		outline.texture_indices.push_back(points.get_texture_index(in_point));
		outline.flips.push_back(points.is_flipped(in_point) ? 1 : 0);
	}

	// Leaves out the last vertex, because the next segment starts on it.
	void add_segment(int in_from, int in_to) {
		curve->clear_points();
		curve->add_point(points.get_position(in_from), points.get_in_handle(in_from), points.get_out_handle(in_from));
		curve->add_point(points.get_position(in_to), points.get_in_handle(in_to), points.get_out_handle(in_to));
		const PackedVector2Array pieces = curve->tessellate(max_stages, tolerance);
		float length = 0.0f;
		for (int i = 1; i < pieces.size(); i++) {
			length += pieces[i].distance_to(pieces[i - 1]);
		}
		float travelled = 0.0f;
		for (int i = 0; i < pieces.size() - 1; i++) {
			travelled += i > 0 ? pieces[i].distance_to(pieces[i - 1]) : 0.0f;
			const float blend = length > CMP_EPSILON ? travelled / length : 0.0f;
			add_vertex(pieces[i], Math::lerp(points.get_width(in_from), points.get_width(in_to), blend), in_from);
		}
	}
};

} // namespace

ContourMesh::Outline ContourMesh::make_outline(const ContourPoints &in_points_arg, int in_max_stages, float in_tolerance) {
	const int count = in_points_arg.get_point_count();
	if (count < 2) {
		return Outline();
	}
	OutlineBuilder builder(in_points_arg, in_max_stages, in_tolerance);
	builder.outline.closed = in_points_arg.is_closed();
	const int segments = builder.outline.closed ? count : count - 1;
	for (int i = 0; i < segments; i++) {
		builder.add_segment(i, (i + 1) % count);
	}
	const int last = builder.outline.closed ? 0 : count - 1;
	builder.add_vertex(in_points_arg.get_position(last), in_points_arg.get_width(last), last);
	return builder.outline;
}

Vector<Surface> ContourMesh::build(const Outline &in_outline, const ContourStyle &in_style) {
	Vector<Surface> surfaces;
	const int count = in_outline.vertices.size();
	RETURN_VALUE_IF_MSG(in_outline.widths.size() != count || in_outline.texture_indices.size() != count || in_outline.flips.size() != count, surfaces, "The outline needs a width, a texture index and a flip for each vertex.");

	const Vector<Ref<ContourEdgeStyle>> edges = in_style.get_active_edges();
	ContourEdges::Options options;
	options.corner_degrees = in_style.get_corner_degrees();
	options.closed = in_outline.closed;
	for (const Ref<ContourEdgeStyle> &edge : edges) {
		options.ranges.push_back({ edge->get_from_degrees(), edge->get_to_degrees() });
	}

	add_fill(in_outline, in_style.get_fill_texture(), surfaces);
	const Frame frame = make_frame(in_outline);
	Vector<RunPath> paths;
	for (const Run &run : ContourEdges::find_runs(in_outline.vertices, options)) {
		paths.push_back(RunPath(frame, run, edges[run.range]));
	}
	for (int i = 0; i < paths.size(); i++) {
		paths.write[i].trim = get_trim(paths[i], paths[(i + paths.size() - 1) % paths.size()], paths[(i + 1) % paths.size()]);
	}
	for (const RunPath &path : paths) {
		add_run(path, surfaces);
	}
	add_corners(paths, surfaces);
	sort_by_depth(surfaces);
	return surfaces;
}
