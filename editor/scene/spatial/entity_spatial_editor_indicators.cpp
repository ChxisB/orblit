/**************************************************************************/
/*  entity_spatial_editor_indicators.cpp                                  */

#include "core/math/aabb.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_grid_math.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/surface_tool.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Selection boxes are lines, so they are seen through walls at a lower opacity.
constexpr float SELECTION_XRAY_ALPHA = 0.15;

// The lengths of the origin axis lines: each one is a pair of distances along the axis.
constexpr real_t ORIGIN_LINE_DISTANCES[5] = { -1000000.0, -1000.0, 0.0, 1000.0, 1000000.0 };

const char *const ORIGIN_SHADER_CODE = R"(
// Draws an axis line as a quad that is three pixels wide. The ends are stored in the instance transform.

shader_type spatial;
render_mode blend_mix, cull_disabled, unshaded, fog_disabled;

vec2 clip_to_pixels(vec4 clip, vec2 viewport) {
	return viewport * (0.5 * clip.xy / clip.w + 0.5);
}

vec3 srgb_to_linear(vec3 srgb) {
	vec3 curved = pow((srgb + vec3(0.055)) * (1.0 / (1.0 + 0.055)), vec3(2.4));
	return mix(curved, srgb * (1.0 / 12.92), lessThan(srgb, vec3(0.04045)));
}

void vertex() {
	// The first end is the instance position. The second one is kept in the diagonal of the basis.
	vec3 start_world = MODEL_MATRIX[3].xyz;
	vec3 end_world = vec3(MODEL_MATRIX[0].x, MODEL_MATRIX[1].y, MODEL_MATRIX[2].z);

	vec4 start_clip = PROJECTION_MATRIX * (VIEW_MATRIX * vec4(start_world, 1.0));
	vec4 end_clip = PROJECTION_MATRIX * (VIEW_MATRIX * vec4(end_world, 1.0));
	vec2 start_pixels = clip_to_pixels(start_clip, VIEWPORT_SIZE);
	vec2 end_pixels = clip_to_pixels(end_clip, VIEWPORT_SIZE);

	vec2 along = normalize(end_pixels - start_pixels);
	vec2 across = vec2(-along.y, along.x);
	vec2 corner_offset = 3.0 * (VERTEX.x * along + VERTEX.y * across);

	vec2 final_pixels = mix(start_pixels + corner_offset, end_pixels + corner_offset, VERTEX.z);
	vec4 final_clip = mix(start_clip, end_clip, VERTEX.z);

	POSITION = vec4(final_clip.w * ((2.0 * final_pixels) / VIEWPORT_SIZE - 1.0), final_clip.z, final_clip.w);
	UV = VERTEX.yz * final_clip.w;

	if (!OUTPUT_IS_SRGB) {
		COLOR.rgb = srgb_to_linear(COLOR.rgb);
	}
}

void fragment() {
	// UV.x runs from -1 to 1, so half of it is the distance to the middle of the line.
	float to_middle = abs(UV.x * 0.5);
	float pixel_width = fwidth(UV.x * 0.5);
	float coverage = smoothstep(pixel_width * 1.0, pixel_width * 0.25, to_middle);

	ALBEDO = COLOR.rgb;
	ALPHA *= COLOR.a * coverage;
}
)";

const char *const GRID_SHADER_CODE = R"(
// Draws the grid lines. They fade out when seen at a slant and when far from the camera on their plane.

shader_type spatial;
render_mode unshaded, fog_disabled;

uniform float grid_size;
uniform bool orthogonal;

vec3 srgb_to_linear(vec3 srgb) {
	vec3 curved = pow((srgb + vec3(0.055)) * (1.0 / (1.0 + 0.055)), vec3(2.4));
	return mix(curved, srgb * (1.0 / 12.92), lessThan(srgb, vec3(0.04045)));
}

void vertex() {
	if (!OUTPUT_IS_SRGB) {
		COLOR.rgb = srgb_to_linear(COLOR.rgb);
	}
}

void fragment() {
	vec3 view_dir = orthogonal ? vec3(0.0, 0.0, -1.0) : VIEW;
	float facing = smoothstep(0.05, 0.2, abs(dot(view_dir, NORMAL)));

	vec3 camera_pos = INV_VIEW_MATRIX[3].xyz;
	vec3 surface_pos = (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
	vec3 surface_normal = (INV_VIEW_MATRIX * vec4(NORMAL, 0.0)).xyz;
	vec3 camera_on_plane = camera_pos * (1.0 - surface_normal);
	float nearness = smoothstep(0.02, 0.3, 1.0 - (distance(surface_pos, camera_on_plane) / grid_size));

	ALBEDO = COLOR.rgb;
	ALPHA = COLOR.a * nearness * facing;
}
)";

