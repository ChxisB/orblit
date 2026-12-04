/**************************************************************************/
/*  skeleton_modification_planar_jiggle.cpp                                   */

#include "skeleton_modification_planar_jiggle.h"

#include "core/object/class_registry.h"
#include "scene/planar/skeleton_planar.h"
#include "scene/resources/world_planar.h"

#ifndef PHYSICS_PLANAR_DISABLED
#include "systems/physics_planar/physics_system_planar.h"
#endif // PHYSICS_PLANAR_DISABLED

bool SkeletonModification2DJiggle::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("joint_data/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, jiggle_data_chain.size(), false);

		if (what == "bone2d_node") {
			set_jiggle_joint_bone2d_node(which, in_value);
		} else if (what == "bone_index") {
			set_jiggle_joint_bone_index(which, in_value);
		} else if (what == "override_defaults") {
			set_jiggle_joint_override(which, in_value);
		} else if (what == "stiffness") {
			set_jiggle_joint_stiffness(which, in_value);
		} else if (what == "mass") {
			set_jiggle_joint_mass(which, in_value);
		} else if (what == "damping") {
			set_jiggle_joint_damping(which, in_value);
		} else if (what == "use_gravity") {
			set_jiggle_joint_use_gravity(which, in_value);
		} else if (what == "gravity") {
			set_jiggle_joint_gravity(which, in_value);
		} else {
			return false;
		}
	} else if (path == "use_colliders") {
		set_use_colliders(in_value);
	} else if (path == "collision_mask") {
		set_collision_mask(in_value);
	} else {
		return false;
	}
	return true;
}

bool SkeletonModification2DJiggle::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("joint_data/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, jiggle_data_chain.size(), false);

		if (what == "bone2d_node") {
			out_ret = get_jiggle_joint_bone2d_node(which);
		} else if (what == "bone_index") {
			out_ret = get_jiggle_joint_bone_index(which);
		} else if (what == "override_defaults") {
			out_ret = get_jiggle_joint_override(which);
		} else if (what == "stiffness") {
			out_ret = get_jiggle_joint_stiffness(which);
		} else if (what == "mass") {
			out_ret = get_jiggle_joint_mass(which);
		} else if (what == "damping") {
			out_ret = get_jiggle_joint_damping(which);
		} else if (what == "use_gravity") {
			out_ret = get_jiggle_joint_use_gravity(which);
		} else if (what == "gravity") {
			out_ret = get_jiggle_joint_gravity(which);
		} else {
			return false;
		}
	} else if (path == "use_colliders") {
		out_ret = get_use_colliders();
	} else if (path == "collision_mask") {
		out_ret = get_collision_mask();
	} else {
		return false;
	}
	return true;
}

void SkeletonModification2DJiggle::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	in_list_arg->push_back(PropertyInfo(Variant::BOOL, "use_colliders", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT));
	if (use_colliders) {
		in_list_arg->push_back(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS, "", PROPERTY_USAGE_DEFAULT));
	}

	for (int i = 0; i < jiggle_data_chain.size(); i++) {
		String base_string = "joint_data/" + itos(i) + "/";

		in_list_arg->push_back(PropertyInfo(Variant::INT, base_string + "bone_index", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT));
		in_list_arg->push_back(PropertyInfo(Variant::ENTITY_PATH, base_string + "bone2d_node", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Bone2D", PROPERTY_USAGE_DEFAULT));
		in_list_arg->push_back(PropertyInfo(Variant::BOOL, base_string + "override_defaults", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT));

		if (jiggle_data_chain[i].override_defaults) {
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, base_string + "stiffness", PROPERTY_HINT_RANGE, "0, 1000, 0.01", PROPERTY_USAGE_DEFAULT));
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, base_string + "mass", PROPERTY_HINT_RANGE, "0.001,1000,0.001,or_greater,exp,suffix:kg", PROPERTY_USAGE_DEFAULT));
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, base_string + "damping", PROPERTY_HINT_RANGE, "0, 1, 0.01", PROPERTY_USAGE_DEFAULT));
			in_list_arg->push_back(PropertyInfo(Variant::BOOL, base_string + "use_gravity", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT));
			if (jiggle_data_chain[i].use_gravity) {
				in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, base_string + "gravity", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT));
			}
		}
	}
}

