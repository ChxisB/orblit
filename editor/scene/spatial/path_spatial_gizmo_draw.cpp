/**************************************************************************/
/*  path_spatial_gizmo_draw.cpp                                           */

#include "editor/scene/spatial/path_spatial_editor_plugin.h"
#include "editor/scene/spatial/path_spatial_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/curve.h"
#include "scene/ui/button.h"

// The end points have their own colors, to show which way the path runs.
static void path_spatial_tint_end_materials(const Ref<StandardMaterial3D> &p_first, const Ref<StandardMaterial3D> &p_last, const Ref<StandardMaterial3D> &p_closed) {
	p_first->set_albedo(Color(0.2, 1.0, 0.0));
	p_last->set_albedo(Color(1.0, 0.2, 0.0));
	p_closed->set_albedo(Color(1.0, 0.8, 0.0));
}

// A path with its own debug color needs its own material.
static Ref<StandardMaterial3D> path_spatial_colored_material(const Color &p_color) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_albedo(p_color);
	material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	material->set_flag(StandardMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
	material->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	return material;
}

void Path3DGizmo::redraw() {
	clear();
	path_spatial_tint_end_materials(gizmo_plugin->get_material("first_pt_handle"), gizmo_plugin->get_material("last_pt_handle"), gizmo_plugin->get_material("closed_pt_handle"));

	const Ref<Curve3D> curve = path->get_curve();
	if (curve.is_null()) {
		return;
	}

	debug_material = gizmo_plugin->get_material("path_material", this);
	const Color color = path->get_debug_custom_color();
	if (color != Color(0.0, 0.0, 0.0)) {
		debug_material = path_spatial_colored_material(color);
	}
	// A transparent color hides the curve.
	if (curve->get_baked_length() > CMP_EPSILON && color.a > 0.0) {
		_draw_curve(curve, debug_material);
	}
	if (Path3DEditorPlugin::singleton->get_edited_path() == path) {
		_draw_edit_handles(curve);
		// The handles stop the editor from drawing the plugin's points itself.
		gizmo_plugin->redraw(this);
	}
}

void Path3DGizmo::_draw_curve(const Ref<Curve3D> &p_curve, const Ref<Material> &p_material) {
	// The baked points are spaced by the bake interval, so a finer step adds
	// no detail. The floor keeps a script value of zero from dividing the length.
	const real_t length = p_curve->get_baked_length();
	const int count = int(length / MAX(p_curve->get_bake_interval(), 0.01)) + 2;
	const real_t step = length / (count - 1);

	Vector<Transform3D> frames;
	frames.resize(count);
	Vector<Vector3> ribbon;
	ribbon.resize(count);
	Transform3D *frame = frames.ptrw();
	Vector3 *point = ribbon.ptrw();
	for (int i = 0; i < count; i++) {
		frame[i] = p_curve->sample_baked_with_rotation(i * step, true, true);
		point[i] = frame[i].origin;
	}

	// Picking tests the ribbon one segment at a time.
	Vector<Vector3> segments;
	segments.resize((count - 1) * 2);
	Vector3 *end = segments.ptrw();
	for (int i = 0; i < count - 1; i++) {
		*end++ = ribbon[i];
		*end++ = ribbon[i + 1];
	}

	add_collision_segments(segments);
	add_lines(path_spatial_rules::direction_marks(frames), p_material);
	add_vertices(ribbon, p_material, Mesh::PRIMITIVE_LINE_STRIP);
}

// Draws the control or tilt handles of the current tool, and the point handles
// outside the point tool, which moves points as subgizmos.
void Path3DGizmo::_draw_edit_handles(const Ref<Curve3D> &p_curve) {
	const Path3DEditorPlugin *plugin = Path3DEditorPlugin::singleton;
	_secondary_handles_info.resize(p_curve->get_point_count() * 3);

	HandleList drawn_handles;
	if (plugin->_is_mode(Path3DEditorPlugin::MODE_EDIT_CURVE)) {
		_draw_control_handles(p_curve, drawn_handles);
	}
	if (plugin->_is_mode(Path3DEditorPlugin::MODE_EDIT_TILT)) {
		_draw_tilt_handles(p_curve, drawn_handles);
	}
	if (!plugin->_is_mode(Path3DEditorPlugin::MODE_EDIT)) {
		_add_point_handles(p_curve);
	}
	if (!drawn_handles.points.is_empty()) {
		add_handles(drawn_handles.points, gizmo_plugin->get_material("sec_handles"), drawn_handles.ids, false, true);
	}
}

void Path3DGizmo::_list_handle(const HandleInfo &p_info, const Vector3 &p_at, HandleList &r_handles) {
	const int id = p_info.point_idx * 3 + p_info.type;
	_secondary_handles_info.write[id] = p_info;
	r_handles.ids.append(id);
	r_handles.points.append(p_at);
}

