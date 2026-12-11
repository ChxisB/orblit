/**************************************************************************/
/*  skeleton_spatial_editor_physical.cpp                                  */

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/skeleton_gizmo_math.h"
#include "editor/scene/spatial/skeleton_spatial_editor_plugin.h"
#include "scene/resources/skeleton_profile.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/physical_bone_simulator_spatial.h"
#include "scene/spatial/physics/physical_bone_spatial.h"
#include "scene/stage/stage.h"
#include "scene/ui/tree.h"

void Skeleton3DEditor::create_physical_skeleton() {
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	RETURN_IF_NULL(get_stage());
	Entity *owner = get_stage()->get_edited_scene_root();

	// A skeleton without bones has nothing to give a body to.
	const int bone_count = skeleton->get_bone_count();
	if (!bone_count) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Cannot create a physical skeleton for a Skeleton3D node with no bones.")));
		return;
	}

	// The rest of every bone relative to the skeleton, and the physical bone each parent gets.
	Vector<BoneInfo> bones_infos;
	bones_infos.resize(bone_count);
	ur->create_action(TTR("Create physical bones"), UndoRedo::MERGE_ALL);

	PhysicalBoneSimulator3D *simulator = heap_new(PhysicalBoneSimulator3D);
	ur->add_do_method(skeleton, "add_child", simulator);
	// The owner makes the simulator part of the saved scene.
	ur->add_do_method(simulator, "set_owner", owner);
	ur->add_do_method(simulator, "set_name", "PhysicalBoneSimulator3D");
	for (int bone_id = 0; bone_id < bone_count; ++bone_id) {
		const int parent = skeleton->get_bone_parent(bone_id);
		// A root bone is its own reference. The others are placed through their parent.
		if (parent < 0) {
			bones_infos.write[bone_id].relative_rest = skeleton->get_bone_rest(bone_id);
			continue;
		}
		bones_infos.write[bone_id].relative_rest = bones_infos[parent].relative_rest * skeleton->get_bone_rest(bone_id);
		if (bones_infos[parent].physical_bone) {
			continue;
		}

		// A parent gets one physical bone, which is the capsule that reaches the first child.
		PhysicalBone3D *physical_bone = create_physical_bone(parent, bone_id, bones_infos);
		CollisionShape3D *collision_shape = physical_bone && physical_bone->get_child(0) ? Object::cast_to<CollisionShape3D>(physical_bone->get_child(0)) : nullptr;
		if (!collision_shape) {
			continue;
		}
		bones_infos.write[parent].physical_bone = physical_bone;

		ur->add_do_method(simulator, "add_child", physical_bone);
		// Both the body and its shape belong to the scene that is saved.
		ur->add_do_method(physical_bone, "set_owner", owner);
		ur->add_do_method(collision_shape, "set_owner", owner);
		// The body follows the bone of its parent.
		ur->add_do_property(physical_bone, "bone_name", skeleton->get_bone_name(parent));

		// A joint to the parent of the parent, when there is one.
		if (skeleton->get_bone_parent(parent) != -1) {
			ur->add_do_method(physical_bone, "set_joint_type", PhysicalBone3D::JOINT_TYPE_PIN);
		}

		ur->add_do_method(Entity3DEditor::get_singleton(), SCENE_NAME(_request_gizmo), physical_bone);
		ur->add_do_method(Entity3DEditor::get_singleton(), SCENE_NAME(_request_gizmo), collision_shape);

		// The redo owns the new body, and the undo takes it out again.
		ur->add_do_reference(physical_bone);
		ur->add_undo_method(simulator, "remove_child", physical_bone);
	}

	ur->add_undo_method(skeleton, "remove_child", simulator);
	ur->commit_action();
}

PhysicalBone3D *Skeleton3DEditor::create_physical_bone(int bone_id, int bone_child_id, const Vector<BoneInfo> &bones_infos) {
	const SkeletonGizmoMath::PhysicalBoneLayout layout = SkeletonGizmoMath::get_physical_bone_layout(skeleton->get_bone_rest(bone_child_id).origin);

	Ref<CapsuleShape3D> capsule;
	capsule.instantiate();
	capsule->set_height(layout.half_height * 2);
	capsule->set_radius(layout.radius);

	CollisionShape3D *bone_shape = heap_new(CollisionShape3D);
	bone_shape->set_shape(capsule);
	bone_shape->set_name("CollisionShape3D");
	bone_shape->set_transform(layout.capsule);

	PhysicalBone3D *physical_bone = heap_new(PhysicalBone3D);
	physical_bone->add_child(bone_shape);
	physical_bone->set_name("Physical Bone " + skeleton->get_bone_name(bone_id));
	physical_bone->set_body_offset(layout.body);
	physical_bone->set_joint_offset(layout.joint);
	return physical_bone;
}

void Skeleton3DEditor::export_skeleton_profile() {
	// A profile without bones would be empty.
	if (!skeleton->get_bone_count()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Cannot export a SkeletonProfile for a Skeleton3D node with no bones.")));
		return;
	}

	file_dialog->set_title(TTR("Export Skeleton Profile As..."));
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);

	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("SkeletonProfile", &extensions);
	file_dialog->clear_filters();
	for (const String &extension : extensions) {
		file_dialog->add_filter("*." + extension);
	}

	file_dialog->popup_file_dialog();
}

void Skeleton3DEditor::_file_selected(const String &in_file) {
	Ref<SkeletonProfile> profile(heap_new(SkeletonProfile));
	profile->set_group_size(1);

	const int bone_count = skeleton->get_bone_count();
	profile->set_bone_size(bone_count);

	// The handles of the profile editor sit where the joints are, seen from the front.
	Vector<Vector2> joint_positions;
	for (int i = 0; i < bone_count; i++) {
		profile->set_bone_name(i, skeleton->get_bone_name(i));
		const int parent = skeleton->get_bone_parent(i);
		if (parent >= 0) {
			profile->set_bone_parent(i, skeleton->get_bone_name(parent));
		}
		profile->set_reference_pose(i, skeleton->get_bone_rest(i));

		const Vector3 origin = skeleton->get_bone_global_rest(i).origin;
		joint_positions.push_back(Vector2(origin.x, origin.y));
	}

	const Vector<Vector2> offsets = SkeletonGizmoMath::get_profile_handle_offsets(joint_positions);
	for (int i = 0; i < offsets.size(); i++) {
		profile->set_handle_offset(i, offsets[i]);
	}

	if (ResourceSaver::save(profile, in_file) != OK) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Error saving file: %s"), in_file));
	}
}