void configure_indicator_instance(RenderingSystem *in_rs, RID in_instance, int32_t in_layer) {
	in_rs->instance_geometry_set_cast_shadows_setting(in_instance, RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF);
	in_rs->instance_set_layer_mask(in_instance, 1 << in_layer);
	in_rs->instance_geometry_set_flag(in_instance, RenderingSystemEnums::INSTANCE_FLAG_IGNORE_OCCLUSION_CULLING, true);
	in_rs->instance_geometry_set_flag(in_instance, RenderingSystemEnums::INSTANCE_FLAG_USE_BAKED_LIGHT, false);
}

RID make_selection_box_instance(const Ref<ArrayMesh> &in_box, RID in_scenario) {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const RID instance = rs->instance_create2(in_box->get_rid(), in_scenario);
	configure_indicator_instance(rs, instance, Entity3DEditorViewport::GIZMO_EDIT_LAYER);
	return instance;
}

Ref<StandardMaterial3D> make_selection_box_material(const Color &in_color, bool in_xray) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	if (in_xray) {
		material->set_flag(StandardMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
	}
	material->set_albedo(in_xray ? in_color * Color(1, 1, 1, SELECTION_XRAY_ALPHA) : in_color);
	material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	return material;
}

Ref<ArrayMesh> commit_unit_box_edges(const Ref<StandardMaterial3D> &in_material) {
	const AABB unit_box(Vector3(), Vector3(1, 1, 1));
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_LINES);
	for (int edge = 0; edge < 12; edge++) {
		Vector3 from;
		Vector3 to;
		unit_box.get_edge(edge, from, to);
		tool->add_vertex(from);
		tool->add_vertex(to);
	}
	tool->set_material(in_material);
	return tool->commit();
}

// A line of the origin axis from one distance to the next. Negative stretches are flipped so that both
// ends of the stored pair keep the same order.
Transform3D make_origin_segment_transform(const Vector3 &in_axis, real_t in_from, real_t in_to) {
	Transform3D transform;
	if (in_from > 0.0) {
		transform = transform.scaled(in_axis * in_to);
		return transform.translated(in_axis * in_from);
	}
	transform = transform.scaled(in_axis * in_from);
	return transform.translated(in_axis * in_to);
}

RID make_grid_mesh(const EntityGridMath::PlaneGrid &in_grid, const Ref<ShaderMaterial> &in_material) {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	arrays[RenderingSystemEnums::ARRAY_VERTEX] = in_grid.points;
	arrays[RenderingSystemEnums::ARRAY_COLOR] = in_grid.colors;
	arrays[RenderingSystemEnums::ARRAY_NORMAL] = in_grid.normals;

	const RID mesh = rs->mesh_create();
	rs->mesh_add_surface_from_arrays(mesh, RenderingSystemEnums::PRIMITIVE_LINES, arrays);
	rs->mesh_surface_set_material(mesh, 0, in_material->get_rid());
	return mesh;
}

} // namespace

Object *Entity3DEditor::_get_editor_data(Object *in_what) {
	Entity3D *sp = Object::cast_to<Entity3D>(in_what);
	if (!sp) {
		return nullptr;
	}

	const RID scenario = sp->get_world_3d()->get_scenario();
	Entity3DEditorSelectedItem *item = heap_new(Entity3DEditorSelectedItem);
	item->sp = sp;
	// The boxes live on the edit layer. Hiding the gizmos hides them too, which is less distracting.
	item->sbox_instance = make_selection_box_instance(selection_box, scenario);
	item->sbox_instance_offset = make_selection_box_instance(selection_box, scenario);
	item->sbox_instance_xray = make_selection_box_instance(selection_box_xray, scenario);
	item->sbox_instance_xray_offset = make_selection_box_instance(selection_box_xray, scenario);
	return item;
}

void Entity3DEditor::_generate_selection_boxes() {
	const Color regular_color = GET_EDITOR_SETTING("editors/spatial/selection_box_color");
	const Color active_color = GET_EDITOR_SETTING("editors/spatial/active_selection_box_color");

	// Each box comes as a solid version and a x-ray version. They are drawn at the same place, so the user
	// sees the selection through surfaces and still gets a sense of depth.
	selection_box_mat = make_selection_box_material(regular_color, false);
	selection_box = commit_unit_box_edges(selection_box_mat);
	selection_box_mat_xray = make_selection_box_material(regular_color, true);
	selection_box_xray = commit_unit_box_edges(selection_box_mat_xray);

	active_selection_box_mat = make_selection_box_material(active_color, false);
	active_selection_box = commit_unit_box_edges(active_selection_box_mat);
	active_selection_box_mat_xray = make_selection_box_material(active_color, true);
	active_selection_box_xray = commit_unit_box_edges(active_selection_box_mat_xray);
}

