/**************************************************************************/
/*  post_import_plugin_skeleton_renamer.cpp                               */

#include "post_import_plugin_skeleton_renamer.h"

#include "core/io/resource_importer.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/bone_map.h"
#include "scene/spatial/bone_attachment_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

void PostImportPluginSkeletonRenamer::get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options) {
	if (in_category == INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE) {
		out_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::BOOL, "retarget/bone_renamer/rename_bones", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), true));
		out_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::BOOL, "retarget/bone_renamer/unique_node/make_unique"), true));
		out_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::STRING, "retarget/bone_renamer/unique_node/skeleton_name"), "GeneralSkeleton"));
	}
}

void PostImportPluginSkeletonRenamer::_internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options, const HashMap<String, String> &in_rename_map) {
	// Prepare objects.
	Object *map = in_options["retarget/bone_map"].get_validated_object();
	if (!map || !bool(in_options["retarget/bone_renamer/rename_bones"])) {
		return;
	}
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node_arg);
	if (skeleton) {
		// Rename bones in Skeleton3D.
		int len = skeleton->get_bone_count();
		for (int i = 0; i < len; i++) {
			String current_bone_name = skeleton->get_bone_name(i);
			const HashMap<String, String>::ConstIterator new_bone_name = in_rename_map.find(current_bone_name);
			if (new_bone_name) {
				skeleton->set_bone_name(i, new_bone_name->value);
			}
		}
	}

	// Rename bones in Skin.
	{
		TypedArray<Entity> nodes = in_base_scene->find_children("*", "ImporterMeshInstance3D");
		while (nodes.size()) {
			ImporterMeshInstance3D *mi = Object::cast_to<ImporterMeshInstance3D>(nodes.pop_back());
			Ref<Skin> skin = mi->get_skin();
			if (skin.is_valid()) {
				Entity *node = mi->get_entity(mi->get_skeleton_path());
				if (node) {
					Skeleton3D *mesh_skeleton = Object::cast_to<Skeleton3D>(node);
					if (mesh_skeleton && node == skeleton) {
						int len = skin->get_bind_count();

						for (int i = 0; i < len; i++) {
							String current_bone_name = skin->get_bind_name(i);
							const HashMap<String, String>::ConstIterator new_bone_name = in_rename_map.find(current_bone_name);

							if (new_bone_name) {
								skin->set_bind_name(i, new_bone_name->value);
							}
						}
					}
				}
			}
		}
	}

	// Rename bones in AnimationPlayer.
	{
		TypedArray<Entity> nodes = in_base_scene->find_children("*", "AnimationPlayer");
		while (nodes.size()) {
			AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(nodes.pop_back());
			for (const StringName &name : ap->get_sorted_animation_list()) {
				Ref<Animation> anim = ap->get_animation(name);
				int len = anim->get_track_count();
				for (int i = 0; i < len; i++) {
					if (anim->track_get_path(i).get_subname_count() != 1 || !(anim->track_get_type(i) == Animation::TYPE_POSITION_3D || anim->track_get_type(i) == Animation::TYPE_ROTATION_3D || anim->track_get_type(i) == Animation::TYPE_SCALE_3D)) {
						continue;
					}
					String track_path = String(anim->track_get_path(i).get_concatenated_names());
					Entity *node = (ap->get_entity(ap->get_root_node()))->get_entity(EntityPath(track_path));
					if (node) {
						Skeleton3D *track_skeleton = Object::cast_to<Skeleton3D>(node);
						if (track_skeleton && track_skeleton == skeleton) {
							String current_bone_name = anim->track_get_path(i).get_subname(0);
							const HashMap<String, String>::ConstIterator new_bone_name = in_rename_map.find(current_bone_name);
							if (new_bone_name) {
								String new_track_path = track_path + ":" + new_bone_name->value;
								anim->track_set_path(i, new_track_path);
							}
						}
					}
				}
			}
		}
	}

	// Rename bones in all Nodes by calling method.
	{
		Dictionary rename_map_dict;
		for (HashMap<String, String>::ConstIterator E = in_rename_map.begin(); E; ++E) {
			rename_map_dict[E->key] = E->value;
		}

		TypedArray<Entity> nodes = in_base_scene->find_children("*", "BoneAttachment3D");
		while (nodes.size()) {
			BoneAttachment3D *attachment = Object::cast_to<BoneAttachment3D>(nodes.pop_back());
			if (attachment) {
				attachment->notify_skeleton_bones_renamed(in_base_scene, skeleton, rename_map_dict);
			}
		}
	}
}

