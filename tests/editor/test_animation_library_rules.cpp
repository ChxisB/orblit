/**************************************************************************/
/*  test_animation_library_rules.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_library_rules)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "editor/animation/animation_library_folding.h"
#include "editor/animation/animation_library_rules.h"
#include "scene/animation/animation_player.h"
#include "tests/test_utils.h"

namespace TestAnimationLibraryRules {

using animation_library_rules::SaveBlock;
using animation_library_rules::Storage;

static Ref<AnimationLibrary> make_library(const Vector<String> &p_animations) {
	Ref<AnimationLibrary> library;
	library.instantiate();
	for (const String &name : p_animations) {
		Ref<Animation> animation;
		animation.instantiate();
		library->add_animation(name, animation);
	}
	return library;
}

TEST_CASE("[Editor][AnimationLibraryRules] A taken name gets the next free number") {
	const Vector<String> taken{ "walk", "walk (2)" };
	const auto is_taken = [&](const String &p_name) { return taken.has(p_name); };
	CHECK(animation_library_rules::free_name("run", "run (", ")", is_taken) == "run");
	CHECK(animation_library_rules::free_name("walk", "walk (", ")", is_taken) == "walk (3)");
}

TEST_CASE("[Editor][AnimationLibraryRules] Storage follows the file that holds the resource") {
	CHECK(animation_library_rules::storage_of("res://none.oresb", "") == Storage::ON_DISK);
	CHECK(animation_library_rules::storage_of("", "") == Storage::BUILT_IN);
	CHECK(animation_library_rules::storage_of("res://none.oscn::1", "res://none.oscn") == Storage::BUILT_IN);
	CHECK(animation_library_rules::storage_of("res://none.oscn::1", "res://other.oscn") == Storage::FOREIGN);
}

TEST_CASE("[Editor][AnimationLibraryRules] Only the edited scene may save its built-in resources") {
	CHECK(animation_library_rules::save_block("res://none.oresb", "") == SaveBlock::NONE);
	CHECK(animation_library_rules::save_block("", "") == SaveBlock::NONE);
	CHECK(animation_library_rules::save_block("res://none.oscn::1", "res://none.oscn") == SaveBlock::NONE);
	CHECK(animation_library_rules::save_block("res://none.oscn::1", "") == SaveBlock::NOT_OWNED);
	CHECK(animation_library_rules::has_own_file("res://none.oresb"));
	CHECK_FALSE(animation_library_rules::has_own_file("res://none.oscn::1"));
}

TEST_CASE("[Editor][AnimationLibraryRules] A file name gives a name a library accepts") {
	CHECK(animation_library_rules::name_from_file("res://walk,fast.tres") == "walk_fast");
	CHECK(animation_library_rules::name_from_file("res://a:b[1.oresb") == "a_b_1");
	CHECK(animation_library_rules::name_from_file("res://idle.tres") == "idle");
}

TEST_CASE("[Editor][AnimationLibraryRules] Names are checked against what the mixer holds") {
	AnimationPlayer *player = heap_new(AnimationPlayer);
	CHECK(animation_library_rules::library_name_error(player, "").is_empty());
	const Ref<AnimationLibrary> global = make_library({ "idle" });
	player->add_animation_library("", global);

	CHECK(animation_library_rules::library_name_error(player, "") == "Enter a library name.");
	CHECK(animation_library_rules::library_name_error(player, "a:b").begins_with("Library name contains"));
	CHECK(animation_library_rules::library_name_error(player, "extra").is_empty());
	CHECK(animation_library_rules::animation_name_error(global, "") == "Animation name can't be empty.");
	CHECK(animation_library_rules::animation_name_error(global, "a/b").begins_with("Animation name contains"));
	CHECK(animation_library_rules::animation_name_error(global, "idle") == "Animation with the same name already exists.");
	CHECK(animation_library_rules::animation_name_error(global, "walk").is_empty());
	CHECK(animation_library_rules::has_path_characters("a,b"));
	CHECK_FALSE(animation_library_rules::has_path_characters(""));

	CHECK(animation_library_rules::mixer_holds(player, global));
	CHECK_FALSE(animation_library_rules::mixer_holds(player, make_library({})));
	CHECK(animation_library_rules::library_holds(global, global->get_animation("idle")));
	CHECK_FALSE(animation_library_rules::library_holds(global, Ref<Animation>()));
	heap_delete(player);
}

TEST_CASE("[Editor][AnimationLibraryRules] Folding follows a mixer that moved") {
	AnimationPlayer *player = heap_new(AnimationPlayer);
	player->add_animation_library("", make_library({ "walk", "idle" }));
	player->add_animation_library("extra", make_library({ "jump" }));
	CHECK(animation_library_folding::signature(player) == String("::,idle,walk::extra,jump").md5_text());

	const String file = TestUtils::get_temp_path("animation_library_folding.cfg");
	DirAccess::remove_absolute(file);
	CHECK(animation_library_folding::restore({ file, "before" }, player).is_empty());

	animation_library_folding::store({ file, "before" }, player, "extra", true);
	CHECK(animation_library_folding::restore({ file, "before" }, player) == Vector<String>{ "extra" });
	CHECK(animation_library_folding::restore({ file, "after" }, player) == Vector<String>{ "extra" });

	animation_library_folding::store({ file, "after" }, player, "extra", false);
	CHECK(animation_library_folding::restore({ file, "after" }, player).is_empty());
	heap_delete(player);
}

} // namespace TestAnimationLibraryRules

#endif // TOOLS_ENABLED