void Entity3DEditor::_update_selection_box_colors() {
	const Color regular_color = GET_EDITOR_SETTING("editors/spatial/selection_box_color");
	const Color active_color = GET_EDITOR_SETTING("editors/spatial/active_selection_box_color");

	if (regular_color != selection_box_mat->get_albedo()) {
		selection_box_mat->set_albedo(regular_color);
		selection_box_mat_xray->set_albedo(regular_color * Color(1, 1, 1, SELECTION_XRAY_ALPHA));
	}
	if (active_color != active_selection_box_mat->get_albedo()) {
		active_selection_box_mat->set_albedo(active_color);
		active_selection_box_mat_xray->set_albedo(active_color * Color(1, 1, 1, SELECTION_XRAY_ALPHA));
	}
}

void Entity3DEditor::_init_indicators() {
	origin_enabled = true;
	grid_enabled = true;

	_init_origin_lines();
	_init_grid_materials();
	_init_manipulator_gizmos();
	_init_trackball_gizmo();
	_generate_selection_boxes();
}

void Entity3DEditor::_init_origin_lines() {
	RenderingSystem *rs = RenderingSystem::get_singleton();

	Ref<Shader> shader = heap_new(Shader);
	shader->set_code(ORIGIN_SHADER_CODE);
	origin_mat.instantiate();
	origin_mat->set_shader(shader);

	// A thin quad, which the shader stretches between the two ends of a line.
	Vector<Vector3> quad;
	quad.push_back(Vector3(0.0, -0.5, 0.0));
	quad.push_back(Vector3(0.0, -0.5, 1.0));
	quad.push_back(Vector3(0.0, 0.5, 1.0));
	quad.push_back(Vector3(0.0, -0.5, 0.0));
	quad.push_back(Vector3(0.0, 0.5, 1.0));
	quad.push_back(Vector3(0.0, 0.5, 0.0));

	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	arrays[RenderingSystemEnums::ARRAY_VERTEX] = quad;
	origin_mesh = rs->mesh_create();
	rs->mesh_add_surface_from_arrays(origin_mesh, RenderingSystemEnums::PRIMITIVE_TRIANGLES, arrays);
	rs->mesh_surface_set_material(origin_mesh, 0, origin_mat->get_rid());

	// Four lines for each axis: the lengths grow by orders of magnitude towards the far ends.
	origin_multimesh = rs->multimesh_create();
	rs->multimesh_set_mesh(origin_multimesh, origin_mesh);
	rs->multimesh_allocate_data(origin_multimesh, 12, RenderingSystemEnums::MultimeshTransformFormat::MULTIMESH_TRANSFORM_3D, true, false);
	rs->multimesh_set_visible_instances(origin_multimesh, -1);

	for (int axis = 0; axis < 3; axis++) {
		const Color axis_color = _get_axis_theme_color(axis);
		Vector3 direction;
		direction[axis] = 1;

		for (int part = 0; part < 4; part++) {
			const Transform3D transform = make_origin_segment_transform(direction, ORIGIN_LINE_DISTANCES[part], ORIGIN_LINE_DISTANCES[part + 1]);
			rs->multimesh_instance_set_transform(origin_multimesh, axis * 4 + part, transform);
			rs->multimesh_instance_set_color(origin_multimesh, axis * 4 + part, axis_color);
		}
	}

	origin_instance = rs->instance_create2(origin_multimesh, get_stage()->get_root()->get_world_3d()->get_scenario());
	configure_indicator_instance(rs, origin_instance, Entity3DEditorViewport::GIZMO_GRID_LAYER);
}

void Entity3DEditor::_init_grid_materials() {
	Ref<Shader> shader = heap_new(Shader);
	shader->set_code(GRID_SHADER_CODE);

	for (int plane = 0; plane < 3; plane++) {
		grid_mat[plane].instantiate();
		grid_mat[plane]->set_shader(shader);
	}

	grid_enable[0] = GET_EDITOR_SETTING("editors/spatial/grid_xy_plane");
	grid_enable[1] = GET_EDITOR_SETTING("editors/spatial/grid_yz_plane");
	grid_enable[2] = GET_EDITOR_SETTING("editors/spatial/grid_xz_plane");
	for (int plane = 0; plane < 3; plane++) {
		grid_visible[plane] = grid_enable[plane];
	}

	_init_grid();
}

