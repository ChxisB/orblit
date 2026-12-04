/**************************************************************************/
/*  skeleton_modification_planar_physicalbones.cpp                            */

#include "skeleton_modification_planar_physicalbones.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/planar/physics/physical_bone_planar.h"
#include "scene/planar/skeleton_planar.h"

bool SkeletonModification2DPhysicalBones::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

#ifdef TOOLS_ENABLED
	// Exposes a way to fetch the PhysicalBone2D nodes from the Orblit editor.
	if (is_setup) {
		if (Engine::get_singleton()->is_editor_hint()) {
			if (path.begins_with("fetch_bones")) {
				fetch_physical_bones();
				notify_property_list_changed();
				return true;
			}
		}
	}
#endif //TOOLS_ENABLED

	if (path.begins_with("joint_")) {
		int which = path.get_slicec('_', 1).to_int();
		String what = path.get_slicec('_', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, physical_bone_chain.size(), false);

		if (what == "nodepath") {
			set_physical_bone_node(which, in_value);
			return true;
		}
	}
	return false;
}

bool SkeletonModification2DPhysicalBones::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		if (path.begins_with("fetch_bones")) {
			// Do nothing!
			return false;
		}
	}
#endif //TOOLS_ENABLED

	if (path.begins_with("joint_")) {
		int which = path.get_slicec('_', 1).to_int();
		String what = path.get_slicec('_', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, physical_bone_chain.size(), false);

		if (what == "nodepath") {
			out_ret = get_physical_bone_node(which);
			return true;
		}
	}
	return false;
}

void SkeletonModification2DPhysicalBones::_get_property_list(List<PropertyInfo> *in_list_arg) const {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		in_list_arg->push_back(PropertyInfo(Variant::BOOL, "fetch_bones", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT));
	}
#endif //TOOLS_ENABLED

	for (int i = 0; i < physical_bone_chain.size(); i++) {
		String base_string = "joint_" + itos(i) + "_";

		in_list_arg->push_back(PropertyInfo(Variant::ENTITY_PATH, base_string + "nodepath", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "PhysicalBone2D", PROPERTY_USAGE_DEFAULT));
	}
}

void SkeletonModification2DPhysicalBones::_execute(float in_delta_arg) {
	RETURN_IF_MSG(!stack || !is_setup || stack->skeleton == nullptr,
			"Modification is not setup and therefore cannot execute!");
	if (!enabled) {
		return;
	}

	if (_simulation_state_dirty) {
		_update_simulation_state();
	}

	for (int i = 0; i < physical_bone_chain.size(); i++) {
		PhysicalBone_Data2D bone_data = physical_bone_chain[i];
		if (bone_data.physical_bone_node_cache.is_null()) {
			PRINT_WARNING_ONCE("PhysicalBone2D cache " + itos(i) + " is out of date. Attempting to update...");
			_physical_bone_update_cache(i);
			continue;
		}

		PhysicalBone2D *physical_bone = ObjectRegistry::get_instance<PhysicalBone2D>(bone_data.physical_bone_node_cache);
		if (!physical_bone) {
			PRINT_ERROR_ONCE("PhysicalBone2D not found at index " + itos(i) + "!");
			return;
		}
		if (physical_bone->get_bone2d_index() < 0 || physical_bone->get_bone2d_index() > stack->skeleton->get_bone_count()) {
			PRINT_ERROR_ONCE("PhysicalBone2D at index " + itos(i) + " has invalid Bone2D!");
			return;
		}
		Bone2D *bone_2d = stack->skeleton->get_bone(physical_bone->get_bone2d_index());

		if (physical_bone->get_simulate_physics() && !physical_bone->get_follow_bone_when_simulating()) {
			bone_2d->set_global_transform(physical_bone->get_global_transform());
			stack->skeleton->set_bone_local_pose_override(physical_bone->get_bone2d_index(), bone_2d->get_transform(), stack->strength, true);
		}
	}
}

void SkeletonModification2DPhysicalBones::_setup_modification(SkeletonModificationStack2D *in_stack) {
	stack = in_stack;

	if (stack) {
		is_setup = true;

		if (stack->skeleton) {
			for (int i = 0; i < physical_bone_chain.size(); i++) {
				_physical_bone_update_cache(i);
			}
		}
	}
}

void SkeletonModification2DPhysicalBones::_physical_bone_update_cache(int in_joint_idx) {
	RETURN_IF_BAD_INDEX_MSG(in_joint_idx, physical_bone_chain.size(), "Cannot update PhysicalBone2D cache: joint index out of range!");
	if (!is_setup || !stack) {
		if (is_setup) {
			PRINT_ERROR_ONCE("Cannot update PhysicalBone2D cache: modification is not properly setup!");
		}
		return;
	}

	physical_bone_chain.write[in_joint_idx].physical_bone_node_cache = ObjectID();
	if (stack->skeleton) {
		if (stack->skeleton->is_inside_stage()) {
			if (stack->skeleton->has_entity(physical_bone_chain[in_joint_idx].physical_bone_node)) {
				Entity *node = stack->skeleton->get_entity(physical_bone_chain[in_joint_idx].physical_bone_node);
				RETURN_IF_MSG(!node || stack->skeleton == node,
						"Cannot update Physical Bone2D " + itos(in_joint_idx) + " cache: node is this modification's skeleton or cannot be found!");
				RETURN_IF_MSG(!node->is_inside_stage(),
						"Cannot update Physical Bone2D " + itos(in_joint_idx) + " cache: node is not in scene tree!");
				physical_bone_chain.write[in_joint_idx].physical_bone_node_cache = node->get_instance_id();
			}
		}
	}
}

int SkeletonModification2DPhysicalBones::get_physical_bone_chain_length() {
	return physical_bone_chain.size();
}

