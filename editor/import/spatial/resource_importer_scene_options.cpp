/**************************************************************************/
/*  resource_importer_scene_options.cpp                                   */

#include "core/io/resource_loader.h"
#include "core/object/script_language.h"
#include "editor/import/spatial/resource_importer_scene.h"
#include "scene/resources/animation_library.h"
#include "scene/resources/bone_map.h"
#include "scene/resources/physics_material.h"
#include "scene/resources/skeleton_profile.h"
#include "scene/spatial/mesh_instance_spatial.h"

namespace {

using SceneImportRules::RestWarning;
using SceneImportRules::ShapeKind;
using SceneImportRules::Visibility;

constexpr uint32_t OPT_REFRESH = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED;
constexpr const char *OPT_LOOP_MODES = "None,Linear,Pingpong";
constexpr const char *OPT_TRACK_MODES = "IfPresent,IfPresentForAll,Never";
constexpr const char *OPT_UNIT_RANGE = "0.0,1.0,0.001";
constexpr const char *OPT_VISIBILITY_RANGE = "0.0,4096.0,0.01,or_greater,suffix:m";

// Appends import options in the order the import dock lists them.
class OptionSink {
	List<ResourceImporter::ImportOption> *list = nullptr;

public:
	explicit OptionSink(List<ResourceImporter::ImportOption> *in_list) :
			list(in_list) {}

	void add(Variant::Type in_type, const String &in_name, const Variant &in_default, PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_string = String(), uint32_t in_usage = PROPERTY_USAGE_DEFAULT) {
		list->push_back(ResourceImporter::ImportOption(PropertyInfo(in_type, in_name, in_hint, in_hint_string, in_usage), in_default));
	}

	// A switch that changes which other options show up asks the dock to refresh.
	void toggle(const String &in_name, bool in_default, bool in_refreshes = false) {
		add(Variant::BOOL, in_name, in_default, PROPERTY_HINT_NONE, String(), in_refreshes ? OPT_REFRESH : int(PROPERTY_USAGE_DEFAULT));
	}

	void choice(const String &in_name, const String &in_labels, int in_default, uint32_t in_usage = PROPERTY_USAGE_DEFAULT) {
		add(Variant::INT, in_name, in_default, PROPERTY_HINT_ENUM, in_labels, in_usage);
	}

	void text(const String &in_name, PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_string = String(), uint32_t in_usage = PROPERTY_USAGE_DEFAULT) {
		add(Variant::STRING, in_name, String(), in_hint, in_hint_string, in_usage);
	}