void Entity3DEditor::_init_grid() {
	if (!grid_enabled) {
		return;
	}
	Camera3D *camera = get_editor_viewport(0)->camera;
	if (camera->get_position() == Vector3()) {
		return; // The camera is not placed yet, so there is nothing to draw the grid around.
	}

	EntityGridMath::CameraView view;
	view.position = camera->get_position();
	view.orthogonal = camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL;
	if (view.orthogonal) {
		view.ortho_size = camera->get_size();
		view.direction = -camera->get_global_transform().get_basis().get_column(2);
	}

	EntityGridMath::Settings settings;
	settings.primary_color = GET_EDITOR_SETTING("editors/spatial/primary_grid_color");
	settings.secondary_color = GET_EDITOR_SETTING("editors/spatial/secondary_grid_color");
	settings.line_count = GET_EDITOR_SETTING("editors/spatial/grid_size");
	settings.primary_steps = GET_EDITOR_SETTING("editors/spatial/primary_grid_steps");
	settings.skip_origin_lines = origin_enabled;

	// A plane is shown if the user turned it on. An orthogonal view needs all of them.
	grid_enable[0] = grid_visible[0] = view.orthogonal || GET_EDITOR_SETTING("editors/spatial/grid_xy_plane");
	grid_enable[1] = grid_visible[1] = view.orthogonal || GET_EDITOR_SETTING("editors/spatial/grid_yz_plane");
	grid_enable[2] = grid_visible[2] = view.orthogonal || GET_EDITOR_SETTING("editors/spatial/grid_xz_plane");

	// The bias shifts the levels: -1.0 divides like a modeling tool does, and 0.5 makes huge cells.
	settings.division_bias = GET_EDITOR_SETTING("editors/spatial/grid_division_level_bias");
	const int level_max = GET_EDITOR_SETTING("editors/spatial/grid_division_level_max");
	const int level_min = GET_EDITOR_SETTING("editors/spatial/grid_division_level_min");
	RETURN_IF_MSG(level_max < level_min, "The 3D grid's maximum division level cannot be lower than its minimum division level.");

	const EntityGridMath::DivisionRange range = EntityGridMath::rescale_division_range(level_min, level_max, settings.primary_steps);
	settings.division_min = range.min_level;
	settings.division_max = range.max_level;

	RenderingSystem *rs = RenderingSystem::get_singleton();
	const RID scenario = get_stage()->get_root()->get_world_3d()->get_scenario();
	for (int axis = 0; axis < 3; axis++) {
		if (!grid_enable[axis]) {
			continue;
		}
		const int plane = (axis + 2) % 3;
		const EntityGridMath::PlaneGrid plane_grid = EntityGridMath::build_plane_grid(axis, settings, view);
		// An orthogonal camera is moved onto each plane in turn, and the next plane starts from there.
		view.position = plane_grid.camera_position;

		grid_mat[plane]->set_shader_parameter("grid_size", plane_grid.fade_distance);
		grid_mat[plane]->set_shader_parameter("orthogonal", view.orthogonal);

		grid[plane] = make_grid_mesh(plane_grid, grid_mat[plane]);
		grid_instance[plane] = rs->instance_create2(grid[plane], scenario);
		// The plane that is shown is decided by the axis that was drawn, not by the plane of the mesh.
		rs->instance_set_visible(grid_instance[plane], grid_visible[axis]);
		configure_indicator_instance(rs, grid_instance[plane], Entity3DEditorViewport::GIZMO_GRID_LAYER);
	}
}

void Entity3DEditor::_finish_indicators() {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	rs->free_rid(origin_instance);
	rs->free_rid(origin_multimesh);
	rs->free_rid(origin_mesh);

	_finish_grid();
}

void Entity3DEditor::_finish_grid() {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	for (int plane = 0; plane < 3; plane++) {
		rs->free_rid(grid_instance[plane]);
		rs->free_rid(grid[plane]);
	}
}

void Entity3DEditor::update_grid() {
	const Camera3D::ProjectionType projection = viewports[0]->camera->get_projection();
	if (projection != grid_camera_last_update_perspective) {
		grid_init_draw = false;
		grid_camera_last_update_perspective = projection;
	}

	const Vector3 camera_position = get_editor_viewport(0)->camera->get_position();
	const bool camera_moved_far = grid_camera_last_update_position.distance_squared_to(camera_position) >= 100.0f;
	if (grid_init_draw && !camera_moved_far) {
		return;
	}

	grid_camera_last_update_position = camera_position;
	grid_init_draw = true;
	_finish_grid();
	_init_grid();
}
