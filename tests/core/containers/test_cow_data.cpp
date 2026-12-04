/**************************************************************************/
/*  test_cow_data.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_cow_data)

#include "core/containers/cowdata.h"

namespace TestCowData {

// Counts live instances, so a test can see that every element is destroyed exactly once.
struct Tracked {
	static inline int live = 0;
	int value;

	Tracked(int in_value = 0) :
			value(in_value) { live++; }
	Tracked(const Tracked &in_other) :
			value(in_other.value) { live++; }
	Tracked(Tracked &&in_other) noexcept :
			value(in_other.value) { live++; }
	Tracked &operator=(const Tracked &) = default;
	~Tracked() { live--; }
};

TEST_CASE("[CowData] A new container owns nothing") {
	CowData<int> data;
	CHECK(data.size() == 0);
	CHECK(data.capacity() == 0);
	CHECK(data.refcount() == 0);
	CHECK(data.ptr() == nullptr);
	CHECK(data.is_empty());
}

TEST_CASE("[CowData] Construct from a list and from a span") {
	CowData<int> from_list{ 4, 5, 6 };
	CHECK(from_list.size() == 3);
	CHECK(from_list.get(2) == 6);

	const int source[] = { 7, 8 };
	CowData<int> from_span(Span<int>(source, 2));
	CHECK(from_span.size() == 2);
	CHECK(from_span.capacity() == 2);
	CHECK(from_span.get(0) == 7);

	CowData<int> empty_list{};
	CHECK(empty_list.ptr() == nullptr);
	CowData<int> empty_span = CowData<int>(Span<int>());
	CHECK(empty_span.ptr() == nullptr);
}

TEST_CASE("[CowData] Capacity grows by half and never drops below two") {
	CowData<int> data;
	data.push_back(1);
	CHECK(data.capacity() == 2);
	data.push_back(2);
	CHECK(data.capacity() == 2);
	data.push_back(3);
	CHECK(data.capacity() == 3);
	data.push_back(4);
	CHECK(data.capacity() == 5);
	for (int i = 5; i <= 6; i++) {
		data.push_back(int(i));
	}
	CHECK(data.capacity() == 8);
}

TEST_CASE("[CowData] A copy shares the buffer until it is written") {
	CowData<int> original{ 1, 2, 3 };
	CowData<int> copy = original;
	CHECK(original.ptr() == copy.ptr());
	CHECK(original.refcount() == 2);

	copy.set(1, 42);
	CHECK(original.ptr() != copy.ptr());
	CHECK(original.refcount() == 1);
	CHECK(copy.refcount() == 1);
	CHECK(original.get(1) == 2);
	CHECK(copy.get(1) == 42);
}

TEST_CASE("[CowData] Writable access separates a shared buffer") {
	CowData<int> original{ 1, 2, 3 };
	CowData<int> copy = original;
	copy.get_m(0) = 10;
	CHECK(original.get(0) == 1);
	CHECK(copy.get(0) == 10);

	CowData<int> third = copy;
	int *writable = third.ptrw();
	writable[2] = 30;
	CHECK(copy.get(2) == 3);
	CHECK(third.get(2) == 30);
}

TEST_CASE("[CowData] Insert into a shared buffer leaves the other copy alone") {
	CowData<int> original{ 1, 2, 3 };
	CowData<int> copy = original;
	CHECK(copy.insert(1, 99) == OK);

	CHECK(original.size() == 3);
	CHECK(original.get(1) == 2);
	CHECK(copy.size() == 4);
	CHECK(copy.get(0) == 1);
	CHECK(copy.get(1) == 99);
	CHECK(copy.get(2) == 2);
	CHECK(copy.get(3) == 3);
}

TEST_CASE("[CowData] Insert at the ends and out of range") {
	CowData<int> data{ 2 };
	CHECK(data.insert(0, 1) == OK);
	CHECK(data.insert(2, 3) == OK);
	CHECK(data.get(0) == 1);
	CHECK(data.get(1) == 2);
	CHECK(data.get(2) == 3);

	MUTE_ERROR_PRINTING
	CHECK(data.insert(5, 9) == ERR_INVALID_PARAMETER);
	CHECK(data.insert(-1, 9) == ERR_INVALID_PARAMETER);
	UNMUTE_ERROR_PRINTING
	CHECK(data.size() == 3);
}

TEST_CASE("[CowData] Remove from a shared buffer leaves the other copy alone") {
	CowData<int> original{ 1, 2, 3, 4 };
	CowData<int> copy = original;
	copy.remove_at(1);

	CHECK(original.size() == 4);
	CHECK(original.get(1) == 2);
	CHECK(copy.size() == 3);
	CHECK(copy.get(0) == 1);
	CHECK(copy.get(1) == 3);
	CHECK(copy.get(2) == 4);
}

TEST_CASE("[CowData] Removing the last element releases the buffer") {
	CowData<int> original{ 7 };
	CowData<int> copy = original;
	copy.remove_at(0);

	CHECK(copy.ptr() == nullptr);
	CHECK(copy.capacity() == 0);
	CHECK(original.size() == 1);
	CHECK(original.refcount() == 1);
}

TEST_CASE("[CowData] The buffer shrinks only when under a quarter is used") {
	CowData<int> data;
	CHECK(data.resize<true>(100) == OK);
	CHECK(data.capacity() >= 100);

	CHECK(data.resize<true>(30) == OK);
	CHECK(data.capacity() >= 100);

	CHECK(data.resize<true>(10) == OK);
	CHECK(data.capacity() == 15);

	CHECK(data.resize<true>(9) == OK);
	CHECK(data.capacity() == 15);
}

TEST_CASE("[CowData] Resize keeps the elements and can initialize new ones") {
	CowData<int> data{ 1, 2, 3 };
	CHECK(data.resize<true>(5) == OK);
	CHECK(data.size() == 5);
	CHECK(data.get(2) == 3);
	CHECK(data.get(3) == 0);
	CHECK(data.get(4) == 0);

	CHECK(data.resize(2) == OK);
	CHECK(data.size() == 2);
	CHECK(data.get(1) == 2);

	MUTE_ERROR_PRINTING
	CHECK(data.resize(-1) == ERR_INVALID_PARAMETER);
	UNMUTE_ERROR_PRINTING
	CHECK(data.size() == 2);
}

TEST_CASE("[CowData] Reserve") {
	CowData<int> data{ 1, 2, 3 };
	CHECK(data.reserve_exact(10) == OK);
	CHECK(data.capacity() == 10);
	CHECK(data.size() == 3);

	CHECK(data.reserve_exact(4) == OK);
	CHECK(data.capacity() == 10);

	CowData<int> copy = data;
	CHECK(copy.reserve_exact(20) == OK);
	CHECK(copy.capacity() == 20);
	CHECK(copy.ptr() != data.ptr());
	CHECK(copy.get(2) == 3);
}

TEST_CASE("[CowData] Append") {
	CowData<int> data;
	CowData<int> other{ 1, 2, 3 };

	CHECK(data.append(other) == OK);
	CHECK(data.ptr() == other.ptr());

	CHECK(data.append(other) == OK);
	CHECK(data.size() == 6);
	CHECK(data.get(3) == 1);
	CHECK(data.get(5) == 3);
	CHECK(other.size() == 3);
}

TEST_CASE("[CowData] Append a span that points into the same buffer") {
	CowData<int> data;
	CHECK(data.reserve_exact(3) == OK);
	CHECK(data.push_back(1) == OK);
	CHECK(data.push_back(2) == OK);
	CHECK(data.push_back(3) == OK);

	// The buffer is full, so this append moves it while reading from it.
	CHECK(data.append(Span<int>(data.ptr() + 1, 2)) == OK);
	CHECK(data.size() == 5);
	CHECK(data.get(3) == 2);
	CHECK(data.get(4) == 3);
}

TEST_CASE("[CowData] Moving leaves the source empty") {
	CowData<int> source{ 1, 2, 3 };
	const int *buffer = source.ptr();

	CowData<int> moved(std::move(source));
	CHECK(moved.ptr() == buffer);
	CHECK(source.ptr() == nullptr);

	CowData<int> assigned{ 9 };
	assigned = std::move(moved);
	CHECK(assigned.ptr() == buffer);
	CHECK(moved.ptr() == nullptr);
	CHECK(assigned.refcount() == 1);
}

TEST_CASE("[CowData] Assigning a container to itself changes nothing") {
	CowData<int> data{ 1, 2 };
	const CowData<int> &alias = data;
	data = alias;
	CHECK(data.refcount() == 1);
	CHECK(data.size() == 2);
}

TEST_CASE("[CowData] Every element is destroyed once") {
	Tracked::live = 0;
	{
		CowData<Tracked> data;
		for (int i = 0; i < 20; i++) {
			CHECK(data.push_back(Tracked(i)) == OK);
		}
		CHECK(Tracked::live == 20);

		CowData<Tracked> copy = data;
		CHECK(Tracked::live == 20);

		CHECK(copy.insert(3, Tracked(100)) == OK);
		CHECK(Tracked::live == 41);

		copy.remove_at(0);
		CHECK(Tracked::live == 40);

		data.clear();
		CHECK(Tracked::live == 20);

		CHECK(copy.resize(5) == OK);
		CHECK(Tracked::live == 5);
	}
	CHECK(Tracked::live == 0);
}

} // namespace TestCowData