	void resource(const String &in_name, const String &in_class, uint32_t in_usage = PROPERTY_USAGE_DEFAULT) {
		add(Variant::OBJECT, in_name, Variant(), PROPERTY_HINT_RESOURCE_TYPE, in_class, in_usage);
	}
};

void opt_list_script_and_skip(OptionSink &out) {
	out.resource("node/script", Script::get_static_class_name());
	out.toggle("import/skip_import", false, true);
}

void opt_list_physics(OptionSink &out) {
	out.toggle("generate/physics", false, true);
	out.choice("generate/navmesh", "Disabled,Mesh + NavMesh,NavMesh Only", 0);
	out.choice("physics/body_type", "StaticBody3D,RigidBody3D,Area3D", 0);
	out.choice("physics/shape_type", "Decompose Convex (Slow),Single Convex (Average),Trimesh (Slow),Box (Fast),Sphere (Fast),Cylinder (Average),Capsule (Fast),Automatic", 7, OPT_REFRESH);
	out.resource("physics/physics_material_override", PhysicsMaterial::get_static_class_name());
	out.add(Variant::INT, "physics/layer", 1, PROPERTY_HINT_LAYERS_3D_PHYSICS);
	out.add(Variant::INT, "physics/mask", 1, PROPERTY_HINT_LAYERS_3D_PHYSICS);
}

void opt_list_render(OptionSink &out) {
	out.add(Variant::INT, "mesh_instance/layers", 1, PROPERTY_HINT_LAYERS_3D_RENDER);
	for (const char *name : { "begin", "begin_margin", "end", "end_margin" }) {
		out.add(Variant::FLOAT, String("mesh_instance/visibility_range_") + name, 0.0f, PROPERTY_HINT_RANGE, OPT_VISIBILITY_RANGE);
	}
	out.choice("mesh_instance/visibility_range_fade_mode", "Disabled,Self,Dependencies", GeometryInstance3D::VISIBILITY_RANGE_FADE_DISABLED);
	out.choice("mesh_instance/cast_shadow", "Off,On,Double-Sided,Shadows Only", GeometryInstance3D::SHADOW_CASTING_SETTING_ON);
}

void opt_list_decomposition(OptionSink &out) {
	// The defaults come from a settings object, so the dock and the decomposition agree.
	Ref<MeshConvexDecompositionSettings> base;
	base.instantiate();

	out.toggle("decomposition/advanced", false, true);
	out.add(Variant::INT, "decomposition/precision", 5, PROPERTY_HINT_RANGE, "1,10,1");
	out.add(Variant::FLOAT, "decomposition/max_concavity", base->get_max_concavity(), PROPERTY_HINT_RANGE, OPT_UNIT_RANGE);
	out.add(Variant::FLOAT, "decomposition/symmetry_planes_clipping_bias", base->get_symmetry_planes_clipping_bias(), PROPERTY_HINT_RANGE, OPT_UNIT_RANGE);
	out.add(Variant::FLOAT, "decomposition/revolution_axes_clipping_bias", base->get_revolution_axes_clipping_bias(), PROPERTY_HINT_RANGE, OPT_UNIT_RANGE);
	out.add(Variant::FLOAT, "decomposition/min_volume_per_convex_hull", base->get_min_volume_per_convex_hull());
	out.add(Variant::INT, "decomposition/resolution", base->get_resolution());
	out.add(Variant::INT, "decomposition/max_num_vertices_per_convex_hull", base->get_max_num_vertices_per_convex_hull(), PROPERTY_HINT_RANGE, "5,512,1");
	out.add(Variant::INT, "decomposition/plane_downsampling", base->get_plane_downsampling(), PROPERTY_HINT_RANGE, "1,16,1");
	out.add(Variant::INT, "decomposition/convexhull_downsampling", base->get_convex_hull_downsampling(), PROPERTY_HINT_RANGE, "1,16,1");
	out.toggle("decomposition/normalize_mesh", base->get_normalize_mesh());
	out.choice("decomposition/mode", "Voxel,Tetrahedron", static_cast<int>(base->get_mode()));
	out.toggle("decomposition/convexhull_approximation", base->get_convex_hull_approximation());
	out.add(Variant::INT, "decomposition/max_convex_hulls", base->get_max_convex_hulls(), PROPERTY_HINT_RANGE, "1,100,1");
	out.toggle("decomposition/project_hull_vertices", base->get_project_hull_vertices());
}

void opt_list_primitives(OptionSink &out) {
	out.add(Variant::VECTOR3, "primitive/size", Vector3(2.0, 2.0, 2.0));
	out.add(Variant::FLOAT, "primitive/height", 1.0);
	out.add(Variant::FLOAT, "primitive/radius", 1.0);
	out.add(Variant::VECTOR3, "primitive/position", Vector3());
	out.add(Variant::VECTOR3, "primitive/rotation", Vector3());
}

void opt_list_mesh_node(OptionSink &out) {
	opt_list_script_and_skip(out);
	opt_list_physics(out);
	opt_list_render(out);
	opt_list_decomposition(out);
	opt_list_primitives(out);
	out.choice("generate/occluder", "Disabled,Mesh + Occluder,Occluder Only", 0, OPT_REFRESH);
	out.add(Variant::FLOAT, "occluder/simplification_distance", 0.1f, PROPERTY_HINT_RANGE, "0.0,2.0,0.01");
}

void opt_list_mesh(OptionSink &out) {
	out.toggle("save_to_file/enabled", false, true);
	out.text("save_to_file/path", PROPERTY_HINT_SAVE_FILE, "*.oresb,*.ores");
	out.text("save_to_file/fallback_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR);
	for (const char *name : { "shadow_meshes", "lightmap_uv", "lods" }) {
		out.choice(String("generate/") + name, "Default,Enable,Disable", 0);
	}
	out.add(Variant::FLOAT, "lods/normal_merge_angle", 20.0f, PROPERTY_HINT_RANGE, "0,180,1,degrees");
}

void opt_list_material(OptionSink &out) {
	out.toggle("use_external/enabled", false, true);
	out.text("use_external/path", PROPERTY_HINT_FILE, "*.omat,*.oresb,*.ores");
	out.text("use_external/fallback_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR);
}

void opt_list_slice(OptionSink &out, int in_slice) {
	using SceneImportRules::get_slice_key;
	out.text(get_slice_key(in_slice, "name"));
	out.add(Variant::INT, get_slice_key(in_slice, "start_frame"), 0);
	out.add(Variant::INT, get_slice_key(in_slice, "end_frame"), 0);
	out.choice(get_slice_key(in_slice, "loop_mode"), OPT_LOOP_MODES, 0);
	out.toggle(get_slice_key(in_slice, "save_to_file/enabled"), false, true);
	out.text(get_slice_key(in_slice, "save_to_file/path"), PROPERTY_HINT_SAVE_FILE, "*.oresb,*.anim,*.ores");
	out.text(get_slice_key(in_slice, "save_to_file/fallback_path"), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR);
	out.toggle(get_slice_key(in_slice, "save_to_file/keep_custom_tracks"), false);
}

void opt_list_animation(OptionSink &out) {
	out.choice("settings/loop_mode", OPT_LOOP_MODES, 0);
	out.toggle("save_to_file/enabled", false, true);
	out.text("save_to_file/path", PROPERTY_HINT_SAVE_FILE, "*.oresb,*.anim,*.ores");
	out.text("save_to_file/fallback_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR);
	// This default is a string, unlike the one of the slices, and saved files rely on it.
	out.add(Variant::BOOL, "save_to_file/keep_custom_tracks", String());
	out.add(Variant::INT, "slices/amount", 0, PROPERTY_HINT_RANGE, "0,256,1", OPT_REFRESH);

	for (int slice = 0; slice < 256; slice++) {
		opt_list_slice(out, slice);
	}
}

void opt_list_animation_node(OptionSink &out) {
	opt_list_script_and_skip(out);
	out.toggle("optimizer/enabled", true, true);
	out.add(Variant::FLOAT, "optimizer/max_velocity_error", 0.01, PROPERTY_HINT_RANGE, "0,1,0.01");
	out.add(Variant::FLOAT, "optimizer/max_angular_error", 0.01, PROPERTY_HINT_RANGE, "0,1,0.01");
	// The range text sits in a field with no hint, and the dock has always shown it that way.
	out.add(Variant::INT, "optimizer/max_precision_error", 3, PROPERTY_HINT_NONE, "1,6,1");
	out.toggle("compression/enabled", false, true);
	out.add(Variant::INT, "compression/page_size", 8, PROPERTY_HINT_RANGE, "4,512,1,suffix:kb");
	for (const char *channel : { "position", "rotation", "scale" }) {
		out.choice(String("import_tracks/") + channel, OPT_TRACK_MODES, 1);
	}
}

void opt_list_rest_warning(OptionSink &out, const String &in_name, const String &in_message) {
	out.add(Variant::STRING, in_name, in_message, PROPERTY_HINT_MULTILINE_TEXT, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY);
}

void opt_list_skeleton_node(OptionSink &out) {
	opt_list_script_and_skip(out);
	out.choice("rest_pose/load_pose", "Default Pose,Use AnimationPlayer,Load External Animation", 0, OPT_REFRESH);
	out.resource("rest_pose/external_animation_library", "Animation,AnimationLibrary", OPT_REFRESH);
	out.add(Variant::STRING, "rest_pose/selected_animation", String(), PROPERTY_HINT_ENUM, "", OPT_REFRESH);
	out.add(Variant::FLOAT, "rest_pose/selected_timestamp", 0.0f, PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:s");

	// These texts are not translated.
	opt_list_rest_warning(out, U"rest_pose/\u26A0_validation_warning/mismatched_or_empty_profile",
			"The external rest animation is missing some bones. "
			"Consider disabling Remove Immutable Tracks on the other file.");
	opt_list_rest_warning(out, U"rest_pose/\u26A0_validation_warning/profile_must_not_be_retargeted",
			"This external rest animation appears to have been imported with a BoneMap. "
			"Disable the bone map when exporting a rest animation from the reference model.");
	opt_list_rest_warning(out, U"rest_pose//no_animation_chosen",
			"Select an animation: Find a FBX or glTF in a compatible rest pose "
			"and export a compatible animation from its import settings.");
	out.resource("retarget/bone_map", BoneMap::get_static_class_name(), OPT_REFRESH);
}

String opt_script_filter() {
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("Script", &extensions);
	String filter;
	for (const String &extension : extensions) {
		filter += (filter.is_empty() ? "*." : ",*.") + extension;
	}
	return filter;
}

// Whether an option of the animation group is switched off by animation/import.
bool opt_animation_switched_off(const String &in_option, const HashMap<StringName, Variant> &in_options) {
	if (!in_option.begins_with("animation/") || in_option == "animation/import") {
		return false;
	}
	return !bool(in_options["animation/import"]);
}

bool opt_bool_option(const HashMap<StringName, Variant> &in_options, const StringName &in_key) {
	return in_options.has(in_key) && in_options[in_key].operator bool();
}

Visibility opt_visibility_decomposition(const String &in_option, const HashMap<StringName, Variant> &in_options, bool in_physics) {
	const int decompose = int(ShapeKind::DECOMPOSE_CONVEX);
	if (!in_physics || !(in_options["physics/shape_type"] == Variant(decompose))) {
		return Visibility::HIDDEN;
	}
	if (in_option == "decomposition/advanced") {
		return Visibility::SHOWN;
	}
	// The precision slider and the detailed settings replace each other.
	const bool advanced = opt_bool_option(in_options, "decomposition/advanced");
	const bool is_precision = in_option == "decomposition/precision";
	return advanced != is_precision ? Visibility::SHOWN : Visibility::HIDDEN;
}

Visibility opt_visibility_primitive(const String &in_option, const HashMap<StringName, Variant> &in_options, bool in_physics) {
	const int shape = in_options["physics/shape_type"].operator int();
	const bool round_body = shape == int(ShapeKind::SPHERE) || shape == int(ShapeKind::CYLINDER) || shape == int(ShapeKind::CAPSULE);
	bool shown = false;
	if (in_option == "primitive/position" || in_option == "primitive/rotation") {
		shown = shape >= int(ShapeKind::BOX);
	} else if (in_option == "primitive/size") {
		shown = shape == int(ShapeKind::BOX);
	} else if (in_option == "primitive/radius") {
		shown = round_body;
	} else {
		shown = shape == int(ShapeKind::CYLINDER) || shape == int(ShapeKind::CAPSULE);
	}
	return in_physics && shown ? Visibility::SHOWN : Visibility::HIDDEN;
}

Visibility opt_visibility_mesh_node(const String &in_option, const HashMap<StringName, Variant> &in_options) {
	const bool physics = opt_bool_option(in_options, "generate/physics");
	if (in_option.contains("physics/")) {
		return physics ? Visibility::SHOWN : Visibility::HIDDEN;
	}
	if (in_option.contains("decomposition/")) {
		return opt_visibility_decomposition(in_option, in_options, physics);
	}
	const bool is_primitive_detail = in_option == "primitive/position" || in_option == "primitive/rotation" || in_option == "primitive/size" || in_option == "primitive/radius" || in_option == "primitive/height";
	if (is_primitive_detail) {
		return opt_visibility_primitive(in_option, in_options, physics);
	}
	if (in_option == "occluder/simplification_distance") {
		// Shown only while an occluder is made.
		const bool occluder = in_options.has("generate/occluder") && in_options["generate/occluder"].operator signed int() != int(SceneImportRules::OccluderMode::DISABLED);
		return occluder ? Visibility::SHOWN : Visibility::HIDDEN;
	}
	return Visibility::UNDECIDED;
}

// A detail option follows the switch that turns its group on, and no plugin is asked about it.
Visibility opt_visibility_follows(const HashMap<StringName, Variant> &in_options, const char *in_switch_option) {
	return bool(in_options[in_switch_option]) ? Visibility::SHOWN : Visibility::HIDDEN;
}

Ref<Animation> opt_pick_rest_animation(Object *in_external, const Ref<Animation> &in_direct, const String &in_selected) {
	const Ref<AnimationLibrary> library(in_external);
	if (library.is_null()) {
		return in_direct;
	}
	LocalVector<StringName> names;
	library->get_animation_list(&names);
	const String name = names.size() == 1 ? String(names[0]) : in_selected;
	return library->has_animation(name) ? library->get_animation(name) : in_direct;
}

RestWarning opt_judge_rest_animation(const Ref<Animation> &in_animation, const HashMap<StringName, Variant> &in_options) {
	Ref<BoneMap> bone_map;
	if (in_options.has("retarget/bone_map")) {
		bone_map = in_options["retarget/bone_map"];
	}
	const Ref<SkeletonProfile> profile = bone_map.is_valid() ? bone_map->get_profile() : Ref<SkeletonProfile>();

	HashSet<StringName> bones_left;
	if (in_animation.is_valid() && bone_map.is_valid() && profile.is_valid()) {
		for (int i = 0; i < profile->get_bone_size(); i++) {
			const StringName bone = bone_map->get_skeleton_bone_name(profile->get_bone_name(i));
			if (bone) {
				bones_left.insert(bone);
			}
		}
	}

	bool has_unique_names = false;
	int found = 0;
	for (int track = 0; in_animation.is_valid() && track < in_animation->get_track_count(); track++) {
		const Animation::TrackType type = in_animation->track_get_type(track);
		if (type != Animation::TYPE_POSITION_3D && type != Animation::TYPE_ROTATION_3D) {
			continue;
		}
		const EntityPath path = in_animation->track_get_path(track);
		const StringName bone = path.get_concatenated_subnames();
		if (!bone) {
			continue;
		}
		has_unique_names = has_unique_names || String(path.get_concatenated_names()).begins_with("%");
		bones_left.erase(bone);
		found++;
	}
	return SceneImportRules::get_rest_warning(in_animation.is_valid(), has_unique_names, found, !bones_left.is_empty());
}

Visibility opt_visibility_rest_pose(const String &in_option, const HashMap<StringName, Variant> &in_options) {
	const int load_pose = in_options.has("rest_pose/load_pose") ? int(in_options["rest_pose/load_pose"]) : 0;
	if (load_pose == 0) {
		return in_option == "rest_pose/load_pose" ? Visibility::UNDECIDED : Visibility::HIDDEN;
	}

	RestWarning warning = RestWarning::NONE;
	if (load_pose == 1 && in_option == "rest_pose/external_animation_library") {
		return Visibility::HIDDEN;
	}
	if (load_pose == 2) {
		Object *external = in_options["rest_pose/external_animation_library"];
		const Ref<Animation> direct(external);
		if (direct.is_valid() && in_option == "rest_pose/selected_animation") {
			return Visibility::HIDDEN;
		}
		const String selected = in_options["rest_pose/selected_animation"];
		warning = opt_judge_rest_animation(opt_pick_rest_animation(external, direct, selected), in_options);
	}

	if (in_option.ends_with("profile_must_not_be_retargeted")) {
		return warning == RestWarning::RETARGETED ? Visibility::SHOWN : Visibility::HIDDEN;
	}
	if (in_option.ends_with("mismatched_or_empty_profile")) {
		return warning == RestWarning::FEW_BONES ? Visibility::SHOWN : Visibility::HIDDEN;
	}
	if (in_option.ends_with("no_animation_chosen")) {
		return warning == RestWarning::NO_ANIMATION ? Visibility::SHOWN : Visibility::HIDDEN;
	}
	return Visibility::UNDECIDED;
}

Visibility opt_visibility_skeleton_node(const String &in_option, const HashMap<StringName, Variant> &in_options) {
	const bool use_retarget = Object::cast_to<BoneMap>(in_options["retarget/bone_map"].get_validated_object()) != nullptr;
	if (!use_retarget && in_option != "retarget/bone_map" && in_option.begins_with("retarget/")) {
		return Visibility::HIDDEN;
	}
	return in_option.begins_with("rest_pose/") ? opt_visibility_rest_pose(in_option, in_options) : Visibility::UNDECIDED;
}

Visibility opt_visibility_animation(const String &in_option, const HashMap<StringName, Variant> &in_options) {
	if (in_option == "save_to_file/path" || in_option == "save_to_file/keep_custom_tracks") {
		return opt_visibility_follows(in_options, "save_to_file/enabled");
	}
	if (in_option.begins_with("slice_")) {
		const int shown_count = in_options["slices/amount"];
		const int slice = in_option.get_slicec('_', 1).to_int() - 1;
		return slice >= shown_count ? Visibility::HIDDEN : Visibility::UNDECIDED;
	}
	return Visibility::UNDECIDED;
}

Visibility opt_visibility_animation_node(const String &in_option, const HashMap<StringName, Variant> &in_options) {
	for (const char *group : { "optimizer", "compression" }) {
		const String prefix = String(group) + "/";
		const String switch_option = prefix + "enabled";
		if (in_option.begins_with(prefix) && in_option != switch_option && !bool(in_options[switch_option])) {
			return Visibility::HIDDEN;
		}
	}
	return Visibility::UNDECIDED;
}

Visibility opt_visibility_for(ResourceImporterScene::InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) {
	switch (in_category) {
		case ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE:
			return opt_visibility_mesh_node(in_option, in_options);
		case ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MESH:
			return in_option == "save_to_file/path" ? opt_visibility_follows(in_options, "save_to_file/enabled") : Visibility::UNDECIDED;
		case ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MATERIAL:
			return in_option == "use_external/path" ? opt_visibility_follows(in_options, "use_external/enabled") : Visibility::UNDECIDED;
		case ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_ANIMATION:
			return opt_visibility_animation(in_option, in_options);
		case ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE:
			return opt_visibility_animation_node(in_option, in_options);
		case ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE:
			return opt_visibility_skeleton_node(in_option, in_options);
		default:
			return Visibility::UNDECIDED;
	}
}

} //namespace

void ResourceImporterScene::get_internal_import_options(InternalImportCategory in_category, List<ImportOption> *out_options) const {
	OptionSink sink(out_options);
	switch (in_category) {
		case INTERNAL_IMPORT_CATEGORY_NODE: {
			sink.text("node/node_type", PROPERTY_HINT_TYPE_STRING, "Entity");
			sink.resource("node/script", Script::get_static_class_name());
			sink.toggle("import/skip_import", false, true);
		} break;
		case INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE:
			opt_list_mesh_node(sink);
			break;
		case INTERNAL_IMPORT_CATEGORY_MESH:
			opt_list_mesh(sink);
			break;
		case INTERNAL_IMPORT_CATEGORY_MATERIAL:
			opt_list_material(sink);
			break;
		case INTERNAL_IMPORT_CATEGORY_ANIMATION:
			opt_list_animation(sink);
			break;
		case INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE:
			opt_list_animation_node(sink);
			break;
		case INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE:
			opt_list_skeleton_node(sink);
			break;
		default:
			break;
	}

	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		plugin->get_internal_import_options(EditorScenePostImportPlugin::InternalImportCategory(in_category), out_options);
	}
}

bool ResourceImporterScene::get_internal_option_visibility(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	const bool skipped = in_options.has("import/skip_import") && in_option != "import/skip_import" && bool(in_options["import/skip_import"]);
	if (skipped) {
		return false;
	}
	const Visibility builtin = opt_visibility_for(in_category, in_option, in_options);
	if (builtin != Visibility::UNDECIDED) {
		return builtin == Visibility::SHOWN;
	}

	// The first plugin that answers with a boolean decides, so a second plugin cannot change it.
	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		const Variant answer = plugin->get_internal_option_visibility(EditorScenePostImportPlugin::InternalImportCategory(in_category), _scene_import_type, in_option, in_options);
		if (answer.get_type() == Variant::BOOL) {
			return answer;
		}
	}
	return true;
}

bool ResourceImporterScene::get_internal_option_update_view_required(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	if (in_category == INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE) {
		const bool changes_shape = in_option == "generate/physics" || in_option == "physics/shape_type" || in_option.contains("decomposition/") || in_option.contains("primitive/");
		if (changes_shape) {
			return true;
		}
	}

	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		const Variant answer = plugin->get_internal_option_update_view_required(EditorScenePostImportPlugin::InternalImportCategory(in_category), in_option, in_options);
		if (answer.get_type() == Variant::BOOL) {
			return answer;
		}
	}
	return false;
}

void ResourceImporterScene::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	OptionSink sink(out_options);
	sink.text("nodes/root_type", PROPERTY_HINT_TYPE_STRING, "Entity");
	sink.text("nodes/root_name");
	sink.resource("nodes/root_script", Script::get_static_class_name());

