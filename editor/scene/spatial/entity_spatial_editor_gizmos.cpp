/**************************************************************************/
/*  entity_spatial_editor_gizmos.cpp                                           */

#include "entity_spatial_editor_gizmos.h"

#include "core/math/geometry_planar.h"
#include "core/math/geometry_spatial.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

#define HANDLE_HALF_SIZE 9.5

bool EditorEntity3DGizmo::is_editable() const {
	RETURN_VALUE_IF_NULL(spatial_node, false);
	Entity *edited_root = spatial_node->get_stage()->get_edited_scene_root();
	if (spatial_node == edited_root) {
		return true;
	}
	if (spatial_node->get_owner() == edited_root) {
		return true;
	}

	if (edited_root->is_editable_instance(spatial_node->get_owner())) {
		return true;
	}

	return false;
}

void EditorEntity3DGizmo::clear() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	for (int i = 0; i < instances.size(); i++) {
		if (instances[i].instance.is_valid()) {
			RS::get_singleton()->free_rid(instances[i].instance);
		}
	}

	billboard_handle = false;
	collision_segments.clear();
	collision_meshes.clear();
	collision_meshes_are_snap_source = false;
	instances.clear();
	handles.clear();
	handle_ids.clear();
	secondary_handles.clear();
	secondary_handle_ids.clear();
}

void EditorEntity3DGizmo::redraw() {
	if (!ORBLIT_VIRTUAL_CALL(_redraw)) {
		RETURN_IF_NULL(gizmo_plugin);
		gizmo_plugin->redraw(this);
	}

	_update_bvh();

	if (Entity3DEditor::get_singleton()->is_current_selected_gizmo(this)) {
		Entity3DEditor::get_singleton()->update_transform_gizmo();
	}
}

String EditorEntity3DGizmo::get_handle_name(int in_id_arg, bool in_secondary) const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_get_handle_name, in_id_arg, in_secondary, ret)) {
		return ret;
	}

	RETURN_VALUE_IF_NULL(gizmo_plugin, "");
	return gizmo_plugin->get_handle_name(this, in_id_arg, in_secondary);
}

bool EditorEntity3DGizmo::is_handle_highlighted(int in_id_arg, bool in_secondary) const {
	bool success;
	if (ORBLIT_VIRTUAL_CALL(_is_handle_highlighted, in_id_arg, in_secondary, success)) {
		return success;
	}

	RETURN_VALUE_IF_NULL(gizmo_plugin, false);
	return gizmo_plugin->is_handle_highlighted(this, in_id_arg, in_secondary);
}

Variant EditorEntity3DGizmo::get_handle_value(int in_id_arg, bool in_secondary) const {
	Variant value;
	if (ORBLIT_VIRTUAL_CALL(_get_handle_value, in_id_arg, in_secondary, value)) {
		return value;
	}

	RETURN_VALUE_IF_NULL(gizmo_plugin, Variant());
	return gizmo_plugin->get_handle_value(this, in_id_arg, in_secondary);
}

void EditorEntity3DGizmo::begin_handle_action(int in_id_arg, bool in_secondary) {
	if (ORBLIT_VIRTUAL_CALL(_begin_handle_action, in_id_arg, in_secondary)) {
		return;
	}

	RETURN_IF_NULL(gizmo_plugin);
	gizmo_plugin->begin_handle_action(this, in_id_arg, in_secondary);
}

void EditorEntity3DGizmo::set_handle(int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) {
	if (ORBLIT_VIRTUAL_CALL(_set_handle, in_id_arg, in_secondary, in_camera, in_point)) {
		return;
	}

	RETURN_IF_NULL(gizmo_plugin);
	gizmo_plugin->set_handle(this, in_id_arg, in_secondary, in_camera, in_point);
}

void EditorEntity3DGizmo::commit_handle(int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel) {
	if (ORBLIT_VIRTUAL_CALL(_commit_handle, in_id_arg, in_secondary, in_restore, in_cancel)) {
		return;
	}

	RETURN_IF_NULL(gizmo_plugin);
	gizmo_plugin->commit_handle(this, in_id_arg, in_secondary, in_restore, in_cancel);
}

int EditorEntity3DGizmo::subgizmos_intersect_ray(Camera3D *in_camera, const Vector2 &in_point) const {
	int id;
	if (ORBLIT_VIRTUAL_CALL(_subgizmos_intersect_ray, in_camera, in_point, id)) {
		return id;
	}

	RETURN_VALUE_IF_NULL(gizmo_plugin, -1);
	return gizmo_plugin->subgizmos_intersect_ray(this, in_camera, in_point);
}

Vector<int> EditorEntity3DGizmo::subgizmos_intersect_frustum(const Camera3D *in_camera, const Vector<Plane> &in_frustum_arg) const {
	TypedArray<Plane> frustum;
	frustum.resize(in_frustum_arg.size());
	for (int i = 0; i < in_frustum_arg.size(); i++) {
		frustum[i] = in_frustum_arg[i];
	}
	Vector<int> ret;
	if (ORBLIT_VIRTUAL_CALL(_subgizmos_intersect_frustum, in_camera, frustum, ret)) {
		return ret;
	}

	RETURN_VALUE_IF_NULL(gizmo_plugin, Vector<int>());
	return gizmo_plugin->subgizmos_intersect_frustum(this, in_camera, in_frustum_arg);
}

Transform3D EditorEntity3DGizmo::get_subgizmo_transform(int in_id_arg) const {
	Transform3D ret;
	if (ORBLIT_VIRTUAL_CALL(_get_subgizmo_transform, in_id_arg, ret)) {
		return ret;
	}

	RETURN_VALUE_IF_NULL(gizmo_plugin, Transform3D());
	return gizmo_plugin->get_subgizmo_transform(this, in_id_arg);
}

void EditorEntity3DGizmo::set_subgizmo_transform(int in_id_arg, Transform3D in_transform) {
	if (ORBLIT_VIRTUAL_CALL(_set_subgizmo_transform, in_id_arg, in_transform)) {
		return;
	}

	RETURN_IF_NULL(gizmo_plugin);
	gizmo_plugin->set_subgizmo_transform(this, in_id_arg, in_transform);
}

