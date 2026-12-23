/**************************************************************************/
/*  entity_spatial_editor_gizmo_registry.cpp                              */

#include "core/math/geometry_spatial.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/gizmos/audio_listener_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/audio_stream_player_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/camera_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/chain_ik_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/cpu_particles_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/decal_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/fog_volume_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/geometry_instance_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/gpu_particles_collision_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/gpu_particles_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/label_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/light_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/lightmap_gi_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/lightmap_probe_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/marker_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/mesh_instance_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/occluder_instance_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/particles_spatial_emission_shape_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/collision_object_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/collision_polygon_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/collision_shape_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/joint_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/physics_bone_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/ray_cast_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/shape_cast_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/soft_body_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/spring_arm_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/physics/vehicle_body_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/reflection_probe_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/spring_bone_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/sprite_base_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/two_bone_ik_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/visible_on_screen_notifier_spatial_gizmo_plugin.h"
#include "editor/scene/spatial/gizmos/voxel_gi_gizmo_plugin.h"
#include "scene/stage/stage.h"

namespace {

// Plugins with a higher priority come first. Plugins of the same priority are sorted by name.
struct PriorityOrder {
	bool operator()(const Ref<EditorEntity3DGizmoPlugin> &in_first, const Ref<EditorEntity3DGizmoPlugin> &in_second) const {
		if (in_first->get_priority() != in_second->get_priority()) {
			return in_first->get_priority() > in_second->get_priority();
		}
		return in_first->get_gizmo_name() < in_second->get_gizmo_name();
	}
};

struct NameOrder {
	bool operator()(const Ref<EditorEntity3DGizmoPlugin> &in_first, const Ref<EditorEntity3DGizmoPlugin> &in_second) const {
		return in_first->get_gizmo_name() < in_second->get_gizmo_name();
	}
};

// Returning false from the callback keeps the query going, so every node it reaches is collected.
struct NodeCollector {
	Vector<Entity3D *> nodes;

	bool operator()(void *in_data) {
		nodes.append(static_cast<Entity3D *>(in_data));
		return false;
	}
};

// One plugin of each type is created and added in the order given.
template <typename... Plugins>
void add_plugins(Entity3DEditor *in_editor) {
	(in_editor->add_gizmo_plugin(Ref<Plugins>(heap_new(Plugins))), ...);
}

} // namespace

void Entity3DEditor::_register_all_gizmos() {
	add_plugins<Camera3DGizmoPlugin, Light3DGizmoPlugin, AudioStreamPlayer3DGizmoPlugin, AudioListener3DGizmoPlugin,
			MeshInstance3DGizmoPlugin, OccluderInstance3DGizmoPlugin, SpriteBase3DGizmoPlugin, Label3DGizmoPlugin,
			GeometryInstance3DGizmoPlugin, Marker3DGizmoPlugin, SpringBoneCollision3DGizmoPlugin,
			SpringBoneSimulator3DGizmoPlugin, VisibleOnScreenNotifier3DGizmoPlugin, GPUParticles3DGizmoPlugin,
			GPUParticlesCollision3DGizmoPlugin, Particles3DEmissionShapeGizmoPlugin, CPUParticles3DGizmoPlugin,
			ReflectionProbeGizmoPlugin, DecalGizmoPlugin, VoxelGIGizmoPlugin, LightmapGIGizmoPlugin,
			LightmapProbeGizmoPlugin, FogVolumeGizmoPlugin, TwoBoneIK3DGizmoPlugin, ChainIK3DGizmoPlugin>(this);
	add_plugins<CollisionObject3DGizmoPlugin, CollisionShape3DGizmoPlugin, CollisionPolygon3DGizmoPlugin,
			Joint3DGizmoPlugin, SoftBody3DGizmoPlugin, ShapeCast3DGizmoPlugin, SpringArm3DGizmoPlugin,
			PhysicalBone3DGizmoPlugin, VehicleWheel3DGizmoPlugin, RayCast3DGizmoPlugin>(this);
}

void Entity3DEditor::add_gizmo_plugin(Ref<EditorEntity3DGizmoPlugin> in_plugin) {
	RETURN_IF(in_plugin.is_null());

	gizmo_plugins_by_priority.push_back(in_plugin);
	gizmo_plugins_by_priority.sort_custom<PriorityOrder>();

	gizmo_plugins_by_name.push_back(in_plugin);
	gizmo_plugins_by_name.sort_custom<NameOrder>();

	_update_gizmos_menu();
}

void Entity3DEditor::remove_gizmo_plugin(Ref<EditorEntity3DGizmoPlugin> in_plugin) {
	gizmo_plugins_by_priority.erase(in_plugin);
	gizmo_plugins_by_name.erase(in_plugin);
	_update_gizmos_menu();
}

void Entity3DEditor::_request_gizmo(Object *in_obj) {
	Entity3D *node = Object::cast_to<Entity3D>(in_obj);
	if (!node) {
		return;
	}

	// Only nodes of the edited scene get gizmos, not the ones the editor creates for itself.
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	const bool in_edited_scene = edited_scene && (node == edited_scene || (node->get_owner() && edited_scene->is_ancestor_of(node)));
	if (!in_edited_scene) {
		return;
	}

	const bool is_selected = (node == selected);
	for (int i = 0; i < gizmo_plugins_by_priority.size(); ++i) {
		const Ref<EditorEntity3DGizmo> node_gizmo = gizmo_plugins_by_priority[i]->get_gizmo(node);
		if (node_gizmo.is_null()) {
			continue;
		}
		node->add_gizmo(node_gizmo);
		if (is_selected != node_gizmo->is_selected()) {
			node_gizmo->set_selected(is_selected);
		}
	}
	if (!node->get_gizmos().is_empty()) {
		node->update_gizmos();
	}
}

void Entity3DEditor::_request_gizmo_for_id(ObjectID in_id_arg) {
	Entity3D *node = ObjectRegistry::get_instance<Entity3D>(in_id_arg);
	if (node) {
		_request_gizmo(node);
	}
}

DynamicBVH::ID Entity3DEditor::insert_gizmo_bvh_node(Entity3D *in_node_arg, const AABB &in_aabb_arg) {
	return gizmo_bvh.insert(in_aabb_arg, in_node_arg);
}

void Entity3DEditor::update_gizmo_bvh_node(DynamicBVH::ID in_id_arg, const AABB &in_aabb_arg) {
	gizmo_bvh.update(in_id_arg, in_aabb_arg);
	gizmo_bvh_needs_optimization = true;
}

void Entity3DEditor::remove_gizmo_bvh_node(DynamicBVH::ID in_id_arg) {
	gizmo_bvh.remove(in_id_arg);
}

Vector<Entity3D *> Entity3DEditor::gizmo_bvh_ray_query(const Vector3 &in_ray_start, const Vector3 &in_ray_end) {
	NodeCollector collector;
	gizmo_bvh.ray_query(in_ray_start, in_ray_end, collector);
	return collector.nodes;
}

Vector<Entity3D *> Entity3DEditor::gizmo_bvh_frustum_query(const Vector<Plane> &in_frustum_arg) {
	const Vector<Vector3> corners = Geometry3D::compute_convex_mesh_points(&in_frustum_arg[0], in_frustum_arg.size());

	NodeCollector collector;
	gizmo_bvh.convex_query(in_frustum_arg.ptr(), in_frustum_arg.size(), corners.ptr(), corners.size(), collector);
	return collector.nodes;
}
