/**************************************************************************/
/*  test_a_hash_map.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_a_hash_map)

#include "core/containers/a_hash_map.h"

namespace TestAHashMap {

using IntMap = AHashMap<int, int>;

// Walks the map from the first entry to the last and back again. Until an erase, the map keeps entries in insertion order.
template <typename MapType>
void expect_insertion_order(MapType &in_map, std::initializer_list<Pair<int, int>> in_order) {
	const Pair<int, int> *wanted = in_order.begin();
	int walked = 0;
	for (const KeyValue<int, int> &entry : in_map) {
		CHECK_MESSAGE((wanted[walked] == Pair<int, int>(entry.key, entry.value)), vformat("Forward step %d is out of order.", walked));
		walked++;
	}
	CHECK(walked == int(in_order.size()));

	for (auto it = in_map.last(); it; --it) {
		walked--;
		CHECK_MESSAGE((wanted[walked] == Pair<int, int>(it->key, it->value)), vformat("Backward step %d is out of order.", walked));
	}
	CHECK(walked == 0);
}

// The scenario behind the "many" cases. Every fifth key is erased and the rest must stay reachable.
template <typename Key, typename MakeKey>
void expect_bulk_erase_keeps_the_rest(int in_count, MakeKey in_make_key) {
	AHashMap<Key, Key> map;
	for (int i = 0; i < in_count; i++) {
		map.insert(in_make_key(i), in_make_key(i));
	}

	int expected_index = 0;
	for (const KeyValue<Key, Key> &entry : map) {
		CHECK(entry.key == in_make_key(expected_index));
		CHECK(entry.value == in_make_key(expected_index));
		expected_index++;
	}
	CHECK(expected_index == in_count);

	int kept = 0;
	for (int i = 0; i < in_count; i++) {
		if (i % 5 == 0) {
			CHECK(map.erase(in_make_key(i)));
		} else {
			kept++;
		}
	}
	CHECK(map.size() == uint32_t(kept));

	for (int i = 0; i < in_count; i++) {
		CHECK(map.has(in_make_key(i)) == (i % 5 != 0));
	}
}

template <typename MapType>
void expect_same_contents(const MapType &in_copy, const MapType &in_source) {
	CHECK(in_copy.size() == in_source.size());
	CHECK(in_copy.get_capacity() == in_source.get_capacity());
	for (const KeyValue<int, int> &entry : in_source) {
		const int *found = in_copy.getptr(entry.key);
		REQUIRE(found != nullptr);
		CHECK(*found == entry.value);
	}
}

TEST_CASE("[AHashMap] A list of pairs fills the map") {
	AHashMap<int, String> map{ { 1, "one" }, { 2, "two" }, { 3, "three" } };

	CHECK(map.size() == 3);
	CHECK(map[1] == "one");
	CHECK(map[2] == "two");
	CHECK(map[3] == "three");
}

TEST_CASE("[AHashMap] The last pair wins when a list repeats a key") {
	AHashMap<int, String> map{ { 8, "first" }, { 8, "second" }, { 8, "third" } };

	CHECK(map.size() == 1);
	CHECK(map[8] == "third");
}

TEST_CASE("[AHashMap] Insert returns an iterator to the new entry") {
	IntMap map;
	IntMap::Iterator inserted = map.insert(17, 34);

	REQUIRE(inserted);
	CHECK(inserted->key == 17);
	CHECK(inserted->value == 34);
	CHECK(map[17] == 34);
	CHECK(map.has(17));
	CHECK(map.find(17));
}

TEST_CASE("[AHashMap] Inserting an existing key replaces its value") {
	IntMap map;
	map.insert(17, 34);
	map.insert(17, 99);

	CHECK(map[17] == 99);
	CHECK(map.size() == 1);
}

TEST_CASE("[AHashMap] Removing through an iterator drops the entry") {
	IntMap map;
	IntMap::Iterator inserted = map.insert(17, 34);
	map.remove(inserted);

	CHECK_FALSE(map.has(17));
	CHECK_FALSE(map.find(17));
}

TEST_CASE("[AHashMap] Erasing by key drops the entry") {
	IntMap map;
	map.insert(17, 34);

	CHECK(map.erase(17));
	CHECK_FALSE(map.has(17));
	CHECK_FALSE(map.find(17));
	CHECK_FALSE(map.erase(17));
}

TEST_CASE("[AHashMap] Size counts each key once") {
	IntMap map;
	for (int key : { 5, 600, 600, 0, 70000, 5 }) {
		map.insert(key, 1);
	}

	CHECK(map.size() == 4);
}

TEST_CASE("[AHashMap] Iteration follows insertion order and a replaced key keeps its place") {
	IntMap map;
	map.insert(5, 50);
	map.insert(600, 6000);
	map.insert(0, 1);
	map.insert(70000, 7);
	map.insert(600, 666);

	expect_insertion_order(map, { { 5, 50 }, { 600, 666 }, { 0, 1 }, { 70000, 7 } });
}

TEST_CASE("[AHashMap] A const map iterates in insertion order too") {
	IntMap map;
	map.insert(9, 90);
	map.insert(4, 40);
	map.insert(6, 60);
	const IntMap const_map(map);

	expect_insertion_order(const_map, { { 9, 90 }, { 4, 40 }, { 6, 60 } });
}

TEST_CASE("[AHashMap] Replacing a key moves the value to the new key") {
	IntMap map;
	map.insert(5, 50);
	map.insert(0, 1234);

	CHECK(map.replace_key(0, 1));
	CHECK_FALSE(map.has(0));
	CHECK(map[1] == 1234);
	CHECK(map[5] == 50);
}

TEST_CASE("[AHashMap] Replacing a key with one the map treats as equal keeps a single entry") {
	// NaN != NaN, but the map's comparison counts it as one key.
	AHashMap<float, int> map;
	map.insert(Math::NaN, 7);

	CHECK(map.replace_key(Math::NaN, Math::NaN));
	CHECK(map.size() == 1);
	CHECK(map[Math::NaN] == 7);
}

TEST_CASE("[AHashMap] Clear empties the map") {
	IntMap map;
	map.insert(5, 50);
	map.insert(600, 6000);

	map.clear();

	CHECK_FALSE(map.has(5));
	CHECK(map.size() == 0);
	CHECK(map.is_empty());
}

TEST_CASE("[AHashMap] Get and getptr give access to the stored value") {
	IntMap map;
	map.insert(5, 50);
	map.insert(600, 6000);

	CHECK(map.get(600) == 6000);
	map.get(600) = 12;
	CHECK(map.get(600) == 12);

	CHECK(*map.getptr(5) == 50);
	*map.getptr(5) = 3;
	CHECK(*map.getptr(5) == 3);

	CHECK(map.getptr(-10) == nullptr);
}

TEST_CASE("[AHashMap] Many integer keys survive erasing every fifth one") {
	expect_bulk_erase_keeps_the_rest<int>(1234, [](int i) { return i; });
}

TEST_CASE("[AHashMap] Many string keys survive erasing every fifth one") {
	// Inserting this many strings can print an excessive collision warning, which this case does not test.
	MUTE_ERROR_PRINTING;
	expect_bulk_erase_keeps_the_rest<String>(432, [](int i) { return itos(i); });
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AHashMap] A copy holds the same entries") {
	IntMap source;
	for (int i = 0; i < 5; i++) {
		source.insert(i * 3, i);
	}

	const IntMap copy(source);

	expect_same_contents(copy, source);
}

TEST_CASE("[AHashMap] Assignment replaces the previous entries") {
	IntMap source;
	for (int i = 0; i < 5; i++) {
		source.insert(i * 3, i);
	}
	IntMap target;
	target.insert(1234, 1);

	target = source;

	expect_same_contents(target, source);
	CHECK_FALSE(target.has(1234));
}

TEST_CASE("[AHashMap] Entries can be read and erased by index") {
	IntMap map;
	// Keys count down while values count up, so the index of a key is its distance from the start.
	for (int position = 0; position < 64; position++) {
		map.insert(200 - position, position * 3);
	}
	for (int position = 0; position < 64; position++) {
		CHECK(map.get_by_index(position).value == position * 3);
	}

	int doomed = map.get_index(190);
	CHECK(doomed == 10);
	CHECK(map.get_by_index(doomed).value == 30);
	CHECK(map.erase_by_index(doomed));
	CHECK(map.get_index(190) == -1);
	CHECK(map.size() == 63);

	// The last entry fills the gap, so insertion order only holds until the first erase.
	// An index past the end erases nothing.
	CHECK(map.get_by_index(doomed).value == 63 * 3);
	CHECK_FALSE(map.erase_by_index(63));
	CHECK(map.size() == 63);
}

// Gives every run of five keys one shared hash. The runs sit eight slots apart, so the Robin Hood
// and backward shift paths run without one run reaching into the next.
struct RunHasher {
	static uint32_t hash(int in_key) { return uint32_t(in_key / 5) * 8 + 3; }
};

TEST_CASE("[AHashMap] Keys that share a hash survive erasing") {
	AHashMap<int, int, RunHasher> map;
	map.reserve(128);
	for (int i = 0; i < 40; i++) {
		map.insert(i, i * 2);
	}
	for (int i = 0; i < 40; i += 3) {
		CHECK(map.erase(i));
	}

	CHECK(map.size() == 26);
	for (int i = 0; i < 40; i++) {
		CHECK(map.has(i) == (i % 3 != 0));
		if (i % 3 != 0) {
			CHECK(map[i] == i * 2);
		}
	}

	for (int i = 0; i < 40; i += 3) {
		map.insert(i, i + 1);
	}
	CHECK(map.size() == 40);
	CHECK(map[12] == 13);
	CHECK(map[13] == 26);
}

TEST_CASE("[AHashMap] An iterator converts to a const iterator") {
	IntMap map;
	map.insert(2, 4);

	IntMap::ConstIterator it = map.find(2);

	REQUIRE(it);
	CHECK(it->value == 4);
	++it;
	CHECK_FALSE(it);
}

TEST_CASE("[AHashMap] An empty map has no last entry") {
	IntMap map;
	CHECK_FALSE(map.last());

	map.insert(8, 16);
	CHECK(map.last()->key == 8);
}

TEST_CASE("[AHashMap] Moving a map takes its entries and leaves a usable source") {
	IntMap source;
	for (int i = 0; i < 50; i++) {
		source.insert(i, i);
	}

	IntMap moved(std::move(source));
	CHECK(moved.size() == 50);
	CHECK(moved[49] == 49);
	CHECK(source.is_empty());

	source.insert(7, 8);
	CHECK(source[7] == 8);
}

TEST_CASE("[AHashMap] Reserving space before the first insert keeps the capacity") {
	IntMap map;
	map.reserve(1000);
	CHECK(map.get_capacity() >= 1000);

	for (int i = 0; i < 100; i++) {
		map.insert(i, i);
	}
	CHECK(map.get_capacity() >= 1000);
	CHECK(map.size() == 100);
}

} // namespace TestAHashMap