void EditorEntity3DGizmo::commit_subgizmos(const Vector<int> &in_ids, const Vector<Transform3D> &in_restore, bool in_cancel) {
	TypedArray<Transform3D> restore;
	restore.resize(in_restore.size());
	for (int i = 0; i < in_restore.size(); i++) {
		restore[i] = in_restore[i];
	}

	if (ORBLIT_VIRTUAL_CALL(_commit_subgizmos, in_ids, restore, in_cancel)) {
		return;
	}

	RETURN_IF_NULL(gizmo_plugin);
	gizmo_plugin->commit_subgizmos(this, in_ids, in_restore, in_cancel);
}

void EditorEntity3DGizmo::set_entity_3d(Entity3D *in_node_arg) {
	RETURN_IF_NULL(in_node_arg);
	spatial_node = in_node_arg;
}

void EditorEntity3DGizmo::Instance::create_instance(Entity3D *in_base, bool in_hidden) {
	instance = RS::get_singleton()->instance_create2(mesh->get_rid(), in_base->get_world_3d()->get_scenario());
	RS::get_singleton()->instance_attach_object_instance_id(instance, in_base->get_instance_id());
	if (skin_reference.is_valid()) {
		RS::get_singleton()->instance_attach_skeleton(instance, skin_reference->get_skeleton());
	}
	if (extra_margin) {
		RS::get_singleton()->instance_set_extra_visibility_margin(instance, 1);
	}
	RS::get_singleton()->instance_geometry_set_cast_shadows_setting(instance, RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF);
	int layer = in_hidden ? 0 : 1 << Entity3DEditorViewport::GIZMO_EDIT_LAYER;
	RS::get_singleton()->instance_set_layer_mask(instance, layer); //gizmos are 26
	RS::get_singleton()->instance_geometry_set_flag(instance, RenderingSystemEnums::INSTANCE_FLAG_IGNORE_OCCLUSION_CULLING, true);
	RS::get_singleton()->instance_geometry_set_flag(instance, RenderingSystemEnums::INSTANCE_FLAG_USE_BAKED_LIGHT, false);
}

void EditorEntity3DGizmo::add_mesh(const Ref<Mesh> &in_mesh, const Ref<Material> &in_material, const Transform3D &in_xform, const Ref<SkinReference> &in_skin_reference) {
	RETURN_IF_NULL(spatial_node);
	RETURN_IF_MSG(in_mesh.is_null(), "EditorEntity3DGizmo.add_mesh() requires a valid Mesh resource.");

	Instance ins;

	ins.mesh = in_mesh;
	ins.skin_reference = in_skin_reference;
	ins.material = in_material;
	ins.xform = in_xform;
	if (valid) {
		ins.create_instance(spatial_node, hidden);
		RS::get_singleton()->instance_set_transform(ins.instance, spatial_node->get_global_transform() * ins.xform);
		if (ins.material.is_valid()) {
			RS::get_singleton()->instance_geometry_set_material_override(ins.instance, in_material->get_rid());
		}
	}

	instances.push_back(ins);
}

bool EditorEntity3DGizmo::_is_selectable() const {
	// A gizmo added without a plugin has nobody to ask, so hiding makes it unselectable.
	return !hidden || (gizmo_plugin && gizmo_plugin->is_selectable_when_hidden());
}

void EditorEntity3DGizmo::_update_bvh() {
	RETURN_IF_NULL(spatial_node);
	RETURN_IF_NULL(gizmo_plugin);

	if (!_is_selectable()) {
		return;
	}

	Transform3D transform = spatial_node->get_global_transform();

	float effective_icon_size = selectable_icon_size > 0.0f ? selectable_icon_size : 0.0f;
	Vector3 icon_size_vector3 = Vector3(effective_icon_size, effective_icon_size, effective_icon_size);
	AABB aabb(transform.origin - icon_size_vector3 * 100.0f, icon_size_vector3 * 200.0f);

	for (const Vector3 &segment_end : collision_segments) {
		aabb.expand_to(transform.xform(segment_end));
	}

	if (!collision_meshes.is_empty()) {
		for (Ref<TriangleMesh> collision_mesh : collision_meshes) {
			if (collision_mesh.is_valid()) {
				aabb.merge_with(transform.xform(collision_mesh->get_aabb()));
			}
		}
	}

	Entity3DEditor::get_singleton()->update_gizmo_bvh_node(
			bvh_node_id,
			aabb);
}

void EditorEntity3DGizmo::add_lines(const Vector<Vector3> &in_lines, const Ref<Material> &in_material, bool in_billboard, const Color &in_modulate) {
	add_vertices(in_lines, in_material, Mesh::PRIMITIVE_LINES, in_billboard, in_modulate);
}

void EditorEntity3DGizmo::add_vertices(const Vector<Vector3> &in_vertices, const Ref<Material> &in_material, Mesh::PrimitiveType in_primitive_type, bool in_billboard, const Color &in_modulate) {
	if (in_vertices.is_empty()) {
		return;
	}

	RETURN_IF_NULL(spatial_node);
	Instance ins;

	Ref<ArrayMesh> mesh = heap_new(ArrayMesh);
	Array a;
	a.resize(Mesh::ARRAY_MAX);

	a[Mesh::ARRAY_VERTEX] = in_vertices;

	Vector<Color> color;
	color.resize(in_vertices.size());
	const Color vertex_color = (is_selected() ? Color(1, 1, 1, 0.8) : Color(1, 1, 1, 0.2)) * in_modulate;
	{
		Color *w = color.ptrw();
		for (int i = 0; i < in_vertices.size(); i++) {
			w[i] = vertex_color;
		}
	}

	a[Mesh::ARRAY_COLOR] = color;

	mesh->add_surface_from_arrays(in_primitive_type, a);
	mesh->surface_set_material(0, in_material);

	if (in_billboard) {
		float md = 0;
		for (int i = 0; i < in_vertices.size(); i++) {
			md = MAX(0, in_vertices[i].length());
		}
		if (md) {
			mesh->set_custom_aabb(AABB(Vector3(-md, -md, -md), Vector3(md, md, md) * 2.0));
		}
	}

	ins.mesh = mesh;
	if (valid) {
		ins.create_instance(spatial_node, hidden);
		RS::get_singleton()->instance_set_transform(ins.instance, spatial_node->get_global_transform());
	}

	instances.push_back(ins);
}