void SkeletonModification2DJiggle::_execute(float in_delta_arg) {
	RETURN_IF_MSG(!stack || !is_setup || stack->skeleton == nullptr,
			"Modification is not setup and therefore cannot execute!");
	if (!enabled) {
		return;
	}
	if (target_node_cache.is_null()) {
		PRINT_WARNING_ONCE("Target cache is out of date. Attempting to update...");
		update_target_cache();
		return;
	}
	Entity2D *target = ObjectRegistry::get_instance<Entity2D>(target_node_cache);
	if (!target || !target->is_inside_stage()) {
		PRINT_ERROR_ONCE("Target node is not in the scene tree. Cannot execute modification!");
		return;
	}

	for (int i = 0; i < jiggle_data_chain.size(); i++) {
		_execute_jiggle_joint(i, target, in_delta_arg);
	}
}

void SkeletonModification2DJiggle::_execute_jiggle_joint(int in_joint_idx, Entity2D *in_target, float in_delta_arg) {
	// Adopted from: https://wiki.unity3d.com/index.php/JiggleBone
	// With modifications by TwistedTwigleg.

	if (jiggle_data_chain[in_joint_idx].bone_idx <= -1 || jiggle_data_chain[in_joint_idx].bone_idx > stack->skeleton->get_bone_count()) {
		PRINT_ERROR_ONCE("Jiggle joint " + itos(in_joint_idx) + " bone index is invalid. Cannot execute modification on joint...");
		return;
	}

	if (jiggle_data_chain[in_joint_idx].bone2d_node_cache.is_null() && !jiggle_data_chain[in_joint_idx].bone2d_node.is_empty()) {
		PRINT_WARNING_ONCE("Bone2D cache for joint " + itos(in_joint_idx) + " is out of date. Updating...");
		jiggle_joint_update_bone2d_cache(in_joint_idx);
	}

	Bone2D *operation_bone = stack->skeleton->get_bone(jiggle_data_chain[in_joint_idx].bone_idx);
	if (!operation_bone) {
		PRINT_ERROR_ONCE("Jiggle joint " + itos(in_joint_idx) + " does not have a Bone2D node or it cannot be found!");
		return;
	}

	Transform2D operation_bone_trans = operation_bone->get_global_transform();
	Vector2 target_position = in_target->get_global_position();

	jiggle_data_chain.write[in_joint_idx].force = (target_position - jiggle_data_chain[in_joint_idx].dynamic_position) * jiggle_data_chain[in_joint_idx].stiffness * in_delta_arg;

	if (jiggle_data_chain[in_joint_idx].use_gravity) {
		jiggle_data_chain.write[in_joint_idx].force += jiggle_data_chain[in_joint_idx].gravity * in_delta_arg;
	}

	jiggle_data_chain.write[in_joint_idx].acceleration = jiggle_data_chain[in_joint_idx].force / jiggle_data_chain[in_joint_idx].mass;
	jiggle_data_chain.write[in_joint_idx].velocity += jiggle_data_chain[in_joint_idx].acceleration * (1 - jiggle_data_chain[in_joint_idx].damping);

	jiggle_data_chain.write[in_joint_idx].dynamic_position += jiggle_data_chain[in_joint_idx].velocity + jiggle_data_chain[in_joint_idx].force;
	jiggle_data_chain.write[in_joint_idx].dynamic_position += operation_bone_trans.get_origin() - jiggle_data_chain[in_joint_idx].last_position;
	jiggle_data_chain.write[in_joint_idx].last_position = operation_bone_trans.get_origin();

	// Collision detection/response
	if (use_colliders) {
		if (execution_mode == SkeletonModificationStack2D::EXECUTION_MODE::execution_mode_physics_process) {
			Ref<World2D> world_2d = stack->skeleton->get_world_2d();
			RETURN_IF(world_2d.is_null());
			PhysicsDirectSpaceState2D *space_state = PhysicsSystem2D::get_singleton()->space_get_direct_state(world_2d->get_space());
			PS2DT::RayResult ray_result;

			PS2DT::RayParameters ray_params;
			ray_params.from = operation_bone_trans.get_origin();
			ray_params.to = jiggle_data_chain[in_joint_idx].dynamic_position;
			ray_params.collision_mask = collision_mask;

			// Add exception support?
			bool ray_hit = space_state->intersect_ray(ray_params, ray_result);

			if (ray_hit) {
				jiggle_data_chain.write[in_joint_idx].dynamic_position = jiggle_data_chain[in_joint_idx].last_noncollision_position;
				jiggle_data_chain.write[in_joint_idx].acceleration = Vector2(0, 0);
				jiggle_data_chain.write[in_joint_idx].velocity = Vector2(0, 0);
			} else {
				jiggle_data_chain.write[in_joint_idx].last_noncollision_position = jiggle_data_chain[in_joint_idx].dynamic_position;
			}
		} else {
			PRINT_WARNING_ONCE("Jiggle 2D modifier: You cannot detect colliders without the stack mode being set to _step!");
		}
	}

	operation_bone->look_at(jiggle_data_chain[in_joint_idx].dynamic_position);
	operation_bone->rotate(-operation_bone->get_bone_angle());
	stack->skeleton->set_bone_local_pose_override(jiggle_data_chain[in_joint_idx].bone_idx, operation_bone->get_transform(), stack->strength, true);
}