	sink.toggle("mesh_library/use_node_names_as_mesh_names", false);
	sink.toggle("mesh_library/create_categories_from_hierarchy", false);
	sink.toggle("array_mesh/deduplicate_surfaces", true);
	sink.toggle("nodes/apply_root_scale", true);
	sink.add(Variant::FLOAT, "nodes/root_scale", 1.0, PROPERTY_HINT_RANGE, "0.001,1000,0.001");
	sink.toggle("nodes/import_as_skeleton_bones", false);
	sink.toggle("nodes/use_name_suffixes", true, true);
	sink.toggle("nodes/use_node_type_suffixes", true);
	sink.toggle("meshes/ensure_tangents", true);
	sink.toggle("meshes/generate_lods", true);
	sink.toggle("meshes/create_shadow_meshes", true);
	sink.choice("meshes/light_baking", "Disabled,Static,Static Lightmaps,Dynamic", 1, OPT_REFRESH);
	sink.add(Variant::FLOAT, "meshes/lightmap_texel_size", 0.2, PROPERTY_HINT_RANGE, "0.001,100,0.001");
	sink.toggle("meshes/force_disable_compression", false);
	sink.toggle("skins/use_named_skins", true);
	sink.toggle("animation/import", true);
	sink.add(Variant::FLOAT, "animation/fps", 30, PROPERTY_HINT_RANGE, "1,120,1");
	// Trimming starts on for FBX files only.
	sink.toggle("animation/trimming", in_path.has_extension("fbx"));
	sink.toggle("animation/remove_immutable_tracks", true);
	sink.toggle("animation/import_rest_as_RESET", false);
	sink.text("import_script/path", PROPERTY_HINT_FILE, opt_script_filter());
	sink.choice("materials/extract", "Keep Internal,Extract Once,Extract and Overwrite", 0);
	sink.choice("materials/extract_format", "Text (*.ores),Binary (*.oresb),Material (*.material)", 0);
	sink.text("materials/extract_path", PROPERTY_HINT_DIR);
	sink.add(Variant::DICTIONARY, "_subresources", Dictionary(), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR);

	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		plugin->get_import_options(in_path, out_options);
	}
	for (const Ref<EditorSceneFormatImporter> &importer : scene_importers) {
		importer->get_import_options(in_path, out_options);
	}
}