void EditorEntity3DGizmo::add_unscaled_billboard(const Ref<Material> &in_material, real_t in_scale, const Color &in_modulate) {
	RETURN_IF_NULL(spatial_node);
	Instance ins;

	Vector<Vector3> vs = {
		Vector3(-in_scale, in_scale, 0),
		Vector3(in_scale, in_scale, 0),
		Vector3(in_scale, -in_scale, 0),
		Vector3(-in_scale, -in_scale, 0)
	};

	Vector<Vector2> uv = {
		Vector2(0, 0),
		Vector2(1, 0),
		Vector2(1, 1),
		Vector2(0, 1)
	};

	Vector<Color> colors = {
		in_modulate,
		in_modulate,
		in_modulate,
		in_modulate
	};

	Vector<int> indices = { 0, 1, 2, 0, 2, 3 };

	Ref<ArrayMesh> mesh = heap_new(ArrayMesh);
	Array a;
	a.resize(Mesh::ARRAY_MAX);
	a[Mesh::ARRAY_VERTEX] = vs;
	a[Mesh::ARRAY_TEX_UV] = uv;
	a[Mesh::ARRAY_INDEX] = indices;
	a[Mesh::ARRAY_COLOR] = colors;
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, a);
	mesh->surface_set_material(0, in_material);

	selectable_icon_size = in_scale;
	mesh->set_custom_aabb(AABB(Vector3(-selectable_icon_size, -selectable_icon_size, -selectable_icon_size) * 100.0f, Vector3(selectable_icon_size, selectable_icon_size, selectable_icon_size) * 200.0f));

	ins.mesh = mesh;
	if (valid) {
		ins.create_instance(spatial_node, hidden);
		RS::get_singleton()->instance_set_transform(ins.instance, spatial_node->get_global_transform());
	}

	selectable_icon_size = in_scale;

	instances.push_back(ins);
}

void EditorEntity3DGizmo::add_collision_triangles(const Ref<TriangleMesh> &in_tmesh) {
	collision_meshes.push_back(in_tmesh);
}

void EditorEntity3DGizmo::add_collision_segments(const Vector<Vector3> &in_lines) {
	int from = collision_segments.size();
	collision_segments.resize(from + in_lines.size());
	for (int i = 0; i < in_lines.size(); i++) {
		collision_segments.write[from + i] = in_lines[i];
	}
}

void EditorEntity3DGizmo::add_handles(const Vector<Vector3> &in_handles, const Ref<Material> &in_material, const Vector<int> &in_ids, bool in_billboard, bool in_secondary) {
	billboard_handle = in_billboard;

	if (!is_selected() || !is_editable()) {
		return;
	}

	RETURN_IF_NULL(spatial_node);

	Vector<Vector3> &handle_list = in_secondary ? secondary_handles : handles;
	Vector<int> &id_list = in_secondary ? secondary_handle_ids : handle_ids;

	if (in_ids.is_empty()) {
		RETURN_IF_MSG(!id_list.is_empty(), "IDs must be provided for all handles, as handles with IDs already exist.");
	} else {
		RETURN_IF_MSG(in_handles.size() != in_ids.size(), "The number of IDs should be the same as the number of handles.");
	}

	bool is_current_hover_gizmo = Entity3DEditor::get_singleton()->get_current_hover_gizmo() == this;
	bool current_hover_handle_secondary;
	int current_hover_handle = Entity3DEditor::get_singleton()->get_current_hover_gizmo_handle(current_hover_handle_secondary);

	Instance ins;
	Ref<ArrayMesh> mesh = heap_new(ArrayMesh);

	Array a;
	a.resize(RenderingSystemEnums::ARRAY_MAX);
	a[RenderingSystemEnums::ARRAY_VERTEX] = in_handles;
	Vector<Color> colors;
	{
		colors.resize(in_handles.size());
		Color *w = colors.ptrw();
		for (int i = 0; i < in_handles.size(); i++) {
			int id = in_ids.is_empty() ? i : in_ids[i];

			Color col(1, 1, 1, 1);
			if (is_handle_highlighted(id, in_secondary)) {
				col = Color(0, 0, 1, 0.9);
			}

			if (!is_current_hover_gizmo || current_hover_handle != id || in_secondary != current_hover_handle_secondary) {
				col.a = 0.8;
			}

			w[i] = col;
		}
	}
	a[RenderingSystemEnums::ARRAY_COLOR] = colors;
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_POINTS, a);
	mesh->surface_set_material(0, in_material);

	if (in_billboard) {
		float md = 0;
		for (int i = 0; i < in_handles.size(); i++) {
			md = MAX(0, in_handles[i].length());
		}
		if (md) {
			mesh->set_custom_aabb(AABB(Vector3(-md, -md, -md), Vector3(md, md, md) * 2.0));
		}
	}

	ins.mesh = mesh;
	ins.extra_margin = true;
	if (valid) {
		ins.create_instance(spatial_node, hidden);
		RS::get_singleton()->instance_set_transform(ins.instance, spatial_node->get_global_transform());
	}
	instances.push_back(ins);

	int current_size = handle_list.size();
	handle_list.resize(current_size + in_handles.size());
	for (int i = 0; i < in_handles.size(); i++) {
		handle_list.write[current_size + i] = in_handles[i];
	}

	if (!in_ids.is_empty()) {
		current_size = id_list.size();
		id_list.resize(current_size + in_ids.size());
		for (int i = 0; i < in_ids.size(); i++) {
			id_list.write[current_size + i] = in_ids[i];
		}
	}
}

void EditorEntity3DGizmo::add_solid_box(const Ref<Material> &in_material, Vector3 in_size_arg, Vector3 in_position, const Transform3D &in_xform) {
	RETURN_IF_NULL(spatial_node);

	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	BoxMesh::create_mesh_array(arrays, in_size_arg);

	PackedVector3Array vertex = arrays[RenderingSystemEnums::ARRAY_VERTEX];
	Vector3 *w = vertex.ptrw();

	for (int i = 0; i < vertex.size(); ++i) {
		w[i] += in_position;
	}

	arrays[RenderingSystemEnums::ARRAY_VERTEX] = vertex;

	Ref<ArrayMesh> m;
	m.instantiate();
	m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	add_mesh(m, in_material, in_xform);
}

