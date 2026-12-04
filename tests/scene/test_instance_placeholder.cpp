/**************************************************************************/
/*  test_instance_placeholder.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_instance_placeholder)

#include "core/config/engine.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "scene/resources/prefab.h"
#include "scene/stage/instance_placeholder.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_utils.h"

namespace TestInstancePlaceholder {

class _TestInstancePlaceholderNode : public Entity {
	ORBLIT_CLASS(_TestInstancePlaceholderNode, Entity);

protected:
	static void register_members() {
		ClassRegistry::bind_method(D_METHOD("set_int_property", "int_property"), &_TestInstancePlaceholderNode::set_int_property);
		ClassRegistry::bind_method(D_METHOD("get_int_property"), &_TestInstancePlaceholderNode::get_int_property);

		ADD_PROPERTY(PropertyInfo(Variant::INT, "int_property"), "set_int_property", "get_int_property");

		ClassRegistry::bind_method(D_METHOD("set_reference_property", "reference_property"), &_TestInstancePlaceholderNode::set_reference_property);
		ClassRegistry::bind_method(D_METHOD("get_reference_property"), &_TestInstancePlaceholderNode::get_reference_property);

		ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "reference_property", PROPERTY_HINT_ENTITY_TYPE), "set_reference_property", "get_reference_property");

		ClassRegistry::bind_method(D_METHOD("set_reference_array_property", "reference_array_property"), &_TestInstancePlaceholderNode::set_reference_array_property);
		ClassRegistry::bind_method(D_METHOD("get_reference_array_property"), &_TestInstancePlaceholderNode::get_reference_array_property);

		// Object element type, then the entity-type hint, as an exported typed Array writes it.
		ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "reference_array_property", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:Entity", Variant::OBJECT, PROPERTY_HINT_ENTITY_TYPE)), "set_reference_array_property", "get_reference_array_property");
	}

public:
	int int_property = 0;

	void set_int_property(int in_int) {
		int_property = in_int;
	}

	int get_int_property() const {
		return int_property;
	}

	Variant reference_property;

	void set_reference_property(const Variant &in_node_arg) {
		reference_property = in_node_arg;
	}

	Variant get_reference_property() const {
		return reference_property;
	}

	Array reference_array_property;

	void set_reference_array_property(const Array &in_array) {
		reference_array_property = in_array;
	}

	Array get_reference_array_property() const {
		return reference_array_property;
	}

	_TestInstancePlaceholderNode() {
		reference_array_property.set_typed(Variant::OBJECT, "Entity", Variant());
	}
};

TEST_CASE("[Stage][InstancePlaceholder] Instantiate from placeholder with no overrides") {
	ORBLIT_REGISTER_CLASS(_TestInstancePlaceholderNode);

	SUBCASE("with non-node values") {
		InstancePlaceholder *ip = heap_new(InstancePlaceholder);
		ip->set_name("TestScene");
		Entity *root = heap_new(Entity);
		Stage::get_singleton()->get_root()->add_child(root);

		root->add_child(ip);
		// Create a scene to instance.
		_TestInstancePlaceholderNode *scene = heap_new(_TestInstancePlaceholderNode);
		scene->set_int_property(12);

		// Pack the scene.
		Ref<Prefab> prefab = heap_new(Prefab);
		const Error err = prefab->pack(scene);
		REQUIRE(err == OK);

		// Instantiate the scene.
		_TestInstancePlaceholderNode *created = Object::cast_to<_TestInstancePlaceholderNode>(ip->create_instance(true, prefab));
		REQUIRE(created != nullptr);
		CHECK(created->get_name() == "TestScene");
		CHECK(created->get_int_property() == 12);

		root->queue_destroy();
		heap_delete(scene);
	}

	SUBCASE("with node value") {
		InstancePlaceholder *ip = heap_new(InstancePlaceholder);
		ip->set_name("TestScene");
		Entity *root = heap_new(Entity);
		Stage::get_singleton()->get_root()->add_child(root);

		root->add_child(ip);
		// Create a scene to instance.
		_TestInstancePlaceholderNode *scene = heap_new(_TestInstancePlaceholderNode);
		Entity *referenced = heap_new(Entity);
		scene->add_child(referenced);
		referenced->set_owner(scene);
		scene->set_reference_property(referenced);
		// Pack the scene.
		Ref<Prefab> prefab = heap_new(Prefab);
		const Error err = prefab->pack(scene);
		REQUIRE(err == OK);

		// Instantiate the scene.
		_TestInstancePlaceholderNode *created = Object::cast_to<_TestInstancePlaceholderNode>(ip->create_instance(true, prefab));
		REQUIRE(created != nullptr);
		CHECK(created->get_name() == "TestScene");
		CHECK(created->get_child_count() == 1);
		CHECK(created->get_reference_property().identity_compare(created->get_child(0, false)));
		CHECK_FALSE(created->get_reference_property().identity_compare(referenced));

		root->queue_destroy();
		heap_delete(scene);
	}

	SUBCASE("with node-array value") {
		InstancePlaceholder *ip = heap_new(InstancePlaceholder);
		ip->set_name("TestScene");
		Entity *root = heap_new(Entity);
		Stage::get_singleton()->get_root()->add_child(root);

		root->add_child(ip);
		// Create a scene to instance.
		_TestInstancePlaceholderNode *scene = heap_new(_TestInstancePlaceholderNode);
		Entity *referenced1 = heap_new(Entity);
		Entity *referenced2 = heap_new(Entity);
		scene->add_child(referenced1);
		scene->add_child(referenced2);
		referenced1->set_owner(scene);
		referenced2->set_owner(scene);
		Array node_array;
		node_array.set_typed(Variant::OBJECT, "Entity", Variant());
		node_array.push_back(referenced1);
		node_array.push_back(referenced2);
		scene->set_reference_array_property(node_array);
		// Pack the scene.
		Ref<Prefab> prefab = heap_new(Prefab);
		const Error err = prefab->pack(scene);
		REQUIRE(err == OK);

		// Instantiate the scene.
		_TestInstancePlaceholderNode *created = Object::cast_to<_TestInstancePlaceholderNode>(ip->create_instance(true, prefab));
		REQUIRE(created != nullptr);
		CHECK(created->get_name() == "TestScene");
		CHECK(created->get_child_count() == 2);
		Array created_array = created->get_reference_array_property();
		REQUIRE(created_array.size() == node_array.size());
		REQUIRE(created_array.size() == created->get_child_count());

		// Iterate over all nodes, since the ordering is not guaranteed.
		for (int i = 0; i < node_array.size(); i++) {
			bool node_found = false;
			for (int j = 0; j < created->get_child_count(); j++) {
				if (created_array[i].identity_compare(created->get_child(j, true))) {
					node_found = true;
				}
			}
			CHECK(node_found);
		}
		root->queue_destroy();
		heap_delete(scene);
	}
}

TEST_CASE("[Stage][InstancePlaceholder] Instantiate from placeholder with overrides") {
	ORBLIT_REGISTER_CLASS(_TestInstancePlaceholderNode);

	SUBCASE("with non-node values") {
		InstancePlaceholder *ip = heap_new(InstancePlaceholder);
		Entity *root = heap_new(Entity);
		Stage::get_singleton()->get_root()->add_child(root);

		root->add_child(ip);
		ip->set_name("TestScene");
		ip->set("int_property", 45);
		// Create a scene to pack.
		_TestInstancePlaceholderNode *scene = heap_new(_TestInstancePlaceholderNode);
		scene->set_int_property(12);

		// Pack the scene.
		Ref<Prefab> prefab = heap_new(Prefab);
		prefab->pack(scene);

		// Instantiate the scene.
		_TestInstancePlaceholderNode *created = Object::cast_to<_TestInstancePlaceholderNode>(ip->create_instance(true, prefab));
		REQUIRE(created != nullptr);
		CHECK(created->get_int_property() == 45);

		root->queue_destroy();
		heap_delete(scene);
	}

	SUBCASE("with node values") {
		InstancePlaceholder *ip = heap_new(InstancePlaceholder);
		ip->set_name("TestScene");
		Entity *root = heap_new(Entity);
		Entity *overriding = heap_new(Entity);
		Stage::get_singleton()->get_root()->add_child(root);

		root->add_child(ip);
		root->add_child(overriding);
		ip->set("reference_property", overriding);
		// Create a scene to instance.
		_TestInstancePlaceholderNode *scene = heap_new(_TestInstancePlaceholderNode);
		Entity *referenced = heap_new(Entity);
		scene->add_child(referenced);
		referenced->set_owner(scene);
		scene->set_reference_property(referenced);
		// Pack the scene.
		Ref<Prefab> prefab = heap_new(Prefab);
		const Error err = prefab->pack(scene);
		REQUIRE(err == OK);

		// Instantiate the scene.
		_TestInstancePlaceholderNode *created = Object::cast_to<_TestInstancePlaceholderNode>(ip->create_instance(true, prefab));
		REQUIRE(created != nullptr);
		CHECK(created->get_name() == "TestScene");
		CHECK(created->get_child_count() == 1);
		CHECK(created->get_reference_property().identity_compare(overriding));
		CHECK_FALSE(created->get_reference_property().identity_compare(referenced));

		root->queue_destroy();
		heap_delete(scene);
	}

	SUBCASE("with node-array value") {
		InstancePlaceholder *ip = heap_new(InstancePlaceholder);
		ip->set_name("TestScene");
		Entity *root = heap_new(Entity);
		Stage::get_singleton()->get_root()->add_child(root);

		Entity *override1 = heap_new(Entity);
		Entity *override2 = heap_new(Entity);
		Entity *override3 = heap_new(Entity);
		root->add_child(ip);
		root->add_child(override1);
		root->add_child(override2);
		root->add_child(override3);

		Array override_node_array;
		override_node_array.set_typed(Variant::OBJECT, "Entity", Variant());
		override_node_array.push_back(override1);
		override_node_array.push_back(override2);
		override_node_array.push_back(override3);

		ip->set("reference_array_property", override_node_array);

		// Create a scene to instance.
		_TestInstancePlaceholderNode *scene = heap_new(_TestInstancePlaceholderNode);
		Entity *referenced1 = heap_new(Entity);
		Entity *referenced2 = heap_new(Entity);

		scene->add_child(referenced1);
		scene->add_child(referenced2);

		referenced1->set_owner(scene);
		referenced2->set_owner(scene);
		Array referenced_array;
		referenced_array.set_typed(Variant::OBJECT, "Entity", Variant());
		referenced_array.push_back(referenced1);
		referenced_array.push_back(referenced2);

		scene->set_reference_array_property(referenced_array);
		// Pack the scene.
		Ref<Prefab> prefab = heap_new(Prefab);
		const Error err = prefab->pack(scene);
		REQUIRE(err == OK);

		// Instantiate the scene.
		_TestInstancePlaceholderNode *created = Object::cast_to<_TestInstancePlaceholderNode>(ip->create_instance(true, prefab));
		REQUIRE(created != nullptr);
		CHECK(created->get_name() == "TestScene");
		CHECK(created->get_child_count() == 2);
		Array created_array = created->get_reference_array_property();
		REQUIRE_FALSE(created_array.size() == referenced_array.size());
		REQUIRE(created_array.size() == override_node_array.size());
		REQUIRE_FALSE(created_array.size() == created->get_child_count());

		// Iterate over all nodes, since the ordering is not guaranteed.
		for (int i = 0; i < override_node_array.size(); i++) {
			bool node_found = false;
			for (int j = 0; j < created_array.size(); j++) {
				if (override_node_array[i].identity_compare(created_array[j])) {
					node_found = true;
				}
			}
			CHECK(node_found);
		}
		root->queue_destroy();
		heap_delete(scene);
	}
}

#ifdef TOOLS_ENABLED
TEST_CASE("[Stage][InstancePlaceholder] Instance a Prefab containing an InstancePlaceholder with no overrides") {
	ORBLIT_REGISTER_CLASS(_TestInstancePlaceholderNode);

	// Create the internal scene.
	_TestInstancePlaceholderNode *internal = heap_new(_TestInstancePlaceholderNode);
	internal->set_name("InternalNode");
	Entity *referenced = heap_new(Entity);
	referenced->set_name("OriginalReference");
	internal->add_child(referenced);
	referenced->set_owner(internal);
	internal->set_reference_property(referenced);

	// Pack the internal scene.
	Ref<Prefab> internal_scene = heap_new(Prefab);
	Error err = internal_scene->pack(internal);
	REQUIRE(err == OK);

	const String internal_path = TestUtils::get_temp_path("instance_placeholder_test_internal.oscn");
	err = ResourceSaver::save(internal_scene, internal_path);
	REQUIRE(err == OK);

	Ref<Prefab> internal_scene_loaded = ResourceLoader::load(internal_path, "Prefab", ResourceFormatLoader::CacheMode::CACHE_MODE_IGNORE, &err);
	REQUIRE(err == OK);

	// Create the main scene.
	Entity *root = heap_new(Entity);
	root->set_name("MainNode");
	Entity *overriding = heap_new(Entity);
	overriding->set_name("OverridingReference");

	_TestInstancePlaceholderNode *internal_created = Object::cast_to<_TestInstancePlaceholderNode>(internal_scene_loaded->instantiate(Prefab::GEN_EDIT_STATE_MAIN_INHERITED));
	internal_created->set_scene_instance_load_placeholder(true);
	root->add_child(internal_created);
	internal_created->set_owner(root);

	root->add_child(overriding);
	overriding->set_owner(root);
	// Here we introduce an error, we override the property with an internal node to the instance placeholder.
	// The InstancePlaceholder is now forced to properly resolve the Entity.
	internal_created->set("reference_property", EntityPath("OriginalReference"));

	// Pack the main scene.
	Ref<Prefab> main_scene = heap_new(Prefab);
	err = main_scene->pack(root);
	REQUIRE(err == OK);

	const String main_path = TestUtils::get_temp_path("instance_placeholder_test_main.oscn");
	err = ResourceSaver::save(main_scene, main_path);
	REQUIRE(err == OK);

	// // Instantiate the scene.
	Ref<Prefab> main_scene_loaded = ResourceLoader::load(main_path, "Prefab", ResourceFormatLoader::CacheMode::CACHE_MODE_IGNORE, &err);
	REQUIRE(err == OK);

	Entity *instanced_main_node = main_scene_loaded->instantiate();
	REQUIRE(instanced_main_node != nullptr);
	Stage::get_singleton()->get_root()->add_child(instanced_main_node);
	CHECK(instanced_main_node->get_name() == "MainNode");
	REQUIRE(instanced_main_node->get_child_count() == 2);
	InstancePlaceholder *instanced_placeholder = Object::cast_to<InstancePlaceholder>(instanced_main_node->get_child(0, true));
	REQUIRE(instanced_placeholder != nullptr);

	_TestInstancePlaceholderNode *final_node = Object::cast_to<_TestInstancePlaceholderNode>(instanced_placeholder->create_instance(true));
	REQUIRE(final_node != nullptr);
	REQUIRE(final_node->get_child_count() == 1);
	REQUIRE(final_node->get_reference_property().identity_compare(final_node->get_child(0, true)));

	instanced_main_node->queue_destroy();
	heap_delete(overriding);
	heap_delete(root);
	heap_delete(internal);
	DirAccess::remove_file_or_error(internal_path);
	DirAccess::remove_file_or_error(main_path);
}

TEST_CASE("[Stage][InstancePlaceholder] Instance a Prefab containing an InstancePlaceholder with overrides") {
	ORBLIT_REGISTER_CLASS(_TestInstancePlaceholderNode);

	// Create the internal scene.
	_TestInstancePlaceholderNode *internal = heap_new(_TestInstancePlaceholderNode);
	internal->set_name("InternalNode");
	Entity *referenced = heap_new(Entity);
	referenced->set_name("OriginalReference");
	internal->add_child(referenced);
	referenced->set_owner(internal);
	internal->set_reference_property(referenced);

	Entity *array_ref1 = heap_new(Entity);
	array_ref1->set_name("ArrayRef1");
	internal->add_child(array_ref1);
	array_ref1->set_owner(internal);
	Entity *array_ref2 = heap_new(Entity);
	array_ref2->set_name("ArrayRef2");
	internal->add_child(array_ref2);
	array_ref2->set_owner(internal);
	Array referenced_array;
	referenced_array.set_typed(Variant::OBJECT, "Entity", Variant());
	referenced_array.push_back(array_ref1);
	referenced_array.push_back(array_ref2);
	internal->set_reference_array_property(referenced_array);

	// Pack the internal scene.
	Ref<Prefab> internal_scene = heap_new(Prefab);
	Error err = internal_scene->pack(internal);
	REQUIRE(err == OK);

	const String internal_path = TestUtils::get_temp_path("instance_placeholder_test_internal_override.oscn");
	err = ResourceSaver::save(internal_scene, internal_path);
	REQUIRE(err == OK);

	Ref<Prefab> internal_scene_loaded = ResourceLoader::load(internal_path, "Prefab", ResourceFormatLoader::CacheMode::CACHE_MODE_IGNORE, &err);
	REQUIRE(err == OK);

	// Create the main scene.
	Entity *root = heap_new(Entity);
	root->set_name("MainNode");
	Entity *overriding = heap_new(Entity);
	overriding->set_name("OverridingReference");
	Entity *array_ext = heap_new(Entity);
	array_ext->set_name("ExternalArrayMember");

	_TestInstancePlaceholderNode *internal_created = Object::cast_to<_TestInstancePlaceholderNode>(internal_scene_loaded->instantiate(Prefab::GEN_EDIT_STATE_MAIN_INHERITED));
	internal_created->set_scene_instance_load_placeholder(true);
	root->add_child(internal_created);
	internal_created->set_owner(root);

	root->add_child(overriding);
	overriding->set_owner(root);
	root->add_child(array_ext);
	array_ext->set_owner(root);
	// Here we introduce an error, we override the property with an internal node to the instance placeholder.
	// The InstancePlaceholder is now forced to properly resolve the Entity.
	internal_created->set_reference_property(overriding);
	Array internal_array = internal_created->get_reference_array_property();
	Array override_array;
	override_array.set_typed(Variant::OBJECT, "Entity", Variant());
	for (int i = 0; i < internal_array.size(); i++) {
		override_array.push_back(internal_array[i]);
	}
	override_array.push_back(array_ext);
	internal_created->set_reference_array_property(override_array);

	// Pack the main scene.
	Ref<Prefab> main_scene = heap_new(Prefab);
	err = main_scene->pack(root);
	REQUIRE(err == OK);

	const String main_path = TestUtils::get_temp_path("instance_placeholder_test_main_override.oscn");
	err = ResourceSaver::save(main_scene, main_path);
	REQUIRE(err == OK);

	// // Instantiate the scene.
	Ref<Prefab> main_scene_loaded = ResourceLoader::load(main_path, "Prefab", ResourceFormatLoader::CacheMode::CACHE_MODE_IGNORE, &err);
	REQUIRE(err == OK);

	// Editor scripts load placeholders too. A node pointer kept there would be saved as one.
	Engine::get_singleton()->set_editor_hint(true);
	Entity *in_editor = main_scene_loaded->instantiate();
	Engine::get_singleton()->set_editor_hint(false);
	REQUIRE(in_editor != nullptr);
	CHECK(in_editor->get_child(0, true)->get("reference_property").get_type() == Variant::ENTITY_PATH);
	heap_delete(in_editor);

	Entity *instanced_main_node = main_scene_loaded->instantiate();
	REQUIRE(instanced_main_node != nullptr);
	Stage::get_singleton()->get_root()->add_child(instanced_main_node);
	CHECK(instanced_main_node->get_name() == "MainNode");
	REQUIRE(instanced_main_node->get_child_count() == 3);
	InstancePlaceholder *instanced_placeholder = Object::cast_to<InstancePlaceholder>(instanced_main_node->get_child(0, true));
	REQUIRE(instanced_placeholder != nullptr);

	_TestInstancePlaceholderNode *final_node = Object::cast_to<_TestInstancePlaceholderNode>(instanced_placeholder->create_instance(true));
	REQUIRE(final_node != nullptr);
	REQUIRE(final_node->get_child_count() == 3);
	REQUIRE(final_node->get_reference_property().identity_compare(instanced_main_node->get_child(1, true)));
	Array final_array = final_node->get_reference_array_property();
	REQUIRE(final_array.size() == 3);
	Array wanted_node_array = {
		instanced_main_node->get_child(2, true), // ExternalArrayMember
		final_node->get_child(1, true), // ArrayRef1
		final_node->get_child(2, true) // ArrayRef2
	};

	// Iterate over all nodes, since the ordering is not guaranteed.
	for (int i = 0; i < wanted_node_array.size(); i++) {
		bool node_found = false;
		for (int j = 0; j < final_array.size(); j++) {
			if (wanted_node_array[i].identity_compare(final_array[j])) {
				node_found = true;
			}
		}
		CHECK(node_found);
	}

	instanced_main_node->queue_destroy();
	heap_delete(array_ext);
	heap_delete(overriding);
	heap_delete(root);
	heap_delete(internal);
	DirAccess::remove_file_or_error(internal_path);
	DirAccess::remove_file_or_error(main_path);
}

#endif // TOOLS_ENABLED

} // namespace TestInstancePlaceholder