void SkeletonModification2DJiggle::_update_jiggle_joint_data() {
	for (int i = 0; i < jiggle_data_chain.size(); i++) {
		if (!jiggle_data_chain[i].override_defaults) {
			set_jiggle_joint_stiffness(i, stiffness);
			set_jiggle_joint_mass(i, mass);
			set_jiggle_joint_damping(i, damping);
			set_jiggle_joint_use_gravity(i, use_gravity);
			set_jiggle_joint_gravity(i, gravity);
		}
	}
}

void SkeletonModification2DJiggle::_setup_modification(SkeletonModificationStack2D *in_stack) {
	stack = in_stack;

	if (stack) {
		is_setup = true;

		if (stack->skeleton) {
			for (int i = 0; i < jiggle_data_chain.size(); i++) {
				int bone_idx = jiggle_data_chain[i].bone_idx;
				if (bone_idx > 0 && bone_idx < stack->skeleton->get_bone_count()) {
					Bone2D *bone2d_node = stack->skeleton->get_bone(bone_idx);
					jiggle_data_chain.write[i].dynamic_position = bone2d_node->get_global_position();
				}

				jiggle_joint_update_bone2d_cache(i);
			}
		}

		update_target_cache();
	}
}

void SkeletonModification2DJiggle::update_target_cache() {
	if (!is_setup || !stack) {
		if (is_setup) {
			PRINT_ERROR_ONCE("Cannot update target cache: modification is not properly setup!");
		}
		return;
	}

	target_node_cache = ObjectID();
	if (stack->skeleton) {
		if (stack->skeleton->is_inside_stage()) {
			if (stack->skeleton->has_entity(target_node)) {
				Entity *node = stack->skeleton->get_entity(target_node);
				RETURN_IF_MSG(!node || stack->skeleton == node,
						"Cannot update target cache: node is this modification's skeleton or cannot be found!");
				RETURN_IF_MSG(!node->is_inside_stage(),
						"Cannot update target cache: node is not in scene tree!");
				target_node_cache = node->get_instance_id();
			}
		}
	}
}

