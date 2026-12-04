/**************************************************************************/
/*  test_animation_properties.cpp                                         */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_properties)

#include "scene/resources/animation.h"

namespace TestAnimationProperties {

// Copies the saved properties of one animation into another the way a resource save and load does:
// in property list order, through the generic property interface.
Ref<Animation> save_and_load(const Ref<Animation> &in_source) {
	Ref<Animation> copy;
	copy.instantiate();
	copy->set_length(in_source->get_length());
	copy->set_loop_mode(in_source->get_loop_mode());
	copy->set_step(in_source->get_step());

	List<PropertyInfo> infos;
	in_source->get_property_list(&infos);
	for (const PropertyInfo &info : infos) {
		const bool saved = info.name == "_compression" || info.name == "markers" || info.name.begins_with("tracks/");
		if (saved) {
			copy->set(info.name, in_source->get(info.name));
		}
	}
	return copy;
}

bool property_is_listed(const Ref<Animation> &in_anim, const String &in_name) {
	List<PropertyInfo> infos;
	in_anim->get_property_list(&infos);
	for (const PropertyInfo &info : infos) {
		if (info.name == in_name) {
			return true;
		}
	}
	return false;
}

// True when the generic setter accepted the value.
bool accepts(const Ref<Animation> &in_anim, const String &in_name, const Variant &in_value) {
	bool valid = false;
	in_anim->set(in_name, in_value, &valid);
	return valid;
}

Vector<real_t> floats(std::initializer_list<real_t> in_values) {
	Vector<real_t> result;
	for (const real_t value : in_values) {
		result.push_back(value);
	}
	return result;
}

Dictionary method_call(const String &in_method, const Array &in_args = Array()) {
	Dictionary call;
	call["method"] = in_method;
	call["args"] = in_args;
	return call;
}

// One track of every type, each with two keys and some non-default settings.
Ref<Animation> make_every_track_type() {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(3.5);
	anim->set_loop_mode(Animation::LOOP_LINEAR);
	anim->set_step(0.1);

	const int position = anim->add_track(Animation::TYPE_POSITION_3D);
	anim->track_set_path(position, EntityPath("Body:position"));
	anim->position_track_insert_key(position, 0.0, Vector3(1, 2, 3));
	anim->position_track_insert_key(position, 1.0, Vector3(4, 5, 6));
	anim->track_set_interpolation_type(position, Animation::INTERPOLATION_CUBIC);
	anim->track_set_key_transition(position, 1, 2.0);

	const int rotation = anim->add_track(Animation::TYPE_ROTATION_3D);
	anim->track_set_path(rotation, EntityPath("Body:rotation"));
	anim->rotation_track_insert_key(rotation, 0.0, Quaternion());
	anim->rotation_track_insert_key(rotation, 1.0, Quaternion(Vector3(0, 1, 0), 1.0));

	const int scale = anim->add_track(Animation::TYPE_SCALE_3D);
	anim->track_set_path(scale, EntityPath("Body:scale"));
	anim->scale_track_insert_key(scale, 0.5, Vector3(1, 1, 1));
	anim->scale_track_insert_key(scale, 1.5, Vector3(2, 2, 2));
	anim->track_set_interpolation_loop_wrap(scale, false);

	const int blend = anim->add_track(Animation::TYPE_BLEND_SHAPE);
	anim->track_set_path(blend, EntityPath("Face:blend_shapes/smile"));
	anim->blend_shape_track_insert_key(blend, 0.0, 0.25f);
	anim->blend_shape_track_insert_key(blend, 2.0, 0.75f);

	const int value = anim->add_track(Animation::TYPE_VALUE);
	anim->track_set_path(value, EntityPath("Lamp:energy"));
	anim->track_insert_key(value, 0.0, 1.5, 1.0);
	anim->track_insert_key(value, 2.0, 4.5, 0.5);
	anim->value_track_set_update_mode(value, Animation::UPDATE_CONTINUOUS);
	anim->track_set_imported(value, true);

	const int method = anim->add_track(Animation::TYPE_METHOD);
	anim->track_set_path(method, EntityPath("Door"));
	anim->track_insert_key(method, 0.5, method_call("open"));
	anim->track_insert_key(method, 1.5, method_call("close", Array{ 1, "fast" }));
	anim->track_set_enabled(method, false);

	const int bezier = anim->add_track(Animation::TYPE_BEZIER);
	anim->track_set_path(bezier, EntityPath("Lamp:range"));
	anim->bezier_track_insert_key(bezier, 0.0, 1.0, Vector2(-0.25, 0), Vector2(0.25, 0.5));
	anim->bezier_track_insert_key(bezier, 1.0, 3.0, Vector2(-0.5, -1), Vector2(0.5, 1));

	const int audio = anim->add_track(Animation::TYPE_AUDIO);
	anim->track_set_path(audio, EntityPath("Speaker"));
	Ref<Resource> stream;
	stream.instantiate();
	anim->audio_track_insert_key(audio, 0.0, stream, 0.25f, 0.5f);
	anim->audio_track_insert_key(audio, 1.0, stream, 0.0f, 1.0f);
	anim->audio_track_set_use_blend(audio, false);

	const int nested = anim->add_track(Animation::TYPE_ANIMATION);
	anim->track_set_path(nested, EntityPath("Player"));
	anim->animation_track_insert_key(nested, 0.0, "idle");
	anim->animation_track_insert_key(nested, 2.0, "walk");

	anim->add_marker("start", 0.25);
	anim->add_marker("end", 3.0);
	anim->set_marker_color("end", Color(1, 0, 0));
	return anim;
}

void check_same_track(const Ref<Animation> &in_expected, const Ref<Animation> &in_actual, int in_track) {
	CAPTURE(in_track);
	REQUIRE(in_actual->get_track_count() > in_track);
	CHECK(in_actual->track_get_type(in_track) == in_expected->track_get_type(in_track));
	CHECK(in_actual->track_get_path(in_track) == in_expected->track_get_path(in_track));
	CHECK(in_actual->track_get_interpolation_type(in_track) == in_expected->track_get_interpolation_type(in_track));
	CHECK(in_actual->track_get_interpolation_loop_wrap(in_track) == in_expected->track_get_interpolation_loop_wrap(in_track));
	CHECK(in_actual->track_is_imported(in_track) == in_expected->track_is_imported(in_track));
	CHECK(in_actual->track_is_enabled(in_track) == in_expected->track_is_enabled(in_track));

	const int count = in_expected->track_get_key_count(in_track);
	REQUIRE(in_actual->track_get_key_count(in_track) == count);
	for (int key = 0; key < count; key++) {
		CAPTURE(key);
		CHECK(in_actual->track_get_key_time(in_track, key) == doctest::Approx(in_expected->track_get_key_time(in_track, key)));
		CHECK(in_actual->track_get_key_transition(in_track, key) == doctest::Approx(in_expected->track_get_key_transition(in_track, key)));
		if (in_expected->track_get_type(in_track) != Animation::TYPE_AUDIO) {
			CHECK(in_actual->track_get_key_value(in_track, key) == in_expected->track_get_key_value(in_track, key));
		}
	}
}

TEST_CASE("[Animation][Properties] The property list names every saved field") {
	Ref<Animation> anim = make_every_track_type();

	CHECK(property_is_listed(anim, "markers"));
	CHECK_FALSE(property_is_listed(anim, "_compression"));
	for (int track = 0; track < anim->get_track_count(); track++) {
		const String prefix = "tracks/" + itos(track) + "/";
		CAPTURE(prefix);
		CHECK(property_is_listed(anim, prefix + "type"));
		CHECK(property_is_listed(anim, prefix + "path"));
		CHECK(property_is_listed(anim, prefix + "imported"));
		CHECK(property_is_listed(anim, prefix + "enabled"));
		CHECK(property_is_listed(anim, prefix + "interp"));
		CHECK(property_is_listed(anim, prefix + "loop_wrap"));
		CHECK(property_is_listed(anim, prefix + "keys"));
		CHECK_FALSE(property_is_listed(anim, prefix + "key_values"));
		CHECK_FALSE(property_is_listed(anim, prefix + "compressed_track"));
		CHECK(property_is_listed(anim, prefix + "use_blend") == (anim->track_get_type(track) == Animation::TYPE_AUDIO));
	}
	CHECK_FALSE(property_is_listed(anim, "tracks/9/type"));
}

TEST_CASE("[Animation][Properties] Track types are saved by name") {
	struct NamedType {
		Animation::TrackType type;
		const char *name;
	};
	const NamedType names[] = {
		{ Animation::TYPE_POSITION_3D, "position_3d" },
		{ Animation::TYPE_ROTATION_3D, "rotation_3d" },
		{ Animation::TYPE_SCALE_3D, "scale_3d" },
		{ Animation::TYPE_BLEND_SHAPE, "blend_shape" },
		{ Animation::TYPE_VALUE, "value" },
		{ Animation::TYPE_METHOD, "method" },
		{ Animation::TYPE_BEZIER, "bezier" },
		{ Animation::TYPE_AUDIO, "audio" },
		{ Animation::TYPE_ANIMATION, "animation" },
	};
	for (const NamedType &entry : names) {
		CAPTURE(entry.name);
		Ref<Animation> anim;
		anim.instantiate();
		CHECK(accepts(anim, "tracks/0/type", entry.name));
		REQUIRE(anim->get_track_count() == 1);
		CHECK(anim->track_get_type(0) == entry.type);
		CHECK(String(anim->get("tracks/0/type")) == entry.name);
	}
}

TEST_CASE("[Animation][Properties] A track type is only accepted for the next track") {
	Ref<Animation> anim;
	anim.instantiate();

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "tracks/1/type", "position_3d"));
	CHECK_FALSE(accepts(anim, "tracks/0/type", "no_such_type"));
	UNMUTE_ERROR_PRINTING;
	CHECK(anim->get_track_count() == 0);

	CHECK(accepts(anim, "tracks/0/type", "value"));
	// The type of an existing track cannot change.
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "tracks/0/type", "method"));
	UNMUTE_ERROR_PRINTING;
	CHECK(anim->track_get_type(0) == Animation::TYPE_VALUE);
}