bool EditorEntity3DGizmo::intersect_frustum(const Camera3D *in_camera, const Vector<Plane> &in_frustum_arg) {
	RETURN_VALUE_IF_NULL(spatial_node, false);
	RETURN_VALUE_IF_NULL(gizmo_plugin, false);
	RETURN_VALUE_IF(!valid, false);

	if (!_is_selectable()) {
		return false;
	}

	if (selectable_icon_size > 0.0f) {
		Vector3 origin = spatial_node->get_global_transform().get_origin();

		const Plane *p = in_frustum_arg.ptr();
		int fc = in_frustum_arg.size();

		bool any_out = false;

		for (int j = 0; j < fc; j++) {
			if (p[j].is_point_over(origin)) {
				any_out = true;
				break;
			}
		}

		return !any_out;
	}

	if (collision_segments.size()) {
		const Plane *p = in_frustum_arg.ptr();
		int fc = in_frustum_arg.size();

		int vc = collision_segments.size();
		const Vector3 *vptr = collision_segments.ptr();
		Transform3D t = spatial_node->get_global_transform();

		bool any_out = false;
		for (int j = 0; j < fc; j++) {
			for (int i = 0; i < vc; i++) {
				Vector3 v = t.xform(vptr[i]);
				if (p[j].is_point_over(v)) {
					any_out = true;
					break;
				}
			}
			if (any_out) {
				break;
			}
		}

		if (!any_out) {
			return true;
		}
	}

	if (!collision_meshes.is_empty()) {
		Transform3D t = spatial_node->get_global_transform();

		Vector3 mesh_scale = t.get_basis().get_scale();
		t.orthonormalize();

		Transform3D it = t.affine_inverse();

		Vector<Plane> transformed_frustum;
		int plane_count = in_frustum_arg.size();
		transformed_frustum.resize(plane_count);

		for (int i = 0; i < plane_count; i++) {
			transformed_frustum.write[i] = it.xform(in_frustum_arg[i]);
		}

		Vector<Vector3> convex_points = Geometry3D::compute_convex_mesh_points(transformed_frustum.ptr(), plane_count);

		for (Ref<TriangleMesh> collision_mesh : collision_meshes) {
			if (collision_mesh.is_valid()) {
				if (collision_mesh->inside_convex_shape(transformed_frustum.ptr(), plane_count, convex_points.ptr(), convex_points.size(), mesh_scale)) {
					return true;
				}
			}
		}
	}

	return false;
}

void EditorEntity3DGizmo::handles_intersect_ray(Camera3D *in_camera, const Vector2 &in_point, bool in_shift_pressed, int &out_id, bool &out_secondary) {
	out_id = -1;
	out_secondary = false;

	RETURN_IF_NULL(spatial_node);
	RETURN_IF(!valid);

	if (hidden) {
		return;
	}

	Transform3D camera_xform = in_camera->get_global_transform();
	Transform3D t = spatial_node->get_global_transform();
	if (billboard_handle) {
		t.set_look_at(t.origin, t.origin - camera_xform.basis.get_column(2), camera_xform.basis.get_column(1));
	}

	float min_d = 1e20;

	for (int i = 0; i < secondary_handles.size(); i++) {
		Vector3 hpos = t.xform(secondary_handles[i]);
		Vector2 p = in_camera->unproject_position(hpos);

		if (p.distance_to(in_point) < HANDLE_HALF_SIZE) {
			real_t dp = in_camera->get_transform().origin.distance_to(hpos);
			if (dp < min_d) {
				min_d = dp;
				if (secondary_handle_ids.is_empty()) {
					out_id = i;
				} else {
					out_id = secondary_handle_ids[i];
				}
				out_secondary = true;
			}
		}
	}

	if (out_id != -1 && in_shift_pressed) {
		return;
	}

	min_d = 1e20;

	for (int i = 0; i < handles.size(); i++) {
		Vector3 hpos = t.xform(handles[i]);
		Vector2 p = in_camera->unproject_position(hpos);

		if (p.distance_to(in_point) < HANDLE_HALF_SIZE) {
			real_t dp = in_camera->get_transform().origin.distance_to(hpos);
			if (dp < min_d) {
				min_d = dp;
				if (handle_ids.is_empty()) {
					out_id = i;
				} else {
					out_id = handle_ids[i];
				}
				out_secondary = false;
			}
		}
	}
}

