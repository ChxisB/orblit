/**************************************************************************/
/*  test_skeleton_rest_fixer.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_skeleton_rest_fixer)

#ifdef TOOLS_ENABLED

#include "editor/import/spatial/post_import_plugin_skeleton_rest_fixer.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/bone_map.h"
#include "scene/spatial/skeleton_spatial.h"

namespace TestSkeletonRestFixer {

// A model with one mapped bone and an animation for a bone it does not have.
struct Model {
	Entity3D *root = heap_new(Entity3D);
	Skeleton3D *skeleton = heap_new(Skeleton3D);
	Ref<Animation> animation = heap_new(Animation);
	Dictionary options;

	Model() {
		skeleton->set_name("GeneralSkeleton");
		root->add_child(skeleton);
		skeleton->set_owner(root);
		skeleton->set_unique_name_in_owner(true);
		skeleton->add_bone("Hips");

		AnimationPlayer *player = heap_new(AnimationPlayer);
		root->add_child(player);
		player->set_owner(root);
		const int track = animation->add_track(Animation::TYPE_ROTATION_3D);
		animation->track_set_path(track, EntityPath("%GeneralSkeleton:Spine"));
		animation->rotation_track_insert_key(track, 0, Quaternion(Vector3(0, 1, 0), 0.5));
		Ref<AnimationLibrary> library = heap_new(AnimationLibrary);
		library->add_animation("walk", animation);
		player->add_animation_library("", library);

		Ref<BoneMap> map = heap_new(BoneMap);
		map->set_profile(Ref<SkeletonProfileHumanoid>(heap_new(SkeletonProfileHumanoid)));
		options["retarget/bone_map"] = map;
		options["retarget/bone_renamer/rename_bones"] = true;
		options["retarget/rest_fixer/apply_node_transforms"] = false;
		options["retarget/rest_fixer/normalize_position_tracks"] = false;
		options["retarget/rest_fixer/retarget_method"] = 2;
		options["retarget/rest_fixer/keep_global_rest_on_leftovers"] = true;
		options["retarget/rest_fixer/copy_bone_skin_scale"] = true;
		options["retarget/rest_fixer/use_global_pose"] = true;
		options["retarget/rest_fixer/original_skeleton_name"] = "OriginalSkeleton";
		options["retarget/rest_fixer/fix_silhouette/enable"] = false;
		options["retarget/rest_fixer/fix_silhouette/filter"] = Array();
	}

	void fix() {
		Ref<PostImportPluginSkeletonRestFixer> fixer = heap_new(PostImportPluginSkeletonRestFixer);
		fixer->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE, root, skeleton, Ref<Resource>(), options);
	}

	~Model() {
		heap_delete(root);
	}
};

TEST_CASE("[Editor][RestFixer] A track for a bone the model lacks is left alone") {
	Model model;
	model.fix();

	CHECK(model.skeleton->get_name() == StringName("OriginalSkeleton"));
	CHECK(model.animation->track_get_path(0) == EntityPath("%GeneralSkeleton:Spine"));
	CHECK(Quaternion(model.animation->track_get_key_value(0, 0)).is_equal_approx(Quaternion(Vector3(0, 1, 0), 0.5)));
}

TEST_CASE("[Editor][RestFixer] A clashing skeleton name changes nothing") {
	Model model;
	model.options["retarget/rest_fixer/original_skeleton_name"] = "GeneralSkeleton";
	MUTE_ERROR_PRINTING;
	model.fix();
	UNMUTE_ERROR_PRINTING;

	CHECK(model.skeleton->get_name() == StringName("GeneralSkeleton"));
	CHECK(model.root->get_child_count() == 2);
}

} // namespace TestSkeletonRestFixer

#endif // TOOLS_ENABLED