TEST_CASE("[Animation][Properties] Saving and loading keeps every track type") {
	Ref<Animation> source = make_every_track_type();
	Ref<Animation> loaded = save_and_load(source);

	CHECK(loaded->get_length() == doctest::Approx(3.5));
	CHECK(loaded->get_loop_mode() == Animation::LOOP_LINEAR);
	CHECK(loaded->get_step() == doctest::Approx(0.1));
	REQUIRE(loaded->get_track_count() == source->get_track_count());
	for (int track = 0; track < source->get_track_count(); track++) {
		check_same_track(source, loaded, track);
	}
}

TEST_CASE("[Animation][Properties] Saving and loading keeps audio and animation clips") {
	Ref<Animation> source = make_every_track_type();
	Ref<Animation> loaded = save_and_load(source);

	CHECK(loaded->audio_track_is_use_blend(7) == false);
	CHECK(loaded->audio_track_get_key_stream(7, 0) == source->audio_track_get_key_stream(7, 0));
	CHECK(loaded->audio_track_get_key_start_offset(7, 0) == doctest::Approx(0.25));
	CHECK(loaded->audio_track_get_key_end_offset(7, 0) == doctest::Approx(0.5));
	CHECK(loaded->audio_track_get_key_end_offset(7, 1) == doctest::Approx(1.0));
	CHECK(loaded->animation_track_get_key_animation(8, 0) == StringName("idle"));
	CHECK(loaded->animation_track_get_key_animation(8, 1) == StringName("walk"));
	CHECK(loaded->value_track_get_update_mode(4) == Animation::UPDATE_CONTINUOUS);
	CHECK(loaded->method_track_get_name(5, 1) == StringName("close"));
	CHECK(loaded->method_track_get_params(5, 1).size() == 2);
}

