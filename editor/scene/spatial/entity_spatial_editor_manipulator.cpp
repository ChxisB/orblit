/**************************************************************************/
/*  entity_spatial_editor_manipulator.cpp                                 */

#include "editor/editor_data.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_gizmo_shapes.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/surface_tool.h"

using namespace Entity3DEditorConstants;

namespace {

// The length of the line that shows an axis a transform is locked to. It is meant to look endless.
constexpr real_t LOCKED_AXIS_LINE_LENGTH = 1048576;

// The index of the view rotation ring. The rings before it turn around the X, Y and Z axis.
constexpr int VIEW_RING_INDEX = 3;

const char *const RING_SHADER_HEAD = R"(
shader_type spatial;
// The rings show through the scene, and the light does not touch them.
render_mode unshaded, depth_test_disabled, fog_disabled;

uniform vec4 albedo;
)";

const char *const RING_SHADER_BASIS_FUNCTION = R"(
// Strips scale and shear from a basis with Gram-Schmidt steps.
mat3 orthonormal_basis(mat3 m) {
	vec3 axis_x = normalize(m[0]);
	vec3 axis_y = normalize(m[1] - axis_x * dot(axis_x, m[1]));
	vec3 axis_z = m[2] - axis_x * dot(axis_x, m[2]);
	axis_z = normalize(axis_z - axis_y * (dot(axis_y, m[2])));
	return mat3(axis_x, axis_y, axis_z);
}
)";

// The ring of an axis grows thicker on the half that turns away from the camera.
const char *const AXIS_RING_SHADER_BODY = R"(
void vertex() {
	mat3 view_rotation = orthonormal_basis(mat3(MODELVIEW_MATRIX));
	float facing = dot(vec3(0.0, 0.0, -1.0), view_rotation * VERTEX);
	if (facing <= 0.005) {
		VERTEX += NORMAL * 0.02;
	}
}

)";

// The view ring is turned so that it always faces the camera, whatever the node is doing.
const char *const VIEW_RING_SHADER_BODY = R"(
void vertex() {
	mat3 to_local = inverse(orthonormal_basis(mat3(MODELVIEW_MATRIX)));
	vec3 toward_camera = to_local * vec3(0.0, 0.0, 1.0);
	vec3 camera_up = to_local * vec3(0.0, 1.0, 0.0);
	mat3 face_camera = mat3(cross(toward_camera, camera_up), camera_up, toward_camera);
	VERTEX = face_camera * (VERTEX + NORMAL * 0.008);
}
)";

const char *const RING_SHADER_FRAGMENT = R"(
void fragment() {
	ALPHA = albedo.a;
	ALBEDO = albedo.rgb;
}
)";

Ref<StandardMaterial3D> make_handle_material(const Color &in_color, bool in_two_sided) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	material->set_on_top_of_alpha();
	material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	if (in_two_sided) {
		material->set_cull_mode(StandardMaterial3D::CULL_DISABLED);
	}
	material->set_albedo(in_color);
	return material;
}

Ref<StandardMaterial3D> make_highlight_material(const Ref<StandardMaterial3D> &in_material, const Color &in_highlight) {
	Ref<StandardMaterial3D> highlighted = in_material->duplicate();
	highlighted->set_albedo(in_highlight);
	return highlighted;
}

void fill_indexed_surface(const Ref<SurfaceTool> &in_tool, const EntityGizmoShapes::IndexedMesh &in_mesh) {
	for (int i = 0; i < in_mesh.vertices.size(); i++) {
		in_tool->set_normal(in_mesh.normals[i]);
		in_tool->add_vertex(in_mesh.vertices[i]);
	}
	for (int i = 0; i < in_mesh.indices.size(); i++) {
		in_tool->add_index(in_mesh.indices[i]);
	}
}

Ref<ArrayMesh> make_triangle_mesh(const Vector<Vector3> &in_points, const Ref<Material> &in_material) {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	for (int i = 0; i < in_points.size(); i++) {
		tool->add_vertex(in_points[i]);
	}
	tool->set_material(in_material);
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	tool->commit(mesh);
	return mesh;
}

Ref<ArrayMesh> make_locked_axis_mesh(int in_axis, const Ref<Material> &in_material) {
	Vector3 direction;
	direction[in_axis] = 1;

	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_LINE_STRIP);
	tool->add_vertex(direction * -LOCKED_AXIS_LINE_LENGTH);
	tool->add_vertex(Vector3());
	tool->add_vertex(direction * LOCKED_AXIS_LINE_LENGTH);
	tool->set_material(in_material);
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	tool->commit(mesh);
	return mesh;
}

template <typename T>
void show_handle_material(const Ref<ArrayMesh> &in_mesh, bool in_lit, const Ref<T> &in_lit_material, const Ref<T> &in_normal_material) {
	in_mesh->surface_set_material(0, in_lit ? in_lit_material : in_normal_material);
}