void SkeletonModification2DJiggle::jiggle_joint_update_bone2d_cache(int in_joint_idx) {
	RETURN_IF_BAD_INDEX_MSG(in_joint_idx, jiggle_data_chain.size(), "Cannot update bone2d cache: joint index out of range!");
	if (!is_setup || !stack) {
		if (is_setup) {
			PRINT_ERROR_ONCE("Cannot update Jiggle " + itos(in_joint_idx) + " Bone2D cache: modification is not properly setup!");
		}
		return;
	}

	jiggle_data_chain.write[in_joint_idx].bone2d_node_cache = ObjectID();
	if (stack->skeleton) {
		if (stack->skeleton->is_inside_stage()) {
			if (stack->skeleton->has_entity(jiggle_data_chain[in_joint_idx].bone2d_node)) {
				Entity *node = stack->skeleton->get_entity(jiggle_data_chain[in_joint_idx].bone2d_node);
				RETURN_IF_MSG(!node || stack->skeleton == node,
						"Cannot update Jiggle joint " + itos(in_joint_idx) + " Bone2D cache: node is this modification's skeleton or cannot be found!");
				RETURN_IF_MSG(!node->is_inside_stage(),
						"Cannot update Jiggle joint " + itos(in_joint_idx) + " Bone2D cache: node is not in scene tree!");
				jiggle_data_chain.write[in_joint_idx].bone2d_node_cache = node->get_instance_id();

				Bone2D *bone = Object::cast_to<Bone2D>(node);
				if (bone) {
					jiggle_data_chain.write[in_joint_idx].bone_idx = bone->get_index_in_skeleton();
				} else {
					RETURN_AFTER_ERROR_MSG("Jiggle joint " + itos(in_joint_idx) + " Bone2D cache: Nodepath to Bone2D is not a Bone2D node!");
				}
			}
		}
	}
}

void SkeletonModification2DJiggle::set_target_node(const EntityPath &in_target_node) {
	target_node = in_target_node;
	update_target_cache();
}

EntityPath SkeletonModification2DJiggle::get_target_node() const {
	return target_node;
}

void SkeletonModification2DJiggle::set_stiffness(float in_stiffness) {
	RETURN_IF_MSG(in_stiffness < 0, "Stiffness cannot be set to a negative value!");
	stiffness = in_stiffness;
	_update_jiggle_joint_data();
}

float SkeletonModification2DJiggle::get_stiffness() const {
	return stiffness;
}

void SkeletonModification2DJiggle::set_mass(float in_mass) {
	RETURN_IF_MSG(in_mass < 0, "Mass cannot be set to a negative value!");
	mass = in_mass;
	_update_jiggle_joint_data();
}

float SkeletonModification2DJiggle::get_mass() const {
	return mass;
}

void SkeletonModification2DJiggle::set_damping(float in_damping) {
	RETURN_IF_MSG(in_damping < 0, "Damping cannot be set to a negative value!");
	RETURN_IF_MSG(in_damping > 1, "Damping cannot be more than one!");
	damping = in_damping;
	_update_jiggle_joint_data();
}

float SkeletonModification2DJiggle::get_damping() const {
	return damping;
}

void SkeletonModification2DJiggle::set_use_gravity(bool in_use_gravity) {
	use_gravity = in_use_gravity;
	_update_jiggle_joint_data();
}

bool SkeletonModification2DJiggle::get_use_gravity() const {
	return use_gravity;
}

void SkeletonModification2DJiggle::set_gravity(Vector2 in_gravity) {
	gravity = in_gravity;
	_update_jiggle_joint_data();
}

Vector2 SkeletonModification2DJiggle::get_gravity() const {
	return gravity;
}

void SkeletonModification2DJiggle::set_use_colliders(bool in_use_colliders) {
	use_colliders = in_use_colliders;
	notify_property_list_changed();
}

bool SkeletonModification2DJiggle::get_use_colliders() const {
	return use_colliders;
}

void SkeletonModification2DJiggle::set_collision_mask(int in_mask_arg) {
	collision_mask = in_mask_arg;
}

int SkeletonModification2DJiggle::get_collision_mask() const {
	return collision_mask;
}

// Jiggle joint data functions
int SkeletonModification2DJiggle::get_jiggle_data_chain_length() {
	return jiggle_data_chain.size();
}

void SkeletonModification2DJiggle::set_jiggle_data_chain_length(int in_length_arg) {
	RETURN_IF(in_length_arg < 0);
	jiggle_data_chain.resize(in_length_arg);
	notify_property_list_changed();
}

