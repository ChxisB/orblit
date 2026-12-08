/**************************************************************************/
/*  test_scale_bench.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_scale_bench)

#include "core/containers/local_vector.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/message_queue.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "scene/animation/animation_player.h"
#include "scene/animation/tween.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/animation.h"
#include "scene/resources/animation_library.h"
#include "scene/resources/prefab.h"
#include "scene/resources/spatial/mesh_library.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/control.h"
#include "scene/ui/item_list.h"
#include "scene/ui/tree.h"
#include "tests/test_utils.h"

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. Needed for the module enabled macros.

#ifdef MODULE_VOXEL_ENABLED
#include "modules/world/voxel/voxel_chunk.h"
#include "modules/world/voxel/voxel_field.h"
#include "modules/world/voxel/voxel_shape.h"
#endif // MODULE_VOXEL_ENABLED
#ifdef MODULE_GRIDMAP_ENABLED
#include "modules/world/gridmap/grid_map.h"
#endif // MODULE_GRIDMAP_ENABLED
#ifdef MODULE_NAVIGATION_SPATIAL_ENABLED
#include "scene/resources/navigation_mesh.h"
#include "scene/spatial/navigation/navigation_region_spatial.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"
#endif // MODULE_NAVIGATION_SPATIAL_ENABLED

#ifndef SPATIAL_DISABLED
#include "scene/spatial/entity_spatial.h"
#endif // SPATIAL_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

namespace TestScaleBench {

// A run that takes longer than this ends the sweep of its scenario, so a slow build still finishes.
constexpr uint64_t BUDGET_USEC = 3000000;
constexpr int FIRST_COUNT = 1000;
constexpr int MAX_COUNT = 256000;
constexpr const char *GROUP = "bench_group";

static uint64_t now() {
	return OS::get_singleton()->get_ticks_usec();
}

// The scene a scenario builds on, so every scenario pays the same in-tree costs a game does.
struct Rig {
	Entity *parent = heap_new(Entity);

	Rig() {
		Stage::get_singleton()->get_root()->add_child(parent);
	}
	~Rig() {
		heap_delete(parent);
	}
};

static void fill_unique(Rig &in_rig, int in_count) {
	for (int i = 0; i < in_count; i++) {
		Entity *child = heap_new(Entity);
		child->set_name(vformat("c%d", i));
		in_rig.parent->add_child(child);
	}
}

// Each scenario builds its own state, times one phase of it and returns that time in microseconds.
using Scenario = uint64_t (*)(int in_count);

static uint64_t add_with_unique_names(int in_count) {
	Rig rig;
	LocalVector<Entity *> children;
	for (int i = 0; i < in_count; i++) {
		Entity *child = heap_new(Entity);
		child->set_name(vformat("c%d", i));
		children.push_back(child);
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		rig.parent->add_child(child);
	}
	return now() - mark;
}

static uint64_t add_with_default_names(int in_count) {
	Rig rig;
	LocalVector<Entity *> children;
	for (int i = 0; i < in_count; i++) {
		children.push_back(heap_new(Entity));
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		rig.parent->add_child(child);
	}
	return now() - mark;
}

static uint64_t add_with_same_name(int in_count) {
	Rig rig;
	LocalVector<Entity *> children;
	for (int i = 0; i < in_count; i++) {
		Entity *child = heap_new(Entity);
		child->set_name("Same");
		children.push_back(child);
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		rig.parent->add_child(child);
	}
	return now() - mark;
}

static uint64_t get_child_by_index(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		CHECK(rig.parent->get_child(i) != nullptr);
	}
	return now() - mark;
}

static uint64_t get_child_by_path(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		CHECK(rig.parent->get_entity_or_null(EntityPath(vformat("c%d", i))) != nullptr);
	}
	return now() - mark;
}

static uint64_t remove_from_front(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	LocalVector<Entity *> children;
	for (int i = 0; i < in_count; i++) {
		children.push_back(rig.parent->get_child(i));
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		rig.parent->remove_child(child);
	}
	const uint64_t took = now() - mark;
	for (Entity *child : children) {
		heap_delete(child);
	}
	return took;
}

static uint64_t remove_from_back(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	LocalVector<Entity *> children;
	for (int i = in_count - 1; i >= 0; i--) {
		children.push_back(rig.parent->get_child(i));
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		rig.parent->remove_child(child);
	}
	const uint64_t took = now() - mark;
	for (Entity *child : children) {
		heap_delete(child);
	}
	return took;
}

static uint64_t free_children_one_by_one(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	LocalVector<Entity *> children;
	for (int i = 0; i < in_count; i++) {
		children.push_back(rig.parent->get_child(i));
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		heap_delete(child);
	}
	return now() - mark;
}

static uint64_t free_whole_tree(int in_count) {
	Entity *parent = heap_new(Entity);
	Stage::get_singleton()->get_root()->add_child(parent);
	for (int i = 0; i < in_count; i++) {
		Entity *child = heap_new(Entity);
		child->set_name(vformat("c%d", i));
		parent->add_child(child);
	}
	const uint64_t mark = now();
	heap_delete(parent);
	return now() - mark;
}

static uint64_t queue_delete_and_flush(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		Stage::get_singleton()->queue_delete(rig.parent->get_child(i));
	}
	Stage::get_singleton()->process(0);
	return now() - mark;
}

static uint64_t join_group(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		rig.parent->get_child(i)->add_to_group(GROUP);
	}
	return now() - mark;
}

static uint64_t ask_group(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	for (int i = 0; i < in_count; i++) {
		rig.parent->get_child(i)->add_to_group(GROUP);
	}
	const uint64_t mark = now();
	CHECK(Stage::get_singleton()->get_entities_in_group(GROUP).size() == in_count);
	return now() - mark;
}

static uint64_t leave_group_by_free(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	LocalVector<Entity *> children;
	for (int i = 0; i < in_count; i++) {
		Entity *child = rig.parent->get_child(i);
		child->add_to_group(GROUP);
		children.push_back(child);
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		heap_delete(child);
	}
	return now() - mark;
}

static uint64_t connect_listeners(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		CHECK(rig.parent->connect("started", member_callable(rig.parent->get_child(i), &Entity::is_ready)) == OK);
	}
	return now() - mark;
}

static uint64_t emit_to_listeners(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	for (int i = 0; i < in_count; i++) {
		rig.parent->connect("started", member_callable(rig.parent->get_child(i), &Entity::is_ready));
	}
	const uint64_t mark = now();
	rig.parent->emit_signal("started");
	return now() - mark;
}

static uint64_t free_listeners_one_by_one(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	LocalVector<Entity *> children;
	for (int i = 0; i < in_count; i++) {
		Entity *child = rig.parent->get_child(i);
		rig.parent->connect("started", member_callable(child, &Entity::is_ready));
		children.push_back(child);
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		heap_delete(child);
	}
	return now() - mark;
}

static uint64_t free_source_with_listeners(int in_count) {
	Entity *source = heap_new(Entity);
	Stage::get_singleton()->get_root()->add_child(source);
	Entity *targets = heap_new(Entity);
	Stage::get_singleton()->get_root()->add_child(targets);
	for (int i = 0; i < in_count; i++) {
		Entity *target = heap_new(Entity);
		target->set_name(vformat("t%d", i));
		targets->add_child(target);
		source->connect("started", member_callable(target, &Entity::is_ready));
	}
	const uint64_t mark = now();
	heap_delete(source);
	const uint64_t took = now() - mark;
	heap_delete(targets);
	return took;
}

static uint64_t enable_frame_callbacks(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		rig.parent->get_child(i)->set_frame_enabled(true);
	}
	return now() - mark;
}

static void enable_frame(Rig &in_rig, int in_count) {
	for (int i = 0; i < in_count; i++) {
		in_rig.parent->get_child(i)->set_frame_enabled(true);
	}
}

static uint64_t disable_frame_callbacks(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	enable_frame(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		rig.parent->get_child(i)->set_frame_enabled(false);
	}
	return now() - mark;
}

static uint64_t free_processing_children(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	enable_frame(rig, in_count);
	LocalVector<Entity *> children;
	for (int i = 0; i < in_count; i++) {
		children.push_back(rig.parent->get_child(i));
	}
	const uint64_t mark = now();
	for (Entity *child : children) {
		heap_delete(child);
	}
	return now() - mark;
}

static uint64_t free_processing_tree(int in_count) {
	Entity *parent = heap_new(Entity);
	Stage::get_singleton()->get_root()->add_child(parent);
	for (int i = 0; i < in_count; i++) {
		Entity *child = heap_new(Entity);
		child->set_name(vformat("c%d", i));
		parent->add_child(child);
		child->set_frame_enabled(true);
	}
	const uint64_t mark = now();
	heap_delete(parent);
	return now() - mark;
}

static uint64_t run_one_frame(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	enable_frame(rig, in_count);
	const uint64_t mark = now();
	Stage::get_singleton()->process(0.016);
	return now() - mark;
}

static uint64_t run_frame_after_one_spawn(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	enable_frame(rig, in_count);
	Stage::get_singleton()->process(0.016);
	Entity *spawned = heap_new(Entity);
	rig.parent->add_child(spawned);
	spawned->set_frame_enabled(true);
	const uint64_t mark = now();
	Stage::get_singleton()->process(0.016);
	return now() - mark;
}

static uint64_t run_frame_after_one_free(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	enable_frame(rig, in_count);
	Stage::get_singleton()->process(0.016);
	heap_delete(rig.parent->get_child(0));
	const uint64_t mark = now();
	Stage::get_singleton()->process(0.016);
	return now() - mark;
}

static uint64_t ask_group_after_one_join(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	for (int i = 0; i < in_count; i++) {
		rig.parent->get_child(i)->add_to_group(GROUP);
	}
	CHECK(Stage::get_singleton()->get_entities_in_group(GROUP).size() == in_count);
	Entity *joined = heap_new(Entity);
	rig.parent->add_child(joined);
	joined->add_to_group(GROUP);
	const uint64_t mark = now();
	CHECK(Stage::get_singleton()->get_entities_in_group(GROUP).size() == in_count + 1);
	return now() - mark;
}

static uint64_t run_one_step(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	for (int i = 0; i < in_count; i++) {
		rig.parent->get_child(i)->set_step_enabled(true);
	}
	const uint64_t mark = now();
	Stage::get_singleton()->physics_process(0.016);
	return now() - mark;
}

#ifndef SPATIAL_DISABLED
static void fill_spatial(Rig &in_rig, int in_count) {
	for (int i = 0; i < in_count; i++) {
		Entity3D *child = heap_new(Entity3D);
		child->set_name(vformat("s%d", i));
		in_rig.parent->add_child(child);
	}
}

static uint64_t move_spatial_children(int in_count) {
	Rig rig;
	fill_spatial(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		Object::cast_to<Entity3D>(rig.parent->get_child(i))->set_position(Vector3(i, 0, 0));
	}
	Stage::get_singleton()->process(0);
	return now() - mark;
}

static uint64_t move_spatial_parent(int in_count) {
	Entity3D *root = heap_new(Entity3D);
	Stage::get_singleton()->get_root()->add_child(root);
	for (int i = 0; i < in_count; i++) {
		Entity3D *child = heap_new(Entity3D);
		child->set_name(vformat("s%d", i));
		root->add_child(child);
	}
	Stage::get_singleton()->process(0);
	const uint64_t mark = now();
	root->set_position(Vector3(1, 2, 3));
	Stage::get_singleton()->process(0);
	const uint64_t took = now() - mark;
	heap_delete(root);
	return took;
}
#endif // SPATIAL_DISABLED

static uint64_t duplicate_flat_tree(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	Entity *copy = rig.parent->duplicate();
	const uint64_t took = now() - mark;
	heap_delete(copy);
	return took;
}

static void set_owners(Rig &in_rig) {
	for (int i = 0; i < in_rig.parent->get_child_count(); i++) {
		in_rig.parent->get_child(i)->set_owner(in_rig.parent);
	}
}

static uint64_t pack_prefab(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	set_owners(rig);
	Ref<Prefab> prefab;
	prefab.instantiate();
	const uint64_t mark = now();
	CHECK(prefab->pack(rig.parent) == OK);
	return now() - mark;
}

static uint64_t instantiate_prefab(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	set_owners(rig);
	Ref<Prefab> prefab;
	prefab.instantiate();
	CHECK(prefab->pack(rig.parent) == OK);
	const uint64_t mark = now();
	Entity *copy = prefab->instantiate();
	const uint64_t took = now() - mark;
	CHECK(copy != nullptr);
	heap_delete(copy);
	return took;
}

static LocalVector<Entity *> children_of(Entity *in_parent) {
	LocalVector<Entity *> children;
	for (int i = 0; i < in_parent->get_child_count(); i++) {
		children.push_back(in_parent->get_child(i));
	}
	return children;
}

static uint64_t reparent_children(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const LocalVector<Entity *> children = children_of(rig.parent);
	Entity *target = heap_new(Entity);
	target->set_name("Target");
	rig.parent->add_child(target);
	const uint64_t mark = now();
	for (Entity *child : children) {
		child->reparent(target, false);
	}
	return now() - mark;
}

static uint64_t move_children_to_front(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const LocalVector<Entity *> children = children_of(rig.parent);
	const uint64_t mark = now();
	for (Entity *child : children) {
		rig.parent->move_child(child, 0);
	}
	return now() - mark;
}

static uint64_t rename_children(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const LocalVector<Entity *> children = children_of(rig.parent);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		children[i]->set_name(vformat("r%d", i));
	}
	return now() - mark;
}

static uint64_t find_children_by_pattern(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	CHECK(rig.parent->find_children("c1*", "", true, false).size() > 0);
	return now() - mark;
}

static uint64_t join_own_group(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		rig.parent->get_child(i)->add_to_group(vformat("g%d", i));
	}
	return now() - mark;
}

static uint64_t free_with_own_group(int in_count) {
	Rig rig;
	fill_unique(rig, in_count);
	for (int i = 0; i < in_count; i++) {
		rig.parent->get_child(i)->add_to_group(vformat("g%d", i));
	}
	const LocalVector<Entity *> children = children_of(rig.parent);
	const uint64_t mark = now();
	for (Entity *child : children) {
		heap_delete(child);
	}
	return now() - mark;
}

static uint64_t make_tweens(int in_count) {
	LocalVector<Ref<Tween>> tweens;
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		Ref<Tween> tween = Stage::get_singleton()->create_tween();
		tween->tween_interval(1000.0);
		tweens.push_back(tween);
	}
	const uint64_t took = now() - mark;
	for (Ref<Tween> &tween : tweens) {
		tween->kill();
	}
	Stage::get_singleton()->process(0);
	return took;
}

static uint64_t run_frame_with_tweens(int in_count) {
	LocalVector<Ref<Tween>> tweens;
	for (int i = 0; i < in_count; i++) {
		Ref<Tween> tween = Stage::get_singleton()->create_tween();
		tween->tween_interval(1000.0);
		tweens.push_back(tween);
	}
	const uint64_t mark = now();
	Stage::get_singleton()->process(0.016);
	const uint64_t took = now() - mark;
	for (Ref<Tween> &tween : tweens) {
		tween->kill();
	}
	Stage::get_singleton()->process(0);
	return took;
}

static uint64_t run_frame_with_timers(int in_count) {
	for (int i = 0; i < in_count; i++) {
		Stage::get_singleton()->create_timer(1000.0);
	}
	const uint64_t mark = now();
	Stage::get_singleton()->process(0.016);
	const uint64_t took = now() - mark;
	Stage::get_singleton()->process(2000.0);
	return took;
}

static uint64_t flush_deferred_calls(int in_count) {
	Rig rig;
	for (int i = 0; i < in_count; i++) {
		member_callable(rig.parent, &Entity::is_ready).call_deferred();
	}
	const uint64_t mark = now();
	MessageQueue::get_singleton()->flush();
	return now() - mark;
}

static uint64_t make_string_names(int in_count) {
	LocalVector<StringName> names;
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		names.push_back(StringName(vformat("sn%d", i)));
	}
	return now() - mark;
}

static uint64_t dictionary_insert(int in_count) {
	Dictionary dict;
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		dict[i] = i;
	}
	return now() - mark;
}

static uint64_t dictionary_erase_oldest(int in_count) {
	Dictionary dict;
	for (int i = 0; i < in_count; i++) {
		dict[i] = i;
	}
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		dict.erase(i);
	}
	return now() - mark;
}

static uint64_t array_pop_front(int in_count) {
	Array queue;
	queue.resize(in_count);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		queue.pop_front();
	}
	return now() - mark;
}

static String prefab_path() {
	return TestUtils::get_temp_path("scale_bench.oscn");
}

static Ref<Prefab> packed_flat_prefab(Rig &in_rig, int in_count) {
	fill_unique(in_rig, in_count);
	set_owners(in_rig);
	Ref<Prefab> prefab;
	prefab.instantiate();
	CHECK(prefab->pack(in_rig.parent) == OK);
	return prefab;
}

static uint64_t save_prefab_text(int in_count) {
	Rig rig;
	const Ref<Prefab> prefab = packed_flat_prefab(rig, in_count);
	const uint64_t mark = now();
	CHECK(ResourceSaver::save(prefab, prefab_path()) == OK);
	return now() - mark;
}

static uint64_t load_prefab_text(int in_count) {
	Rig rig;
	const Ref<Prefab> prefab = packed_flat_prefab(rig, in_count);
	CHECK(ResourceSaver::save(prefab, prefab_path()) == OK);
	const uint64_t mark = now();
	const Ref<Resource> loaded = ResourceLoader::load(prefab_path(), "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	const uint64_t took = now() - mark;
	CHECK(loaded.is_valid());
	return took;
}

#ifndef PHYSICS_SPATIAL_DISABLED
// The default body limit of the physics system is 10240, so these sweeps stop at 8000.
constexpr int MAX_BODY_COUNT = 8000;

static void step_physics_frame() {
	PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
	Stage::get_singleton()->flush_transform_notifications();
	physics->end_sync();
	physics->step(1.0 / 60.0);
	physics->sync();
	physics->flush_queries();
}

// Spheres on a grid three units apart, so none of them touches another.
static LocalVector<RigidBody3D *> make_bodies(int in_count, bool in_asleep) {
	Ref<SphereShape3D> sphere;
	sphere.instantiate();
	LocalVector<RigidBody3D *> bodies;
	for (int i = 0; i < in_count; i++) {
		RigidBody3D *body = heap_new(RigidBody3D);
		CollisionShape3D *shape = heap_new(CollisionShape3D);
		shape->set_shape(sphere);
		body->add_child(shape);
		body->set_position(Vector3(3 * (i % 20), 3 * ((i / 20) % 20), 3 * (i / 400)));
		body->set_sleeping(in_asleep);
		bodies.push_back(body);
	}
	return bodies;
}

static uint64_t add_rigid_bodies(int in_count) {
	Rig rig;
	const LocalVector<RigidBody3D *> bodies = make_bodies(in_count, false);
	const uint64_t mark = now();
	for (RigidBody3D *body : bodies) {
		rig.parent->add_child(body);
	}
	const uint64_t took = now() - mark;
	step_physics_frame();
	return took;
}

static uint64_t step_falling_bodies(int in_count) {
	Rig rig;
	for (RigidBody3D *body : make_bodies(in_count, false)) {
		rig.parent->add_child(body);
	}
	step_physics_frame();
	const uint64_t mark = now();
	step_physics_frame();
	return now() - mark;
}

static uint64_t step_sleeping_bodies(int in_count) {
	Rig rig;
	for (RigidBody3D *body : make_bodies(in_count, true)) {
		rig.parent->add_child(body);
	}
	step_physics_frame();
	step_physics_frame();
	const uint64_t mark = now();
	step_physics_frame();
	return now() - mark;
}

static uint64_t free_rigid_bodies(int in_count) {
	Rig rig;
	const LocalVector<RigidBody3D *> bodies = make_bodies(in_count, false);
	for (RigidBody3D *body : bodies) {
		rig.parent->add_child(body);
	}
	step_physics_frame();
	const uint64_t mark = now();
	for (RigidBody3D *body : bodies) {
		heap_delete(body);
	}
	return now() - mark;
}
#endif // PHYSICS_SPATIAL_DISABLED

static uint64_t add_controls_to_container(int in_count) {
	Rig rig;
	VBoxContainer *box = heap_new(VBoxContainer);
	rig.parent->add_child(box);
	LocalVector<Control *> controls;
	for (int i = 0; i < in_count; i++) {
		Control *control = heap_new(Control);
		control->set_custom_minimum_size(Size2(10, 10));
		controls.push_back(control);
	}
	const uint64_t mark = now();
	for (Control *control : controls) {
		box->add_child(control);
	}
	Stage::get_singleton()->process(0);
	const uint64_t took = now() - mark;
	CHECK(box->get_child_count() == in_count);
	return took;
}

static uint64_t lay_out_container(int in_count) {
	Rig rig;
	VBoxContainer *box = heap_new(VBoxContainer);
	rig.parent->add_child(box);
	for (int i = 0; i < in_count; i++) {
		Control *control = heap_new(Control);
		control->set_custom_minimum_size(Size2(10, 10));
		box->add_child(control);
	}
	Stage::get_singleton()->process(0);
	const uint64_t mark = now();
	// A new width resorts the children. queue_sort is protected.
	box->set_size(Size2(200, 200));
	Stage::get_singleton()->process(0);
	return now() - mark;
}

static uint64_t add_tree_items(int in_count) {
	Rig rig;
	Tree *tree = heap_new(Tree);
	rig.parent->add_child(tree);
	tree->set_hide_root(true);
	TreeItem *root = tree->create_item();
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		tree->create_item(root);
	}
	const uint64_t took = now() - mark;
	CHECK(root->get_child_count() == in_count);
	return took;
}

static uint64_t free_tree_items(int in_count) {
	Rig rig;
	Tree *tree = heap_new(Tree);
	rig.parent->add_child(tree);
	tree->set_hide_root(true);
	TreeItem *root = tree->create_item();
	for (int i = 0; i < in_count; i++) {
		tree->create_item(root);
	}
	const uint64_t mark = now();
	tree->clear();
	return now() - mark;
}

static uint64_t add_list_items(int in_count) {
	Rig rig;
	ItemList *list = heap_new(ItemList);
	rig.parent->add_child(list);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		list->add_item("item");
	}
	const uint64_t took = now() - mark;
	CHECK(list->get_item_count() == in_count);
	return took;
}

static uint64_t move_planar_children(int in_count) {
	Rig rig;
	for (int i = 0; i < in_count; i++) {
		Entity2D *child = heap_new(Entity2D);
		child->set_name(vformat("p%d", i));
		rig.parent->add_child(child);
	}
	Stage::get_singleton()->process(0);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		Object::cast_to<Entity2D>(rig.parent->get_child(i))->set_position(Point2(i, 0));
	}
	Stage::get_singleton()->process(0);
	return now() - mark;
}

#ifdef MODULE_VOXEL_ENABLED
// Chunks of one value cost no sample array, so a sweep to 256000 stays small.
static Vector3i voxel_place(int in_index) {
	return Vector3i(in_index % 64, (in_index / 64) % 64, in_index / 4096);
}

static uint64_t put_voxel_chunks(int in_count) {
	VoxelField field;
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		VoxelChunk chunk;
		chunk.collapse();
		field.put_chunk(voxel_place(i), std::move(chunk));
	}
	const uint64_t took = now() - mark;
	CHECK(field.get_chunk_count() == in_count);
	return took;
}

// One small brush in the middle of each chunk, so the cost of an edit must not depend on how many chunks are loaded.
static uint64_t edit_voxel_chunks(int in_count) {
	VoxelField field;
	for (int i = 0; i < in_count; i++) {
		VoxelChunk chunk;
		chunk.collapse();
		field.put_chunk(voxel_place(i), std::move(chunk));
	}
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		const Vector3 center = Vector3(voxel_place(i)) * VoxelChunk::SIZE + Vector3(8, 8, 8);
		field.edit(VoxelShape::ball(center, 3.0f), VoxelField::ADD);
	}
	const uint64_t took = now() - mark;
	CHECK(field.count_edited_chunks() == in_count);
	return took;
}
#endif // MODULE_VOXEL_ENABLED

#ifdef MODULE_GRIDMAP_ENABLED
static uint64_t set_grid_cells(int in_count) {
	Ref<MeshLibrary> library;
	library.instantiate();
	Ref<BoxMesh> box;
	box.instantiate();
	library->create_item(0);
	library->set_item_mesh(0, box);
	Rig rig;
	GridMap *grid = heap_new(GridMap);
	grid->set_mesh_library(library);
	grid->set_octant_size(8);
	rig.parent->add_child(grid);
	const uint64_t mark = now();
	for (int i = 0; i < in_count; i++) {
		grid->set_cell_item(Vector3i(i % 100, (i / 100) % 100, i / 10000), 0);
	}
	Stage::get_singleton()->process(0);
	const uint64_t took = now() - mark;
	CHECK(grid->get_used_cells().size() == in_count);
	return took;
}
#endif // MODULE_GRIDMAP_ENABLED

#ifndef SPATIAL_DISABLED
// One second long, moves a node a unit along x.
static Ref<Animation> unit_slide_animation() {
	Ref<Animation> animation;
	animation.instantiate();
	animation->set_length(1.0);
	animation->set_loop_mode(Animation::LOOP_LINEAR);
	const int track = animation->add_track(Animation::TYPE_VALUE);
	animation->track_set_path(track, EntityPath(".:position"));
	animation->track_insert_key(track, 0.0, Vector3());
	animation->track_insert_key(track, 1.0, Vector3(1, 0, 0));
	return animation;
}

static uint64_t start_animation_players(int in_count) {
	Ref<Animation> animation = unit_slide_animation();
	Ref<AnimationLibrary> library;
	library.instantiate();
	library->add_animation("clip", animation);
	Rig rig;
	LocalVector<AnimationPlayer *> players;
	for (int i = 0; i < in_count; i++) {
		Entity3D *target = heap_new(Entity3D);
		AnimationPlayer *player = heap_new(AnimationPlayer);
		target->add_child(player);
		rig.parent->add_child(target);
		player->add_animation_library("", library);
		players.push_back(player);
	}
	const uint64_t mark = now();
	for (AnimationPlayer *player : players) {
		player->play("clip");
	}
	Stage::get_singleton()->process(1.0 / 60.0);
	const uint64_t took = now() - mark;
	// The first frame of a clip sits at time zero, so only the second one moves the target.
	Stage::get_singleton()->process(1.0 / 60.0);
	CHECK(Object::cast_to<Entity3D>(players[0]->get_parent())->get_position().x > 0.0);
	return took;
}

static uint64_t run_frame_of_animation_players(int in_count) {
	Ref<Animation> animation = unit_slide_animation();
	Ref<AnimationLibrary> library;
	library.instantiate();
	library->add_animation("clip", animation);
	Rig rig;
	LocalVector<Entity3D *> targets;
	for (int i = 0; i < in_count; i++) {
		Entity3D *target = heap_new(Entity3D);
		AnimationPlayer *player = heap_new(AnimationPlayer);
		target->add_child(player);
		rig.parent->add_child(target);
		player->add_animation_library("", library);
		player->play("clip");
		targets.push_back(target);
	}
	Stage::get_singleton()->process(1.0 / 60.0);
	const real_t before = targets[0]->get_position().x;
	const uint64_t mark = now();
	Stage::get_singleton()->process(1.0 / 60.0);
	const uint64_t took = now() - mark;
	CHECK(targets[0]->get_position().x > before);
	return took;
}
#endif // SPATIAL_DISABLED

#ifdef MODULE_NAVIGATION_SPATIAL_ENABLED
// A map of its own, so the rows do not depend on what the stage's world made.
struct NavigationMap {
	RID rid;

	NavigationMap() {
		NavigationSystem3D *navigation = NavigationSystem3D::get_singleton();
		rid = navigation->map_create();
		navigation->map_set_active(rid, true);
		// A synchronous rebuild, so one sync leaves the map ready to query.
		navigation->map_set_use_async_iterations(rid, false);
	}

	~NavigationMap() {
		NavigationSystem3D::get_singleton()->free_rid(rid);
		// The commit drops the map from the process counts.
		NavigationSystem3D::get_singleton()->physics_process(0.0);
	}
};

// Regions are unit squares side by side along x, so each shares an edge with the next.
static void make_navigation_row(Rig &in_rig, RID in_map, int in_count) {
	Ref<NavigationMesh> mesh;
	mesh.instantiate();
	Vector<Vector3> corners;
	corners.push_back(Vector3(0, 0, 0));
	corners.push_back(Vector3(1, 0, 0));
	corners.push_back(Vector3(1, 0, 1));
	corners.push_back(Vector3(0, 0, 1));
	mesh->set_vertices(corners);
	Vector<int> polygon;
	for (int i = 0; i < 4; i++) {
		polygon.push_back(i);
	}
	mesh->add_polygon(polygon);
	for (int i = 0; i < in_count; i++) {
		NavigationRegion3D *region = heap_new(NavigationRegion3D);
		region->set_navigation_map(in_map);
		// Builds on the calling thread, so one sync leaves the map ready and the timing has no thread wake-ups in it.
		NavigationSystem3D::get_singleton()->region_set_use_async_iterations(region->get_rid(), false);
		region->set_navigation_mesh(mesh);
		region->set_position(Vector3(i, 0, 0));
		in_rig.parent->add_child(region);
	}
}

static void sync_navigation(int in_polygons) {
	NavigationSystem3D *navigation = NavigationSystem3D::get_singleton();
	navigation->physics_process(1.0 / 60.0);
	navigation->sync();
	REQUIRE(navigation->get_process_info(NavigationSystem3D::INFO_POLYGON_COUNT) == in_polygons);
}

static uint64_t add_navigation_regions(int in_count) {
	NavigationMap map;
	Rig rig;
	const uint64_t mark = now();
	make_navigation_row(rig, map.rid, in_count);
	Stage::get_singleton()->flush_transform_notifications();
	return now() - mark;
}

static uint64_t build_navigation_map(int in_count) {
	NavigationMap map;
	Rig rig;
	make_navigation_row(rig, map.rid, in_count);
	Stage::get_singleton()->flush_transform_notifications();
	const uint64_t mark = now();
	sync_navigation(in_count);
	return now() - mark;
}

static uint64_t path_across_navigation_regions(int in_count) {
	NavigationMap map;
	Rig rig;
	make_navigation_row(rig, map.rid, in_count);
	Stage::get_singleton()->flush_transform_notifications();
	sync_navigation(in_count);
	const uint64_t mark = now();
	const Vector<Vector3> path = NavigationSystem3D::get_singleton()->map_get_path(map.rid, Vector3(0.5, 0, 0.5), Vector3(in_count - 0.5, 0, 0.5), true);
	const uint64_t took = now() - mark;
	CHECK(path.size() >= 2);
	return took;
}
#endif // MODULE_NAVIGATION_SPATIAL_ENABLED

struct Entry {
	const char *name;
	Scenario run;
	int max_count = MAX_COUNT;
};

static const Entry SCENARIOS[] = {
	{ "add child, unique names", add_with_unique_names },
	{ "add child, default names", add_with_default_names },
	{ "add child, same name", add_with_same_name },
	{ "get_child by index", get_child_by_index },
	{ "get a child by path", get_child_by_path },
	{ "remove from the front", remove_from_front },
	{ "remove from the back", remove_from_back },
	{ "free children one by one", free_children_one_by_one },
	{ "free the whole tree", free_whole_tree },
	{ "queue_delete and flush", queue_delete_and_flush },
	{ "join a group", join_group },
	{ "ask a group", ask_group },
	{ "leave a group by free", leave_group_by_free },
	{ "connect listeners", connect_listeners },
	{ "emit to listeners", emit_to_listeners },
	{ "free listeners one by one", free_listeners_one_by_one },
	{ "free a source with listeners", free_source_with_listeners },
	{ "enable frame callbacks", enable_frame_callbacks },
	{ "disable frame callbacks", disable_frame_callbacks },
	{ "free processing children", free_processing_children },
	{ "free a processing tree", free_processing_tree },
	{ "run one frame", run_one_frame },
	{ "run a frame after one spawn", run_frame_after_one_spawn },
	{ "run a frame after one free", run_frame_after_one_free },
	{ "ask a group after one join", ask_group_after_one_join },
	{ "run one step", run_one_step },
#ifndef SPATIAL_DISABLED
	{ "move spatial children", move_spatial_children },
	{ "move a spatial parent", move_spatial_parent },
#endif // SPATIAL_DISABLED
	{ "duplicate a flat tree", duplicate_flat_tree },
	{ "pack a prefab", pack_prefab },
	{ "instantiate a prefab", instantiate_prefab },
	{ "reparent children", reparent_children },
	{ "move children to the front", move_children_to_front },
	{ "rename children", rename_children },
	{ "find children by pattern", find_children_by_pattern },
	{ "join a group of its own", join_own_group },
	{ "free with a group of its own", free_with_own_group },
	{ "make tweens", make_tweens },
	{ "run a frame with tweens", run_frame_with_tweens },
	{ "run a frame with timers", run_frame_with_timers },
	{ "flush deferred calls", flush_deferred_calls },
	{ "make string names", make_string_names },
	{ "dictionary insert", dictionary_insert },
	{ "dictionary erase oldest", dictionary_erase_oldest },
	{ "array pop_front", array_pop_front },
	{ "save a prefab as text", save_prefab_text },
	{ "load a prefab from text", load_prefab_text },
	{ "add controls to a container", add_controls_to_container, 64000 },
	{ "lay out a container", lay_out_container, 64000 },
	{ "add tree items", add_tree_items, 64000 },
	{ "free tree items", free_tree_items, 64000 },
	{ "add list items", add_list_items, 64000 },
	{ "move planar children", move_planar_children },
#ifndef SPATIAL_DISABLED
	{ "start animation players", start_animation_players, 64000 },
	{ "run a frame of animation players", run_frame_of_animation_players, 64000 },
#endif // SPATIAL_DISABLED
#ifdef MODULE_NAVIGATION_SPATIAL_ENABLED
	{ "add navigation regions", add_navigation_regions, 16000 },
	{ "build a navigation map", build_navigation_map, 16000 },
	{ "path across navigation regions", path_across_navigation_regions, 16000 },
#endif // MODULE_NAVIGATION_SPATIAL_ENABLED
#ifdef MODULE_VOXEL_ENABLED
	{ "put voxel chunks", put_voxel_chunks },
	{ "edit voxel chunks", edit_voxel_chunks, 16000 },
#endif // MODULE_VOXEL_ENABLED
#ifdef MODULE_GRIDMAP_ENABLED
	{ "set grid cells", set_grid_cells },
#endif // MODULE_GRIDMAP_ENABLED
#ifndef PHYSICS_SPATIAL_DISABLED
	{ "add rigid bodies", add_rigid_bodies, MAX_BODY_COUNT },
	{ "step falling bodies", step_falling_bodies, MAX_BODY_COUNT },
	{ "step sleeping bodies", step_sleeping_bodies, MAX_BODY_COUNT },
	{ "free rigid bodies", free_rigid_bodies, MAX_BODY_COUNT },
#endif // PHYSICS_SPATIAL_DISABLED
};

// Prints microseconds for each item at every size, then how many times longer the last run took than the one before
// it. A cost that grows with the count shows near 2 when it is linear and near 4 when it is quadratic.
static void sweep(const Entry &in_entry) {
	String row = vformat("%-30s", in_entry.name);
	uint64_t last = 0;
	uint64_t before = 0;
	for (int count = FIRST_COUNT; count <= in_entry.max_count; count *= 2) {
		before = last;
		last = in_entry.run(count);
		row += vformat(" %8.3f", double(last) / count);
		if (last > BUDGET_USEC) {
			break;
		}
	}
	if (before > 0) {
		row += vformat("   x%.2f", double(last) / double(before));
	}
	print_line(row);
}

// Run it with --no-skip --test-case="*ScaleBench*". It checks nothing about speed, so it stays out of the normal suite.
// Compare two builds back to back, never against an older table.
TEST_CASE("[Stage][ScaleBench] What the engine costs at each size" * doctest::skip()) {
	print_line("us per item at 1000, 2000, 4000 and so on, then the growth of the last doubling");
	for (const Entry &entry : SCENARIOS) {
		sweep(entry);
	}
}

} // namespace TestScaleBench
