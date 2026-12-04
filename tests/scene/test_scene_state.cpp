/**************************************************************************/
/*  test_scene_state.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_scene_state)

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "scene/resources/prefab.h"
#include "tests/test_utils.h"

namespace TestSceneState {

// A state whose node table was damaged by a change in a scene it instances:
// "missing" is gone, so the node under it has no parent, and "x" has to be
// searched for by id inside that loose branch.
static Ref<SceneState> make_detached_state() {
	Ref<SceneState> state;
	state.instantiate();
	const int type = state->add_name("Entity");
	const int instantiated = SceneState::TYPE_INSTANTIATED;
	state->add_node(-1, -1, type, state->add_name("root"), -1, -1, 1);
	state->add_node(0, -1, instantiated, state->add_name("missing"), -1, -1, 0);
	state->add_node(1, -1, type, state->add_name("loose"), -1, -1, 2);
	state->add_node(2, -1, instantiated, state->add_name("x"), -1, -1, 3);
	return state;
}

TEST_CASE("[SceneState] A child of a detached branch is searched only inside it") {
	const Ref<SceneState> state = make_detached_state();

	MUTE_ERROR_PRINTING;
	Entity *root = state->instantiate(SceneState::GEN_EDIT_STATE_DISABLED);
	UNMUTE_ERROR_PRINTING;

	REQUIRE(root != nullptr);
	CHECK(root->get_child_count() == 0);
	heap_delete(root);
}

TEST_CASE("[SceneState] A bundle loads back into the same bundle") {
	Entity *root = heap_new(Entity);
	root->set_name("Root");
	Entity *child = heap_new(Entity);
	child->set_name("Child");
	root->add_child(child);
	child->set_owner(root);
	child->add_to_group("saved", true);
	child->connect("renamed", Callable(root, "queue_destroy").bind(2).unbind(1), Object::CONNECT_PERSIST);

	Ref<SceneState> packed;
	packed.instantiate();
	REQUIRE(packed->pack(root) == OK);
	heap_delete(root);

	Ref<SceneState> loaded;
	loaded.instantiate();
	loaded->set_bundled_scene(packed->get_bundled_scene());

	CHECK(Variant(loaded->get_bundled_scene()) == Variant(packed->get_bundled_scene()));
	CHECK(loaded->get_entity_path(1) == EntityPath("./Child"));
	CHECK(loaded->get_connection_unbinds(0) == 1);
}

TEST_CASE("[Prefab] Reloading from the file picks up what changed on disk") {
	// Only a res:// file is reloaded.
	const String old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
	TestProjectSettingsInternalsAccessor::resource_path() = TestUtils::get_temp_path("");
	const String path = "res://prefab_reload.oscn";
	Entity *root = heap_new(Entity);
	root->set_name("Root");
	Ref<Prefab> first;
	first.instantiate();
	REQUIRE(first->pack(root) == OK);
	REQUIRE(ResourceSaver::save(first, path) == OK);
	const Ref<Prefab> loaded = ResourceLoader::load(path, "Prefab", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(loaded.is_valid());

	Entity *child = heap_new(Entity);
	root->add_child(child);
	child->set_owner(root);
	Ref<Prefab> second;
	second.instantiate();
	REQUIRE(second->pack(root) == OK);
	REQUIRE(ResourceSaver::save(second, path) == OK);
	heap_delete(root);

	loaded->reload_from_file();
	CHECK(loaded->get_state()->get_entity_count() == 2);
	TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
}

} // namespace TestSceneState