void SkeletonModification2DJiggle::set_jiggle_joint_bone2d_node(int in_joint_idx, const EntityPath &in_target_node) {
	RETURN_IF_BAD_INDEX_MSG(in_joint_idx, jiggle_data_chain.size(), "Jiggle joint out of range!");
	jiggle_data_chain.write[in_joint_idx].bone2d_node = in_target_node;
	jiggle_joint_update_bone2d_cache(in_joint_idx);

	notify_property_list_changed();
}

EntityPath SkeletonModification2DJiggle::get_jiggle_joint_bone2d_node(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_joint_idx, jiggle_data_chain.size(), EntityPath(), "Jiggle joint out of range!");
	return jiggle_data_chain[in_joint_idx].bone2d_node;
}

void SkeletonModification2DJiggle::set_jiggle_joint_bone_index(int in_joint_idx, int in_bone_idx) {
	RETURN_IF_BAD_INDEX_MSG(in_joint_idx, jiggle_data_chain.size(), "Jiggle joint out of range!");
	RETURN_IF_MSG(in_bone_idx < 0, "Bone index is out of range: The index is too low!");

	if (is_setup) {
		if (stack->skeleton) {
			RETURN_IF_BAD_INDEX_MSG(in_bone_idx, stack->skeleton->get_bone_count(), "Passed-in Bone index is out of range!");
			jiggle_data_chain.write[in_joint_idx].bone_idx = in_bone_idx;
			jiggle_data_chain.write[in_joint_idx].bone2d_node_cache = stack->skeleton->get_bone(in_bone_idx)->get_instance_id();
			jiggle_data_chain.write[in_joint_idx].bone2d_node = stack->skeleton->get_path_to(stack->skeleton->get_bone(in_bone_idx));
		} else {
			PRINT_WARNING("Cannot verify the Jiggle joint " + itos(in_joint_idx) + " bone index for this modification...");
			jiggle_data_chain.write[in_joint_idx].bone_idx = in_bone_idx;
		}
	} else {
		jiggle_data_chain.write[in_joint_idx].bone_idx = in_bone_idx;
	}

	notify_property_list_changed();
}

int SkeletonModification2DJiggle::get_jiggle_joint_bone_index(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_joint_idx, jiggle_data_chain.size(), -1, "Jiggle joint out of range!");
	return jiggle_data_chain[in_joint_idx].bone_idx;
}

void SkeletonModification2DJiggle::set_jiggle_joint_override(int in_joint_idx, bool in_override) {
	RETURN_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size());
	jiggle_data_chain.write[in_joint_idx].override_defaults = in_override;
	_update_jiggle_joint_data();
	notify_property_list_changed();
}

bool SkeletonModification2DJiggle::get_jiggle_joint_override(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size(), false);
	return jiggle_data_chain[in_joint_idx].override_defaults;
}

void SkeletonModification2DJiggle::set_jiggle_joint_stiffness(int in_joint_idx, float in_stiffness) {
	RETURN_IF_MSG(in_stiffness < 0, "Stiffness cannot be set to a negative value!");
	RETURN_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size());
	jiggle_data_chain.write[in_joint_idx].stiffness = in_stiffness;
}

float SkeletonModification2DJiggle::get_jiggle_joint_stiffness(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size(), -1);
	return jiggle_data_chain[in_joint_idx].stiffness;
}

void SkeletonModification2DJiggle::set_jiggle_joint_mass(int in_joint_idx, float in_mass) {
	RETURN_IF_MSG(in_mass < 0, "Mass cannot be set to a negative value!");
	RETURN_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size());
	jiggle_data_chain.write[in_joint_idx].mass = in_mass;
}

float SkeletonModification2DJiggle::get_jiggle_joint_mass(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size(), -1);
	return jiggle_data_chain[in_joint_idx].mass;
}

void SkeletonModification2DJiggle::set_jiggle_joint_damping(int in_joint_idx, float in_damping) {
	RETURN_IF_MSG(in_damping < 0, "Damping cannot be set to a negative value!");
	RETURN_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size());
	jiggle_data_chain.write[in_joint_idx].damping = in_damping;
}

float SkeletonModification2DJiggle::get_jiggle_joint_damping(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size(), -1);
	return jiggle_data_chain[in_joint_idx].damping;
}

