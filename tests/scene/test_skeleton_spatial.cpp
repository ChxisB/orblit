/**************************************************************************/
/*  test_skeleton_spatial.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_skeleton_spatial)

#ifndef SPATIAL_DISABLED

#include "core/object/callable_mp.h"
#include "scene/spatial/skeleton_modifier_spatial.h"
#include "scene/spatial/skeleton_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestSkeleton3D {

struct ErrorCounter {
	int count = 0;
	ErrorHandlerList handler;

	ErrorCounter() {
		handler.errfunc = [](void *in_self, const char *, const char *, int, const char *, const char *, bool, ErrorHandlerType) {
			static_cast<ErrorCounter *>(in_self)->count++;
		};
		handler.userdata = this;
		add_error_handler(&handler);
	}
	~ErrorCounter() { remove_error_handler(&handler); }
};

class ScriptedModifier : public SkeletonModifier3D {
	ORBLIT_CLASS(ScriptedModifier, SkeletonModifier3D)

public:
	void (*action)(Skeleton3D &) = nullptr;

	virtual void _process_modification(double in_delta) override {
		if (action) {
			action(*get_skeleton());
		}
	}
};

// Keeps what the first bone looks like while the skins are written.
class PoseWatcher : public Object {
	ORBLIT_CLASS(PoseWatcher, Object)

public:
	Skeleton3D *skeleton = nullptr;
	Vector3 during_update;
	Vector3 on_enabled_changed;
	bool move_once = false;

	void updated() {
		during_update = skeleton->get_bone_pose_position(0);
		if (move_once) {
			move_once = false;
			skeleton->set_bone_pose_position(0, Vector3(1, 0, 0));
		}
	}
	void enabled_changed(int in_bone) { on_enabled_changed = skeleton->get_bone_global_pose(in_bone).origin; }

	void watch(Skeleton3D *in_skeleton) {
		skeleton = in_skeleton;
		skeleton->connect("skeleton_updated", member_callable(this, &PoseWatcher::updated));
		skeleton->connect("bone_enabled_changed", member_callable(this, &PoseWatcher::enabled_changed));
	}
};

static Skeleton3D *make_chain(int in_length) {
	Skeleton3D *skeleton = heap_new(Skeleton3D);
	for (int i = 0; i < in_length; i++) {
		skeleton->add_bone(vformat("bone%d", i));
		if (i > 0) {
			skeleton->set_bone_parent(i, i - 1);
		}
	}
	return skeleton;
}

static void step() {
	Stage::get_singleton()->process(0.1);
}

TEST_CASE("[Skeleton3D] Test per-bone meta") {
	Skeleton3D *skeleton = heap_new(Skeleton3D);
	skeleton->add_bone("root");
	skeleton->set_bone_rest(0, Transform3D());

	// Adding meta to bone.
	skeleton->set_bone_meta(0, "key1", "value1");
	skeleton->set_bone_meta(0, "key2", 12345);
	CHECK_MESSAGE(skeleton->get_bone_meta(0, "key1") == "value1", "Bone meta missing.");
	CHECK_MESSAGE(skeleton->get_bone_meta(0, "key2") == Variant(12345), "Bone meta missing.");

	// Rename bone and check if meta persists.
	skeleton->set_bone_name(0, "renamed_root");
	CHECK_MESSAGE(skeleton->get_bone_meta(0, "key1") == "value1", "Bone meta missing.");
	CHECK_MESSAGE(skeleton->get_bone_meta(0, "key2") == Variant(12345), "Bone meta missing.");

	// Retrieve list of keys.
	List<StringName> keys;
	skeleton->get_bone_meta_list(0, &keys);
	CHECK_MESSAGE(keys.size() == 2, "Wrong number of bone meta keys.");
	CHECK_MESSAGE(keys.find("key1"), "key1 not found in bone meta list");
	CHECK_MESSAGE(keys.find("key2"), "key2 not found in bone meta list");

	// Removing meta.
	skeleton->set_bone_meta(0, "key1", Variant());
	skeleton->set_bone_meta(0, "key2", Variant());
	CHECK_MESSAGE(!skeleton->has_bone_meta(0, "key1"), "Bone meta key1 should be deleted.");
	CHECK_MESSAGE(!skeleton->has_bone_meta(0, "key2"), "Bone meta key2 should be deleted.");
	List<StringName> should_be_empty_keys;
	skeleton->get_bone_meta_list(0, &should_be_empty_keys);
	CHECK_MESSAGE(should_be_empty_keys.size() == 0, "Wrong number of bone meta keys.");

	// Deleting non-existing key should succeed.
	skeleton->set_bone_meta(0, "non-existing-key", Variant());
	heap_delete(skeleton);
}

TEST_CASE("[Skeleton3D] Bone names") {
	Skeleton3D *skeleton = make_chain(1);

	SUBCASE("A refused name is reported once") {
		ErrorCounter errors;
		MUTE_ERROR_PRINTING;
		CHECK(skeleton->add_bone("a:b") == -1);
		UNMUTE_ERROR_PRINTING;
		CHECK(errors.count == 1);
	}
	SUBCASE("Renaming refuses what adding refuses") {
		MUTE_ERROR_PRINTING;
		skeleton->set_bone_name(0, "a/b");
		skeleton->set_bone_name(0, "");
		UNMUTE_ERROR_PRINTING;
		CHECK(skeleton->get_bone_name(0) == "bone0");
	}
	SUBCASE("The joined names follow every change") {
		CHECK(skeleton->get_concatenated_bone_names() == StringName("bone0"));
		skeleton->add_bone("tip");
		CHECK(skeleton->get_concatenated_bone_names() == StringName("bone0,tip"));
		skeleton->set_bone_name(0, "root");
		CHECK(skeleton->get_concatenated_bone_names() == StringName("root,tip"));
		skeleton->clear_bones();
		CHECK(skeleton->get_concatenated_bone_names() == StringName());
	}
	heap_delete(skeleton);
}

TEST_CASE("[Skeleton3D] A loop of parents is cut") {
	Skeleton3D *skeleton = make_chain(3);
	skeleton->set_bone_parent(0, 2);

	MUTE_ERROR_PRINTING;
	const Vector<int> roots = skeleton->get_parentless_bones();
	UNMUTE_ERROR_PRINTING;

	CHECK(roots.size() == 1);
	CHECK(skeleton->get_bone_global_pose(2).is_equal_approx(Transform3D()));
	CHECK_FALSE(skeleton->is_bone_parent_of(0, 9));
	heap_delete(skeleton);
}

TEST_CASE("[Skeleton3D] Localizing rests works at any depth") {
	Skeleton3D *skeleton = make_chain(4);
	for (int i = 0; i < 4; i++) {
		skeleton->set_bone_rest(i, Transform3D(Basis(), Vector3(i + 1, 0, 0)));
	}

	skeleton->localize_rests();

	for (int i = 0; i < 4; i++) {
		CHECK(skeleton->get_bone_rest(i).origin.is_equal_approx(Vector3(1, 0, 0)));
		CHECK(skeleton->get_bone_global_rest(i).origin.is_equal_approx(Vector3(i + 1, 0, 0)));
	}
	heap_delete(skeleton);
}

TEST_CASE("[Skeleton3D] Global poses follow poses set outside the stage") {
	Skeleton3D *skeleton = make_chain(2);
	CHECK(skeleton->get_bone_global_pose(1).origin == Vector3());

	skeleton->set_bone_pose_position(0, Vector3(1, 2, 3));

	CHECK(skeleton->get_bone_global_pose(1).origin.is_equal_approx(Vector3(1, 2, 3)));
	heap_delete(skeleton);
}

TEST_CASE("[Skeleton3D] Clearing the bones keeps the skins bound") {
	Skeleton3D *skeleton = make_chain(1);
	Ref<Skin> skin;
	skin.instantiate();
	skin->add_bind(0, Transform3D());
	const Ref<SkinReference> before = skeleton->register_skin(skin);

	skeleton->clear_bones();
	skeleton->add_bone("again");

	CHECK(skeleton->register_skin(skin) == before);
	heap_delete(skeleton);
}

TEST_CASE("[Skeleton3D][Stage] Poses while modifiers run") {
	Skeleton3D *skeleton = make_chain(1);
	PoseWatcher watcher;
	watcher.watch(skeleton);
	ScriptedModifier *modifier = heap_new(ScriptedModifier);
	skeleton->add_child(modifier);
	Stage::get_singleton()->get_root()->add_child(skeleton);
	step();

	SUBCASE("A bone left as it was is not blended later") {
		modifier->set_influence(0.5);
		modifier->action = [](Skeleton3D &io_skeleton) { io_skeleton.set_bone_pose_position(0, Vector3()); };
		skeleton->advance(0.1);
		step();

		modifier->action = nullptr;
		skeleton->set_bone_pose_position(0, Vector3(8, 0, 0));
		step();

		CHECK(watcher.during_update.is_equal_approx(Vector3(8, 0, 0)));
	}
	SUBCASE("The blend starts from the pose before the modifier") {
		modifier->set_influence(0.5);
		modifier->action = [](Skeleton3D &io_skeleton) {
			io_skeleton.set_bone_pose_position(0, Vector3(10, 0, 0));
			(void)io_skeleton.get_bone_global_pose(0);
			io_skeleton.set_bone_pose_position(0, Vector3(10, 0, 0));
		};
		skeleton->advance(0.1);
		step();

		CHECK(watcher.during_update.is_equal_approx(Vector3(5, 0, 0)));
	}
	SUBCASE("A disabled bone keeps the pose it was given") {
		skeleton->set_bone_enabled(0, false);
		skeleton->set_bone_pose_position(0, Vector3(4, 0, 0));
		modifier->action = [](Skeleton3D &io_skeleton) { (void)io_skeleton.get_bone_pose(0); };
		step();

		CHECK(skeleton->get_bone_pose(0).origin.is_equal_approx(Vector3(4, 0, 0)));
	}
	SUBCASE("A pose set while updating does not stop later updates") {
		// A modifier asks for an update every frame, which hides the stall.
		skeleton->remove_child(modifier);
		heap_delete(modifier);
		step();

		watcher.move_once = true;
		skeleton->set_bone_pose_position(0, Vector3(2, 0, 0));
		step();

		skeleton->set_bone_pose_position(0, Vector3(3, 0, 0));
		step();

		CHECK(watcher.during_update.is_equal_approx(Vector3(3, 0, 0)));
	}
	SUBCASE("A listener sees a bone that was just switched off") {
		skeleton->set_bone_pose_position(0, Vector3(4, 0, 0));
		(void)skeleton->get_bone_global_pose(0);

		skeleton->set_bone_enabled(0, false);

		CHECK(watcher.on_enabled_changed.is_equal_approx(Vector3()));
	}

	Stage::get_singleton()->get_root()->remove_child(skeleton);
	heap_delete(skeleton);
}

} // namespace TestSkeleton3D

#endif // SPATIAL_DISABLED
