/**************************************************************************/
/*  physical_bone_simulator_spatial.cpp                                        */

#include "physical_bone_simulator_spatial.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/spatial/physics/physical_bone_spatial.h"

void PhysicalBoneSimulator3D::_skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) {
	if (in_old) {
		if (in_old->is_connected(CACHED_NAME("bone_list_changed"), member_callable(this, &PhysicalBoneSimulator3D::_bone_list_changed))) {
			in_old->disconnect(CACHED_NAME("bone_list_changed"), member_callable(this, &PhysicalBoneSimulator3D::_bone_list_changed));
		}
		if (in_old->is_connected(SCENE_NAME(pose_updated), member_callable(this, &PhysicalBoneSimulator3D::_pose_updated))) {
			in_old->disconnect(SCENE_NAME(pose_updated), member_callable(this, &PhysicalBoneSimulator3D::_pose_updated));
		}
	}
	if (in_new) {
		if (!in_new->is_connected(CACHED_NAME("bone_list_changed"), member_callable(this, &PhysicalBoneSimulator3D::_bone_list_changed))) {
			in_new->connect(CACHED_NAME("bone_list_changed"), member_callable(this, &PhysicalBoneSimulator3D::_bone_list_changed));
		}
		if (!in_new->is_connected(SCENE_NAME(pose_updated), member_callable(this, &PhysicalBoneSimulator3D::_pose_updated))) {
			in_new->connect(SCENE_NAME(pose_updated), member_callable(this, &PhysicalBoneSimulator3D::_pose_updated));
		}
	}
	_bone_list_changed();
}

void PhysicalBoneSimulator3D::_bone_list_changed() {
	bones.clear();
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}
	for (int i = 0; i < skeleton->get_bone_count(); i++) {
		SimulatedBone sb;
		sb.parent = skeleton->get_bone_parent(i);
		sb.child_bones = skeleton->get_bone_children(i);
		bones.push_back(sb);
	}
	_rebuild_physical_bones_cache();
	_pose_updated();
}

void PhysicalBoneSimulator3D::_pose_updated() {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton || simulating) {
		return;
	}
	// If this triggers that means that we likely haven't rebuilt the bone list yet.
	if (skeleton->get_bone_count() != (int)bones.size()) {
		// NOTE: this is re-entrant and will call _pose_updated again.
		_bone_list_changed();
	} else {
		for (int i = 0; i < skeleton->get_bone_count(); i++) {
			_bone_pose_updated(skeleton, i);
		}
	}
}

void PhysicalBoneSimulator3D::_bone_pose_updated(Skeleton3D *in_skeleton, int in_bone_id) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_bone_id, bones.size());
	bones[in_bone_id].global_pose = in_skeleton->get_bone_global_pose(in_bone_id);
}

void PhysicalBoneSimulator3D::_set_active(bool in_active) {
	if (!Engine::get_singleton()->is_editor_hint()) {
		_reset_physical_bones_state();
	}
}

void PhysicalBoneSimulator3D::_reset_physical_bones_state() {
	for (uint32_t i = 0; i < bones.size(); i += 1) {
		if (bones[i].physical_bone) {
			bones[i].physical_bone->reset_physics_simulation_state();
		}
	}
}

bool PhysicalBoneSimulator3D::is_simulating_physics() const {
	return simulating;
}

int PhysicalBoneSimulator3D::find_bone(const String &in_name_arg) const {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return -1;
	}
	return skeleton->find_bone(in_name_arg);
}

String PhysicalBoneSimulator3D::get_bone_name(int in_bone) const {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return String();
	}
	return skeleton->get_bone_name(in_bone);
}

int PhysicalBoneSimulator3D::get_bone_count() const {
	return bones.size();
}

bool PhysicalBoneSimulator3D::is_bone_parent_of(int in_bone, int in_parent_bone_id) const {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return false;
	}
	return skeleton->is_bone_parent_of(in_bone, in_parent_bone_id);
}

void PhysicalBoneSimulator3D::bind_physical_bone_to_bone(int in_bone, PhysicalBone3D *in_physical_bone) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	RETURN_IF(bones[in_bone].physical_bone);
	RETURN_IF_NULL(in_physical_bone);
	bones[in_bone].physical_bone = in_physical_bone;

	_rebuild_physical_bones_cache();
}

void PhysicalBoneSimulator3D::unbind_physical_bone_from_bone(int in_bone) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	bones[in_bone].physical_bone = nullptr;

	_rebuild_physical_bones_cache();
}

PhysicalBone3D *PhysicalBoneSimulator3D::get_physical_bone(int in_bone) {
	// A new physical bone has no bone id until a name is picked. That is not an error.
	if (in_bone < 0) {
		return nullptr;
	}
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, nullptr);

	return bones[in_bone].physical_bone;
}

PhysicalBone3D *PhysicalBoneSimulator3D::get_physical_bone_parent(int in_bone) {
	// A new physical bone has no bone id until a name is picked. That is not an error.
	if (in_bone < 0) {
		return nullptr;
	}
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, nullptr);

	if (bones[in_bone].cache_parent_physical_bone) {
		return bones[in_bone].cache_parent_physical_bone;
	}

	return _get_physical_bone_parent(in_bone);
}

PhysicalBone3D *PhysicalBoneSimulator3D::_get_physical_bone_parent(int in_bone) {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, nullptr);

	const int parent_bone = bones[in_bone].parent;
	if (parent_bone < 0) {
		return nullptr;
	}

	PhysicalBone3D *pb = bones[parent_bone].physical_bone;
	if (pb) {
		return pb;
	} else {
		return get_physical_bone_parent(parent_bone);
	}
}