TEST_CASE("[Animation][Properties] Saving and loading keeps markers and their colors") {
	Ref<Animation> loaded = save_and_load(make_every_track_type());

	CHECK(loaded->has_marker("start"));
	CHECK(loaded->get_marker_time("start") == doctest::Approx(0.25));
	CHECK(loaded->get_marker_color("start") == Color(1, 1, 1));
	CHECK(loaded->get_marker_time("end") == doctest::Approx(3.0));
	CHECK(loaded->get_marker_color("end") == Color(1, 0, 0));
	CHECK(loaded->get_next_marker(0.0) == StringName("start"));
}

TEST_CASE("[Animation][Properties] A marker without a color is white and a marker without a time is rejected") {
	Ref<Animation> anim;
	anim.instantiate();

	Dictionary plain;
	plain["name"] = "plain";
	plain["time"] = 1.0;
	CHECK(accepts(anim, "markers", Array{ plain }));
	CHECK(anim->get_marker_color("plain") == Color(1, 1, 1));

	Dictionary nameless;
	nameless["time"] = 2.0;
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "markers", Array{ nameless }));
	UNMUTE_ERROR_PRINTING;
	CHECK(anim->get_marker_names().size() == 1);
}

TEST_CASE("[Animation][Properties] Transform keys are stored as time, transition and components") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "position_3d"));
	CHECK(accepts(anim, "tracks/0/keys", floats({ 0.0, 1.0, 1, 2, 3, 2.0, 0.5, 4, 5, 6 })));

	REQUIRE(anim->track_get_key_count(0) == 2);
	Vector3 position;
	anim->position_track_get_key(0, 1, &position);
	CHECK(position == Vector3(4, 5, 6));
	CHECK(anim->track_get_key_time(0, 1) == doctest::Approx(2.0));
	CHECK(anim->track_get_key_transition(0, 1) == doctest::Approx(0.5));

	const Vector<real_t> saved = anim->get("tracks/0/keys");
	REQUIRE(saved.size() == 10);
	CHECK(saved[0] == doctest::Approx(0.0));
	CHECK(saved[2] == doctest::Approx(1.0));
	CHECK(saved[5] == doctest::Approx(2.0));
	CHECK(saved[9] == doctest::Approx(6.0));
}

