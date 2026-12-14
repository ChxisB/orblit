/**************************************************************************/
/*  test_hash_map.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_hash_map)

#include "core/containers/hash_map.h"

namespace TestHashMap {

using IntMap = HashMap<int, int>;

// Every Object and Entity embeds maps, so a larger map costs memory in every scene.
static_assert(sizeof(IntMap) <= 4 * sizeof(void *) + 2 * sizeof(uint32_t), "A HashMap must stay at four pointers and two counts.");

// The map keeps entries in insertion order, so a walk must match the order they went in.
template <typename MapType>
void expect_insertion_order(const MapType &in_map, std::initializer_list<Pair<int, int>> in_order) {
	const Pair<int, int> *wanted = in_order.begin();
	int walked = 0;
	for (const KeyValue<int, int> &entry : in_map) {
		CHECK_MESSAGE((wanted[walked] == Pair<int, int>(entry.key, entry.value)), vformat("Step %d is out of order.", walked));
		walked++;
	}
	CHECK(walked == int(in_order.size()));
}

TEST_CASE("[HashMap] A list of pairs fills the map") {
	HashMap<int, String> map{ { 1, "one" }, { 2, "two" }, { 3, "three" } };

	CHECK(map.size() == 3);
	CHECK(map[1] == "one");
	CHECK(map[2] == "two");
	CHECK(map[3] == "three");
}

TEST_CASE("[HashMap] The last pair wins when a list repeats a key") {
	HashMap<int, String> map{ { 8, "first" }, { 8, "second" }, { 8, "third" } };

	CHECK(map.size() == 1);
	CHECK(map[8] == "third");
}

TEST_CASE("[HashMap] Insert returns an iterator to the new entry") {
	IntMap map;
	IntMap::Iterator inserted = map.insert(17, 34);

	REQUIRE(inserted);
	CHECK(inserted->key == 17);
	CHECK(inserted->value == 34);
	CHECK(map[17] == 34);
	CHECK(map.has(17));
	CHECK(map.find(17));
}

TEST_CASE("[HashMap] Inserting an existing key replaces its value") {
	IntMap map;
	map.insert(17, 34);
	map.insert(17, 99);

	CHECK(map[17] == 99);
	CHECK(map.size() == 1);
}

TEST_CASE("[HashMap] Removing through an iterator drops the entry") {
	IntMap map;
	IntMap::Iterator inserted = map.insert(17, 34);
	map.remove(inserted);

	CHECK_FALSE(map.has(17));
	CHECK_FALSE(map.find(17));
}

TEST_CASE("[HashMap] Erasing by key drops the entry") {
	IntMap map;
	map.insert(17, 34);

	CHECK(map.erase(17));
	CHECK_FALSE(map.has(17));
	CHECK_FALSE(map.find(17));
	CHECK_FALSE(map.erase(17));
}

TEST_CASE("[HashMap] Replacing a key moves the value to the new key") {
	IntMap map;
	map.insert(5, 50);
	map.insert(0, 1234);

	CHECK(map.replace_key(0, 1));
	CHECK_FALSE(map.has(0));
	CHECK(map[1] == 1234);
	CHECK(map[5] == 50);
}

TEST_CASE("[HashMap] Replacing a key with one the map treats as equal keeps a single entry") {
	// NaN != NaN, but the map's comparison counts it as one key.
	HashMap<float, int> map;
	map.insert(Math::NaN, 7);

	CHECK(map.replace_key(Math::NaN, Math::NaN));
	CHECK(map.size() == 1);
	CHECK(map[Math::NaN] == 7);
}

TEST_CASE("[HashMap] Size counts each key once") {
	IntMap map;
	for (int key : { 5, 600, 600, 0, 70000, 5 }) {
		map.insert(key, 1);
	}

	CHECK(map.size() == 4);
}

TEST_CASE("[HashMap] Iteration follows insertion order and a replaced key keeps its place") {
	IntMap map;
	map.insert(5, 50);
	map.insert(600, 6000);
	map.insert(0, 1);
	map.insert(70000, 7);
	map.insert(600, 666);

	expect_insertion_order(map, { { 5, 50 }, { 600, 666 }, { 0, 1 }, { 70000, 7 } });
}

TEST_CASE("[HashMap] A const map iterates in insertion order too") {
	IntMap map;
	map.insert(9, 90);
	map.insert(4, 40);
	map.insert(6, 60);
	const IntMap const_map(map);

	expect_insertion_order(const_map, { { 9, 90 }, { 4, 40 }, { 6, 60 } });
}

TEST_CASE("[HashMap] Sorting orders entries by key, ascending or by a custom order") {
	IntMap map;
	for (int key : { 13, 2, 40, 7, 21, 0, 9 }) {
		map.insert(key, key);
	}

	map.sort();
	expect_insertion_order(map, { { 0, 0 }, { 2, 2 }, { 7, 7 }, { 9, 9 }, { 13, 13 }, { 21, 21 }, { 40, 40 } });

	struct Descending {
		bool operator()(const KeyValue<int, int> &in_left, const KeyValue<int, int> &in_right) const {
			return in_left.key > in_right.key;
		}
	};
	map.sort_custom<Descending>();
	expect_insertion_order(map, { { 40, 40 }, { 21, 21 }, { 13, 13 }, { 9, 9 }, { 7, 7 }, { 2, 2 }, { 0, 0 } });
}

TEST_CASE("[HashMap] C string keys accept a null pointer") {
	HashMap<const char *, int> map;
	const char *label = "label";

	map[nullptr] = 1;
	map[label] = 2;
	CHECK(map.has(nullptr));
	CHECK(map[nullptr] == 1);
	CHECK(map[label] == 2);
	CHECK(map.size() == 2);

	CHECK(map.erase(nullptr));
	CHECK_FALSE(map.has(nullptr));
	CHECK(map.has(label));
}

} // namespace TestHashMap