void PhysicalBoneSimulator3D::_rebuild_physical_bones_cache() {
	const int b_size = bones.size();
	for (int i = 0; i < b_size; ++i) {
		PhysicalBone3D *parent_pb = _get_physical_bone_parent(i);
		if (parent_pb != bones[i].cache_parent_physical_bone) {
			bones[i].cache_parent_physical_bone = parent_pb;
			if (bones[i].physical_bone) {
				bones[i].physical_bone->_on_bone_parent_changed();
			}
		}
	}
}

void _pb_stop_simulation(Entity *in_node_arg) {
	for (int i = in_node_arg->get_child_count() - 1; i >= 0; --i) {
		PhysicalBone3D *pb = Object::cast_to<PhysicalBone3D>(in_node_arg->get_child(i));
		if (!pb) {
			continue;
		}
		_pb_stop_simulation(pb);
	}
	PhysicalBone3D *pb = Object::cast_to<PhysicalBone3D>(in_node_arg);
	if (pb) {
		pb->set_simulate_physics(false);
	}
}

void PhysicalBoneSimulator3D::physical_bones_stop_simulation() {
	simulating = false;
	_reset_physical_bones_state();
	_pb_stop_simulation(this);
}

void _pb_start_simulation(const PhysicalBoneSimulator3D *in_simulator, Entity *in_node_arg, const Vector<int> &in_sim_bones) {
	for (int i = in_node_arg->get_child_count() - 1; i >= 0; --i) {
		PhysicalBone3D *pb = Object::cast_to<PhysicalBone3D>(in_node_arg->get_child(i));
		if (!pb) {
			continue;
		}
		_pb_start_simulation(in_simulator, pb, in_sim_bones);
	}
	PhysicalBone3D *pb = Object::cast_to<PhysicalBone3D>(in_node_arg);
	if (pb) {
		if (in_sim_bones.is_empty()) { // If no bones are specified, activate ragdoll on full body.
			pb->set_simulate_physics(true);
		} else {
			for (int i = in_sim_bones.size() - 1; i >= 0; --i) {
				if (in_sim_bones[i] == pb->get_bone_id() || in_simulator->is_bone_parent_of(pb->get_bone_id(), in_sim_bones[i])) {
					pb->set_simulate_physics(true);
					break;
				}
			}
		}
	}
}

void PhysicalBoneSimulator3D::physical_bones_start_simulation_on(const TypedArray<StringName> &in_bones) {
	_pose_updated();

	simulating = true;
	_reset_physical_bones_state();

	Vector<int> sim_bones;
	if (in_bones.size() > 0) {
		sim_bones.resize(in_bones.size());
		int c = 0;
		for (int i = sim_bones.size() - 1; i >= 0; --i) {
			int bone_id = find_bone(in_bones[i]);
			if (bone_id != -1) {
				sim_bones.write[c++] = bone_id;
			}
		}
		sim_bones.resize(c);
	}

	_pb_start_simulation(this, this, sim_bones);
}

void _physical_bones_add_remove_collision_exception(bool in_add, Entity *in_node_arg, RID in_exception) {
	for (int i = in_node_arg->get_child_count() - 1; i >= 0; --i) {
		_physical_bones_add_remove_collision_exception(in_add, in_node_arg->get_child(i), in_exception);
	}

	CollisionObject3D *co = Object::cast_to<CollisionObject3D>(in_node_arg);
	if (co) {
		if (in_add) {
			PhysicsSystem3D::get_singleton()->body_add_collision_exception(co->get_rid(), in_exception);
		} else {
			PhysicsSystem3D::get_singleton()->body_remove_collision_exception(co->get_rid(), in_exception);
		}
	}
}

void PhysicalBoneSimulator3D::physical_bones_add_collision_exception(RID in_exception) {
	_physical_bones_add_remove_collision_exception(true, this, in_exception);
}

void PhysicalBoneSimulator3D::physical_bones_remove_collision_exception(RID in_exception) {
	_physical_bones_add_remove_collision_exception(false, this, in_exception);
}

Transform3D PhysicalBoneSimulator3D::get_bone_global_pose(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Transform3D());
	return bones[in_bone].global_pose;
}

void PhysicalBoneSimulator3D::set_bone_global_pose(int in_bone, const Transform3D &in_pose) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	bones[in_bone].global_pose = in_pose;
}

void PhysicalBoneSimulator3D::_process_modification(double in_delta_arg) {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}
	RETURN_IF(skeleton->get_bone_count() != (int)bones.size());
	for (int i = 0; i < skeleton->get_bone_count(); i++) {
		if (!bones[i].physical_bone) {
			continue;
		}
		if (bones[i].physical_bone->is_simulating_physics() == false) {
			_bone_pose_updated(skeleton, i);
			bones[i].physical_bone->reset_to_rest_position();
		} else if (simulating) {
			skeleton->set_bone_global_pose(i, bones[i].global_pose);
		}
	}
}

void PhysicalBoneSimulator3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_simulating_physics"), &PhysicalBoneSimulator3D::is_simulating_physics);

	ClassRegistry::bind_method(D_METHOD("physical_bones_stop_simulation"), &PhysicalBoneSimulator3D::physical_bones_stop_simulation);
	ClassRegistry::bind_method(D_METHOD("physical_bones_start_simulation", "bones"), &PhysicalBoneSimulator3D::physical_bones_start_simulation_on, DEFVAL(Array()));
	ClassRegistry::bind_method(D_METHOD("physical_bones_add_collision_exception", "exception"), &PhysicalBoneSimulator3D::physical_bones_add_collision_exception);
	ClassRegistry::bind_method(D_METHOD("physical_bones_remove_collision_exception", "exception"), &PhysicalBoneSimulator3D::physical_bones_remove_collision_exception);
}

PhysicalBoneSimulator3D::PhysicalBoneSimulator3D() {
}
