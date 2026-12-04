/**************************************************************************/
/*  collision_polygon_spatial_gizmo_plugin.cpp                                 */

#include "collision_polygon_spatial_gizmo_plugin.h"

#include "core/math/geometry_planar.h"
#include "scene/spatial/physics/collision_polygon_spatial.h"

CollisionPolygon3DGizmoPlugin::CollisionPolygon3DGizmoPlugin() {
	create_collision_material("shape_material", 2.0);
	create_collision_material("shape_material_arraymesh", 0.0625);

	create_collision_material("shape_material_disabled", 0.0625);
	create_collision_material("shape_material_arraymesh_disabled", 0.015625);
}

void CollisionPolygon3DGizmoPlugin::create_collision_material(const String &in_name_arg, float in_alpha) {
	Vector<Ref<StandardMaterial3D>> mats;

	const Color collision_color(1.0, 1.0, 1.0, in_alpha);

	for (int i = 0; i < 4; i++) {
		bool instantiated = i < 2;

		Ref<StandardMaterial3D> material;
		material.instantiate();

		Color color = collision_color;
		color.a *= instantiated ? 0.25 : 1.0;

		material->set_albedo(color);
		material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
		material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
		material->set_render_priority(StandardMaterial3D::RENDER_PRIORITY_MIN + 1);
		material->set_cull_mode(StandardMaterial3D::CULL_BACK);
		material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
		material->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		material->set_flag(StandardMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);

		mats.push_back(material);
	}

	materials[in_name_arg] = mats;
}

bool CollisionPolygon3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<CollisionPolygon3D>(in_spatial) != nullptr;
}

String CollisionPolygon3DGizmoPlugin::get_gizmo_name() const {
	return "CollisionPolygon3D";
}

int CollisionPolygon3DGizmoPlugin::get_priority() const {
	return -1;
}

void CollisionPolygon3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	CollisionPolygon3D *polygon = Object::cast_to<CollisionPolygon3D>(in_gizmo->get_entity_3d());

	in_gizmo->clear();

	const Ref<StandardMaterial3D> material =
			get_material(!polygon->is_disabled() ? "shape_material" : "shape_material_disabled", in_gizmo);
	const Ref<StandardMaterial3D> material_arraymesh =
			get_material(!polygon->is_disabled() ? "shape_material_arraymesh" : "shape_material_arraymesh_disabled", in_gizmo);

	const Color collision_color = polygon->is_disabled() ? Color(1.0, 1.0, 1.0, 0.75) : polygon->get_debug_color();

	Vector<Vector2> points = polygon->get_polygon();
	float depth = polygon->get_depth() * 0.5;

	Vector<Vector3> lines;
	const int points_size = points.size();

	for (int i = 0; i < points_size; i++) {
		int n = (i + 1) % points_size;
		lines.push_back(Vector3(points[i].x, points[i].y, depth));
		lines.push_back(Vector3(points[n].x, points[n].y, depth));
		lines.push_back(Vector3(points[i].x, points[i].y, -depth));
		lines.push_back(Vector3(points[n].x, points[n].y, -depth));
		lines.push_back(Vector3(points[i].x, points[i].y, depth));
		lines.push_back(Vector3(points[i].x, points[i].y, -depth));
	}

	if (polygon->get_debug_fill_enabled()) {
		Ref<ArrayMesh> array_mesh;
		array_mesh.instantiate();

		Vector<Vector3> verts;
		Vector<Color> colors;
		Vector<int> indices;

		// Determine orientation of the 2D polygon's vertices to determine
		// which direction to draw outer polygons.
		float signed_area = 0.0f;
		for (int i = 0; i < points_size; i++) {
			const int j = (i + 1) % points_size;
			signed_area += points[i].x * points[j].y - points[j].x * points[i].y;
		}

		// Generate triangles for the sides of the extruded polygon.
		for (int i = 0; i < points_size; i++) {
			verts.push_back(Vector3(points[i].x, points[i].y, depth));
			verts.push_back(Vector3(points[i].x, points[i].y, -depth));

			colors.push_back(collision_color);
			colors.push_back(collision_color);
		}

		const int verts_size = verts.size();
		for (int i = 0; i < verts_size; i += 2) {
			const int j = (i + 1) % verts_size;
			const int k = (i + 2) % verts_size;
			const int l = (i + 3) % verts_size;

			indices.push_back(i);
			if (signed_area < 0) {
				indices.push_back(j);
				indices.push_back(k);
			} else {
				indices.push_back(k);
				indices.push_back(j);
			}

			indices.push_back(j);
			if (signed_area < 0) {
				indices.push_back(l);
				indices.push_back(k);
			} else {
				indices.push_back(k);
				indices.push_back(l);
			}
		}

		Vector<Vector<Vector2>> decomp = Geometry2D::decompose_polygon_in_convex(polygon->get_polygon());

		// Generate triangles for the bottom cap of the extruded polygon.
		for (int i = 0; i < decomp.size(); i++) {
			Vector<Vector3> cap_verts_bottom;
			Vector<Color> cap_colours_bottom;
			Vector<int> cap_indices_bottom;

			const int index_offset = verts.size();

			const Vector<Vector2> &convex = decomp[i];
			const int convex_size = convex.size();

			for (int j = 0; j < convex_size; j++) {
				cap_verts_bottom.push_back(Vector3(convex[j].x, convex[j].y, -depth));
				cap_colours_bottom.push_back(collision_color);
			}

			if (convex_size >= 3) {
				for (int j = 1; j < convex_size; j++) {
					const int k = (j + 1) % convex_size;

					cap_indices_bottom.push_back(index_offset + 0);
					cap_indices_bottom.push_back(index_offset + j);
					cap_indices_bottom.push_back(index_offset + k);
				}
			}
			verts.append_array(cap_verts_bottom);
			colors.append_array(cap_colours_bottom);
			indices.append_array(cap_indices_bottom);
		}

		// Generate triangles for the top cap of the extruded polygon.
		for (int i = 0; i < decomp.size(); i++) {
			Vector<Vector3> cap_verts_top;
			Vector<Color> cap_colours_top;
			Vector<int> cap_indices_top;

			const int index_offset = verts.size();

			const Vector<Vector2> &convex = decomp[i];
			const int convex_size = convex.size();

			for (int j = 0; j < convex_size; j++) {
				cap_verts_top.push_back(Vector3(convex[j].x, convex[j].y, depth));
				cap_colours_top.push_back(collision_color);
			}

			if (convex_size >= 3) {
				for (int j = 1; j < convex_size; j++) {
					const int k = (j + 1) % convex_size;

					cap_indices_top.push_back(index_offset + k);
					cap_indices_top.push_back(index_offset + j);
					cap_indices_top.push_back(index_offset + 0);
				}
			}
			verts.append_array(cap_verts_top);
			colors.append_array(cap_colours_top);
			indices.append_array(cap_indices_top);
		}

		Array a;
		a.resize(Mesh::ARRAY_MAX);
		a[RenderingSystemEnums::ARRAY_VERTEX] = verts;
		a[RenderingSystemEnums::ARRAY_COLOR] = colors;
		a[RenderingSystemEnums::ARRAY_INDEX] = indices;
		array_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, a);

		in_gizmo->add_mesh(array_mesh, material_arraymesh);
	}

	in_gizmo->add_lines(lines, material, false, collision_color);
	in_gizmo->add_collision_segments(lines);
}