bool EditorEntity3DGizmo::intersect_ray(Camera3D *in_camera, const Point2 &in_point, Vector3 &out_pos_arg, Vector3 &out_normal) {
	RETURN_VALUE_IF_NULL(spatial_node, false);
	RETURN_VALUE_IF_NULL(gizmo_plugin, false);
	RETURN_VALUE_IF(!valid, false);

	if (!_is_selectable()) {
		return false;
	}

	if (selectable_icon_size > 0.0f) {
		Transform3D t = spatial_node->get_global_transform();
		Vector3 camera_position = in_camera->get_camera_transform().origin;
		if (!camera_position.is_equal_approx(t.origin)) {
			t.set_look_at(t.origin, camera_position);
		}

		float scale = t.origin.distance_to(in_camera->get_camera_transform().origin);

		if (in_camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL) {
			float aspect = in_camera->get_viewport()->get_visible_rect().size.aspect();
			float size = in_camera->get_size();
			scale = size / aspect;
		}

		Point2 center = in_camera->unproject_position(t.origin);

		Transform3D orig_camera_transform = in_camera->get_camera_transform();

		if (!orig_camera_transform.origin.is_equal_approx(t.origin) &&
				Math::abs(orig_camera_transform.basis.get_column(Vector3::AXIS_Z).dot(Vector3(0, 1, 0))) < 0.99) {
			in_camera->look_at(t.origin);
		}

		Vector3 c0 = t.xform(Vector3(selectable_icon_size, selectable_icon_size, 0) * scale);
		Vector3 c1 = t.xform(Vector3(-selectable_icon_size, -selectable_icon_size, 0) * scale);

		Point2 p0 = in_camera->unproject_position(c0);
		Point2 p1 = in_camera->unproject_position(c1);

		in_camera->set_global_transform(orig_camera_transform);

		Rect2 rect(p0, (p1 - p0).abs());

		rect.set_position(center - rect.get_size() / 2.0);

		if (rect.has_point(in_point)) {
			out_pos_arg = t.origin;
			out_normal = -in_camera->project_ray_normal(in_point);
			return true;
		}
	}

	if (collision_segments.size()) {
		Plane camp(-in_camera->get_transform().basis.get_column(2).normalized(), in_camera->get_transform().origin);

		int vc = collision_segments.size();
		const Vector3 *vptr = collision_segments.ptr();
		Transform3D t = spatial_node->get_global_transform();
		if (billboard_handle) {
			t.set_look_at(t.origin, t.origin - in_camera->get_transform().basis.get_column(2), in_camera->get_transform().basis.get_column(1));
		}

		Vector3 cp;
		float cpd = 1e20;

		for (int i = 0; i < vc / 2; i++) {
			const Vector3 a = t.xform(vptr[i * 2 + 0]);
			const Vector3 b = t.xform(vptr[i * 2 + 1]);
			const Vector2 segment_a = in_camera->unproject_position(a);
			const Vector2 segment_b = in_camera->unproject_position(b);

			Vector2 p = Geometry2D::get_closest_point_to_segment(in_point, segment_a, segment_b);

			float pd = p.distance_to(in_point);

			if (pd < cpd) {
				float d = segment_a.distance_to(segment_b);
				Vector3 tcp;
				if (d > 0) {
					float d2 = segment_a.distance_to(p) / d;
					tcp = a + (b - a) * d2;

				} else {
					tcp = a;
				}

				if (camp.distance_to(tcp) < in_camera->get_near()) {
					continue;
				}
				cp = tcp;
				cpd = pd;
			}
		}

		if (cpd < 8) {
			out_pos_arg = cp;
			out_normal = -in_camera->project_ray_normal(in_point);
			return true;
		}
	}

	if (!collision_meshes.is_empty()) {
		Transform3D gt = spatial_node->get_global_transform();

		if (billboard_handle) {
			gt.set_look_at(gt.origin, gt.origin - in_camera->get_transform().basis.get_column(2), in_camera->get_transform().basis.get_column(1));
		}

		Transform3D ai = gt.affine_inverse();
		Vector3 ray_from = ai.xform(in_camera->project_ray_origin(in_point));
		Vector3 ray_dir = ai.basis.xform(in_camera->project_ray_normal(in_point)).normalized();
		Vector3 rpos, rnorm;

		for (Ref<TriangleMesh> collision_mesh : collision_meshes) {
			if (collision_mesh.is_valid()) {
				if (collision_mesh->intersect_ray(ray_from, ray_dir, rpos, rnorm)) {
					out_pos_arg = gt.xform(rpos);
					out_normal = gt.basis.xform(rnorm).normalized();
					return true;
				}
			}
		}
	}

	return false;
}

bool EditorEntity3DGizmo::is_subgizmo_selected(int in_id_arg) const {
	Entity3DEditor *ed = Entity3DEditor::get_singleton();
	RETURN_VALUE_IF_NULL(ed, false);
	return ed->is_current_selected_gizmo(this) && ed->is_subgizmo_selected(in_id_arg);
}

Vector<int> EditorEntity3DGizmo::get_subgizmo_selection() const {
	Vector<int> ret;

	Entity3DEditor *ed = Entity3DEditor::get_singleton();
	RETURN_VALUE_IF_NULL(ed, ret);

	if (ed->is_current_selected_gizmo(this)) {
		ret = ed->get_subgizmo_selection();
	}

	return ret;
}

void EditorEntity3DGizmo::create() {
	RETURN_IF_NULL(spatial_node);
	RETURN_IF(valid);
	valid = true;

	for (int i = 0; i < instances.size(); i++) {
		instances.write[i].create_instance(spatial_node, hidden);
	}

	bvh_node_id = Entity3DEditor::get_singleton()->insert_gizmo_bvh_node(
			spatial_node,
			AABB(spatial_node->get_global_position(), Vector3(0, 0, 0)));

	transform();
}

void EditorEntity3DGizmo::transform() {
	RETURN_IF_NULL(spatial_node);
	RETURN_IF(!valid);
	for (int i = 0; i < instances.size(); i++) {
		RS::get_singleton()->instance_set_transform(instances[i].instance, spatial_node->get_global_transform() * instances[i].xform);
	}

	_update_bvh();
}

void EditorEntity3DGizmo::free() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RETURN_IF_NULL(spatial_node);
	RETURN_IF(!valid);

	for (int i = 0; i < instances.size(); i++) {
		if (instances[i].instance.is_valid()) {
			RS::get_singleton()->free_rid(instances[i].instance);
		}
		instances.write[i].instance = RID();
	}

	clear();

	Entity3DEditor::get_singleton()->remove_gizmo_bvh_node(bvh_node_id);
	bvh_node_id = DynamicBVH::ID();

	valid = false;
}

void EditorEntity3DGizmo::set_hidden(bool in_hidden) {
	if (hidden == in_hidden) {
		return;
	}

	hidden = in_hidden;
	int layer = hidden ? 0 : 1 << Entity3DEditorViewport::GIZMO_EDIT_LAYER;
	for (int i = 0; i < instances.size(); ++i) {
		RS::get_singleton()->instance_set_layer_mask(instances[i].instance, layer);
	}

	_update_bvh();
}

void EditorEntity3DGizmo::set_plugin(EditorEntity3DGizmoPlugin *in_plugin) {
	gizmo_plugin = in_plugin;
}

