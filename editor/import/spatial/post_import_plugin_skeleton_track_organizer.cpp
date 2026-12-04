/**************************************************************************/
/*  post_import_plugin_skeleton_track_organizer.cpp                       */

#include "post_import_plugin_skeleton_track_organizer.h"

#include "core/io/resource_importer.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/bone_map.h"
#include "scene/spatial/skeleton_spatial.h"

void PostImportPluginSkeletonTrackOrganizer::get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options) {
	if (in_category == INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE) {
		out_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::BOOL, "retarget/remove_tracks/except_bone_transform"), false));
		out_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::BOOL, "retarget/remove_tracks/unimportant_positions"), true));
		out_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::INT, "retarget/remove_tracks/unmapped_bones", PROPERTY_HINT_ENUM, "None,Remove,Separate Library"), 0));
	}
}

void PostImportPluginSkeletonTrackOrganizer::internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options) {
	if (in_category == INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE) {
		// Prepare objects.
		Object *map = in_options["retarget/bone_map"].get_validated_object();
		if (!map) {
			return;
		}
		BoneMap *bone_map = Object::cast_to<BoneMap>(map);
		Ref<SkeletonProfile> profile = bone_map->get_profile();
		if (profile.is_null()) {
			return;
		}
		Skeleton3D *src_skeleton = Object::cast_to<Skeleton3D>(in_node_arg);
		if (!src_skeleton) {
			return;
		}
		bool remove_except_bone = bool(in_options["retarget/remove_tracks/except_bone_transform"]);
		bool remove_positions = bool(in_options["retarget/remove_tracks/unimportant_positions"]);
		int separate_unmapped_bones = int(in_options["retarget/remove_tracks/unmapped_bones"]);

		if (!remove_positions && separate_unmapped_bones == 0) {
			return;
		}

		TypedArray<Entity> nodes = in_base_scene->find_children("*", "AnimationPlayer");
		while (nodes.size()) {
			AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(nodes.pop_back());

			Ref<AnimationLibrary> unmapped_al;
			unmapped_al.instantiate();

			for (const StringName &name : ap->get_sorted_animation_list()) {
				Ref<Animation> anim = ap->get_animation(name);
				int track_len = anim->get_track_count();
				Vector<int> remove_indices;
				Vector<int> mapped_bone_indices;
				Vector<int> unmapped_bone_indices;
				for (int i = 0; i < track_len; i++) {
					String track_path = String(anim->track_get_path(i).get_concatenated_names());
					Entity *node = (ap->get_entity(ap->get_root_node()))->get_entity(EntityPath(track_path));
					if (!node) {
						if (remove_except_bone) {
							remove_indices.push_back(i);
						}
						continue;
					}
					Skeleton3D *track_skeleton = Object::cast_to<Skeleton3D>(node);
					if (track_skeleton && track_skeleton == src_skeleton) {
						if (anim->track_get_path(i).get_subname_count() != 1 || !(anim->track_get_type(i) == Animation::TYPE_POSITION_3D || anim->track_get_type(i) == Animation::TYPE_ROTATION_3D || anim->track_get_type(i) == Animation::TYPE_SCALE_3D)) {
							if (remove_except_bone) {
								remove_indices.push_back(i);
							}
							continue;
						}
						StringName bn = anim->track_get_path(i).get_subname(0);
						if (bn) {
							int prof_idx = profile->find_bone(bone_map->find_profile_bone_name(bn));
							if (prof_idx < 0) {
								unmapped_bone_indices.push_back(i);
								continue;
							}
							if (remove_positions && anim->track_get_type(i) == Animation::TYPE_POSITION_3D && prof_idx >= 0) {
								StringName prof_bn = profile->get_bone_name(prof_idx);
								if (prof_bn == profile->get_root_bone() || prof_bn == profile->get_scale_base_bone()) {
									mapped_bone_indices.push_back(i);
									continue;
								}
								remove_indices.push_back(i);
							} else {
								mapped_bone_indices.push_back(i);
							}
						}
					}
					if (remove_except_bone) {
						remove_indices.push_back(i);
					}
				}

				if (separate_unmapped_bones == 2 && !unmapped_bone_indices.is_empty()) {
					Ref<Animation> unmapped_anim = anim->duplicate();
					Vector<int> to_delete;
					to_delete.append_array(mapped_bone_indices);
					to_delete.append_array(remove_indices);
					to_delete.sort();
					to_delete.reverse();
					for (int E : to_delete) {
						unmapped_anim->remove_track(E);
					}
					unmapped_al->add_animation(name, unmapped_anim);
				}

				if (separate_unmapped_bones >= 1) {
					remove_indices.append_array(unmapped_bone_indices);
					remove_indices.sort();
				}
				remove_indices.reverse();
				for (int i = 0; i < remove_indices.size(); i++) {
					anim->remove_track(remove_indices[i]);
				}
			}

			if (unmapped_al->get_animation_list_size() == 0) {
				unmapped_al.unref();
			} else if (separate_unmapped_bones == 2) {
				ap->add_animation_library("unmapped_bones", unmapped_al);
			}
		}
	}
}
