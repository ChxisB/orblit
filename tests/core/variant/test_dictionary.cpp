/**************************************************************************/
/*  test_dictionary.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_dictionary)

#include "core/object/ref_counted.h"
#include "core/variant/typed_dictionary.h"
#include "tests/core/variant/container_checks.h"

namespace TestDictionary {

using ContainerChecks::check_cycle_comparison;
using ContainerChecks::check_equality;

// {1: {1: 1}, {2: 2}: [2], [3]: 3}. Two of the keys are containers, and the sample keeps their
// handles so a test can edit a key after it went into the dictionary.
struct NestedSample {
	Dictionary key_dictionary = { { 2, 2 } };
	Array key_array = { 3 };
	Dictionary dictionary = { { 1, Dictionary({ { 1, 1 } }) }, { key_dictionary, Array({ 2 }) }, { key_array, 3 } };
};

static Dictionary make_self_containing() {
	Dictionary loop;
	loop[1] = loop;
	return loop;
}

TEST_CASE("[Dictionary] string and StringName keys address the same entry") {
	Dictionary map;
	map["Hello"] = 0;
	CHECK_EQ(int(map["Hello"]), 0);
	map["Hello"] = 3;
	CHECK_EQ(int(map["Hello"]), 3);
	map["World!"] = 4;
	CHECK_EQ(int(map["World!"]), 4);

	// A key keeps the type it was inserted with.
	map[StringName("HelloName")] = 6;
	CHECK_EQ(int(map[StringName("HelloName")]), 6);
	CHECK_EQ(map.find_key(6).get_type(), Variant::STRING_NAME);
	map[StringName("HelloName")] = 7;
	CHECK_EQ(int(map[StringName("HelloName")]), 7);

	// A StringName finds the String entry with the same text, and the other way round.
	map[StringName("Hello")] = 8;
	CHECK_EQ(int(map["Hello"]), 8);
	map["Hello"] = 9;
	CHECK_EQ(int(map[StringName("Hello")]), 9);
}

TEST_CASE("[Dictionary] any Variant type can be a key") {
	const Variant keys[] = { 12345, false, Vector2(10, 20), 0 };
	const int values[] = { -5, 128, 30, 400 };

	Dictionary map;
	for (int i = 0; i < 4; i++) {
		map[keys[i]] = values[i];
	}

	// The integer 0 and the bool false are different keys, so none overwrote another.
	CHECK_EQ(map.size(), 4);
	for (int i = 0; i < 4; i++) {
		CHECK_EQ(int(map[keys[i]]), values[i]);
	}
}

TEST_CASE("[Dictionary] reading a missing key of a read-only dictionary adds nothing") {
	Dictionary map = { { 1, 10 }, { 2, 20 } };
	const int length = map.size();
	map.make_read_only();

	CHECK_EQ(map["This key does not exist"].get_type(), Variant::NIL);
	CHECK_EQ(map.size(), length);
}

TEST_CASE("[Dictionary] brace lists build untyped and typed dictionaries") {
	Dictionary mixed{
		{ 7, "seven" },
		{ "bytes", PackedByteArray({ 1, 2, 3 }) },
		{ "inner", Dictionary({ { "depth", 2 } }) },
		{ Vector2(1, 2), "point" },
	};
	CHECK_EQ(mixed.size(), 4);
	CHECK_EQ(mixed[7], Variant("seven"));
	CHECK_EQ(PackedByteArray(mixed["bytes"])[2], 3);
	CHECK_EQ(Dictionary(mixed["inner"])["depth"], Variant(2));
	CHECK_EQ(mixed[Vector2(1, 2)], Variant("point"));

	TypedDictionary<double, double> doubled{
		{ 1.5, 10.0 },
		{ 2.5, 20.0 },
	};
	CHECK_EQ(doubled[1.5], Variant(10.0));
	CHECK_EQ(doubled[2.5], Variant(20.0));
}

TEST_CASE("[Dictionary] key and value lists follow insertion order") {
	Dictionary ordered;
	CHECK(ordered.get_key_list().is_empty());
	CHECK(ordered.keys().is_empty());
	CHECK(ordered.values().is_empty());

	ordered[4] = 3;
	ordered[3] = 1;

	const LocalVector<Variant> key_list = ordered.get_key_list();
	CHECK_EQ(key_list.size(), 2u);
	CHECK_EQ(int(key_list[0]), 4);
	CHECK_EQ(int(key_list[1]), 3);

	CHECK_EQ(int(ordered.get_key_at_index(0)), 4);
	CHECK_EQ(int(ordered.get_key_at_index(1)), 3);

	const Array expected_keys = { 4, 3 };
	const Array expected_values = { 3, 1 };
	CHECK_EQ(ordered.keys(), expected_keys);
	CHECK_EQ(ordered.values(), expected_values);
}

TEST_CASE("[Dictionary] getptr and get_valid find existing keys") {
	Dictionary map = { { 1, 3 } };

	const Variant *found = map.getptr(1);
	CHECK(found != nullptr);
	if (found != nullptr) {
		CHECK_EQ(int(*found), 3);
	}
	CHECK(map.getptr(2) == nullptr);
	CHECK_EQ(int(map.get_valid(1)), 3);
}

TEST_CASE("[Dictionary] set, get and get_or_add") {
	Dictionary map;

	CHECK(map.set(1, 3));
	CHECK_EQ(int(map.get(1, -1)), 3);
	CHECK(map.set(1, 5));
	CHECK_EQ(int(map.get(1, -1)), 5);
	CHECK_EQ(int(map.get(2, -1)), -1);

	// get_or_add returns what is there, and stores the default for a missing key.
	CHECK_EQ(int(map.get_or_add(1, 7)), 5);
	CHECK_EQ(int(map.get_or_add(2, 7)), 7);
	CHECK_EQ(int(map.get(2, -1)), 7);
}

TEST_CASE("[Dictionary] a read-only dictionary rejects set") {
	Dictionary map;
	CHECK_FALSE(map.is_read_only());
	CHECK(map.set(1, 1));

	map.make_read_only();
	CHECK(map.is_read_only());

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(map.set(1, 2));
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(int(map[1]), 1);
}

TEST_CASE("[Dictionary] size, is_empty and clear agree") {
	Dictionary map;
	CHECK(map.is_empty());
	CHECK_EQ(map.size(), 0);

	map[1] = 3;
	CHECK_FALSE(map.is_empty());
	CHECK_EQ(map.size(), 1);

	map.clear();
	CHECK(map.is_empty());
	CHECK_EQ(map.size(), 0);
}

TEST_CASE("[Dictionary] has and has_all test for keys") {
	Dictionary map;
	CHECK_FALSE(map.has(1));

	map[1] = 3;
	CHECK(map.has(1));

	Array wanted = { 1 };
	CHECK(map.has_all(wanted));
	wanted.push_back(2);
	CHECK_FALSE(map.has_all(wanted));
}

TEST_CASE("[Dictionary] merge and merged keep or replace shared keys") {
	const Dictionary base = { { "key1", 1 }, { "key2", 2 } };
	const Dictionary incoming = { { "key2", 200 }, { "key3", 300 } };
	const Dictionary keep_existing = { { "key1", 1 }, { "key2", 2 }, { "key3", 300 } };
	const Dictionary take_incoming = { { "key1", 1 }, { "key2", 200 }, { "key3", 300 } };

	for (const bool overwrite : { false, true }) {
		const Dictionary &expected = overwrite ? take_incoming : keep_existing;

		Dictionary changed_in_place = base.duplicate();
		changed_in_place.merge(incoming, overwrite);
		CHECK_EQ(changed_in_place, expected);

		CHECK_EQ(base.merged(incoming, overwrite), expected);
	}
}

TEST_CASE("[Dictionary] deep duplicate clones values and keys") {
	NestedSample sample;
	const Dictionary &source = sample.dictionary;
	Dictionary deep = source.duplicate(true);
	CHECK_MESSAGE(deep.id() != source.id(), "The outer dictionary is new.");
	CHECK_MESSAGE(Dictionary(deep[1]).id() != Dictionary(source[1]).id(), "The nested dictionary is cloned.");
	CHECK_MESSAGE(Array(deep[sample.key_dictionary]).id() != Array(source[sample.key_dictionary]).id(), "The nested array is cloned.");
	CHECK_EQ(deep, source);
	CHECK_EQ(deep, source.duplicate_deep());

	const auto check_reversible_edit = [&](auto in_edit, auto in_undo) {
		in_edit();
		CHECK_NE(deep, source);
		in_undo();
		CHECK_EQ(deep, source);
	};
	check_reversible_edit([&] { deep[0] = 0; }, [&] { deep.erase(0); });
	check_reversible_edit(
			[&] {
				Dictionary nested = deep[1];
				nested[0] = 0;
			},
			[&] { Dictionary(deep[1]).erase(0); });

	// The copy owns its keys, so editing a key of the source no longer matches.
	check_reversible_edit([&] { sample.key_dictionary[0] = 0; }, [&] { sample.key_dictionary.erase(0); });
	check_reversible_edit([&] { sample.key_array.push_back(0); }, [&] { sample.key_array.pop_back(); });
}

TEST_CASE("[Dictionary] shallow duplicate shares values") {
	NestedSample sample;
	const Dictionary &source = sample.dictionary;
	Dictionary shallow = source.duplicate(false);
	CHECK_MESSAGE(shallow.id() != source.id(), "The outer dictionary is new.");
	CHECK_MESSAGE(Dictionary(shallow[1]).id() == Dictionary(source[1]).id(), "The nested dictionary is shared.");
	CHECK_MESSAGE(Array(shallow[sample.key_dictionary]).id() == Array(source[sample.key_dictionary]).id(), "The nested array is shared.");
	CHECK_EQ(shallow, source);

	shallow[0] = 0;
	CHECK_NE(shallow, source);
}

TEST_CASE("[Dictionary] duplicating cycles stays bounded") {
	Dictionary loop = make_self_containing();
	CHECK_EQ(loop, loop.duplicate(false));

	// A deep copy of a cycle stops at the recursion limit with an error and must not crash.
	MUTE_ERROR_PRINTING;
	loop.duplicate(true);
	UNMUTE_ERROR_PRINTING;

	Dictionary first;
	Dictionary second;
	first[2] = second;
	second[1] = first;
	CHECK_EQ(first, first.duplicate(false));

	MUTE_ERROR_PRINTING;
	first.duplicate(true);
	UNMUTE_ERROR_PRINTING;

	// Cycles keep each other alive, so cut them before the dictionaries go out of scope.
	loop.clear();
	first.clear();
	second.clear();
}

TEST_CASE("[Dictionary] hash follows values and keys") {
	NestedSample sample;
	Dictionary &dictionary = sample.dictionary;
	const uint32_t original_hash = dictionary.hash();

	const auto check_reversible_edit = [&](auto in_edit, auto in_undo) {
		in_edit();
		CHECK_NE(dictionary.hash(), original_hash);
		in_undo();
		CHECK_EQ(dictionary.hash(), original_hash);
	};
	check_reversible_edit([&] { dictionary[0] = 0; }, [&] { dictionary.erase(0); });
	check_reversible_edit(
			[&] {
				Dictionary nested = dictionary[1];
				nested[0] = 0;
			},
			[&] { Dictionary(dictionary[1]).erase(0); });
	check_reversible_edit([&] { Array(dictionary[sample.key_dictionary]).push_back(0); }, [&] { Array(dictionary[sample.key_dictionary]).pop_back(); });
	check_reversible_edit([&] { sample.key_dictionary[0] = 0; }, [&] { sample.key_dictionary.erase(0); });
	check_reversible_edit([&] { sample.key_array.push_back(0); }, [&] { sample.key_array.pop_back(); });

	CHECK_EQ(dictionary.duplicate(true).hash(), original_hash);
}

TEST_CASE("[Dictionary] hashing a cycle reaches the recursion limit") {
	Dictionary loop = make_self_containing();

	MUTE_ERROR_PRINTING;
	loop.hash();
	UNMUTE_ERROR_PRINTING;

	loop.clear();
}

TEST_CASE("[Dictionary] two empty dictionaries are equal") {
	const Dictionary first;
	const Dictionary second;
	CHECK_EQ(first, second);
	CHECK_FALSE(first != second);
}

TEST_CASE("[Dictionary] flat dictionaries compare by value") {
	check_equality<Dictionary>({ { 1, 1 } }, { { 1, 1 } }, { { 2, 1 } });
}

TEST_CASE("[Dictionary] nested dictionaries compare by value") {
	// {1: {2: {3: 4}}} against {1: {2: {3: 0}}}.
	const Dictionary source = { { 1, Dictionary({ { 2, Dictionary({ { 3, 4 } }) } }) } };
	const Dictionary different = { { 1, Dictionary({ { 2, Dictionary({ { 3, 0 } }) } }) } };
	check_equality(source, source.duplicate(true), different);
}

TEST_CASE("[Dictionary] nested arrays compare by value") {
	// {1: [2, 3]} against {1: [2, 0]}.
	const Dictionary source = { { 1, { 2, 3 } } };
	const Dictionary different = { { 1, { 2, 0 } } };
	check_equality(source, source.duplicate(true), different);
}

TEST_CASE("[Dictionary] comparing cycles reaches the recursion limit") {
	Dictionary left = make_self_containing();
	Dictionary right = make_self_containing();
	check_cycle_comparison(left, right, true);

	left[2] = 2;
	right[2] = 2;
	check_cycle_comparison(left, right, true);

	left[3] = 3;
	right[3] = 0;
	check_cycle_comparison(left, right, false);

	left.clear();
	right.clear();
}

TEST_CASE("[Dictionary] a dictionary in a two step cycle equals itself") {
	Dictionary first;
	Dictionary second;
	first[1] = second;
	second[1] = first;

	CHECK_EQ(first, first);
	CHECK_FALSE(first != first);

	first.clear();
	second.clear();
}

TEST_CASE("[Dictionary] find_key returns the first key holding a value") {
	Dictionary names;
	names[2] = "two";
	names[6] = "six";
	names[10] = "ten";
	names["2"] = "two";

	const Array expected_keys = { 2, 6, 10, "2" };
	CHECK_EQ(names.keys(), expected_keys);
	CHECK_EQ(names.find_key("two"), Variant(2));
	CHECK_EQ(names.find_key("does not exist"), Variant());
}

TEST_CASE("[Dictionary] sort orders the keys") {
	Dictionary numbers;
	numbers[30] = 3;
	numbers[20] = 2;
	numbers[40] = 4;
	numbers[10] = 1;

	const Array unsorted_keys = { 30, 20, 40, 10 };
	CHECK_EQ(numbers.keys(), unsorted_keys);
	numbers.sort();
	const Array sorted_keys = { 10, 20, 30, 40 };
	CHECK_EQ(numbers.keys(), sorted_keys);

	Dictionary letters;
	letters["b"] = 2;
	letters["c"] = 3;
	letters["a"] = 1;
	letters.sort();
	const Array sorted_letters = { "a", "b", "c" };
	CHECK_EQ(letters.keys(), sorted_letters);
}

TEST_CASE("[Dictionary] assign converts between untyped and typed dictionaries") {
	Dictionary loose;
	loose["key1"] = "value";
	CHECK_EQ(loose.size(), 1);

	Dictionary strict;
	strict.set_typed(Variant::STRING, StringName(), Variant(), Variant::STRING, StringName(), Variant());
	strict.assign(loose);
	CHECK_EQ(strict.size(), 1);
	strict["key2"] = "value";

	loose.assign(strict);
	CHECK_EQ(loose.size(), 2);
	loose["key3"] = 5;
	CHECK_EQ(loose.size(), 3);

	// An int value does not fit the String value type, so the assignment fails and strict keeps its two entries.
	MUTE_ERROR_PRINTING;
	strict.assign(loose);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(strict.size(), 2);
}

TEST_CASE("[Dictionary] typed dictionaries share data only with the same types") {
	TypedDictionary<int, int> ints;
	ints[0] = 1;
	TypedDictionary<double, double> doubles;
	doubles[0] = 1.0;

	Dictionary ints_untyped = ints;
	TypedDictionary<int, int> ints_again = ints_untyped;
	Dictionary doubles_untyped = doubles;
	TypedDictionary<int, int> doubles_as_ints = doubles_untyped;

	ints_untyped[0] = 2;
	ints_again[0] = 3;
	CHECK_EQ(ints[0], Variant(3));
	CHECK_EQ(ints_untyped[0], Variant(3));
	CHECK_EQ(ints_again[0], Variant(3));

	doubles_untyped[0] = 2.0;
	doubles_as_ints[0] = 3.0;
	CHECK_EQ(doubles[0], Variant(2.0));
	CHECK_EQ(doubles_untyped[0], Variant(2.0));
	CHECK_EQ(doubles_as_ints[0], Variant(3.0));
}

TEST_CASE("[Dictionary] set_typed records key and value types") {
	Dictionary untyped;
	CHECK_FALSE(untyped.is_typed());
	CHECK_FALSE(untyped.is_typed_key());
	CHECK_FALSE(untyped.is_typed_value());

	Dictionary entities;
	entities.set_typed(Variant::STRING, StringName(), Variant(), Variant::OBJECT, "Entity", Variant());
	CHECK(entities.is_typed());
	CHECK(entities.is_typed_key());
	CHECK(entities.is_typed_value());
	CHECK_EQ(entities.get_typed_key_builtin(), Variant::STRING);
	CHECK_EQ(entities.get_typed_value_builtin(), Variant::OBJECT);
	CHECK_EQ(entities.get_typed_value_class_name(), "Entity");

	CHECK_FALSE(entities.is_same_typed(untyped));
	CHECK_FALSE(entities.is_same_typed_key(untyped));
	CHECK_FALSE(entities.is_same_typed_value(untyped));

	Dictionary strings;
	strings.set_typed(Variant::STRING, StringName(), Variant(), Variant::STRING, StringName(), Variant());
	CHECK_FALSE(entities.is_same_typed(strings));
	CHECK(entities.is_same_typed_key(strings));
	CHECK_FALSE(entities.is_same_typed_value(strings));
}

TEST_CASE("[Dictionary] range-for visits every entry") {
	const Dictionary pairs = { { 1, 2 }, { 3, 4 }, { 5, 6 } };

	int visited = 0;
	for (const KeyValue<Variant, Variant> &entry : pairs) {
		CHECK_EQ(int(entry.value), int(entry.key) + 1);
		visited++;
	}
	CHECK_EQ(visited, pairs.size());
}

TEST_CASE("[Dictionary] typed dictionaries take Object pointers as values") {
	Object *first = heap_new(Object);
	Object *second = heap_new(Object);
	TypedDictionary<double, Object *> by_position = {
		{ 1.0, first },
		{ 2.0, second },
	};
	CHECK_EQ(by_position[1.0], Variant(first));
	CHECK_EQ(by_position[2.0], Variant(second));

	heap_delete(first);
	heap_delete(second);
}

TEST_CASE("[Dictionary] typed dictionaries take RefCounted references as values") {
	Ref<RefCounted> first = heap_new(RefCounted);
	Ref<RefCounted> second = heap_new(RefCounted);
	TypedDictionary<double, Ref<RefCounted>> by_position = {
		{ 1.0, first },
		{ 2.0, second },
	};
	CHECK_EQ(by_position[1.0], Variant(first));
	CHECK_EQ(by_position[2.0], Variant(second));
}

} // namespace TestDictionary