TEST_CASE("[Animation][Properties] Rotation and blend shape keys use their own stride") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "rotation_3d"));
	REQUIRE(accepts(anim, "tracks/1/type", "blend_shape"));

	CHECK(accepts(anim, "tracks/0/keys", floats({ 0.0, 1.0, 0, 0, 0, 1 })));
	CHECK(accepts(anim, "tracks/1/keys", floats({ 0.0, 1.0, 0.5, 1.0, 1.0, 0.75 })));

	Quaternion rotation;
	anim->rotation_track_get_key(0, 0, &rotation);
	CHECK(rotation == Quaternion());
	CHECK(anim->track_get_key_count(1) == 2);
	float shape = 0;
	anim->blend_shape_track_get_key(1, 1, &shape);
	CHECK(shape == doctest::Approx(0.75f));
}

TEST_CASE("[Animation][Properties] A flat key array must hold whole keys") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "position_3d"));

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "tracks/0/keys", floats({ 0.0, 1.0, 1, 2 })));
	UNMUTE_ERROR_PRINTING;
	CHECK(anim->track_get_key_count(0) == 0);

	CHECK(accepts(anim, "tracks/0/keys", Vector<real_t>()));
	CHECK(anim->track_get_key_count(0) == 0);
}

TEST_CASE("[Animation][Properties] Older files name the keys of a track key_values") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "scale_3d"));

	CHECK(accepts(anim, "tracks/0/key_values", floats({ 0.0, 1.0, 2, 2, 2 })));
	CHECK(anim->track_get_key_count(0) == 1);

	bool valid = true;
	anim->get("tracks/0/key_values", &valid);
	CHECK_FALSE(valid);
}