void SkeletonModification2DPhysicalBones::set_physical_bone_chain_length(int in_length_arg) {
	RETURN_IF(in_length_arg < 0);
	physical_bone_chain.resize(in_length_arg);
	notify_property_list_changed();
}

void SkeletonModification2DPhysicalBones::fetch_physical_bones() {
	RETURN_IF_NULL_MSG(stack, "No modification stack found! Cannot fetch physical bones!");
	RETURN_IF_NULL_MSG(stack->skeleton, "No skeleton found! Cannot fetch physical bones!");

	physical_bone_chain.clear();

	List<Entity *> node_queue = List<Entity *>();
	node_queue.push_back(stack->skeleton);

	while (node_queue.size() > 0) {
		Entity *node_to_process = node_queue.front()->get();
		node_queue.pop_front();

		if (node_to_process != nullptr) {
			PhysicalBone2D *potential_bone = Object::cast_to<PhysicalBone2D>(node_to_process);
			if (potential_bone) {
				PhysicalBone_Data2D new_data = PhysicalBone_Data2D();
				new_data.physical_bone_node = stack->skeleton->get_path_to(potential_bone);
				new_data.physical_bone_node_cache = potential_bone->get_instance_id();
				physical_bone_chain.push_back(new_data);
			}
			for (int i = 0; i < node_to_process->get_child_count(); i++) {
				node_queue.push_back(node_to_process->get_child(i));
			}
		}
	}
}

void SkeletonModification2DPhysicalBones::start_simulation(const TypedArray<StringName> &in_bones) {
	_simulation_state_dirty = true;
	_simulation_state_dirty_names = in_bones;
	_simulation_state_dirty_process = true;

	if (is_setup) {
		_update_simulation_state();
	}
}

void SkeletonModification2DPhysicalBones::stop_simulation(const TypedArray<StringName> &in_bones) {
	_simulation_state_dirty = true;
	_simulation_state_dirty_names = in_bones;
	_simulation_state_dirty_process = false;

	if (is_setup) {
		_update_simulation_state();
	}
}

void SkeletonModification2DPhysicalBones::_update_simulation_state() {
	if (!_simulation_state_dirty) {
		return;
	}
	_simulation_state_dirty = false;

	if (_simulation_state_dirty_names.is_empty()) {
		for (int i = 0; i < physical_bone_chain.size(); i++) {
			PhysicalBone2D *physical_bone = Object::cast_to<PhysicalBone2D>(stack->skeleton->get_entity(physical_bone_chain[i].physical_bone_node));
			if (!physical_bone) {
				continue;
			}

			physical_bone->set_simulate_physics(_simulation_state_dirty_process);
		}
	} else {
		for (int i = 0; i < physical_bone_chain.size(); i++) {
			PhysicalBone2D *physical_bone = ObjectRegistry::get_instance<PhysicalBone2D>(physical_bone_chain[i].physical_bone_node_cache);
			if (!physical_bone) {
				continue;
			}
			if (_simulation_state_dirty_names.has(physical_bone->get_name())) {
				physical_bone->set_simulate_physics(_simulation_state_dirty_process);
			}
		}
	}
}

void SkeletonModification2DPhysicalBones::set_physical_bone_node(int in_joint_idx, const EntityPath &in_nodepath) {
	RETURN_IF_BAD_INDEX_MSG(in_joint_idx, physical_bone_chain.size(), "Joint index out of range!");
	physical_bone_chain.write[in_joint_idx].physical_bone_node = in_nodepath;
	_physical_bone_update_cache(in_joint_idx);
}

EntityPath SkeletonModification2DPhysicalBones::get_physical_bone_node(int in_joint_idx) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_joint_idx, physical_bone_chain.size(), EntityPath(), "Joint index out of range!");
	return physical_bone_chain[in_joint_idx].physical_bone_node;
}

void SkeletonModification2DPhysicalBones::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_physical_bone_chain_length", "length"), &SkeletonModification2DPhysicalBones::set_physical_bone_chain_length);
	ClassRegistry::bind_method(D_METHOD("get_physical_bone_chain_length"), &SkeletonModification2DPhysicalBones::get_physical_bone_chain_length);

	ClassRegistry::bind_method(D_METHOD("set_physical_bone_node", "joint_idx", "physicalbone2d_node"), &SkeletonModification2DPhysicalBones::set_physical_bone_node);
	ClassRegistry::bind_method(D_METHOD("get_physical_bone_node", "joint_idx"), &SkeletonModification2DPhysicalBones::get_physical_bone_node);

	ClassRegistry::bind_method(D_METHOD("fetch_physical_bones"), &SkeletonModification2DPhysicalBones::fetch_physical_bones);
	ClassRegistry::bind_method(D_METHOD("start_simulation", "bones"), &SkeletonModification2DPhysicalBones::start_simulation, DEFVAL(Array()));
	ClassRegistry::bind_method(D_METHOD("stop_simulation", "bones"), &SkeletonModification2DPhysicalBones::stop_simulation, DEFVAL(Array()));

	ADD_PROPERTY(PropertyInfo(Variant::INT, "physical_bone_chain_length", PROPERTY_HINT_RANGE, "0,100,1"), "set_physical_bone_chain_length", "get_physical_bone_chain_length");
}

SkeletonModification2DPhysicalBones::SkeletonModification2DPhysicalBones() {
	stack = nullptr;
	is_setup = false;
	physical_bone_chain = Vector<PhysicalBone_Data2D>();
	enabled = true;
	editor_draw_gizmo = false; // Nothing to really show in a gizmo right now.
}

SkeletonModification2DPhysicalBones::~SkeletonModification2DPhysicalBones() {
}