void set_albedo_alpha(const Ref<StandardMaterial3D> &in_material, float in_alpha) {
	Color color = in_material->get_albedo();
	color.a = in_alpha;
	in_material->set_albedo(color);
}

// What the gizmo is centered on and turned to. The basis only comes from the last entry that was counted.
struct GizmoPivot {
	Vector3 center;
	Basis basis;
	int count = 0;
	bool use_local_basis = false;

	void add(const Transform3D &in_transform, int in_last_index) {
		center += in_transform.origin;
		if (count == in_last_index && use_local_basis) {
			basis = in_transform.basis;
		}
		count++;
	}
};

void add_subgizmos_to_pivot(const Entity3DEditorSelectedItem *in_item, GizmoPivot &r_pivot) {
	const int last_index = static_cast<int>(in_item->subgizmos.size()) - 1;
	for (const KeyValue<int, Transform3D> &entry : in_item->subgizmos) {
		const Transform3D world = in_item->sp->get_global_transform() * in_item->gizmo->get_subgizmo_transform(entry.key);
		if (world.is_finite()) {
			r_pivot.add(world, last_index);
		}
	}
}

void add_selected_nodes_to_pivot(EditorSelection *in_selection, GizmoPivot &r_pivot) {
	const List<Entity *> &selection = in_selection->get_top_selected_node_list();
	const int last_index = selection.size() - 1;
	for (Entity *entity : selection) {
		Entity3D *node = Object::cast_to<Entity3D>(entity);
		if (!node || node->has_meta("_edit_lock_")) {
			continue;
		}
		Entity3DEditorSelectedItem *item = in_selection->get_node_editor_data<Entity3DEditorSelectedItem>(node);
		if (!item) {
			continue;
		}
		const Transform3D world = item->sp->get_global_transform();
		if (world.is_finite()) {
			r_pivot.add(world, last_index);
		}
	}
}

} // namespace

Color Entity3DEditor::_get_axis_theme_color(int in_axis) const {
	switch (in_axis) {
		case 0:
			return get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor));
		case 1:
			return get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor));
		case 2:
			return get_theme_color(CACHED_NAME("axis_z_color"), EditorStringName(Editor));
		case VIEW_RING_INDEX:
			return get_theme_color(CACHED_NAME("axis_view_plane_color"), EditorStringName(Editor));
		default:
			return Color();
	}
}

void Entity3DEditor::_init_manipulator_gizmos() {
	for (int axis = 0; axis < 4; axis++) {
		Color color = _get_axis_theme_color(axis);
		color.a = color.a * (float)GET_EDITOR_SETTING("editors/spatial/manipulator_gizmo_opacity");
		const Color highlight = Color::from_hsv(color.get_h(), color.get_s() * 0.25, 1.0, 1);

		if (axis < VIEW_RING_INDEX) {
			_build_axis_handles(axis, color, highlight);
		}
		_build_rotation_ring(axis, color, highlight);
	}
}

void Entity3DEditor::_build_axis_handles(int in_axis, const Color &in_color, const Color &in_highlight) {
	const Ref<StandardMaterial3D> material = make_handle_material(in_color, false);
	const Ref<StandardMaterial3D> material_hl = make_highlight_material(material, in_highlight);
	gizmo_color[in_axis] = material;
	gizmo_color_hl[in_axis] = material_hl;

	move_gizmo[in_axis] = make_triangle_mesh(EntityGizmoShapes::move_arrow(), material);
	scale_gizmo[in_axis] = make_triangle_mesh(EntityGizmoShapes::scale_arrow(), material);
	axis_gizmo[in_axis] = make_locked_axis_mesh(in_axis, material_hl);

	// The squares are seen from both sides. The scale square is made last, so its materials are the ones
	// that the highlight code and the opacity setting reach.
	Ref<ArrayMesh> *const plane_meshes[2] = { &move_plane_gizmo[in_axis], &scale_plane_gizmo[in_axis] };
	for (Ref<ArrayMesh> *plane_mesh : plane_meshes) {
		const Ref<StandardMaterial3D> plane_material = make_handle_material(in_color, true);
		*plane_mesh = make_triangle_mesh(EntityGizmoShapes::plane_handle(), plane_material);
		plane_gizmo_color[in_axis] = plane_material;
		plane_gizmo_color_hl[in_axis] = make_highlight_material(plane_material, in_highlight);
	}
}

