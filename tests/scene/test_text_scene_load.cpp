/**************************************************************************/
/*  test_text_scene_load.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_text_scene_load)

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "scene/resources/prefab.h"
#include "scene/resources/resource_format_text.h"
#include "tests/test_utils.h"

namespace TestTextSceneLoad {

String read_text(const String &in_path) {
	return FileAccess::get_file_as_string(in_path);
}

void write_text(const String &in_path, const String &in_text) {
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(in_text);
}

Ref<Prefab> pack_and_save(Entity *in_root, const String &in_path) {
	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(in_root) == OK);
	REQUIRE(ResourceSaver::save(prefab, in_path) == OK);
	return prefab;
}

TEST_CASE("[Prefab][TextScene] A saved tree loads back with owners, groups, signals and a sub scene") {
	const String sub_path = TestUtils::get_temp_path("text_load_sub.oscn");
	Entity *sub_root = heap_new(Entity);
	sub_root->set_name("Sub");
	Entity *sub_child = heap_new(Entity);
	sub_child->set_name("SubChild");
	sub_root->add_child(sub_child);
	sub_child->set_owner(sub_root);
	pack_and_save(sub_root, sub_path);
	heap_delete(sub_root);

	Ref<Prefab> sub_prefab = ResourceLoader::load(sub_path, "Prefab", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(sub_prefab.is_valid());

	Entity *root = heap_new(Entity);
	root->set_name("Root");
	Entity *a = heap_new(Entity);
	a->set_name("A");
	Entity *a_child = heap_new(Entity);
	a_child->set_name("AChild");
	Entity *b = heap_new(Entity);
	b->set_name("B");
	root->add_child(a);
	a->add_child(a_child);
	root->add_child(b);
	a->set_owner(root);
	a_child->set_owner(root);
	b->set_owner(root);
	a->add_to_group("kept", true);
	a_child->add_to_group("kept", true);
	// A saved connection needs a method the class binds by name.
	a->connect("started", Callable(b, "get_name"), Object::CONNECT_PERSIST);

	Entity *placed = sub_prefab->instantiate();
	REQUIRE(placed != nullptr);
	root->add_child(placed);
	placed->set_owner(root);

	const String path = TestUtils::get_temp_path("text_load_tree.oscn");
	pack_and_save(root, path);
	heap_delete(root);

	Error err = OK;
	Ref<Prefab> loaded = ResourceLoader::load(path, "Prefab", ResourceFormatLoader::CACHE_MODE_IGNORE, &err);
	REQUIRE(err == OK);
	REQUIRE(loaded.is_valid());
	Entity *tree = loaded->instantiate();
	REQUIRE(tree != nullptr);

	CHECK(tree->get_name() == "Root");
	REQUIRE(tree->get_child_count() == 3);
	Entity *a2 = tree->get_entity_or_null(EntityPath("A"));
	Entity *a_child2 = tree->get_entity_or_null(EntityPath("A/AChild"));
	Entity *b2 = tree->get_entity_or_null(EntityPath("B"));
	Entity *placed2 = tree->get_entity_or_null(EntityPath("Sub"));
	REQUIRE(a2 != nullptr);
	REQUIRE(a_child2 != nullptr);
	REQUIRE(b2 != nullptr);
	REQUIRE(placed2 != nullptr);

	CHECK(a2->get_owner() == tree);
	CHECK(a_child2->get_owner() == tree);
	CHECK(b2->get_owner() == tree);
	CHECK(a2->is_in_group("kept"));
	CHECK(a_child2->is_in_group("kept"));
	CHECK_FALSE(b2->is_in_group("kept"));
	CHECK(a2->is_connected("started", Callable(b2, "get_name")));

	CHECK(placed2->get_scene_file_path() == sub_path);
	CHECK(placed2->get_owner() == tree);
	CHECK(placed2->get_child_count() == 1);
	CHECK(placed2->get_child(0)->get_name() == "SubChild");

	heap_delete(tree);
}

// The tag lines are indented and the sub resources are not in file order of the nodes.
TEST_CASE("[Prefab][TextScene] Progress ends at one when tags are indented") {
	const String path = TestUtils::get_temp_path("text_load_progress.oscn");
	write_text(path,
			"[orb_scene format=3]\n"
			"\n"
			"  [sub_resource type=\"Resource\" id=\"Resource_a\"]\n"
			"\n"
			"\t[sub_resource type=\"Resource\" id=\"Resource_b\"]\n"
			"\n"
			"[node name=\"Root\" type=\"Entity\"]\n"
			"\n"
			"   [node name=\"Child\" type=\"Entity\" parent=\".\"]\n");

	ResourceFormatLoaderText format_loader;
	Error err = OK;
	float progress = 0.0f;
	Ref<Resource> loaded = format_loader.load(path, path, &err, false, &progress, ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(err == OK);
	REQUIRE(loaded.is_valid());
	CHECK(progress == doctest::Approx(1.0f));
}

TEST_CASE("[Prefab][TextScene] Renaming a dependency keeps the rest of the file") {
	const String path = TestUtils::get_temp_path("text_load_rename.oscn");
	const String body = "[node name=\"Root\" type=\"Entity\"]\n\n[node name=\"Child\" type=\"Entity\" parent=\".\"]\n";
	write_text(path,
			"[orb_scene load_steps=2 format=3]\n"
			"\n"
			"[ext_resource type=\"Resource\" path=\"res://old_dependency.res\" id=\"1_a\"]\n"
			"\n" +
					body);

	HashMap<String, String> renames;
	renames["res://old_dependency.res"] = "res://new_dependency.res";
	ResourceFormatLoaderText format_loader;
	REQUIRE(format_loader.rename_dependencies(path, renames) == OK);

	const String text = read_text(path);
	CHECK(text.contains("res://new_dependency.res"));
	CHECK_FALSE(text.contains("res://old_dependency.res"));
	CHECK(text.ends_with(body));
}

} // namespace TestTextSceneLoad
