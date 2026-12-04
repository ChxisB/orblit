/**************************************************************************/
/*  test_array.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_array)

#include "core/object/callable_mp.h"
#include "core/variant/array.h"
#include "core/variant/typed_array.h"
#include "tests/core/variant/container_checks.h"
#include "tests/test_tools.h"

namespace TestArray {

using ContainerChecks::check_cycle_comparison;
using ContainerChecks::check_equality;

// A std::initializer_list<int> does not convert to the variant list that Array takes.
static Array array_of(std::initializer_list<int> in_values) {
	Array result;
	for (const int value : in_values) {
		result.push_back(value);
	}
	return result;
}

static void check_ints(const Array &in_actual, std::initializer_list<int> in_expected) {
	CHECK_EQ(in_actual, array_of(in_expected));
}

// [1, [2, 2], {3: 3}]: a plain value, a nested array and a nested dictionary.
static Array make_nested_sample() {
	return { 1, { 2, 2 }, Dictionary({ { 3, 3 } }) };
}

static Array make_self_containing() {
	Array loop;
	loop.push_back(loop);
	return loop;
}

static bool is_even_number(int in_value) {
	return in_value % 2 == 0;
}

static bool is_odd_number(int in_value) {
	return in_value % 2 == 1;
}

static bool is_even_variant(const Variant &in_value) {
	return int(in_value) % 2 == 0;
}

static bool comes_later(int in_left, int in_right) {
	return in_right < in_left;
}

static int add_pair(int in_left, int in_right) {
	return in_left + in_right;
}

static void check_strictly_ordered(const Array &in_small, const Array &in_large) {
	CHECK(in_small != in_large);
	CHECK(in_small < in_large);
	CHECK(in_small <= in_large);
	CHECK(in_large > in_small);
	CHECK(in_large >= in_small);
}

TEST_CASE("[Array] brace lists build and replace the contents") {
	Array mixed = { 0, 1, "test", true, { 0.0, 1.0 } };
	const Variant expected_elements[] = { Variant(0), Variant(1), Variant("test"), Variant(true), Variant({ 0.0, 1.0 }) };
	CHECK_EQ(mixed.size(), 5);
	for (int i = 0; i < 5; i++) {
		CHECK_EQ(mixed[i], expected_elements[i]);
	}

	mixed = { "reassign" };
	CHECK_EQ(mixed.size(), 1);
	CHECK_EQ(mixed[0], Variant("reassign"));

	const TypedArray<int> typed = { 0, 1, 2 };
	CHECK_EQ(typed.size(), 3);
	check_ints(typed, { 0, 1, 2 });
}

TEST_CASE("[Array] size, is_empty and clear agree") {
	Array items;
	CHECK(items.is_empty());
	CHECK_EQ(items.size(), 0);

	items.push_back(1);
	CHECK_FALSE(items.is_empty());
	CHECK_EQ(items.size(), 1);

	items.clear();
	CHECK(items.is_empty());
	CHECK_EQ(items.size(), 0);
}

TEST_CASE("[Array] fill overwrites every slot and ignores an empty array") {
	Array sized;
	sized.resize(5);
	sized.fill(7);
	check_ints(sized, { 7, 7, 7, 7, 7 });

	Array nothing;
	nothing.fill(7);
	CHECK(nothing.is_empty());
}

TEST_CASE("[Array] reverse handles odd, even and empty sizes") {
	Array odd = array_of({ 1, 2, 3 });
	odd.reverse();
	check_ints(odd, { 3, 2, 1 });

	Array even = { "a", "b", "c", "d" };
	even.reverse();
	const Array reversed_letters = { "d", "c", "b", "a" };
	CHECK_EQ(even, reversed_letters);

	Array nothing;
	nothing.reverse();
	CHECK(nothing.is_empty());
}

TEST_CASE("[Array] comparison operators order by content") {
	check_strictly_ordered(Array(), array_of({ 1 }));
	check_strictly_ordered(array_of({ 1 }), array_of({ 2 }));

	const Array source = array_of({ 2 });
	const Array copy = source;
	CHECK(copy == source);
}

TEST_CASE("[Array] append and append_array add to the back") {
	Array list;
	for (const int value : { 1, 2, 3 }) {
		list.append(value);
	}
	list.append("test");
	const Array expected_list = { 1, 2, 3, "test" };
	CHECK_EQ(list, expected_list);

	Array base = array_of({ 1 });
	base.append_array(Array());
	check_ints(base, { 1 });
	base.append_array(array_of({ 2 }));
	check_ints(base, { 1, 2 });
}

TEST_CASE("[Array] resize pads with null and truncates") {
	Array list;
	list.resize(2);
	CHECK_EQ(list.size(), 2);
	CHECK(list[0].is_null());
	CHECK(list[1].is_null());

	list.resize(0);
	CHECK(list.is_empty());
}

TEST_CASE("[Array] insert takes a position, including a negative one") {
	Array list;
	list.insert(0, 8);
	check_ints(list, { 8 });
	list.insert(1, 16);
	check_ints(list, { 8, 16 });
	list.insert(-1, 3);
	check_ints(list, { 8, 3, 16 });
	list.insert(0, 2);
	check_ints(list, { 2, 8, 3, 16 });
}

TEST_CASE("[Array] erase removes the first matching value only") {
	Array list = array_of({ 2, 1, 2 });
	list.erase(2);
	check_ints(list, { 1, 2 });
}

TEST_CASE("[Array] front and back follow pushes") {
	Array list = array_of({ 1 });
	CHECK_EQ(int(list.front()), 1);
	CHECK_EQ(int(list.back()), 1);

	list.push_back(3);
	CHECK_EQ(int(list.front()), 1);
	CHECK_EQ(int(list.back()), 3);
}

TEST_CASE("[Array] has and count look at equal values") {
	const Array pair = array_of({ 1, 1 });
	CHECK(pair.has(1));
	CHECK_FALSE(pair.has(2));
	CHECK_EQ(pair.count(1), 2);
	CHECK_EQ(pair.count(2), 0);
}

TEST_CASE("[Array] remove_at takes positions from either end") {
	Array from_front = array_of({ 1, 2 });
	from_front.remove_at(0);
	check_ints(from_front, { 2 });
	from_front.remove_at(0);
	CHECK(from_front.is_empty());

	Array from_back = array_of({ 3, 4 });
	from_back.remove_at(-1);
	check_ints(from_back, { 3 });
	from_back.remove_at(-1);
	CHECK(from_back.is_empty());
}

TEST_CASE("[Array] remove_at on an empty array reports an error and changes nothing") {
	ErrorDetector detector;
	Array list;

	MUTE_ERROR_PRINTING;
	list.remove_at(0);
	UNMUTE_ERROR_PRINTING;

	CHECK(detector.has_error);
	CHECK(list.is_empty());
}

TEST_CASE("[Array] get and set address single elements") {
	Array list = array_of({ 1, 2, 3 });
	for (int i = 0; i < 3; i++) {
		CHECK_EQ(int(list.get(i)), i + 1);
	}

	list.set(1, 5);
	check_ints(list, { 1, 5, 3 });
}

TEST_CASE("[Array] sort orders ascending and bsearch finds the insertion point") {
	struct Search {
		int needle;
		int position;
	};
	const Search searches[] = { { 1, 0 }, { 3, 2 }, { -100, 0 }, { 100, 4 } };

	Array list = array_of({ 3, 4, 2, 1 });
	list.sort();
	check_ints(list, { 1, 2, 3, 4 });
	for (const Search &search : searches) {
		CAPTURE(search.needle);
		CHECK_EQ(list.bsearch(search.needle), search.position);
	}
}

TEST_CASE("[Array] sort_custom and bsearch_custom use the given order") {
	struct Search {
		int needle;
		int position;
	};
	const Search searches[] = { { 1, 3 }, { 4, 0 }, { 100, 0 }, { -100, 4 } };
	const Callable descending = static_callable(comes_later);

	Array list = array_of({ 3, 4, 2, 1 });
	list.sort_custom(descending);
	check_ints(list, { 4, 3, 2, 1 });
	for (const Search &search : searches) {
		CAPTURE(search.needle);
		CHECK_EQ(list.bsearch_custom(search.needle, descending), search.position);
	}
}

TEST_CASE("[Array] filter, any and all take a predicate") {
	const Callable odd = static_callable(is_odd_number);
	const Callable even = static_callable(is_even_number);
	const Array numbers = array_of({ 1, 2, 3, 4, 5, 6, 7 });
	CHECK(numbers.any(odd));
	CHECK(numbers.any(even));
	CHECK_FALSE(numbers.all(odd));
	CHECK_FALSE(numbers.all(even));

	const Array odds = numbers.filter(odd);
	check_ints(odds, { 1, 3, 5, 7 });
	check_ints(numbers.filter(even), { 2, 4, 6 });

	CHECK(odds.all(odd));
	CHECK(odds.any(odd));
	CHECK_FALSE(odds.all(even));
	CHECK_FALSE(odds.any(even));
}

TEST_CASE("[Array] map transforms and reduce folds") {
	const Array numbers = array_of({ 1, 2, 3, 4, 5 });
	check_ints(numbers.map(static_callable(add_pair).bind(5)), { 6, 7, 8, 9, 10 });
	CHECK_EQ(int(numbers.reduce(static_callable(add_pair), 0)), 15);
}

TEST_CASE("[Array] push_front, pop_front and pop_back work on both ends") {
	Array list;
	list.push_front(1);
	list.push_front(2);
	check_ints(list, { 2, 1 });

	list.pop_front();
	check_ints(list, { 1 });

	list.push_front(2);
	list.push_front(3);
	list.pop_back();
	check_ints(list, { 3, 2 });
}

TEST_CASE("[Array] pop_at returns the value it removes") {
	Array list = array_of({ 2, 4, 6, 8, 10 });

	CHECK_EQ(int(list.pop_at(2)), 6);
	check_ints(list, { 2, 4, 8, 10 });
	CHECK_EQ(int(list.pop_at(2)), 8);
	check_ints(list, { 2, 4, 10 });
	CHECK_EQ(int(list.pop_at(-1)), 10);
	check_ints(list, { 2, 4 });
	CHECK_EQ(int(list.pop_at(0)), 2);
	check_ints(list, { 4 });
	CHECK_EQ(int(list.pop_at(0)), 4);
	CHECK(list.is_empty());
}

TEST_CASE("[Array] pop_at reports an out of range position but not an empty array") {
	ErrorDetector detector;
	Array list = array_of({ 2, 4 });

	detector.clear();
	MUTE_ERROR_PRINTING;
	const Variant missing = list.pop_at(-15);
	UNMUTE_ERROR_PRINTING;
	CHECK(missing.is_null());
	CHECK(detector.has_error);
	check_ints(list, { 2, 4 });

	list.clear();
	detector.clear();
	CHECK(list.pop_at(24).is_null());
	CHECK_FALSE(detector.has_error);
}

TEST_CASE("[Array] min and max scan the whole array") {
	Array list;
	list.push_back(3);
	list.push_front(4);
	list.push_back(5);
	list.push_back(2);
	CHECK_EQ(int(list.max()), 5);
	CHECK_EQ(int(list.min()), 2);
}

TEST_CASE("[Array] slice clamps positive and negative bounds") {
	const Array source = array_of({ 0, 1, 2, 3, 4, 5 });
	check_ints(source.slice(0, 0), {});
	check_ints(source.slice(1, 3), { 1, 2 });
	check_ints(source.slice(1, -1), { 1, 2, 3, 4 });
	check_ints(source.slice(3), { 3, 4, 5 });
	check_ints(source.slice(2, -2), { 2, 3 });
	check_ints(source.slice(-2), { 4, 5 });
	check_ints(source.slice(2, 42), { 2, 3, 4, 5 });
	check_ints(source.slice(6), {});
	check_ints(Array().slice(1), {});
}

TEST_CASE("[Array] slice with a negative step walks backwards") {
	const Array source = array_of({ 0, 1, 2, 3, 4, 5 });
	check_ints(source.slice(4, 0, -2), { 4, 2 });
	check_ints(source.slice(5, 0, -2), { 5, 3, 1 });
	check_ints(source.slice(10, 0, -2), { 5, 3, 1 });
	check_ints(source.slice(2, -10, -1), { 2, 1, 0 });
}

TEST_CASE("[Array] slice with a range that runs the wrong way is empty") {
	const Array source = array_of({ 0, 1, 2, 3, 4, 5 });

	MUTE_ERROR_PRINTING;
	check_ints(source.slice(4, 1), {});
	check_ints(source.slice(3, -4), {});
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Array] deep duplicate clones nested containers") {
	const Array source = make_nested_sample();
	Array deep = source.duplicate(true);
	CHECK_MESSAGE(deep.id() != source.id(), "The outer array is new.");
	CHECK_MESSAGE(Array(deep[1]).id() != Array(source[1]).id(), "The nested array is cloned.");
	CHECK_MESSAGE(Dictionary(deep[2]).id() != Dictionary(source[2]).id(), "The nested dictionary is cloned.");
	CHECK_EQ(deep, source);

	// Edits to the copy, at either level, leave the source untouched.
	deep.push_back(1);
	CHECK_NE(deep, source);
	deep.pop_back();
	Array(deep[1]).push_back(1);
	CHECK_NE(deep, source);
	Array(deep[1]).pop_back();
	CHECK_EQ(deep, source);
}

TEST_CASE("[Array] shallow duplicate shares nested containers") {
	const Array source = make_nested_sample();
	Array shallow = source.duplicate(false);
	CHECK_MESSAGE(shallow.id() != source.id(), "The outer array is new.");
	CHECK_MESSAGE(Array(shallow[1]).id() == Array(source[1]).id(), "The nested array is shared.");
	CHECK_MESSAGE(Dictionary(shallow[2]).id() == Dictionary(source[2]).id(), "The nested dictionary is shared.");
	CHECK_EQ(shallow, source);

	shallow.push_back(1);
	CHECK_NE(shallow, source);
}

TEST_CASE("[Array] duplicating cycles stays bounded") {
	Array loop = make_self_containing();
	CHECK_EQ(loop, loop.duplicate(false));

	// A deep copy of a cycle stops at the recursion limit with an error and must not crash.
	MUTE_ERROR_PRINTING;
	loop.duplicate(true);
	UNMUTE_ERROR_PRINTING;

	Array first;
	Array second;
	second.push_back(first);
	first.push_back(second);
	CHECK_EQ(first, first.duplicate(false));

	MUTE_ERROR_PRINTING;
	first.duplicate(true);
	UNMUTE_ERROR_PRINTING;

	// Cycles keep each other alive, so cut them before the arrays go out of scope.
	loop.clear();
	first.clear();
	second.clear();
}

TEST_CASE("[Array] hash follows nested content") {
	Array sample = make_nested_sample();
	const uint32_t original_hash = sample.hash();

	const auto check_reversible_edit = [&](auto in_edit, auto in_undo) {
		in_edit();
		CHECK_NE(sample.hash(), original_hash);
		in_undo();
		CHECK_EQ(sample.hash(), original_hash);
	};
	check_reversible_edit([&] { sample.push_back(1); }, [&] { sample.pop_back(); });
	check_reversible_edit([&] { Array(sample[1]).push_back(1); }, [&] { Array(sample[1]).pop_back(); });
	check_reversible_edit(
			[&] {
				Dictionary nested = sample[2];
				nested[1] = 1;
			},
			[&] { Dictionary(sample[2]).erase(1); });

	CHECK_EQ(sample.duplicate(true).hash(), sample.hash());
}

TEST_CASE("[Array] hashing cycles reaches the recursion limit") {
	Array left = make_self_containing();
	Array right = make_self_containing();

	MUTE_ERROR_PRINTING;
	CHECK_EQ(left.hash(), right.hash());
	UNMUTE_ERROR_PRINTING;

	left.clear();
	right.clear();
}

TEST_CASE("[Array] two empty arrays are equal") {
	const Array first;
	const Array second;
	CHECK_EQ(first, second);
	CHECK_FALSE(first != second);
}

TEST_CASE("[Array] flat arrays compare by value") {
	check_equality(array_of({ 1 }), array_of({ 1 }), array_of({ 2 }));
}

TEST_CASE("[Array] nested arrays compare by value") {
	// [[[1], 2], 3] against [[[1, 0], 2], 3].
	const Array source = { { { 1 }, 2 }, 3 };
	const Array different = { { { 1, 0 }, 2 }, 3 };
	check_equality(source, source.duplicate(true), different);
}

TEST_CASE("[Array] nested dictionaries compare by value") {
	// [{1: 2}, 3] against [{1: 0}, 3].
	const Array source = { Dictionary({ { 1, 2 } }), 3 };
	const Array different = { Dictionary({ { 1, 0 } }), 3 };
	check_equality(source, source.duplicate(true), different);
}

TEST_CASE("[Array] comparing cycles reaches the recursion limit") {
	Array left = make_self_containing();
	Array right = make_self_containing();
	check_cycle_comparison(left, right, true);

	left.push_back(1);
	right.push_back(1);
	check_cycle_comparison(left, right, true);

	left.push_back(1);
	right.push_back(2);
	check_cycle_comparison(left, right, false);

	left.clear();
	right.clear();
}

TEST_CASE("[Array] an array in a two step cycle equals itself") {
	Array first;
	Array second;
	second.push_back(first);
	first.push_back(second);

	CHECK_EQ(first, first);
	CHECK_FALSE(first != first);

	first.clear();
	second.clear();
}

TEST_CASE("[Array] range-for visits elements in order") {
	Array values = array_of({ 4, 5, 6 });

	int position = 0;
	for (Variant &element : values) {
		CHECK_EQ(int(element), 4 + position);
		position++;
	}
	CHECK_EQ(position, values.size());

	position = 0;
	for (const Variant &element : (const Array &)values) {
		CHECK_EQ(int(element), 4 + position);
		position++;
	}
	CHECK_EQ(position, values.size());
}

TEST_CASE("[Array] writing through the iterator respects read-only arrays") {
	const Array replacement = array_of({ 2, 3, 4 });
	Array writable = array_of({ 1, 2, 3 });
	Array locked = array_of({ 1, 2, 3 });
	locked.make_read_only();

	int position = 0;
	for (Variant &element : writable) {
		element = replacement[position++];
	}
	CHECK_EQ(writable, replacement);

	position = 0;
	for (Variant &element : locked) {
		element = replacement[position++];
	}
	check_ints(locked, { 1, 2, 3 });
}

TEST_CASE("[Array] typed arrays share data only with the same element type") {
	TypedArray<int> ints = { 1 };
	TypedArray<double> doubles = { 1.0 };

	Array ints_untyped = ints;
	TypedArray<int> ints_again = ints_untyped;
	Array doubles_untyped = doubles;
	TypedArray<int> doubles_as_ints = doubles_untyped;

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

TEST_CASE("[Array] find and rfind search forwards and backwards") {
	const Array letters = { "a", "b", "c", "a", "b", "c" };

	CHECK_EQ(letters.find("a"), 0);
	CHECK_EQ(letters.find("c"), 2);
	CHECK_EQ(letters.find("a", 1), 3);

	CHECK_EQ(letters.rfind("b"), 4);
	CHECK_EQ(letters.rfind("c", -2), 2);
}

TEST_CASE("[Array] find_custom and rfind_custom locate by predicate") {
	const Array numbers = array_of({ 1, 3, 4, 5, 8, 9 });
	const Callable is_even = static_callable(is_even_variant);

	CHECK_EQ(numbers.find_custom(is_even), 2);
	CHECK_EQ(numbers.rfind_custom(is_even), 4);
}

TEST_CASE("[Array] set_typed restricts the element type") {
	Array floats;
	CHECK_FALSE(floats.is_typed());

	floats.set_typed(Variant::FLOAT, StringName(), Variant());
	CHECK(floats.is_typed());
	CHECK_EQ(floats.get_typed_builtin(), Variant::FLOAT);

	floats.push_back(1);
	CHECK_EQ(floats.size(), 1);

	MUTE_ERROR_PRINTING;
	floats.push_back("test wrong type");
	CHECK_EQ(floats.size(), 1);
	UNMUTE_ERROR_PRINTING;

	Array integers;
	integers.set_typed(Variant::INT, StringName(), Variant());
	CHECK_FALSE(floats.is_same_typed(integers));

	Array entities;
	entities.set_typed(Variant::OBJECT, "Entity", Variant());
	CHECK_EQ(entities.get_typed_class_name(), "Entity");
}

} // namespace TestArray