void Path3DGizmo::_draw_control_handles(const Ref<Curve3D> &p_curve, HandleList &r_handles) {
	const int count = p_curve->get_point_count();
	const bool closed = p_curve->is_closed();
	PackedVector3Array lines;
	const auto add = [&](const HandleInfo &p_info, const Vector3 &p_offset) {
		const Vector3 position = p_curve->get_point_position(p_info.point_idx);
		_list_handle(p_info, position + p_offset, r_handles);
		lines.append(position);
		lines.append(position + p_offset);
	};

	for (int i = 0; i < count; i++) {
		// An open path has no segment before its first point or after its last.
		if (closed || i > 0) {
			add({ i, HANDLE_TYPE_IN }, p_curve->get_point_in(i));
		}
		if (closed || i < count - 1) {
			add({ i, HANDLE_TYPE_OUT }, p_curve->get_point_out(i));
		}
	}
	if (lines.size() > 1) {
		add_lines(lines, gizmo_plugin->get_material("path_thin_material", this));
	}
}

void Path3DGizmo::_draw_tilt_handles(const Ref<Curve3D> &p_curve, HandleList &r_handles) {
	const float disk_size = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_settings/path3d_tilt_disk_size");
	PackedVector3Array lines;
	for (int i = 0; i < p_curve->get_point_count(); i++) {
		const Vector3 position = p_curve->get_point_position(i);
		const Vector3 knob = position + p_curve->get_point_baked_posture(i, true).get_column(1) * disk_size;
		_list_handle({ i, HANDLE_TYPE_TILT }, knob, r_handles);
		lines.append(position);
		lines.append(knob);
		// The disk does not turn with the tilt, so the handle shows the angle.
		add_vertices(path_spatial_rules::tilt_disk(position, p_curve->get_point_baked_posture(i, false), disk_size), debug_material, Mesh::PRIMITIVE_LINE_STRIP);
	}
	if (lines.size() > 1) {
		add_lines(lines, gizmo_plugin->get_material("path_tilt_material", this));
	}
}

// The handle id of a point is its index.
void Path3DGizmo::_add_point_handles(const Ref<Curve3D> &p_curve) {
	const int count = p_curve->get_point_count();
	if (count == 0) {
		return;
	}
	const bool closed = p_curve->is_closed();
	const Ref<Material> plain = gizmo_plugin->get_material("handles");
	if (count > 1) {
		add_handles({ p_curve->get_point_position(count - 1) }, closed ? plain : Ref<Material>(gizmo_plugin->get_material("last_pt_handle")), { count - 1 });
	}
	add_handles({ p_curve->get_point_position(0) }, gizmo_plugin->get_material(closed ? "closed_pt_handle" : "first_pt_handle"), { 0 });
	if (count <= 2) {
		return;
	}
	PackedVector3Array middle;
	Vector<int> ids;
	for (int i = 1; i < count - 1; i++) {
		middle.append(p_curve->get_point_position(i));
		ids.append(i);
	}
	add_handles(middle, plain, ids);
}

void Path3DGizmoPlugin::redraw(EditorEntity3DGizmo *p_gizmo) {
	const Path3D *path = Object::cast_to<Path3D>(p_gizmo->get_entity_3d());
	RETURN_IF_NULL(path);
	const Ref<Curve3D> curve = path->get_curve();

	const Ref<StandardMaterial3D> plain = get_material("handles", p_gizmo);
	const Ref<StandardMaterial3D> first = get_material("first_pt_handle", p_gizmo);
	const Ref<StandardMaterial3D> last = get_material("last_pt_handle", p_gizmo);
	const Ref<StandardMaterial3D> closed = get_material("closed_pt_handle", p_gizmo);
	const Ref<StandardMaterial3D> picked = get_material("selected_pt_handle", p_gizmo);
	path_spatial_tint_end_materials(first, last, closed);
	picked->set_albedo(Color(0.2, 0.5, 1.0));

	// One batch of points for each color.
	enum Kind {
		KIND_FIRST,
		KIND_LAST,
		KIND_PLAIN,
		KIND_PICKED,
		KIND_MAX,
	};
	PackedVector3Array points[KIND_MAX];
	const PackedInt32Array selection = p_gizmo->get_subgizmo_selection();
	const int end = curve->get_point_count() - 1;
	for (int i = 0; i <= end; i++) {
		Kind kind = i == 0 ? KIND_FIRST : (i == end ? KIND_LAST : KIND_PLAIN);
		if (selection.has(i)) {
			kind = KIND_PICKED;
		}
		points[kind].push_back(curve->get_point_position(i));
	}

	const bool loops = curve->is_closed();
	const Ref<StandardMaterial3D> kind_materials[KIND_MAX] = { loops ? closed : first, loops ? plain : last, plain, picked };
	for (int kind = 0; kind < KIND_MAX; kind++) {
		if (!points[kind].is_empty()) {
			p_gizmo->add_vertices(points[kind], kind_materials[kind], Mesh::PRIMITIVE_POINTS);
		}
	}
}