void EditorEntity3DGizmo::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_lines", "lines", "material", "billboard", "modulate"), &EditorEntity3DGizmo::add_lines, DEFVAL(false), DEFVAL(Color(1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("add_mesh", "mesh", "material", "transform", "skeleton"), &EditorEntity3DGizmo::add_mesh, DEFVAL(Variant()), DEFVAL(Transform3D()), DEFVAL(Ref<SkinReference>()));
	ClassRegistry::bind_method(D_METHOD("add_collision_segments", "segments"), &EditorEntity3DGizmo::add_collision_segments);
	ClassRegistry::bind_method(D_METHOD("add_collision_triangles", "triangles"), &EditorEntity3DGizmo::add_collision_triangles);
	ClassRegistry::bind_method(D_METHOD("add_unscaled_billboard", "material", "default_scale", "modulate"), &EditorEntity3DGizmo::add_unscaled_billboard, DEFVAL(1), DEFVAL(Color(1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("add_handles", "handles", "material", "ids", "billboard", "secondary"), &EditorEntity3DGizmo::add_handles, DEFVAL(false), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("set_entity_3d", "node"), &EditorEntity3DGizmo::_set_node_3d);
	ClassRegistry::bind_method(D_METHOD("get_entity_3d"), &EditorEntity3DGizmo::get_entity_3d);
	ClassRegistry::bind_method(D_METHOD("get_plugin"), &EditorEntity3DGizmo::get_plugin);
	ClassRegistry::bind_method(D_METHOD("clear"), &EditorEntity3DGizmo::clear);
	ClassRegistry::bind_method(D_METHOD("set_hidden", "hidden"), &EditorEntity3DGizmo::set_hidden);
	ClassRegistry::bind_method(D_METHOD("is_subgizmo_selected", "id"), &EditorEntity3DGizmo::is_subgizmo_selected);
	ClassRegistry::bind_method(D_METHOD("get_subgizmo_selection"), &EditorEntity3DGizmo::get_subgizmo_selection);
	ClassRegistry::bind_method(D_METHOD("is_selected"), &EditorEntity3DGizmo::is_selected);

	ORBLIT_VIRTUAL_BIND(_redraw);
	ORBLIT_VIRTUAL_BIND(_get_handle_name, "id", "secondary");
	ORBLIT_VIRTUAL_BIND(_is_handle_highlighted, "id", "secondary");

	ORBLIT_VIRTUAL_BIND(_get_handle_value, "id", "secondary");
	ORBLIT_VIRTUAL_BIND(_begin_handle_action, "id", "secondary");
	ORBLIT_VIRTUAL_BIND(_set_handle, "id", "secondary", "camera", "point");
	ORBLIT_VIRTUAL_BIND(_commit_handle, "id", "secondary", "restore", "cancel");

	ORBLIT_VIRTUAL_BIND(_subgizmos_intersect_ray, "camera", "point");
	ORBLIT_VIRTUAL_BIND(_subgizmos_intersect_frustum, "camera", "frustum");
	ORBLIT_VIRTUAL_BIND(_set_subgizmo_transform, "id", "transform");
	ORBLIT_VIRTUAL_BIND(_get_subgizmo_transform, "id");
	ORBLIT_VIRTUAL_BIND(_commit_subgizmos, "ids", "restores", "cancel");
}

EditorEntity3DGizmo::EditorEntity3DGizmo() {
	valid = false;
	billboard_handle = false;
	hidden = false;
	selected = false;
	spatial_node = nullptr;
	gizmo_plugin = nullptr;
	selectable_icon_size = -1.0f;
}

EditorEntity3DGizmo::~EditorEntity3DGizmo() {
	if (gizmo_plugin != nullptr) {
		gizmo_plugin->unregister_gizmo(this);
	}
	clear();
}

/////

void EditorEntity3DGizmoPlugin::create_material(const String &in_name_arg, const Color &in_color, bool in_billboard, bool in_on_top, bool in_use_vertex_color) {
	Color instantiated_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/instantiated");

	Vector<Ref<StandardMaterial3D>> mats;

	for (int i = 0; i < 4; i++) {
		bool selected = i % 2 == 1;
		bool instantiated = i < 2;

		Ref<StandardMaterial3D> material = Ref<StandardMaterial3D>(heap_new(StandardMaterial3D));

		Color color = instantiated ? instantiated_color : in_color;

		if (!selected) {
			color.a *= 0.3;
		}

		material->set_albedo(color);
		material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
		material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
		material->set_render_priority(StandardMaterial3D::RENDER_PRIORITY_MIN + 1);
		material->set_cull_mode(StandardMaterial3D::CULL_DISABLED);
		material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);

		if (in_use_vertex_color) {
			material->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
			material->set_flag(StandardMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
		}

		if (in_billboard) {
			material->set_billboard_mode(StandardMaterial3D::BILLBOARD_ENABLED);
		}

		if (in_on_top && selected) {
			material->set_on_top_of_alpha();
		}

		mats.push_back(material);
	}

	materials[in_name_arg] = mats;
}

void EditorEntity3DGizmoPlugin::create_icon_material(const String &in_name_arg, const Ref<Texture2D> &in_texture, bool in_on_top, const Color &in_albedo) {
	Color instantiated_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/instantiated");

	Vector<Ref<StandardMaterial3D>> icons;

	for (int i = 0; i < 4; i++) {
		bool selected = i % 2 == 1;
		bool instantiated = i < 2;

		Ref<StandardMaterial3D> icon = Ref<StandardMaterial3D>(heap_new(StandardMaterial3D));

		Color color = instantiated ? instantiated_color : in_albedo;

		if (!selected) {
			color.r *= 0.6;
			color.g *= 0.6;
			color.b *= 0.6;
		}

		icon->set_albedo(color);

		icon->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
		icon->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		icon->set_flag(StandardMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
		icon->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
		icon->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA_SCISSOR);
		icon->set_alpha_scissor_threshold(0.1);
		icon->set_texture(StandardMaterial3D::TEXTURE_ALBEDO, in_texture);
		icon->set_flag(StandardMaterial3D::FLAG_FIXED_SIZE, true);
		icon->set_billboard_mode(StandardMaterial3D::BILLBOARD_ENABLED);
		icon->set_render_priority(StandardMaterial3D::RENDER_PRIORITY_MIN);

		if (in_on_top && selected) {
			icon->set_on_top_of_alpha();
		}

		icons.push_back(icon);
	}

	materials[in_name_arg] = icons;
}

void EditorEntity3DGizmoPlugin::create_handle_material(const String &in_name_arg, bool in_billboard, const Ref<Texture2D> &in_icon) {
	Ref<StandardMaterial3D> handle_material = Ref<StandardMaterial3D>(heap_new(StandardMaterial3D));

	handle_material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	handle_material->set_flag(StandardMaterial3D::FLAG_USE_POINT_SIZE, true);
	Ref<Texture2D> handle_t = in_icon.is_valid() ? in_icon : EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Editor3DHandle"), EditorStringName(EditorIcons));
	handle_material->set_point_size(handle_t->get_width());
	handle_material->set_texture(StandardMaterial3D::TEXTURE_ALBEDO, handle_t);
	handle_material->set_albedo(Color(1, 1, 1));
	handle_material->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	handle_material->set_flag(StandardMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
	handle_material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	handle_material->set_on_top_of_alpha();
	if (in_billboard) {
		handle_material->set_billboard_mode(StandardMaterial3D::BILLBOARD_ENABLED);
		handle_material->set_on_top_of_alpha();
	}
	handle_material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);

	materials[in_name_arg] = Vector<Ref<StandardMaterial3D>>();
	materials[in_name_arg].push_back(handle_material);
}

void EditorEntity3DGizmoPlugin::add_material(const String &in_name_arg, Ref<StandardMaterial3D> in_material) {
	materials[in_name_arg] = Vector<Ref<StandardMaterial3D>>();
	materials[in_name_arg].push_back(in_material);
}

Ref<StandardMaterial3D> EditorEntity3DGizmoPlugin::get_material(const String &in_name_arg, const Ref<EditorEntity3DGizmo> &in_gizmo) {
	RETURN_VALUE_IF(!materials.has(in_name_arg), Ref<StandardMaterial3D>());
	RETURN_VALUE_IF(materials[in_name_arg].is_empty(), Ref<StandardMaterial3D>());

	if (in_gizmo.is_null() || materials[in_name_arg].size() == 1) {
		return materials[in_name_arg][0];
	}

	int index = (in_gizmo->is_selected() ? 1 : 0) + (in_gizmo->is_editable() ? 2 : 0);

	Ref<StandardMaterial3D> mat = materials[in_name_arg][index];

	bool on_top_mat = mat->get_flag(StandardMaterial3D::FLAG_DISABLE_DEPTH_TEST);

	if (!on_top_mat && current_state == ON_TOP && in_gizmo->is_selected()) {
		mat = mat->duplicate();
		mat->set_flag(StandardMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
	}

	return mat;
}

String EditorEntity3DGizmoPlugin::get_gizmo_name() const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_get_gizmo_name, ret)) {
		return ret;
	}

	PRINT_WARNING_ONCE("A 3D editor gizmo has no name defined (it will appear as \"Unnamed Gizmo\" in the \"View > Gizmos\" menu). To resolve this, override the `_get_gizmo_name()` function to return a String in the script that extends EditorEntity3DGizmoPlugin.");
	return TTR("Unnamed Gizmo");
}

