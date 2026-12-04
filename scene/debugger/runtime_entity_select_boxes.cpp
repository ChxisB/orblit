/**************************************************************************/
/*  runtime_entity_select_boxes.cpp                                       */

#ifdef DEBUG_ENABLED

#include "scene/debugger/runtime_entity_select.h"

#ifndef SPATIAL_DISABLED

#include "scene/debugger/selection_geometry.h"
#include "scene/resources/surface_tool.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/spatial/physics/collision_shape_spatial.h"
#endif

// The edges of a unit cube. Without the depth test a hidden box still shows.
static Ref<ArrayMesh> _runtime_select_box_mesh(const Color &in_color, bool in_depth_test) {
	Ref<SurfaceTool> surface = heap_new(SurfaceTool);
	surface->begin(Mesh::PRIMITIVE_LINES);
	const AABB cube(Vector3(), Vector3(1, 1, 1));
	for (int i = 0; i < 12; i++) {
		Vector3 from;
		Vector3 to;
		cube.get_edge(i, from, to);
		surface->add_vertex(from);
		surface->add_vertex(to);
	}

	Ref<StandardMaterial3D> material = heap_new(StandardMaterial3D);
	material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	material->set_flag(StandardMaterial3D::FLAG_DISABLE_DEPTH_TEST, !in_depth_test);
	material->set_albedo(in_color);
	material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	surface->set_material(material);
	return surface->commit();
}

static RID _runtime_select_box_instance(const Ref<ArrayMesh> &in_mesh, RID in_scenario) {
	RenderingSystem *rs = RS::get_singleton();
	const RID instance = rs->instance_create2(in_mesh->get_rid(), in_scenario);
	rs->instance_geometry_set_cast_shadows_setting(instance, RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF);
	rs->instance_geometry_set_flag(instance, RenderingSystemEnums::INSTANCE_FLAG_IGNORE_OCCLUSION_CULLING, true);
	rs->instance_geometry_set_flag(instance, RenderingSystemEnums::INSTANCE_FLAG_USE_BAKED_LIGHT, false);
	return instance;
}

static void _runtime_select_place_instance(RID in_instance, const Transform3D &in_xform, bool in_visible) {
	RS::get_singleton()->instance_set_visible(in_instance, in_visible);
	RS::get_singleton()->instance_set_transform(in_instance, in_xform);
}

// What a box wraps: the mesh or debug shape of the node, else a unit cube.
static AABB _runtime_select_bounds(Entity3D *in_node) {
	const VisualInstance3D *visual = Object::cast_to<VisualInstance3D>(in_node);
	if (visual) {
		return visual->get_aabb();
	}
#ifndef PHYSICS_SPATIAL_DISABLED
	CollisionShape3D *collision_shape = Object::cast_to<CollisionShape3D>(in_node);
	if (collision_shape) {
		const Ref<Shape3D> shape = collision_shape->get_shape();
		if (shape.is_valid()) {
			return shape->get_debug_mesh()->get_aabb();
		}
	}
#endif // PHYSICS_SPATIAL_DISABLED
	return AABB(Vector3(-0.5, -0.5, -0.5), Vector3(1, 1, 1));
}

RuntimeEntitySelect::SelectionBox::~SelectionBox() {
	if (instances[0].is_valid()) {
		for (const RID &instance : instances) {
			RS::get_singleton()->free_rid(instance);
		}
		for (const RID &instance : xray_instances) {
			RS::get_singleton()->free_rid(instance);
		}
	}
}

void RuntimeEntitySelect::_create_box_meshes(const Color &in_color) {
	sbox_mesh = _runtime_select_box_mesh(in_color, true);
	sbox_mesh_xray = _runtime_select_box_mesh(in_color * Color(1, 1, 1, 0.15), false);
}

Ref<RuntimeEntitySelect::SelectionBox> RuntimeEntitySelect::_create_selection_box(RID in_scenario) const {
	Ref<SelectionBox> box;
	box.instantiate();
	for (RID &instance : box->instances) {
		instance = _runtime_select_box_instance(sbox_mesh, in_scenario);
	}
	for (RID &instance : box->xray_instances) {
		instance = _runtime_select_box_instance(sbox_mesh_xray, in_scenario);
	}
	return box;
}

// Keeps the box a node already has, or makes one.
void RuntimeEntitySelect::_box_3d_node(Entity *in_node, HashMap<ObjectID, Ref<SelectionBox>> &r_boxes) const {
	const Entity3D *node = Object::cast_to<Entity3D>(in_node);
	if (!node || !node->is_inside_world()) {
		return;
	}

	const ObjectID id = node->get_instance_id();
	if (selected_3d_nodes.has(id)) {
		r_boxes[id] = selected_3d_nodes[id];
	} else if (sbox_mesh.is_valid() && sbox_mesh_xray.is_valid()) {
		r_boxes[id] = _create_selection_box(node->get_world_3d()->get_scenario());
	}
}

void RuntimeEntitySelect::_update_selection_boxes() {
	for (const KeyValue<ObjectID, Ref<SelectionBox>> &kv : selected_3d_nodes) {
		Entity3D *node = ObjectRegistry::get_instance<Entity3D>(kv.key);
		if (!node->is_inside_stage()) {
			continue;
		}

		const Transform3D global = node->get_global_transform();
		// Not quite the identity: the box has always taken in this rounding.
		const AABB bounds = (global.affine_inverse() * global).xform(_runtime_select_bounds(node));
		SelectionBox &box = **kv.value;
		if (global == box.transform && bounds == box.bounds) {
			continue;
		}
		box.transform = global;
		box.bounds = bounds;

		const Transform3D xforms[2] = {
			SelectionGeometry::box_transform(global, bounds, 0.005),
			SelectionGeometry::box_transform(global, bounds, 0.01),
		};
		for (int i = 0; i < 2; i++) {
			_runtime_select_place_instance(box.instances[i], xforms[i], selection_visible);
			_runtime_select_place_instance(box.xray_instances[i], xforms[i], selection_visible);
		}
	}
}

#endif // SPATIAL_DISABLED

#endif // DEBUG_ENABLED
