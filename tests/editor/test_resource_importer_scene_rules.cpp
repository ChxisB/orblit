/**************************************************************************/
/*  test_resource_importer_scene_rules.cpp                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_resource_importer_scene_rules)

#ifdef TOOLS_ENABLED

#include "editor/import/spatial/resource_importer_scene_rules.h"

namespace TestResourceImporterSceneRules {

using namespace SceneImportRules;

TEST_CASE("[Editor][SceneImportRules] A name hint is a marked suffix and copy numbers are ignored") {
	CHECK(has_name_hint("wall-col", "col"));
	CHECK(has_name_hint("wall_col", "col"));
	CHECK(has_name_hint("Wall-COL", "col"));
	CHECK(has_name_hint("wall-col_001", "col"));
	CHECK(has_name_hint("wall-col 2", "col"));
	CHECK(has_name_hint("$col_wall", "col"));
	CHECK_FALSE(has_name_hint("wall", "col"));
	CHECK_FALSE(has_name_hint("wallcol", "col"));
	CHECK_FALSE(has_name_hint("wall-col-x", "col"));
	CHECK_FALSE(has_name_hint("col-wall", "col"));
}

TEST_CASE("[Editor][SceneImportRules] Stripping a hint keeps the copy marks, and drops them when nothing matches") {
	CHECK(strip_name_hint("wall-col", "col") == "wall");
	CHECK(strip_name_hint("wall_col", "col") == "wall");
	CHECK(strip_name_hint("wall-col_001", "col") == "wall_001");
	CHECK(strip_name_hint("wall-Col", "col") == "wall");
	CHECK(strip_name_hint("a$colb", "col") == "ab");
	CHECK(strip_name_hint("-col", "col").is_empty());
	// Without a hint the copy marks are cut as well.
	CHECK(strip_name_hint("wall_01", "col") == "wall");
	CHECK(strip_name_hint("wall", "col") == "wall");
}

TEST_CASE("[Editor][SceneImportRules] The first matching hint decides the role of a node") {
	CHECK(get_node_role("a-occ", false) == NodeRole::OCCLUDER);
	CHECK(get_node_role("a-occonly", true) == NodeRole::OCCLUDER);
	CHECK(get_node_role("a-navmesh", true) == NodeRole::NAVMESH);
	CHECK(get_node_role("a-navmesh", false) == NodeRole::PLAIN);
	CHECK(get_node_role("a-colonly", false) == NodeRole::COLLISION_ONLY);
	CHECK(get_node_role("a-convcolonly", true) == NodeRole::COLLISION_ONLY);
	CHECK(get_node_role("a-rigid", true) == NodeRole::RIGID_BODY);
	CHECK(get_node_role("a-rigid", false) == NodeRole::PLAIN);
	CHECK(get_node_role("a-col", true) == NodeRole::COLLISION);
	CHECK(get_node_role("a-convcol", true) == NodeRole::COLLISION);
	CHECK(get_node_role("a-col", false) == NodeRole::PLAIN);
	CHECK(get_node_role("car-vehicle", false) == NodeRole::VEHICLE);
	CHECK(get_node_role("tire-wheel", true) == NodeRole::WHEEL);
	CHECK(get_node_role("plain", true) == NodeRole::MESH_DATA);
	CHECK(get_node_role("plain", false) == NodeRole::PLAIN);
}

TEST_CASE("[Editor][SceneImportRules] The import type hides the options it has no use for") {
	CHECK(get_type_visibility("MeshLibrary", "mesh_library/use_node_names_as_mesh_names") == Visibility::SHOWN);
	CHECK(get_type_visibility("Prefab", "mesh_library/use_node_names_as_mesh_names") == Visibility::HIDDEN);
	CHECK(get_type_visibility("ArrayMesh", "array_mesh/deduplicate_surfaces") == Visibility::SHOWN);
	CHECK(get_type_visibility("MeshLibrary", "array_mesh/deduplicate_surfaces") == Visibility::HIDDEN);

	CHECK(get_type_visibility("Prefab", "nodes/root_type") == Visibility::UNDECIDED);
	CHECK(get_type_visibility("Prefab", "animation/fps") == Visibility::UNDECIDED);

	CHECK(get_type_visibility("AnimationLibrary", "animation/import") == Visibility::HIDDEN);
	CHECK(get_type_visibility("AnimationLibrary", "nodes/root_script") == Visibility::HIDDEN);
	CHECK(get_type_visibility("AnimationLibrary", "meshes/generate_lods") == Visibility::HIDDEN);
	CHECK(get_type_visibility("AnimationLibrary", "skins/use_named_skins") == Visibility::HIDDEN);
	CHECK(get_type_visibility("AnimationLibrary", "animation/fps") == Visibility::UNDECIDED);
	CHECK(get_type_visibility("AnimationLibrary", "nodes/root_scale") == Visibility::UNDECIDED);

	for (const String type : { "MeshLibrary", "ArrayMesh" }) {
		CHECK(get_type_visibility(type, "animation/fps") == Visibility::HIDDEN);
		CHECK(get_type_visibility(type, "skins/use_named_skins") == Visibility::HIDDEN);
		CHECK(get_type_visibility(type, "import_script/path") == Visibility::HIDDEN);
		CHECK(get_type_visibility(type, "nodes/root_scale") == Visibility::SHOWN);
		CHECK(get_type_visibility(type, "nodes/root_name") == Visibility::HIDDEN);
		CHECK(get_type_visibility(type, "meshes/generate_lods") == Visibility::UNDECIDED);
	}
}

TEST_CASE("[Editor][SceneImportRules] An automatic shape follows the body type") {
	const int box = int(ShapeKind::BOX);
	const int automatic = int(ShapeKind::AUTOMATIC);
	const int dynamic = int(BodyKind::DYNAMIC);
	const int area = int(BodyKind::AREA);

	CHECK(resolve_shape_kind(nullptr, nullptr) == ShapeKind::TRIMESH);
	CHECK(resolve_shape_kind(&automatic, nullptr) == ShapeKind::TRIMESH);
	CHECK(resolve_shape_kind(nullptr, &dynamic) == ShapeKind::DECOMPOSE_CONVEX);
	CHECK(resolve_shape_kind(&automatic, &area) == ShapeKind::TRIMESH);
	CHECK(resolve_shape_kind(&box, &dynamic) == ShapeKind::BOX);
}

TEST_CASE("[Editor][SceneImportRules] The physics mode follows the body type when physics is on") {
	const int statistics = int(BodyKind::STATIC);
	const int dynamic = int(BodyKind::DYNAMIC);
	const int area = int(BodyKind::AREA);
	const int unknown = 9;

	CHECK(get_physics_mode(false, &dynamic) == PhysicsMode::NONE);
	CHECK(get_physics_mode(true, nullptr) == PhysicsMode::MESH_AND_STATIC);
	CHECK(get_physics_mode(true, &statistics) == PhysicsMode::MESH_AND_STATIC);
	CHECK(get_physics_mode(true, &dynamic) == PhysicsMode::RIGID_AND_MESH);
	CHECK(get_physics_mode(true, &area) == PhysicsMode::AREA_ONLY);
	CHECK(get_physics_mode(true, &unknown) == PhysicsMode::MESH_AND_STATIC);
}

TEST_CASE("[Editor][SceneImportRules] A rest animation is judged by the bones it moves") {
	CHECK(get_rest_warning(false, false, 99, false) == RestWarning::NO_ANIMATION);
	CHECK(get_rest_warning(true, true, 99, false) == RestWarning::RETARGETED);
	CHECK(get_rest_warning(true, false, 14, false) == RestWarning::FEW_BONES);
	CHECK(get_rest_warning(true, false, 15, true) == RestWarning::FEW_BONES);
	CHECK(get_rest_warning(true, false, 15, false) == RestWarning::NONE);
}

TEST_CASE("[Editor][SceneImportRules] A lightmap cache is placed by its checksum and known ones are skipped") {
	Vector<String> sums;
	CHECK(get_cache_slot(sums, "b") == 0);

	sums.push_back("b");
	sums.push_back("d");
	CHECK(get_cache_slot(sums, "a") == 0);
	CHECK(get_cache_slot(sums, "c") == 1);
	CHECK(get_cache_slot(sums, "e") == 2);
	CHECK(get_cache_slot(sums, "b") == CACHE_KNOWN);
	CHECK(get_cache_slot(sums, "d") == CACHE_KNOWN);
}

TEST_CASE("[Editor][SceneImportRules] Slice settings are packed in sevens with the times in seconds") {
	CHECK(get_slice_key(0, "name") == "slice_1/name");
	CHECK(get_slice_key(11, "save_to_file/path") == "slice_12/save_to_file/path");

	Dictionary settings;
	settings["slices/amount"] = 2;
	for (int i = 0; i < 2; i++) {
		settings[get_slice_key(i, "name")] = i == 0 ? "walk" : "run";
		settings[get_slice_key(i, "start_frame")] = i * 30;
		settings[get_slice_key(i, "end_frame")] = i * 30 + 15;
		settings[get_slice_key(i, "loop_mode")] = Animation::LOOP_LINEAR;
		settings[get_slice_key(i, "save_to_file/enabled")] = i == 1;
		settings[get_slice_key(i, "save_to_file/path")] = "res://clip.anim";
		settings[get_slice_key(i, "save_to_file/keep_custom_tracks")] = true;
	}

	const Array slices = get_animation_slices(settings, 30.0f);
	REQUIRE(slices.size() == 14);
	CHECK(String(slices[0]) == "walk");
	CHECK(float(slices[1]) == doctest::Approx(0.0f));
	CHECK(float(slices[2]) == doctest::Approx(0.5f));
	CHECK(int(slices[3]) == int(Animation::LOOP_LINEAR));
	CHECK_FALSE(bool(slices[4]));
	CHECK(String(slices[5]) == "res://clip.anim");
	CHECK(bool(slices[6]));
	CHECK(String(slices[7]) == "run");
	CHECK(float(slices[8]) == doctest::Approx(1.0f));
	CHECK(float(slices[9]) == doctest::Approx(1.5f));
	CHECK(bool(slices[11]));

	settings["slices/amount"] = 0;
	CHECK(get_animation_slices(settings, 30.0f).is_empty());

	Dictionary sparse;
	sparse["slices/amount"] = 1;
	CHECK(get_animation_slices(sparse, 30.0f).size() == 7);
	CHECK(sparse.size() == 1);
}

TEST_CASE("[Editor][SceneImportRules] Only position, rotation and scale tracks are trimmed") {
	CHECK(get_trim_channel(Animation::TYPE_POSITION_3D) == CHANNEL_POSITION);
	CHECK(get_trim_channel(Animation::TYPE_ROTATION_3D) == CHANNEL_ROTATION);
	CHECK(get_trim_channel(Animation::TYPE_SCALE_3D) == CHANNEL_SCALE);
	CHECK(get_trim_channel(Animation::TYPE_BLEND_SHAPE) == -1);
	CHECK(get_trim_channel(Animation::TYPE_VALUE) == -1);
}

TEST_CASE("[Editor][SceneImportRules] A new track keeps the tracks of a node in channel order") {
	const EntityPath node("Node");
	Ref<Animation> anim;
	anim.instantiate();
	anim->track_set_path(anim->add_track(Animation::TYPE_POSITION_3D), EntityPath("Other"));
	anim->track_set_path(anim->add_track(Animation::TYPE_POSITION_3D), node);
	anim->track_set_path(anim->add_track(Animation::TYPE_SCALE_3D), node);
	anim->track_set_path(anim->add_track(Animation::TYPE_POSITION_3D), EntityPath("Last"));

	// Rotation goes between the position and the scale of the same node.
	CHECK(get_track_insert_position(**anim, node, Animation::TYPE_ROTATION_3D) == 2);
	// A node without tracks gets no position, so the track is appended.
	CHECK(get_track_insert_position(**anim, EntityPath("Nothing"), Animation::TYPE_POSITION_3D) == -1);

	// A position goes in front of a scale track that is already there.
	Ref<Animation> scaled;
	scaled.instantiate();
	scaled->track_set_path(scaled->add_track(Animation::TYPE_POSITION_3D), EntityPath("Other"));
	scaled->track_set_path(scaled->add_track(Animation::TYPE_SCALE_3D), node);
	CHECK(get_track_insert_position(**scaled, node, Animation::TYPE_POSITION_3D) == 1);

	// A scale goes behind the position and the rotation.
	Ref<Animation> moved;
	moved.instantiate();
	moved->track_set_path(moved->add_track(Animation::TYPE_POSITION_3D), node);
	moved->track_set_path(moved->add_track(Animation::TYPE_ROTATION_3D), node);
	CHECK(get_track_insert_position(**moved, node, Animation::TYPE_SCALE_3D) == 2);
}

TEST_CASE("[Editor][SceneImportRules] Kept tracks move to the front in order and the rest are removed") {
	Ref<Animation> anim;
	anim.instantiate();
	for (int i = 0; i < 5; i++) {
		anim->track_set_path(anim->add_track(Animation::TYPE_POSITION_3D), EntityPath(String::num_int64(i)));
	}

	LocalVector<int> kept;
	kept.push_back(1);
	kept.push_back(3);
	kept.push_back(4);
	keep_tracks(**anim, kept);

	REQUIRE(anim->get_track_count() == 3);
	CHECK(anim->track_get_path(0) == EntityPath("1"));
	CHECK(anim->track_get_path(1) == EntityPath("3"));
	CHECK(anim->track_get_path(2) == EntityPath("4"));

	keep_tracks(**anim, LocalVector<int>());
	CHECK(anim->get_track_count() == 0);
}

} //namespace TestResourceImporterSceneRules

#endif // TOOLS_ENABLED