int EditorEntity3DGizmoPlugin::get_priority() const {
	int ret;
	if (ORBLIT_VIRTUAL_CALL(_get_priority, ret)) {
		return ret;
	}
	return 0;
}

Ref<EditorEntity3DGizmo> EditorEntity3DGizmoPlugin::get_gizmo(Entity3D *in_spatial) {
	if (get_script_instance() && get_script_instance()->has_method("_get_gizmo")) {
		return get_script_instance()->call("_get_gizmo", in_spatial);
	}

	Ref<EditorEntity3DGizmo> ref = create_gizmo(in_spatial);

	if (ref.is_null()) {
		return ref;
	}

	ref->set_plugin(this);
	ref->set_entity_3d(in_spatial);
	ref->set_hidden(current_state == HIDDEN);

	current_gizmos.insert(ref.ptr());
	return ref;
}

void EditorEntity3DGizmoPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_material", "name", "color", "billboard", "on_top", "use_vertex_color"), &EditorEntity3DGizmoPlugin::create_material, DEFVAL(false), DEFVAL(false), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("create_icon_material", "name", "texture", "on_top", "color"), &EditorEntity3DGizmoPlugin::create_icon_material, DEFVAL(false), DEFVAL(Color(1, 1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("create_handle_material", "name", "billboard", "texture"), &EditorEntity3DGizmoPlugin::create_handle_material, DEFVAL(false), DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("add_material", "name", "material"), &EditorEntity3DGizmoPlugin::add_material);

	ClassRegistry::bind_method(D_METHOD("get_material", "name", "gizmo"), &EditorEntity3DGizmoPlugin::get_material, DEFVAL(Ref<EditorEntity3DGizmo>()));

	ORBLIT_VIRTUAL_BIND(_has_gizmo, "for_node_3d");
	ORBLIT_VIRTUAL_BIND(_create_gizmo, "for_node_3d");

	ORBLIT_VIRTUAL_BIND(_get_gizmo_name);
	ORBLIT_VIRTUAL_BIND(_get_priority);
	ORBLIT_VIRTUAL_BIND(_can_be_hidden);
	ORBLIT_VIRTUAL_BIND(_is_selectable_when_hidden);
	ORBLIT_VIRTUAL_BIND(_can_commit_handle_on_click);

	ORBLIT_VIRTUAL_BIND(_redraw, "gizmo");
	ORBLIT_VIRTUAL_BIND(_get_handle_name, "gizmo", "handle_id", "secondary");
	ORBLIT_VIRTUAL_BIND(_is_handle_highlighted, "gizmo", "handle_id", "secondary");
	ORBLIT_VIRTUAL_BIND(_get_handle_value, "gizmo", "handle_id", "secondary");

	ORBLIT_VIRTUAL_BIND(_begin_handle_action, "gizmo", "handle_id", "secondary");
	ORBLIT_VIRTUAL_BIND(_set_handle, "gizmo", "handle_id", "secondary", "camera", "screen_pos");
	ORBLIT_VIRTUAL_BIND(_commit_handle, "gizmo", "handle_id", "secondary", "restore", "cancel");

	ORBLIT_VIRTUAL_BIND(_subgizmos_intersect_ray, "gizmo", "camera", "screen_pos");
	ORBLIT_VIRTUAL_BIND(_subgizmos_intersect_frustum, "gizmo", "camera", "frustum_planes");
	ORBLIT_VIRTUAL_BIND(_get_subgizmo_transform, "gizmo", "subgizmo_id");
	ORBLIT_VIRTUAL_BIND(_set_subgizmo_transform, "gizmo", "subgizmo_id", "transform");
	ORBLIT_VIRTUAL_BIND(_commit_subgizmos, "gizmo", "ids", "restores", "cancel");
}