void PostImportPluginSkeletonRenamer::internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options) {
	if (in_category == INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE) {
		// Prepare objects.
		Object *map = in_options["retarget/bone_map"].get_validated_object();
		if (!map || !bool(in_options["retarget/bone_renamer/rename_bones"])) {
			return;
		}
		Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node_arg);
		BoneMap *bone_map = Object::cast_to<BoneMap>(map);
		int len = skeleton->get_bone_count();

		// First, prepare main rename map.
		HashMap<String, String> main_rename_map;
		for (int i = 0; i < len; i++) {
			String bone_name = skeleton->get_bone_name(i);
			String target_name = bone_map->find_profile_bone_name(bone_name);
			if (target_name.is_empty()) {
				continue;
			}
			main_rename_map.insert(bone_name, target_name);
		}

		// Preprocess of renaming bones to avoid to conflict with original bone name.
		HashMap<String, String> pre_rename_map; // HashMap<skeleton bone name, target(profile) bone name>
		{
			Vector<String> solved_name_stack;
			for (int i = 0; i < len; i++) {
				String bone_name = skeleton->get_bone_name(i);
				String target_name = bone_map->find_profile_bone_name(bone_name);
				if (target_name.is_empty() || bone_name == target_name || skeleton->find_bone(target_name) == -1) {
					continue; // No conflicting.
				}

				// Solve conflicting.
				Ref<SkeletonProfile> profile = bone_map->get_profile();
				String solved_name = target_name;
				for (int j = 2; skeleton->find_bone(solved_name) >= 0 || profile->find_bone(solved_name) >= 0 || solved_name_stack.has(solved_name); j++) {
					solved_name = target_name + itos(j);
				}
				solved_name_stack.push_back(solved_name);
				pre_rename_map.insert(target_name, solved_name);
			}
			_internal_process(in_category, in_base_scene, in_node_arg, in_resource, in_options, pre_rename_map);
		}

		// Main process of renaming bones.
		{
			// Apply pre-renaming result to prepared main rename map.
			LocalVector<String> remove_queue;
			for (const KeyValue<String, String> &kv : main_rename_map) {
				if (pre_rename_map.has(kv.key)) {
					remove_queue.push_back(kv.key);
				}
			}
			for (const String &key : remove_queue) {
				main_rename_map.insert(pre_rename_map[key], main_rename_map[key]);
				main_rename_map.erase(key);
			}
			_internal_process(in_category, in_base_scene, in_node_arg, in_resource, in_options, main_rename_map);
		}

		// Make unique skeleton.
		if (bool(in_options["retarget/bone_renamer/unique_node/make_unique"])) {
			String unique_name = String(in_options["retarget/bone_renamer/unique_node/skeleton_name"]);
			RETURN_IF_MSG(unique_name.is_empty(), "Skeleton unique name cannot be empty.");

			TypedArray<Entity> nodes = in_base_scene->find_children("*", "AnimationPlayer");
			while (nodes.size()) {
				AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(nodes.pop_back());
				for (const StringName &name : ap->get_sorted_animation_list()) {
					Ref<Animation> anim = ap->get_animation(name);
					int track_len = anim->get_track_count();
					for (int i = 0; i < track_len; i++) {
						String track_path = String(anim->track_get_path(i).get_concatenated_names());
						Entity *orig_node = (ap->get_entity(ap->get_root_node()))->get_entity(EntityPath(track_path));
						Entity *node = (ap->get_entity(ap->get_root_node()))->get_entity(EntityPath(track_path));
						while (node) {
							Skeleton3D *track_skeleton = Object::cast_to<Skeleton3D>(node);
							if (track_skeleton && track_skeleton == skeleton) {
								if (node == orig_node) {
									if (anim->track_get_path(i).get_subname_count() > 0) {
										anim->track_set_path(i, UNIQUE_NODE_PREFIX + unique_name + String(":") + anim->track_get_path(i).get_concatenated_subnames());
									} else {
										anim->track_set_path(i, UNIQUE_NODE_PREFIX + unique_name);
									}
								} else {
									if (anim->track_get_path(i).get_subname_count() > 0) {
										anim->track_set_path(i, UNIQUE_NODE_PREFIX + unique_name + "/" + String(node->get_path_to(orig_node)) + String(":") + anim->track_get_path(i).get_concatenated_subnames());
									} else {
										anim->track_set_path(i, UNIQUE_NODE_PREFIX + unique_name + "/" + String(node->get_path_to(orig_node)));
									}
								}
								break;
							}
							node = node->get_parent();
						}
					}
				}
			}
			skeleton->set_name(unique_name);
			skeleton->set_unique_name_in_owner(true);
		}
	}
}