void SkeletonModification2DJiggle::set_jiggle_joint_use_gravity(int in_joint_idx, bool in_use_gravity) {
	RETURN_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size());
	jiggle_data_chain.write[in_joint_idx].use_gravity = in_use_gravity;
	notify_property_list_changed();
}

bool SkeletonModification2DJiggle::get_jiggle_joint_use_gravity(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size(), false);
	return jiggle_data_chain[in_joint_idx].use_gravity;
}

void SkeletonModification2DJiggle::set_jiggle_joint_gravity(int in_joint_idx, Vector2 in_gravity) {
	RETURN_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size());
	jiggle_data_chain.write[in_joint_idx].gravity = in_gravity;
}

Vector2 SkeletonModification2DJiggle::get_jiggle_joint_gravity(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint_idx, jiggle_data_chain.size(), Vector2(0, 0));
	return jiggle_data_chain[in_joint_idx].gravity;
}

void SkeletonModification2DJiggle::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_target_node", "target_nodepath"), &SkeletonModification2DJiggle::set_target_node);
	ClassRegistry::bind_method(D_METHOD("get_target_node"), &SkeletonModification2DJiggle::get_target_node);

	ClassRegistry::bind_method(D_METHOD("set_jiggle_data_chain_length", "length"), &SkeletonModification2DJiggle::set_jiggle_data_chain_length);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_data_chain_length"), &SkeletonModification2DJiggle::get_jiggle_data_chain_length);

	ClassRegistry::bind_method(D_METHOD("set_stiffness", "stiffness"), &SkeletonModification2DJiggle::set_stiffness);
	ClassRegistry::bind_method(D_METHOD("get_stiffness"), &SkeletonModification2DJiggle::get_stiffness);
	ClassRegistry::bind_method(D_METHOD("set_mass", "mass"), &SkeletonModification2DJiggle::set_mass);
	ClassRegistry::bind_method(D_METHOD("get_mass"), &SkeletonModification2DJiggle::get_mass);
	ClassRegistry::bind_method(D_METHOD("set_damping", "damping"), &SkeletonModification2DJiggle::set_damping);
	ClassRegistry::bind_method(D_METHOD("get_damping"), &SkeletonModification2DJiggle::get_damping);
	ClassRegistry::bind_method(D_METHOD("set_use_gravity", "use_gravity"), &SkeletonModification2DJiggle::set_use_gravity);
	ClassRegistry::bind_method(D_METHOD("get_use_gravity"), &SkeletonModification2DJiggle::get_use_gravity);
	ClassRegistry::bind_method(D_METHOD("set_gravity", "gravity"), &SkeletonModification2DJiggle::set_gravity);
	ClassRegistry::bind_method(D_METHOD("get_gravity"), &SkeletonModification2DJiggle::get_gravity);

	ClassRegistry::bind_method(D_METHOD("set_use_colliders", "use_colliders"), &SkeletonModification2DJiggle::set_use_colliders);
	ClassRegistry::bind_method(D_METHOD("get_use_colliders"), &SkeletonModification2DJiggle::get_use_colliders);
	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "collision_mask"), &SkeletonModification2DJiggle::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &SkeletonModification2DJiggle::get_collision_mask);

	// Jiggle joint data functions
	ClassRegistry::bind_method(D_METHOD("reset"), &SkeletonModification2DJiggle::reset);
	ClassRegistry::bind_method(D_METHOD("set_jiggle_joint_bone2d_node", "joint_idx", "bone2d_node"), &SkeletonModification2DJiggle::set_jiggle_joint_bone2d_node);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_joint_bone2d_node", "joint_idx"), &SkeletonModification2DJiggle::get_jiggle_joint_bone2d_node);
	ClassRegistry::bind_method(D_METHOD("set_jiggle_joint_bone_index", "joint_idx", "bone_idx"), &SkeletonModification2DJiggle::set_jiggle_joint_bone_index);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_joint_bone_index", "joint_idx"), &SkeletonModification2DJiggle::get_jiggle_joint_bone_index);
	ClassRegistry::bind_method(D_METHOD("set_jiggle_joint_override", "joint_idx", "override"), &SkeletonModification2DJiggle::set_jiggle_joint_override);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_joint_override", "joint_idx"), &SkeletonModification2DJiggle::get_jiggle_joint_override);
	ClassRegistry::bind_method(D_METHOD("set_jiggle_joint_stiffness", "joint_idx", "stiffness"), &SkeletonModification2DJiggle::set_jiggle_joint_stiffness);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_joint_stiffness", "joint_idx"), &SkeletonModification2DJiggle::get_jiggle_joint_stiffness);
	ClassRegistry::bind_method(D_METHOD("set_jiggle_joint_mass", "joint_idx", "mass"), &SkeletonModification2DJiggle::set_jiggle_joint_mass);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_joint_mass", "joint_idx"), &SkeletonModification2DJiggle::get_jiggle_joint_mass);
	ClassRegistry::bind_method(D_METHOD("set_jiggle_joint_damping", "joint_idx", "damping"), &SkeletonModification2DJiggle::set_jiggle_joint_damping);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_joint_damping", "joint_idx"), &SkeletonModification2DJiggle::get_jiggle_joint_damping);
	ClassRegistry::bind_method(D_METHOD("set_jiggle_joint_use_gravity", "joint_idx", "use_gravity"), &SkeletonModification2DJiggle::set_jiggle_joint_use_gravity);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_joint_use_gravity", "joint_idx"), &SkeletonModification2DJiggle::get_jiggle_joint_use_gravity);
	ClassRegistry::bind_method(D_METHOD("set_jiggle_joint_gravity", "joint_idx", "gravity"), &SkeletonModification2DJiggle::set_jiggle_joint_gravity);
	ClassRegistry::bind_method(D_METHOD("get_jiggle_joint_gravity", "joint_idx"), &SkeletonModification2DJiggle::get_jiggle_joint_gravity);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "target_nodepath", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Entity2D"), "set_target_node", "get_target_node");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "jiggle_data_chain_length", PROPERTY_HINT_RANGE, "0,100,1"), "set_jiggle_data_chain_length", "get_jiggle_data_chain_length");
	ADD_GROUP("Default Joint Settings", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "stiffness"), "set_stiffness", "get_stiffness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mass"), "set_mass", "get_mass");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "damping", PROPERTY_HINT_RANGE, "0, 1, 0.01"), "set_damping", "get_damping");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_gravity"), "set_use_gravity", "get_use_gravity");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "gravity"), "set_gravity", "get_gravity");
	ADD_GROUP("", "");
}

