/**************************************************************************/
/*  test_rb_map.cpp                                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_rb_map)

#include "core/containers/rb_map.h"
#include "core/string/ustring.h"

namespace TestRBMap {

// Keys 0 to in_count - 1 in a scrambled order. in_count must not share a factor with 7919.
static void fill_scrambled(RBMap<int, int> &out_map, int in_count) {
	for (int i = 0; i < in_count; i++) {
		int key = (i * 7919) % in_count;
		out_map.insert(key, key * 2);
	}
}

static void check_sorted(const RBMap<int, int> &in_map) {
	int previous = -1;
	int count = 0;
	for (const RBMap<int, int>::Element *E = in_map.front(); E; E = E->next()) {
		CHECK(E->key() > previous);
		CHECK(E->value() == E->key() * 2);
		previous = E->key();
		count++;
	}
	CHECK(count == in_map.size());
}

TEST_CASE("[RBMap] Insert and find") {
	RBMap<int, int> map;
	CHECK(map.is_empty());
	CHECK(map.find(1) == nullptr);

	RBMap<int, int>::Element *e = map.insert(1, 10);
	CHECK(e->key() == 1);
	CHECK(e->value() == 10);
	CHECK(map.size() == 1);
	CHECK(map.has(1));
	CHECK_FALSE(map.has(2));
	CHECK(map.find(1) == e);
}

TEST_CASE("[RBMap] Insert an existing key replaces the value") {
	RBMap<int, int> map;
	RBMap<int, int>::Element *first = map.insert(1, 10);
	RBMap<int, int>::Element *second = map.insert(1, 20);

	CHECK(first == second);
	CHECK(map.size() == 1);
	CHECK(map[1] == 20);
}

TEST_CASE("[RBMap] Index operator inserts a default value") {
	RBMap<int, int> map;
	map[5] += 3;
	CHECK(map[5] == 3);
	CHECK(map.size() == 1);
}

TEST_CASE("[RBMap] String keys") {
	RBMap<String, int> map;
	map.insert("b", 2);
	map.insert("a", 1);
	map.insert("c", 3);

	CHECK(map.front()->key() == "a");
	CHECK(map.back()->key() == "c");
	CHECK(map["b"] == 2);
}

TEST_CASE("[RBMap] Iterate in key order") {
	RBMap<int, int> map;
	fill_scrambled(map, 1009);

	CHECK(map.size() == 1009);
	check_sorted(map);

	int expected = 0;
	for (const KeyValue<int, int> &kv : map) {
		CHECK(kv.key == expected);
		expected++;
	}
	CHECK(expected == 1009);
}

TEST_CASE("[RBMap] Front, back, next and prev") {
	RBMap<int, int> map{ { 2, 20 }, { 1, 10 }, { 3, 30 } };

	CHECK(map.front()->key() == 1);
	CHECK(map.back()->key() == 3);
	CHECK(map.front()->next()->key() == 2);
	CHECK(map.back()->prev()->key() == 2);
	CHECK(map.front()->prev() == nullptr);
	CHECK(map.back()->next() == nullptr);
}

TEST_CASE("[RBMap] Lower bound and find closest") {
	RBMap<int, int> map{ { 10, 1 }, { 20, 2 }, { 30, 3 } };

	CHECK(map.lower_bound(10)->key() == 10);
	CHECK(map.lower_bound(11)->key() == 20);
	CHECK(map.lower_bound(31) == nullptr);

	CHECK(map.find_closest(20)->key() == 20);
	CHECK(map.find_closest(21)->key() == 20);
	CHECK(map.find_closest(5) == nullptr);
	CHECK(map.find_closest(99)->key() == 30);
}

TEST_CASE("[RBMap] Erase by key and by element") {
	RBMap<int, int> map;
	fill_scrambled(map, 1009);

	for (int i = 0; i < 1009; i += 2) {
		CHECK(map.erase(i));
	}
	CHECK_FALSE(map.erase(0));
	CHECK(map.size() == 504);
	check_sorted(map);

	while (map.front()) {
		map.erase(map.front());
	}
	CHECK(map.is_empty());
	CHECK(map.front() == nullptr);
	CHECK(map.back() == nullptr);

	map.insert(7, 14);
	CHECK(map.size() == 1);
}

TEST_CASE("[RBMap] Erase from an empty map") {
	RBMap<int, int> map;
	CHECK_FALSE(map.erase(1));
	map.erase(static_cast<RBMap<int, int>::Element *>(nullptr));
	CHECK(map.is_empty());
}

TEST_CASE("[RBMap] The tree stays balanced") {
	RBMap<int, int> map;
	for (int i = 0; i < 4096; i++) {
		map.insert(i, i);
	}
	// A red-black tree is at most twice as deep as a perfect one: 2 * log2(4097).
	CHECK(map.calculate_depth() <= 24);
}

TEST_CASE("[RBMap] Clear") {
	RBMap<int, int> map;
	fill_scrambled(map, 101);
	map.clear();

	CHECK(map.is_empty());
	CHECK(map.front() == nullptr);
	map.insert(1, 2);
	CHECK(map.size() == 1);
}

TEST_CASE("[RBMap] Copy and move") {
	RBMap<int, int> source;
	fill_scrambled(source, 101);

	RBMap<int, int> copy(source);
	CHECK(copy.size() == 101);
	check_sorted(copy);
	copy.erase(0);
	CHECK(source.has(0));

	RBMap<int, int> assigned;
	assigned.insert(500, 1000);
	assigned = source;
	CHECK(assigned.size() == 101);
	CHECK_FALSE(assigned.has(500));

	RBMap<int, int> moved(std::move(source));
	CHECK(moved.size() == 101);
	CHECK(source.is_empty());
	check_sorted(moved);

	RBMap<int, int> move_assigned;
	move_assigned = std::move(moved);
	CHECK(move_assigned.size() == 101);
	check_sorted(move_assigned);
}

} // namespace TestRBMap