void Entity3DEditor::_build_rotation_ring(int in_axis, const Color &in_color, const Color &in_highlight) {
	Ref<Shader> shader = heap_new(Shader);
	const String body = in_axis == VIEW_RING_INDEX ? VIEW_RING_SHADER_BODY : AXIS_RING_SHADER_BODY;
	shader->set_code(String(RING_SHADER_HEAD) + RING_SHADER_BASIS_FUNCTION + body + RING_SHADER_FRAGMENT);

	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_render_priority(Material::RENDER_PRIORITY_MAX);
	material->set_shader(shader);
	material->set_shader_parameter("albedo", in_color);
	rotate_gizmo_color[in_axis] = material;

	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	fill_indexed_surface(tool, EntityGizmoShapes::rotation_ring());
	rotate_gizmo[in_axis].instantiate();
	rotate_gizmo[in_axis]->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, tool->commit_to_arrays());
	rotate_gizmo[in_axis]->surface_set_material(0, material);

	Ref<ShaderMaterial> material_hl = material->duplicate();
	material_hl->set_shader_parameter("albedo", in_highlight);
	rotate_gizmo_color_hl[in_axis] = material_hl;
}

void Entity3DEditor::_init_trackball_gizmo() {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	fill_indexed_surface(tool, EntityGizmoShapes::trackball_sphere());

	// Invisible until hovered, so the sphere only catches the mouse. It never hides what is behind it.
	trackball_sphere_material.instantiate();
	trackball_sphere_material->set_albedo(Color(1.0, 1.0, 1.0, 0.0));
	trackball_sphere_material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	trackball_sphere_material->set_cull_mode(StandardMaterial3D::CULL_DISABLED);
	trackball_sphere_material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	trackball_sphere_material->set_flag(StandardMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
	trackball_sphere_material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	trackball_sphere_material_hl = make_highlight_material(trackball_sphere_material, Color(1.0, 1.0, 1.0, TRACKBALL_HIGHLIGHT_ALPHA));

	trackball_sphere_gizmo.instantiate();
	tool->set_material(trackball_sphere_material);
	tool->commit(trackball_sphere_gizmo);
}

void Entity3DEditor::select_gizmo_highlight_axis(int in_axis) {
	// Each handle family has its own block of numbers, three axes wide. The rotation rings come between them.
	const int move_base = 0;
	const int rotate_base = 3;
	const int move_plane_base = 6;
	const int scale_base = 9;
	const int scale_plane_base = 12;

	for (int i = 0; i < 3; i++) {
		show_handle_material(move_gizmo[i], in_axis == move_base + i, gizmo_color_hl[i], gizmo_color[i]);
		show_handle_material(move_plane_gizmo[i], in_axis == move_plane_base + i, plane_gizmo_color_hl[i], plane_gizmo_color[i]);
		show_handle_material(scale_gizmo[i], in_axis == scale_base + i, gizmo_color_hl[i], gizmo_color[i]);
		show_handle_material(scale_plane_gizmo[i], in_axis == scale_plane_base + i, plane_gizmo_color_hl[i], plane_gizmo_color[i]);
		show_handle_material(rotate_gizmo[i], in_axis == rotate_base + i, rotate_gizmo_color_hl[i], rotate_gizmo_color[i]);
	}
	show_handle_material(rotate_gizmo[VIEW_RING_INDEX], in_axis == GIZMO_HIGHLIGHT_AXIS_VIEW_ROTATION, rotate_gizmo_color_hl[VIEW_RING_INDEX], rotate_gizmo_color[VIEW_RING_INDEX]);
	show_handle_material(trackball_sphere_gizmo, in_axis == GIZMO_HIGHLIGHT_AXIS_TRACKBALL, trackball_sphere_material_hl, trackball_sphere_material);
}

void Entity3DEditor::update_gizmo_opacity() {
	if (!origin_instance.is_valid()) {
		return;
	}

	const float opacity = GET_EDITOR_SETTING("editors/spatial/manipulator_gizmo_opacity");
	for (int i = 0; i < 3; i++) {
		set_albedo_alpha(gizmo_color[i], opacity);
		set_albedo_alpha(gizmo_color_hl[i], 1.0);
		set_albedo_alpha(plane_gizmo_color[i], opacity);
		set_albedo_alpha(plane_gizmo_color_hl[i], 1.0);
	}
}

void Entity3DEditor::update_transform_gizmo() {
	GizmoPivot pivot;
	pivot.use_local_basis = are_local_coords_enabled();

	Entity3DEditorSelectedItem *item = selected ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(selected) : nullptr;
	if (item && item->gizmo.is_valid()) {
		add_subgizmos_to_pivot(item, pivot);
	} else {
		add_selected_nodes_to_pivot(editor_selection, pivot);
	}

	gizmo.visible = pivot.count > 0;
	gizmo.transform.origin = pivot.count > 0 ? pivot.center / pivot.count : Vector3();
	gizmo.transform.basis = pivot.basis;

	for (uint32_t i = 0; i < VIEWPORTS_COUNT; i++) {
		viewports[i]->update_transform_gizmo_view();
	}
}
