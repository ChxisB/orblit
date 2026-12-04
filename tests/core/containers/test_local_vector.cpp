/**************************************************************************/
/*  test_local_vector.cpp                                                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_local_vector)

#include "core/containers/local_vector.h"

namespace TestLocalVector {

void expect_contents(const LocalVector<int> &in_actual, std::initializer_list<int> in_expected) {
	REQUIRE_MESSAGE(in_actual.size() == in_expected.size(), vformat("Holds %d elements, expected %d.", int(in_actual.size()), int(in_expected.size())));
	int index = 0;
	for (const int expected : in_expected) {
		CHECK_MESSAGE(in_actual[index] == expected, vformat("Element %d is %d, expected %d.", index, in_actual[index], expected));
		index++;
	}
}

TEST_CASE("[LocalVector] List initialization keeps the order") {
	const LocalVector<int> vector{ 0, 1, 2, 3, 4 };
	expect_contents(vector, { 0, 1, 2, 3, 4 });
}

TEST_CASE("[LocalVector] Push back adds at the end") {
	LocalVector<int> vector;
	for (int value = 0; value < 5; value++) {
		vector.push_back(value);
	}
	expect_contents(vector, { 0, 1, 2, 3, 4 });
}

TEST_CASE("[LocalVector] Push back accepts an element of the same vector") {
	// Growing moves the storage, so the argument must be copied before that happens.
	LocalVector<int> vector{ 5, 6 };
	const int pushes = 20;
	for (int i = 0; i < pushes; i++) {
		vector.push_back(vector[1]);
	}
	REQUIRE(vector.size() == 2 + pushes);
	CHECK(vector[0] == 5);
	for (int i = 1; i < 2 + pushes; i++) {
		CHECK_MESSAGE(vector[i] == 6, vformat("Element %d is %d, expected 6.", i, vector[i]));
	}
}

TEST_CASE("[LocalVector] Find and has locate an element") {
	struct Probe {
		int value;
		int64_t index;
	};
	const Probe probes[] = {
		{ 0, 3 },
		{ 1, 1 },
		{ 2, 4 },
		{ 3, 0 },
		{ 4, 2 },
		{ -1, -1 },
		{ 5, -1 },
	};

	const LocalVector<int> vector{ 3, 1, 4, 0, 2 };
	for (const Probe &probe : probes) {
		const int64_t found = vector.find(probe.value);
		CHECK_MESSAGE(found == probe.index, vformat("find(%d) gives %d, expected %d.", probe.value, found, probe.index));
		CHECK_MESSAGE(vector.has(probe.value) == (probe.index != -1), vformat("has(%d) disagrees with find.", probe.value));
	}
}

TEST_CASE("[LocalVector] Find can start from a given index") {
	const LocalVector<int> vector{ 7, 1, 7, 2 };
	CHECK(vector.find(7) == 0);
	CHECK(vector.find(7, 1) == 2);
	CHECK(vector.find(7, 3) == -1);
	CHECK(vector.find(7, 4) == -1);
	// A negative start counts back from the end.
	CHECK(vector.find(7, -2) == 2);
}

TEST_CASE("[LocalVector] Remove at shifts the later elements down") {
	LocalVector<int> vector{ 0, 1, 2, 3, 4 };

	vector.remove_at(0);
	expect_contents(vector, { 1, 2, 3, 4 });
	vector.remove_at(2);
	expect_contents(vector, { 1, 2, 4 });
	vector.remove_at(1);
	expect_contents(vector, { 1, 4 });
	vector.remove_at(0);
	expect_contents(vector, { 4 });
}

TEST_CASE("[LocalVector] Remove at unordered fills the gap with the last element") {
	LocalVector<int> vector{ 0, 1, 2, 3, 4 };

	vector.remove_at_unordered(1);
	expect_contents(vector, { 0, 4, 2, 3 });
	vector.remove_at_unordered(0);
	expect_contents(vector, { 3, 4, 2 });
	// Removing the last element has nothing to move.
	vector.remove_at_unordered(2);
	expect_contents(vector, { 3, 4 });
	vector.remove_at_unordered(0);
	expect_contents(vector, { 4 });
	vector.remove_at_unordered(0);
	CHECK(vector.is_empty());
	CHECK(vector.size() == 0);
}

TEST_CASE("[LocalVector] Erase removes the first match and says whether it found one") {
	LocalVector<int> vector{ 1, 3, 0, 2, 4 };
	CHECK(vector.erase(2));
	expect_contents(vector, { 1, 3, 0, 4 });
	CHECK_FALSE(vector.erase(2));
	expect_contents(vector, { 1, 3, 0, 4 });

	LocalVector<int> repeated{ 5, 5, 6 };
	CHECK(repeated.erase(5));
	expect_contents(repeated, { 5, 6 });
}

TEST_CASE("[LocalVector] Erase unordered fills the gap with the last element") {
	LocalVector<int> vector{ 1, 3, 0, 2, 4 };
	CHECK(vector.erase_unordered(1));
	expect_contents(vector, { 4, 3, 0, 2 });
	CHECK_FALSE(vector.erase_unordered(1));
	expect_contents(vector, { 4, 3, 0, 2 });
}

TEST_CASE("[LocalVector] Resize and removal keep the capacity, reset gives it back") {
	LocalVector<int> vector;
	CHECK(vector.is_empty());
	CHECK(vector.size() == 0);
	CHECK(vector.get_capacity() == 0);

	vector.resize(10);
	CHECK(vector.size() == 10);
	CHECK(vector.get_capacity() >= 10);

	// Only growing changes the capacity.
	vector.resize(5);
	CHECK(vector.size() == 5);
	CHECK(vector.get_capacity() >= 10);

	for (int i = 0; i < 3; i++) {
		vector.remove_at(0);
	}
	CHECK(vector.size() == 2);
	CHECK(vector.get_capacity() >= 10);

	vector.reset();
	CHECK(vector.size() == 0);
	CHECK(vector.get_capacity() == 0);
}

TEST_CASE("[LocalVector] Reserve makes room without adding elements") {
	LocalVector<int> vector;
	vector.reserve(3);
	CHECK(vector.is_empty());
	CHECK(vector.size() == 0);
	CHECK(vector.get_capacity() >= 3);

	const uint32_t reserved = vector.get_capacity();
	for (int i = 0; i < 3; i++) {
		vector.push_back(0);
	}
	CHECK(vector.size() == 3);
	CHECK(vector.get_capacity() == reserved);

	vector.push_back(0);
	CHECK(vector.size() == 4);
	CHECK(vector.get_capacity() >= 4);
}

} // namespace TestLocalVector