SkeletonModification2DJiggle::SkeletonModification2DJiggle() {
	stack = nullptr;
	is_setup = false;
	jiggle_data_chain = Vector<Jiggle_Joint_Data2D>();
	stiffness = 3;
	mass = 0.75;
	damping = 0.75;
	use_gravity = false;
	gravity = Vector2(0, 6.0);
	enabled = true;
	editor_draw_gizmo = false; // Nothing to really show in a gizmo right now.
}

void SkeletonModification2DJiggle::reset() {
	if (!is_setup || !stack || !stack->skeleton) {
		return;
	}

	for (int i = 0; i < jiggle_data_chain.size(); i++) {
		const int bone_idx = jiggle_data_chain[i].bone_idx;
		if (bone_idx <= -1 || bone_idx >= stack->skeleton->get_bone_count()) {
			continue;
		}
		Bone2D *bone = stack->skeleton->get_bone(bone_idx);
		if (bone) {
			Vector2 bone_pos = bone->get_global_position();
			jiggle_data_chain.write[i].dynamic_position = bone_pos;
			jiggle_data_chain.write[i].last_position = bone_pos;
			jiggle_data_chain.write[i].last_noncollision_position = bone_pos;
			jiggle_data_chain.write[i].velocity = Vector2(0, 0);
			jiggle_data_chain.write[i].acceleration = Vector2(0, 0);
			jiggle_data_chain.write[i].force = Vector2(0, 0);
		}
	}
}

SkeletonModification2DJiggle::~SkeletonModification2DJiggle() {
}
