/**************************************************************************/
/*  post_import_plugin_skeleton_rest_fixer.cpp                            */

#include "post_import_plugin_skeleton_rest_fixer.h"

#include "core/io/resource_importer.h"
#include "editor/import/spatial/skeleton_rest_fix.h"

void PostImportPluginSkeletonRestFixer::get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options) {
	if (in_category != INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE) {
		return;
	}
	const auto add = [out_options](PropertyInfo p_property, const Variant &p_default) {
		p_property.name = "retarget/rest_fixer/" + p_property.name;
		out_options->push_back(ResourceImporter::ImportOption(p_property, p_default));
	};
	const uint32_t updates_others = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED;

	add(PropertyInfo(Variant::BOOL, "apply_node_transforms"), true);
	add(PropertyInfo(Variant::BOOL, "normalize_position_tracks"), true);
	add(PropertyInfo(Variant::BOOL, "reset_all_bone_poses_after_import"), true);
	add(PropertyInfo(Variant::INT, "retarget_method", PROPERTY_HINT_ENUM, "None,Overwrite Axis,Use Retarget Modifier", updates_others), 1);
	add(PropertyInfo(Variant::BOOL, "keep_global_rest_on_leftovers"), true);
	add(PropertyInfo(Variant::STRING, U"\u26A0_validation_warning/skeleton_bones_must_be_renamed", PROPERTY_HINT_MULTILINE_TEXT, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY),
			"The skeleton modifier option uses SkeletonProfile as a list of bone names and retargets by name matching. Without renaming, retargeting by modifier will not work and the track path of the animation will be broken and it will be not playbacked correctly.");
	add(PropertyInfo(Variant::BOOL, "copy_bone_skin_scale"), true);
	add(PropertyInfo(Variant::BOOL, "use_global_pose"), true);
	add(PropertyInfo(Variant::STRING, "original_skeleton_name"), "OriginalSkeleton");
	add(PropertyInfo(Variant::BOOL, "fix_silhouette/enable", PROPERTY_HINT_NONE, "", updates_others), false);
	add(PropertyInfo(Variant::ARRAY, "fix_silhouette/filter", PROPERTY_HINT_ARRAY_TYPE, vformat("%s:", Variant::STRING_NAME)), Array());
	add(PropertyInfo(Variant::FLOAT, "fix_silhouette/threshold"), 15);
	add(PropertyInfo(Variant::FLOAT, "fix_silhouette/base_height_adjustment", PROPERTY_HINT_RANGE, "-1,1,0.01"), 0.0);
}

Variant PostImportPluginSkeletonRestFixer::get_internal_option_visibility(InternalImportCategory in_category, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	if (in_category != INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE || !in_option.begins_with("retarget/")) {
		return Variant();
	}
	const String name = in_option.trim_prefix("retarget/rest_fixer/");
	const auto method_is = [&in_options](int p_method) {
		return int(in_options["retarget/rest_fixer/retarget_method"]) == p_method;
	};

	if (name.begins_with("fix_silhouette/")) {
		if (!name.ends_with("enable") && !bool(in_options["retarget/rest_fixer/fix_silhouette/enable"])) {
			return false;
		}
	} else if (name == "keep_global_rest_on_leftovers") {
		return method_is(1);
	} else if (name == "original_skeleton_name" || name == "copy_bone_skin_scale" || name == "use_global_pose") {
		return method_is(2);
	} else if (name.ends_with("skeleton_bones_must_be_renamed")) {
		return method_is(2) && !bool(in_options["retarget/bone_renamer/rename_bones"]);
	}
	return Variant();
}

void PostImportPluginSkeletonRestFixer::internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options) {
	if (in_category != INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE) {
		return;
	}
	BoneMap *bone_map = Object::cast_to<BoneMap>(in_options["retarget/bone_map"].get_validated_object());
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node_arg);
	if (!bone_map || bone_map->get_profile().is_null() || !skeleton) {
		return;
	}
	SkeletonRestFix(in_base_scene, skeleton, bone_map, in_options).run();
}
