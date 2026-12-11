/**************************************************************************/
/*  test_animation_key_edit_support.cpp                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_key_edit_support)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_key_edit_support.h"

namespace TestAnimationKeyEditSupport {

using namespace AnimationKeyEditSupport;

static Dictionary make_method_key(const String &in_method, const Array &in_args) {
	Dictionary key;
	key["method"] = StringName(in_method);
	key["args"] = in_args;
	return key;
}

TEST_CASE("[Editor] Key properties are read by track type") {
	Ref<Animation> anim;
	anim.instantiate();

	SUBCASE("a bezier key exposes its value, handles and mode") {
		const int track = anim->add_track(Animation::TYPE_BEZIER);
		anim->bezier_track_insert_key(track, 0.5, 2.5, Vector2(-1, 0), Vector2(1, 0));
		Variant out;
		CHECK(read_property(*anim.ptr(), track, 0, "value", out) == ReadResult::FOUND);
		CHECK(double(out) == doctest::Approx(2.5));
		CHECK(read_property(*anim.ptr(), track, 0, "out_handle", out) == ReadResult::FOUND);
		CHECK(Vector2(out).is_equal_approx(Vector2(1, 0)));
		CHECK(read_property(*anim.ptr(), track, 0, "stream", out) == ReadResult::NOT_FOUND);
	}

	SUBCASE("every key answers easing") {
		const int track = anim->add_track(Animation::TYPE_VALUE);
		anim->track_insert_key(track, 0.0, 1.0, 0.25);
		Variant out;
		CHECK(read_property(*anim.ptr(), track, 0, "easing", out) == ReadResult::FOUND);
		CHECK(double(out) == doctest::Approx(0.25));
	}

	SUBCASE("a transform key only answers its own kind of property") {
		const int track = anim->add_track(Animation::TYPE_POSITION_3D);
		anim->position_track_insert_key(track, 0.0, Vector3(1, 2, 3));
		Variant out;
		CHECK(read_property(*anim.ptr(), track, 0, "position", out) == ReadResult::FOUND);
		CHECK(Vector3(out).is_equal_approx(Vector3(1, 2, 3)));
		CHECK(read_property(*anim.ptr(), track, 0, "value", out) == ReadResult::NOT_FOUND);
	}

	SUBCASE("a method key exposes its name, count and arguments") {
		Array args;
		args.push_back(7);
		args.push_back(String("x"));
		const int track = anim->add_track(Animation::TYPE_METHOD);
		anim->track_insert_key(track, 0.0, make_method_key("jump", args));
		Variant out;
		CHECK(read_property(*anim.ptr(), track, 0, "name", out) == ReadResult::FOUND);
		CHECK(StringName(out) == StringName("jump"));
		CHECK(read_property(*anim.ptr(), track, 0, "arg_count", out) == ReadResult::FOUND);
		CHECK(int(out) == 2);
		CHECK(read_property(*anim.ptr(), track, 0, "args/1/value", out) == ReadResult::FOUND);
		CHECK(String(out) == "x");
		CHECK(read_property(*anim.ptr(), track, 0, "args/0/type", out) == ReadResult::FOUND);
		CHECK(int(out) == int(Variant::INT));
		CHECK(read_property(*anim.ptr(), track, 0, "args/1/other", out) == ReadResult::NOT_FOUND);
	}
}

TEST_CASE("[Editor] Simple setters are found by track type and property") {
	CHECK(find_simple_setter(Animation::TYPE_VALUE, "value") != nullptr);
	CHECK(find_simple_setter(Animation::TYPE_BLEND_SHAPE, "value") == find_simple_setter(Animation::TYPE_VALUE, "value"));
	CHECK(find_simple_setter(Animation::TYPE_VALUE, "value")->rebases_entity_path);

	const SimpleSetter *handle = find_simple_setter(Animation::TYPE_BEZIER, "in_handle");
	REQUIRE(handle != nullptr);
	CHECK(String(handle->setter) == "bezier_track_set_key_in_handle");
	CHECK(handle->refreshes_player);

	const SimpleSetter *stream = find_simple_setter(Animation::TYPE_AUDIO, "stream");
	REQUIRE(stream != nullptr);
	CHECK_FALSE(stream->refreshes_player);

	CHECK(find_simple_setter(Animation::TYPE_AUDIO, "value") == nullptr);
	CHECK(find_simple_setter(Animation::TYPE_BEZIER, "handle_mode") == nullptr);
	CHECK(is_transform_property("rotation"));
	CHECK_FALSE(is_transform_property("value"));
}

TEST_CASE("[Editor] A method key is edited one property at a time") {
	Array args;
	args.push_back(1);
	args.push_back(String("a"));
	const Dictionary old_key = make_method_key("run", args);
	const std::function<void(Variant &)> keep_path = [](Variant &) {};
	MethodKeyEdit edit;

	SUBCASE("renaming changes only the method") {
		REQUIRE(edit_method_key(old_key, "name", StringName("walk"), keep_path, edit));
		CHECK(StringName(edit.next["method"]) == StringName("walk"));
		CHECK_FALSE(edit.mergeable);
		CHECK_FALSE(edit.rebuild_inspector);
		CHECK(StringName(old_key["method"]) == StringName("run"));
	}

	SUBCASE("a new argument count asks for a rebuilt inspector") {
		REQUIRE(edit_method_key(old_key, "arg_count", 4, keep_path, edit));
		CHECK(Vector<Variant>(edit.next["args"]).size() == 4);
		CHECK(edit.rebuild_inspector);
	}

	SUBCASE("an argument value merges with the previous edit") {
		REQUIRE(edit_method_key(old_key, "args/1/value", String("b"), keep_path, edit));
		CHECK(String(Vector<Variant>(edit.next["args"])[1]) == "b");
		CHECK(edit.mergeable);
	}

	SUBCASE("an argument type converts the stored value") {
		REQUIRE(edit_method_key(old_key, "args/0/type", int(Variant::FLOAT), keep_path, edit));
		const Vector<Variant> next_args = edit.next["args"];
		CHECK(next_args[0].get_type() == Variant::FLOAT);
		CHECK(double(next_args[0]) == doctest::Approx(1.0));
		CHECK(edit.rebuild_inspector);
	}

	SUBCASE("setting the type it already has changes nothing") {
		REQUIRE(edit_method_key(old_key, "args/0/type", int(Variant::INT), keep_path, edit));
		CHECK_FALSE(edit.rebuild_inspector);
	}

	SUBCASE("an entity path argument goes through the rebase callback") {
		bool rebased = false;
		const std::function<void(Variant &)> rebase = [&rebased](Variant &io_value) {
			rebased = true;
			io_value = EntityPath("Rebased");
		};
		REQUIRE(edit_method_key(old_key, "args/0/value", EntityPath("Picked"), rebase, edit));
		CHECK(rebased);
		CHECK(EntityPath(Vector<Variant>(edit.next["args"])[0]) == EntityPath("Rebased"));
	}
}

TEST_CASE("[Editor] Method key rows list a type and a value per argument") {
	Array args;
	args.push_back(1);
	args.push_back(Variant());
	List<PropertyInfo> rows;
	append_method_properties(&rows, make_method_key("run", args));

	Vector<String> names;
	for (const PropertyInfo &row : rows) {
		names.push_back(row.name);
	}
	// A nil argument has no value row, because the inspector cannot edit a nil.
	const Vector<String> expected = { "name", "arg_count", "args/0/type", "args/0/value", "args/1/type" };
	CHECK(names == expected);
}

TEST_CASE("[Editor] The value row follows the track hint, then the sample") {
	List<PropertyInfo> rows;

	SUBCASE("a track hint wins and is renamed") {
		append_value_property(&rows, PropertyInfo(Variant::INT, "other", PROPERTY_HINT_RANGE, "0,9"), 3.5);
		REQUIRE(rows.size() == 1);
		CHECK(rows.front()->get().name == "value");
		CHECK(rows.front()->get().type == Variant::INT);
		CHECK(rows.front()->get().hint_string == "0,9");
	}

	SUBCASE("without a hint the sample gives the type") {
		append_value_property(&rows, PropertyInfo(), Vector2(1, 2));
		REQUIRE(rows.size() == 1);
		CHECK(rows.front()->get().type == Variant::VECTOR2);
	}

	SUBCASE("a nil sample gives no row") {
		append_value_property(&rows, PropertyInfo(), Variant());
		CHECK(rows.is_empty());
	}
}

TEST_CASE("[Editor] The animation hint ends with the stop entry") {
	Ref<Animation> anim;
	anim.instantiate();
	const int track = anim->add_track(Animation::TYPE_ANIMATION);
	CHECK(get_player_animation_hint(nullptr, *anim.ptr(), track) == "[stop]");
}

} //namespace TestAnimationKeyEditSupport

#endif
