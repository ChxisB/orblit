/**************************************************************************/
/*  entity_spatial_editor_floor_snap.cpp                                  */

#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_panel_rules.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/physics_body_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "scene/stage/stage.h"
#include "systems/physics_spatial/physics_system_spatial_types.h"

namespace {

// The farthest a node is dropped. A floor below this has no effect.
constexpr float MAX_FLOOR_DROP = 500.0;

template <typename T>
void collect_nodes_of_type(Entity *in_root, HashSet<T *> &r_found) {
	T *match = Entity::cast_to<T>(in_root);
	if (match) {
		r_found.insert(match);
	}
	for (int i = 0; i < in_root->get_child_count(); i++) {
		collect_nodes_of_type<T>(in_root->get_child(i), r_found);
	}
}

// The ray must not hit the node that is being moved, nor anything that belongs to it.
HashSet<RID> collect_body_rids(Entity *in_root) {
	HashSet<PhysicsBody3D *> bodies;
	collect_nodes_of_type<PhysicsBody3D>(in_root, bodies);

	HashSet<RID> rids;
	for (const PhysicsBody3D *body : bodies) {
		rids.insert(body->get_rid());
	}
	return rids;
}

struct FloorTarget {
	Entity3D *node = nullptr;
	EntityPanelRules::FloorProbe probe;
};

EntityPanelRules::FloorProbe probe_node_bounds(Entity3D *in_node) {
	HashSet<CollisionShape3D *> shapes;
	collect_nodes_of_type<CollisionShape3D>(in_node, shapes);
	HashSet<VisualInstance3D *> visuals;
	collect_nodes_of_type<VisualInstance3D>(in_node, visuals);

	Vector<EntityPanelRules::ShapeBounds> collision;
	for (const CollisionShape3D *shape : shapes) {
		EntityPanelRules::ShapeBounds entry;
		entry.valid = shape->get_shape().is_valid();
		if (entry.valid) {
			entry.bounds = shape->get_global_transform().xform(shape->get_shape()->get_debug_mesh()->get_aabb());
		}
		collision.push_back(entry);
	}

	Vector<AABB> visual;
	for (const VisualInstance3D *instance : visuals) {
		visual.push_back(instance->get_global_transform().xform(instance->get_aabb()));
	}

	return EntityPanelRules::plan_floor_probe(collision, visual, in_node->get_global_transform().origin);
}

bool cast_floor_ray(PhysicsDirectSpaceState3D *in_space, const FloorTarget &in_target, PS3DT::RayResult &r_hit) {
	PS3DT::RayParameters ray;
	ray.from = in_target.probe.from;
	ray.to = ray.from - Vector3(0.0, MAX_FLOOR_DROP, 0.0);
	ray.exclude = collect_body_rids(in_target.node);
	return in_space->intersect_ray(ray, r_hit);
}

} // namespace

void Entity3DEditor::snap_selected_nodes_to_floor() {
	do_snap_selected_nodes_to_floor = true;
}

void Entity3DEditor::_snap_selected_nodes_to_floor() {
	Vector<FloorTarget> targets;
	for (Entity *entity : editor_selection->get_top_selected_node_list()) {
		Entity3D *node = Object::cast_to<Entity3D>(entity);
		if (node) {
			FloorTarget target;
			target.node = node;
			target.probe = probe_node_bounds(node);
			targets.push_back(target);
		}
	}
	if (targets.is_empty()) {
		return;
	}

	PhysicsDirectSpaceState3D *space = get_stage()->get_root()->get_world_3d()->get_direct_space_state();
	PS3DT::RayResult hit;

	// The undo action is only recorded when at least one node has a floor below it.
	bool any_floor = false;
	for (const FloorTarget &target : targets) {
		if (cast_floor_ray(space, target, hit)) {
			any_floor = true;
			break;
		}
	}
	if (!any_floor) {
		EditorNode::get_singleton()->show_warning(TTR("Couldn't find a solid floor to snap the selection to."));
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Snap Nodes to Floor"));
	for (const FloorTarget &target : targets) {
		if (!cast_floor_ray(space, target, hit)) {
			continue;
		}
		Transform3D dropped = target.node->get_global_transform();
		dropped.origin.y = hit.position.y;
		dropped.origin = dropped.origin - Vector3(0, target.probe.origin_height, 0);

		Entity3D *parent = target.node->get_parent_entity_3d();
		const Transform3D local = parent ? parent->get_global_transform().affine_inverse() * dropped : dropped;
		undo_redo->add_do_method(target.node, "set_transform", local);
		undo_redo->add_undo_method(target.node, "set_transform", target.node->get_transform());
	}
	undo_redo->commit_action();
}
