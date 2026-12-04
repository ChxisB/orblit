/**************************************************************************/
/*  test_hash_set.cpp                                                     */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_hash_set)

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"

namespace TestHashSet {

Vector<int> keys_in_iteration_order(const HashSet<int> &in_set) {
	Vector<int> keys;
	for (const int &key : in_set) {
		keys.push_back(key);
	}
	return keys;
}

void expect_keys_in_order(const HashSet<int> &in_set, std::initializer_list<int> in_expected) {
	CHECK_EQ(keys_in_iteration_order(in_set), Vector<int>(in_expected));
}

// Inserts `in_count` keys, checks that iteration follows the insertion order,
// erases every fifth key and checks that the others are still found.
template <typename Key, typename MakeKey>
void fill_iterate_and_erase_every_fifth(int in_count, MakeKey in_make_key) {
	HashSet<Key> set;
	for (int i = 0; i < in_count; i++) {
		set.insert(in_make_key(i));
	}

	int visited = 0;
	for (const Key &key : set) {
		CHECK_MESSAGE(key == in_make_key(visited), vformat("Iteration step %d returned another key.", visited));
		CHECK_MESSAGE(set.has(in_make_key(visited)), vformat("Key %d is missing.", visited));
		visited++;
	}
	CHECK(visited == in_count);

	uint32_t kept = 0;
	for (int i = 0; i < in_count; i++) {
		if (i % 5 == 0) {
			CHECK_MESSAGE(set.erase(in_make_key(i)), vformat("Key %d was not erased.", i));
		} else {
			kept++;
		}
	}
	CHECK(set.size() == kept);

	for (int i = 0; i < in_count; i++) {
		CHECK_MESSAGE(set.has(in_make_key(i)) == (i % 5 != 0), vformat("Key %d is in the wrong state after the erase pass.", i));
	}
}

TEST_CASE("[HashSet] List initialization") {
	const HashSet<int> set{ 0, 1, 2, 3, 4 };
	CHECK(set.size() == 5);
	for (int key = 0; key < 5; key++) {
		CHECK_MESSAGE(set.has(key), vformat("Key %d is missing.", key));
	}
}

TEST_CASE("[HashSet] List initialization keeps a repeated key once") {
	const HashSet<int> set{ 0, 0, 0, 0, 0 };
	CHECK(set.size() == 1);
	CHECK(set.has(0));
}

TEST_CASE("[HashSet] Insert returns an iterator to the key") {
	HashSet<int> set;
	const HashSet<int>::Iterator inserted = set.insert(42);

	CHECK(inserted);
	CHECK(*inserted == 42);
	CHECK(set.has(42));
	CHECK(set.find(42));
}

TEST_CASE("[HashSet] Inserting a key twice keeps one copy") {
	HashSet<int> set;
	const HashSet<int>::Iterator first = set.insert(42);
	const HashSet<int>::Iterator second = set.insert(42);

	CHECK(set.size() == 1);
	CHECK(set.has(42));
	CHECK(first == second);
}

TEST_CASE("[HashSet] Insert, iterate and erase many integers") {
	fill_iterate_and_erase_every_fifth<int>(12343, [](int in_index) { return in_index; });
}

TEST_CASE("[HashSet] Insert, iterate and erase many strings") {
	// String keys own memory, so the set must give all of it back.
	const uint64_t memory_before = Memory::get_mem_usage();
	fill_iterate_and_erase_every_fifth<String>(4018, [](int in_index) { return itos(in_index); });
	CHECK(Memory::get_mem_usage() == memory_before);
}

TEST_CASE("[HashSet] Erase through an iterator") {
	HashSet<int> set;
	const HashSet<int>::Iterator inserted = set.insert(42);
	set.remove(inserted);

	CHECK_FALSE(set.has(42));
	CHECK_FALSE(set.find(42));
	CHECK(set.size() == 0);
}

TEST_CASE("[HashSet] Erase through a key") {
	HashSet<int> set{ 42, 49 };

	CHECK(set.erase(42));
	CHECK_FALSE(set.has(42));
	CHECK_FALSE(set.find(42));
	CHECK(set.has(49));
	CHECK(set.size() == 1);

	CHECK_FALSE(set.erase(42));
	CHECK(set.size() == 1);
}

TEST_CASE("[HashSet] Erasing some keys leaves the others") {
	HashSet<int> set{ 1, 2, 3, 4 };
	set.erase(1);
	set.erase(3);

	CHECK(set.size() == 2);
	CHECK_FALSE(set.has(1));
	CHECK(set.has(2));
	CHECK_FALSE(set.has(3));
	CHECK(set.has(4));
}

TEST_CASE("[HashSet] Size counts each key once") {
	HashSet<int> set;
	for (const int key : { 42, 123, 123, 0, 123485 }) {
		set.insert(key);
	}
	CHECK(set.size() == 4);
}

TEST_CASE("[HashSet] Iteration follows the insertion order") {
	HashSet<int> set;
	for (const int key : { 42, 123, 0, 123485 }) {
		set.insert(key);
	}
	expect_keys_in_order(set, { 42, 123, 0, 123485 });
}

TEST_CASE("[HashSet] A copy has the same keys in the same order and is independent") {
	const HashSet<int> original{ 42, 123, 0, 123485 };

	HashSet<int> assigned;
	assigned = original;
	expect_keys_in_order(assigned, { 42, 123, 0, 123485 });

	HashSet<int> constructed(original);
	expect_keys_in_order(constructed, { 42, 123, 0, 123485 });

	constructed.insert(7);
	CHECK(constructed.size() == 5);
	CHECK(original.size() == 4);
	CHECK_FALSE(original.has(7));
}

TEST_CASE("[HashSet] Equality ignores the insertion order") {
	struct Pair {
		HashSet<int> left;
		HashSet<int> right;
		bool equal;
	};
	const Pair pairs[] = {
		{ {}, {}, true },
		{ {}, { 1, 2, 3 }, false },
		{ { 1, 2, 3 }, {}, false },
		{ { 1, 2, 3 }, { 1, 2, 3, 4 }, false },
		{ { 1, 2, 3, 4 }, { 4, 3, 2 }, false },
		{ { 1, 2, 3 }, { 1, 2, 3 }, true },
		{ { 1, 2, 3 }, { 3, 2, 1 }, true },
		{ { 1, 2, 3 }, { 1, 2, 8 }, false },
	};

	int row = 0;
	for (const Pair &pair : pairs) {
		CHECK_MESSAGE((pair.left == pair.right) == pair.equal, vformat("Row %d: == gives the wrong answer.", row));
		CHECK_MESSAGE((pair.left != pair.right) == !pair.equal, vformat("Row %d: != gives the wrong answer.", row));
		row++;
	}
}

} // namespace TestHashSet