bool EditorEntity3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	bool success = false;
	ORBLIT_VIRTUAL_CALL(_has_gizmo, in_spatial, success);
	return success;
}

Ref<EditorEntity3DGizmo> EditorEntity3DGizmoPlugin::create_gizmo(Entity3D *in_spatial) {
	Ref<EditorEntity3DGizmo> ret;
	if (ORBLIT_VIRTUAL_CALL(_create_gizmo, in_spatial, ret)) {
		return ret;
	}

	Ref<EditorEntity3DGizmo> ref;
	if (has_gizmo(in_spatial)) {
		ref.instantiate();
	}
	return ref;
}

bool EditorEntity3DGizmoPlugin::can_be_hidden() const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_can_be_hidden, ret);
	return ret;
}

bool EditorEntity3DGizmoPlugin::is_selectable_when_hidden() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_is_selectable_when_hidden, ret);
	return ret;
}

bool EditorEntity3DGizmoPlugin::can_commit_handle_on_click() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_can_commit_handle_on_click, ret);
	return ret;
}

void EditorEntity3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	ORBLIT_VIRTUAL_CALL(_redraw, in_gizmo);
}

bool EditorEntity3DGizmoPlugin::is_handle_highlighted(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_is_handle_highlighted, Ref<EditorEntity3DGizmo>(in_gizmo), in_id_arg, in_secondary, ret);
	return ret;
}

String EditorEntity3DGizmoPlugin::get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_handle_name, Ref<EditorEntity3DGizmo>(in_gizmo), in_id_arg, in_secondary, ret);
	return ret;
}

Variant EditorEntity3DGizmoPlugin::get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	Variant ret;
	ORBLIT_VIRTUAL_CALL(_get_handle_value, Ref<EditorEntity3DGizmo>(in_gizmo), in_id_arg, in_secondary, ret);
	return ret;
}

void EditorEntity3DGizmoPlugin::begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) {
	ORBLIT_VIRTUAL_CALL(_begin_handle_action, Ref<EditorEntity3DGizmo>(in_gizmo), in_id_arg, in_secondary);
}

void EditorEntity3DGizmoPlugin::set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) {
	ORBLIT_VIRTUAL_CALL(_set_handle, Ref<EditorEntity3DGizmo>(in_gizmo), in_id_arg, in_secondary, in_camera, in_point);
}

void EditorEntity3DGizmoPlugin::commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel) {
	ORBLIT_VIRTUAL_CALL(_commit_handle, Ref<EditorEntity3DGizmo>(in_gizmo), in_id_arg, in_secondary, in_restore, in_cancel);
}

int EditorEntity3DGizmoPlugin::subgizmos_intersect_ray(const EditorEntity3DGizmo *in_gizmo, Camera3D *in_camera, const Vector2 &in_point) const {
	int ret = -1;
	ORBLIT_VIRTUAL_CALL(_subgizmos_intersect_ray, Ref<EditorEntity3DGizmo>(in_gizmo), in_camera, in_point, ret);
	return ret;
}

Vector<int> EditorEntity3DGizmoPlugin::subgizmos_intersect_frustum(const EditorEntity3DGizmo *in_gizmo, const Camera3D *in_camera, const Vector<Plane> &in_frustum_arg) const {
	TypedArray<Plane> frustum;
	frustum.resize(in_frustum_arg.size());
	for (int i = 0; i < in_frustum_arg.size(); i++) {
		frustum[i] = in_frustum_arg[i];
	}
	Vector<int> ret;
	ORBLIT_VIRTUAL_CALL(_subgizmos_intersect_frustum, Ref<EditorEntity3DGizmo>(in_gizmo), in_camera, frustum, ret);
	return ret;
}

Transform3D EditorEntity3DGizmoPlugin::get_subgizmo_transform(const EditorEntity3DGizmo *in_gizmo, int in_id_arg) const {
	Transform3D ret;
	ORBLIT_VIRTUAL_CALL(_get_subgizmo_transform, Ref<EditorEntity3DGizmo>(in_gizmo), in_id_arg, ret);
	return ret;
}

void EditorEntity3DGizmoPlugin::set_subgizmo_transform(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, Transform3D in_transform) {
	ORBLIT_VIRTUAL_CALL(_set_subgizmo_transform, Ref<EditorEntity3DGizmo>(in_gizmo), in_id_arg, in_transform);
}

void EditorEntity3DGizmoPlugin::commit_subgizmos(const EditorEntity3DGizmo *in_gizmo, const Vector<int> &in_ids, const Vector<Transform3D> &in_restore, bool in_cancel) {
	TypedArray<Transform3D> restore;
	restore.resize(in_restore.size());
	for (int i = 0; i < in_restore.size(); i++) {
		restore[i] = in_restore[i];
	}

	ORBLIT_VIRTUAL_CALL(_commit_subgizmos, Ref<EditorEntity3DGizmo>(in_gizmo), in_ids, restore, in_cancel);
}

void EditorEntity3DGizmoPlugin::set_state(int in_state_arg) {
	current_state = in_state_arg;
	for (EditorEntity3DGizmo *current : current_gizmos) {
		current->set_hidden(current_state == HIDDEN);
	}
}

int EditorEntity3DGizmoPlugin::get_state() const {
	return current_state;
}

void EditorEntity3DGizmoPlugin::unregister_gizmo(EditorEntity3DGizmo *in_gizmo) {
	current_gizmos.erase(in_gizmo);
}

EditorEntity3DGizmoPlugin::EditorEntity3DGizmoPlugin() {
	current_state = VISIBLE;
}

EditorEntity3DGizmoPlugin::~EditorEntity3DGizmoPlugin() {
	for (EditorEntity3DGizmo *current : current_gizmos) {
		current->set_plugin(nullptr);
		current->get_entity_3d()->remove_gizmo(current);
	}
	if (Entity3DEditor::get_singleton()) {
		Entity3DEditor::get_singleton()->update_all_gizmos();
	}
}

//////