TEST_CASE("[Animation][Properties] Value track keys read the update mode in both spellings") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "value"));

	Dictionary keys;
	keys["times"] = floats({ 0.0, 1.0 });
	keys["values"] = Array{ 1.0, 2.0 };
	keys["cont"] = true;
	CHECK(accepts(anim, "tracks/0/keys", keys));
	CHECK(anim->value_track_get_update_mode(0) == Animation::UPDATE_CONTINUOUS);
	CHECK(anim->track_get_key_count(0) == 2);
	CHECK(anim->track_get_key_transition(0, 0) == doctest::Approx(1.0));

	keys["cont"] = false;
	CHECK(accepts(anim, "tracks/0/keys", keys));
	CHECK(anim->value_track_get_update_mode(0) == Animation::UPDATE_DISCRETE);

	// The newer spelling wins over "cont" and a negative number reads as the first mode.
	keys["update"] = -4;
	CHECK(accepts(anim, "tracks/0/keys", keys));
	CHECK(anim->value_track_get_update_mode(0) == Animation::UPDATE_CONTINUOUS);

	keys["update"] = int(Animation::UPDATE_CAPTURE);
	CHECK(accepts(anim, "tracks/0/keys", keys));
	CHECK(anim->value_track_get_update_mode(0) == Animation::UPDATE_CAPTURE);
	CHECK(anim->is_capture_included());
}

TEST_CASE("[Animation][Properties] Value track keys need matching lists") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "value"));

	Dictionary missing;
	missing["times"] = floats({ 0.0 });
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "tracks/0/keys", missing));
	UNMUTE_ERROR_PRINTING;

	Dictionary uneven;
	uneven["times"] = floats({ 0.0, 1.0 });
	uneven["values"] = Array{ 1.0 };
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "tracks/0/keys", uneven));
	UNMUTE_ERROR_PRINTING;

	Dictionary bad_transitions;
	bad_transitions["times"] = floats({ 0.0, 1.0 });
	bad_transitions["values"] = Array{ 1.0, 2.0 };
	bad_transitions["transitions"] = floats({ 1.0 });
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "tracks/0/keys", bad_transitions));
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Animation][Properties] Method track keys replace the old keys and keep their order") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "method"));
	anim->track_insert_key(0, 9.0, method_call("stale"));

	Dictionary keys;
	keys["times"] = floats({ 2.0, 1.0 });
	keys["values"] = Array{ method_call("late"), method_call("early") };
	CHECK(accepts(anim, "tracks/0/keys", keys));

	REQUIRE(anim->track_get_key_count(0) == 2);
	CHECK(anim->method_track_get_name(0, 0) == StringName("early"));
	CHECK(anim->method_track_get_name(0, 1) == StringName("late"));
}

TEST_CASE("[Animation][Properties] Bezier keys hold five floats each") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "bezier"));

	Dictionary keys;
	keys["times"] = floats({ 0.0, 1.0 });
	keys["points"] = floats({ 1.0, -0.1, -0.2, 0.3, 0.4, 2.0, -0.5, 0.0, 0.5, 0.0 });
	CHECK(accepts(anim, "tracks/0/keys", keys));
	REQUIRE(anim->track_get_key_count(0) == 2);
	CHECK(anim->bezier_track_get_key_value(0, 1) == doctest::Approx(2.0));
	CHECK(anim->bezier_track_get_key_in_handle(0, 0).is_equal_approx(Vector2(-0.1, -0.2)));
	CHECK(anim->bezier_track_get_key_out_handle(0, 0).is_equal_approx(Vector2(0.3, 0.4)));

	Dictionary wrong;
	wrong["times"] = floats({ 0.0, 1.0 });
	wrong["points"] = floats({ 1.0, 0.0, 0.0, 0.0, 0.0 });
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "tracks/0/keys", wrong));
	UNMUTE_ERROR_PRINTING;
}