bool ResourceImporterScene::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	const Visibility by_type = SceneImportRules::get_type_visibility(_scene_import_type, in_option);
	if (by_type != Visibility::UNDECIDED) {
		return by_type == Visibility::SHOWN;
	}
	if (_scene_import_type == "Prefab" && opt_animation_switched_off(in_option, in_options)) {
		return false;
	}

	if (in_option == "nodes/use_node_type_suffixes" && in_options.has("nodes/use_name_suffixes")) {
		return in_options["nodes/use_name_suffixes"];
	}
	// Only the Static Lightmaps mode of light baking uses a texel size.
	if (in_option == "meshes/lightmap_texel_size" && int(in_options["meshes/light_baking"]) != int(SceneImportRules::LightBake::STATIC_LIGHTMAPS)) {
		return false;
	}

	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		const Variant answer = plugin->get_option_visibility(in_path, _scene_import_type, in_option, in_options);
		if (answer.get_type() == Variant::BOOL && !answer) {
			return false;
		}
	}
	for (const Ref<EditorSceneFormatImporter> &importer : scene_importers) {
		const Variant answer = importer->get_option_visibility(in_path, _scene_import_type, in_option, in_options);
		if (answer.get_type() == Variant::BOOL && !answer) {
			return false;
		}
	}
	return true;
}
