/**************************************************************************/
/*  test_animation_insert_rules.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_insert_rules)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_insert_rules.h"

namespace TestAnimationInsertRules {

using namespace AnimationInsertRules;

InsertCandidate make_candidate(Animation::TrackType in_type, Variant::Type in_value_type, bool in_creates, const String &in_query) {
	InsertCandidate candidate;
	candidate.type = in_type;
	candidate.value_type = in_value_type;
	candidate.creates_track = in_creates;
	candidate.query = in_query;
	return candidate;
}

TEST_CASE("[Editor] Numbers, vectors and colours can be curves") {
	CHECK(is_bezier_value_type(Variant::FLOAT));
	CHECK(is_bezier_value_type(Variant::VECTOR3));
	CHECK(is_bezier_value_type(Variant::COLOR));
	CHECK_FALSE(is_bezier_value_type(Variant::STRING));
	CHECK_FALSE(is_bezier_value_type(Variant::BOOL));
}

TEST_CASE("[Editor] The bezier value types keep the order of the property picker") {
	const Vector<Variant::Type> types = get_bezier_value_types();
	REQUIRE(types.size() == 7);
	CHECK(types[0] == Variant::INT);
	CHECK(types[6] == Variant::COLOR);
}

TEST_CASE("[Editor] Smooth value types are interpolated by default") {
	CHECK(is_continuous_value_type(Variant::FLOAT));
	CHECK(is_continuous_value_type(Variant::TRANSFORM3D));
	CHECK(is_continuous_value_type(Variant::PACKED_COLOR_ARRAY));
	CHECK_FALSE(is_continuous_value_type(Variant::INT));
	CHECK_FALSE(is_continuous_value_type(Variant::BOOL));
	CHECK_FALSE(is_continuous_value_type(Variant::STRING));
}

TEST_CASE("[Editor] A vector splits into one bezier track per component") {
	bool valid = false;
	Vector<String> parts = get_bezier_subindices(Variant::VECTOR3, valid);
	CHECK(valid);
	REQUIRE(parts.size() == 3);
	CHECK(parts[0] == ":x");
	CHECK(parts[2] == ":z");

	parts = get_bezier_subindices(Variant::COLOR, valid);
	REQUIRE(parts.size() == 4);
	CHECK(parts[3] == ":a");

	parts = get_bezier_subindices(Variant::PLANE, valid);
	CHECK(parts[3] == ":d");
}

TEST_CASE("[Editor] A number is its own bezier track") {
	bool valid = false;
	Vector<String> parts = get_bezier_subindices(Variant::FLOAT, valid);
	CHECK(valid);
	REQUIRE(parts.size() == 1);
	CHECK(parts[0].is_empty());

	// An unknown type is taken for a float.
	parts = get_bezier_subindices(Variant::NIL, valid);
	CHECK(valid);
	CHECK(parts.size() == 1);
}

TEST_CASE("[Editor] A type without a bezier form is not valid") {
	bool valid = true;
	const Vector<String> parts = get_bezier_subindices(Variant::STRING, valid);
	CHECK_FALSE(valid);
	CHECK(parts.is_empty());
}

TEST_CASE("[Editor] A bezier track takes the whole value or one component") {
	Variant component;
	const Vector3 position(1, 2, 3);

	CHECK(get_bezier_component("Node:position", "Node:position", position, component));
	CHECK(Vector3(component) == position);

	CHECK(get_bezier_component("Node:position:y", "Node:position", position, component));
	CHECK(real_t(component) == doctest::Approx(2));
}

TEST_CASE("[Editor] A bezier track of another property takes no component") {
	Variant component;
	CHECK_FALSE(get_bezier_component("Node:scale:y", "Node:position", Vector3(1, 2, 3), component));
	CHECK_FALSE(get_bezier_component("Node:position", "Node:position:y", 1.0, component));
	CHECK_FALSE(get_bezier_component("Node", "Node:position", 1.0, component));
}

TEST_CASE("[Editor] The summary counts the tracks the inserts would create") {
	Vector<InsertCandidate> candidates;
	candidates.push_back(make_candidate(Animation::TYPE_VALUE, Variant::FLOAT, true, "property 'a'"));
	candidates.push_back(make_candidate(Animation::TYPE_VALUE, Variant::VECTOR3, false, "property 'b'"));
	candidates.push_back(make_candidate(Animation::TYPE_VALUE, Variant::COLOR, true, "property 'c'"));

	const InsertSummary summary = summarize_inserts(candidates);
	CHECK(summary.new_track_count == 2);
	CHECK(summary.last_new_track_query == "property 'c'");
	CHECK(summary.all_bezier);
	CHECK(summary.any_resettable);
}

TEST_CASE("[Editor] One value that is no number rules out bezier tracks") {
	Vector<InsertCandidate> candidates;
	candidates.push_back(make_candidate(Animation::TYPE_VALUE, Variant::FLOAT, true, ""));
	candidates.push_back(make_candidate(Animation::TYPE_VALUE, Variant::STRING, true, ""));
	CHECK_FALSE(summarize_inserts(candidates).all_bezier);
}

TEST_CASE("[Editor] A key on a bezier track keeps the choice open") {
	Vector<InsertCandidate> candidates;
	candidates.push_back(make_candidate(Animation::TYPE_BEZIER, Variant::NIL, false, ""));
	candidates.push_back(make_candidate(Animation::TYPE_VALUE, Variant::FLOAT, false, ""));
	CHECK(summarize_inserts(candidates).all_bezier);
}

TEST_CASE("[Editor] Method and audio keys are never bezier and never reset") {
	Vector<InsertCandidate> candidates;
	candidates.push_back(make_candidate(Animation::TYPE_METHOD, Variant::NIL, true, ""));
	candidates.push_back(make_candidate(Animation::TYPE_AUDIO, Variant::NIL, true, ""));

	const InsertSummary summary = summarize_inserts(candidates);
	CHECK_FALSE(summary.all_bezier);
	CHECK_FALSE(summary.any_resettable);
}

TEST_CASE("[Editor] Shift skips the dialog and the setting turns that around") {
	CHECK_FALSE(needs_insert_confirmation(true, true, 2));
	CHECK(needs_insert_confirmation(false, true, 2));
	CHECK(needs_insert_confirmation(true, false, 2));
	CHECK_FALSE(needs_insert_confirmation(false, false, 2));
}

TEST_CASE("[Editor] Inserting into existing tracks never asks") {
	CHECK_FALSE(needs_insert_confirmation(false, true, 0));
	CHECK_FALSE(needs_insert_confirmation(true, false, 0));
}

TEST_CASE("[Editor] The dialog text names one track or counts several") {
	InsertSummary summary;
	summary.new_track_count = 1;
	summary.last_new_track_query = "node 'Hero'";
	CHECK(get_insert_dialog_text(summary, false) == "Create new track for node 'Hero' and insert key?");

	summary.new_track_count = 3;
	CHECK(get_insert_dialog_text(summary, false) == "Create 3 new tracks and insert keys?");
	CHECK(get_insert_dialog_text(summary, true).ends_with("Hold Shift when clicking the key icon to skip this dialog."));
}

TEST_CASE("[Editor] A method key takes defaults for the arguments it has none for") {
	MethodInfo info("jump", PropertyInfo(Variant::INT, "height"), PropertyInfo(Variant::STRING, "style"), PropertyInfo(Variant::BOOL, "loud"));
	info.default_arguments.push_back("slow");
	info.default_arguments.push_back(true);

	const Dictionary key = make_method_key(info);
	CHECK(String(key["method"]) == "jump");

	const Array args = key["args"];
	REQUIRE(args.size() == 3);
	CHECK(int(args[0]) == 0);
	CHECK(String(args[1]) == "slow");
	CHECK(bool(args[2]));
}

TEST_CASE("[Editor] Tracks that hold properties accept any node") {
	const TrackTarget target = get_track_target(Animation::TYPE_VALUE);
	CHECK(target.classes.is_empty());
	CHECK(target.wrong_node_warning.is_empty());

	Object *node = heap_new(Object);
	CHECK(is_track_target_node(target, *node));
	heap_delete(node);
}

TEST_CASE("[Editor] Audio tracks name the three player classes") {
	const TrackTarget target = get_track_target(Animation::TYPE_AUDIO);
	CHECK(target.classes.size() == 3);
	CHECK_FALSE(target.wrong_node_warning.is_empty());

	Object *node = heap_new(Object);
	CHECK_FALSE(is_track_target_node(target, *node));
	heap_delete(node);
}

TEST_CASE("[Editor] Method tracks have their own picker title") {
	CHECK(get_track_target(Animation::TYPE_METHOD).pick_title == "Pick a node to select method:");
	CHECK(get_track_target(Animation::TYPE_VALUE).pick_title == "Pick a node to animate:");
}

TEST_CASE("[Editor] The node picker prefers a name that starts with the filter") {
	Vector<String> names;
	names.push_back("Left Arm");
	names.push_back("Arm Mesh");
	names.push_back("Armature");

	CHECK(pick_search_result(names, "arm") == 1);
	CHECK(pick_search_result(names, "ARMA") == 2);
	// No name starts with the filter, so the first match wins.
	CHECK(pick_search_result(names, "mesh") == 0);
	CHECK(pick_search_result(Vector<String>(), "arm") == -1);
}

} //namespace TestAnimationInsertRules

#endif