#ifdef TOOLS_ENABLED
TEST_CASE("[Animation][Properties] A short handle mode list leaves the other handles free") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "bezier"));

	Dictionary keys;
	keys["times"] = floats({ 0.0, 1.0, 2.0 });
	keys["points"] = floats({ 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 0, 0, 0, 0 });
	Vector<int> modes;
	modes.push_back(Animation::HANDLE_MODE_BALANCED);
	keys["handle_modes"] = modes;
	CHECK(accepts(anim, "tracks/0/keys", keys));

	CHECK(anim->bezier_track_get_key_handle_mode(0, 0) == Animation::HANDLE_MODE_BALANCED);
	CHECK(anim->bezier_track_get_key_handle_mode(0, 1) == Animation::HANDLE_MODE_FREE);
	CHECK(anim->bezier_track_get_key_handle_mode(0, 2) == Animation::HANDLE_MODE_FREE);

	Dictionary without_modes;
	without_modes["times"] = floats({ 0.0 });
	without_modes["points"] = floats({ 0, 0, 0, 0, 0 });
	CHECK(accepts(anim, "tracks/0/keys", without_modes));
	CHECK(anim->bezier_track_get_key_handle_mode(0, 0) == Animation::HANDLE_MODE_FREE);
}
#endif // TOOLS_ENABLED

TEST_CASE("[Animation][Properties] Audio keys without all their fields are skipped") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "audio"));

	Ref<Resource> stream;
	stream.instantiate();
	Dictionary complete;
	complete["stream"] = stream;
	complete["start_offset"] = 0.5;
	complete["end_offset"] = 1.5;
	Dictionary partial;
	partial["stream"] = stream;

	Dictionary keys;
	keys["times"] = floats({ 0.0, 1.0, 2.0 });
	keys["clips"] = Array{ partial, complete, partial };
	CHECK(accepts(anim, "tracks/0/keys", keys));

	REQUIRE(anim->track_get_key_count(0) == 1);
	CHECK(anim->track_get_key_time(0, 0) == doctest::Approx(1.0));
	CHECK(anim->audio_track_get_key_start_offset(0, 0) == doctest::Approx(0.5));
}

TEST_CASE("[Animation][Properties] The use_blend field only exists on audio tracks") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "audio"));
	REQUIRE(accepts(anim, "tracks/1/type", "value"));

	CHECK(accepts(anim, "tracks/0/use_blend", false));
	CHECK_FALSE(anim->audio_track_is_use_blend(0));
	CHECK(bool(anim->get("tracks/0/use_blend")) == false);

	// Reading the field on another track type is accepted and changes nothing.
	CHECK(accepts(anim, "tracks/1/use_blend", false));
	CHECK(anim->get("tracks/1/use_blend").get_type() == Variant::NIL);
}

TEST_CASE("[Animation][Properties] Unknown names are not handled") {
	Ref<Animation> anim;
	anim.instantiate();
	REQUIRE(accepts(anim, "tracks/0/type", "value"));

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "tracks/0/no_such_field", 1));
	CHECK_FALSE(accepts(anim, "tracks/4/path", EntityPath("A")));
	UNMUTE_ERROR_PRINTING;

	bool valid = true;
	anim->get("tracks/0/no_such_field", &valid);
	CHECK_FALSE(valid);
}

TEST_CASE("[Animation][Properties] Compression data is only accepted before any track") {
	Ref<Animation> anim;
	anim.instantiate();

	Dictionary incomplete;
	incomplete["fps"] = 30;
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "_compression", incomplete));
	UNMUTE_ERROR_PRINTING;

	Dictionary newer;
	newer["fps"] = 30;
	newer["bounds"] = Array();
	newer["pages"] = Array();
	newer["format_version"] = 1000;
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "_compression", newer));
	UNMUTE_ERROR_PRINTING;

	newer["format_version"] = 1;
	CHECK(accepts(anim, "_compression", newer));
	CHECK(property_is_listed(anim, "_compression"));

	REQUIRE(accepts(anim, "tracks/0/type", "position_3d"));
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(accepts(anim, "_compression", newer));
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Animation][Properties] Compressed tracks save their data index and keep their keys") {
	Ref<Animation> source;
	source.instantiate();
	source->set_length(2.0);
	const int moving = source->add_track(Animation::TYPE_POSITION_3D);
	source->track_set_path(moving, EntityPath("Body:position"));
	for (int i = 0; i <= 8; i++) {
		source->position_track_insert_key(moving, i * 0.25, Vector3(i, i * 0.5, -i));
	}
	const int turning = source->add_track(Animation::TYPE_ROTATION_3D);
	source->track_set_path(turning, EntityPath("Body:rotation"));
	for (int i = 0; i <= 8; i++) {
		source->rotation_track_insert_key(turning, i * 0.25, Quaternion(Vector3(0, 1, 0), i * 0.1));
	}
	const int plain = source->add_track(Animation::TYPE_VALUE);
	source->track_set_path(plain, EntityPath("Lamp:energy"));
	source->track_insert_key(plain, 0.0, 1.0);
	source->compress(8192, 30, 4.0);
	REQUIRE(source->track_is_compressed(moving));

	CHECK(property_is_listed(source, "_compression"));
	CHECK(property_is_listed(source, "tracks/0/compressed_track"));
	CHECK_FALSE(property_is_listed(source, "tracks/0/keys"));
	CHECK_FALSE(property_is_listed(source, "tracks/0/interp"));
	CHECK(property_is_listed(source, "tracks/2/keys"));

	Ref<Animation> loaded = save_and_load(source);
	REQUIRE(loaded->get_track_count() == 3);
	CHECK(loaded->track_is_compressed(moving));
	CHECK(loaded->track_is_compressed(turning));
	CHECK_FALSE(loaded->track_is_compressed(plain));
	CHECK(loaded->track_get_key_count(moving) == source->track_get_key_count(moving));

	for (double time = 0.0; time <= 2.0; time += 0.125) {
		CAPTURE(time);
		const Vector3 expected = source->position_track_interpolate(moving, time);
		const Vector3 actual = loaded->position_track_interpolate(moving, time);
		CHECK(actual.is_equal_approx(expected));
		CHECK(loaded->rotation_track_interpolate(turning, time).is_equal_approx(source->rotation_track_interpolate(turning, time)));
	}
}

TEST_CASE("[Animation][Properties] The data index of a track that cannot be compressed is not saved") {
	Ref<Animation> anim;
	anim.instantiate();
	const int moving = anim->add_track(Animation::TYPE_POSITION_3D);
	anim->track_set_path(moving, EntityPath("Body:position"));
	anim->position_track_insert_key(moving, 0.0, Vector3());
	anim->position_track_insert_key(moving, 1.0, Vector3(1, 1, 1));
	const int plain = anim->add_track(Animation::TYPE_VALUE);
	anim->track_set_path(plain, EntityPath("Lamp:energy"));
	anim->compress(8192, 30, 4.0);

	MUTE_ERROR_PRINTING;
	bool valid = true;
	anim->get("tracks/1/compressed_track", &valid);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(valid);
}

} // namespace TestAnimationProperties
