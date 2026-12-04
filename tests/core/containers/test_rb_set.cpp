/**************************************************************************/
/*  test_rb_set.cpp                                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_rb_set)

#include "core/containers/rb_set.h"
#include "core/string/ustring.h"

namespace TestRBSet {

// Values 0 to in_count - 1 in a scrambled order. in_count must not share a factor with 7919.
static void fill_scrambled(RBSet<int> &out_set, int in_count) {
	for (int i = 0; i < in_count; i++) {
		out_set.insert((i * 7919) % in_count);
	}
}

static void check_sorted(const RBSet<int> &in_set_arg) {
	int previous = -1;
	int count = 0;
	for (const RBSet<int>::Element *E = in_set_arg.front(); E; E = E->next()) {
		CHECK(E->get() > previous);
		previous = E->get();
		count++;
	}
	CHECK(count == in_set_arg.size());
}

TEST_CASE("[RBSet] Insert and find") {
	RBSet<int> set;
	CHECK(set.is_empty());
	CHECK(set.find(1) == nullptr);

	RBSet<int>::Element *e = set.insert(1);
	CHECK(e->get() == 1);
	CHECK(set.size() == 1);
	CHECK(set.has(1));
	CHECK_FALSE(set.has(2));
	CHECK(set.find(1) == e);
}

TEST_CASE("[RBSet] Insert an existing value keeps one element") {
	RBSet<int> set;
	RBSet<int>::Element *first = set.insert(1);
	RBSet<int>::Element *second = set.insert(1);

	CHECK(first == second);
	CHECK(set.size() == 1);
}

TEST_CASE("[RBSet] String values") {
	RBSet<String> set{ "b", "a", "c", "a" };

	CHECK(set.size() == 3);
	CHECK(set.front()->get() == "a");
	CHECK(set.back()->get() == "c");
	CHECK(set.has("b"));
}

TEST_CASE("[RBSet] Iterate in order") {
	RBSet<int> set;
	fill_scrambled(set, 1009);

	CHECK(set.size() == 1009);
	check_sorted(set);

	int expected = 0;
	for (const int &value : set) {
		CHECK(value == expected);
		expected++;
	}
	CHECK(expected == 1009);
}

TEST_CASE("[RBSet] Front, back, next and prev") {
	RBSet<int> set{ 2, 1, 3 };

	CHECK(set.front()->get() == 1);
	CHECK(set.back()->get() == 3);
	CHECK(set.front()->next()->get() == 2);
	CHECK(set.back()->prev()->get() == 2);
	CHECK(set.front()->prev() == nullptr);
	CHECK(set.back()->next() == nullptr);
}

TEST_CASE("[RBSet] Lower bound") {
	RBSet<int> set{ 10, 20, 30 };

	CHECK(set.lower_bound(10)->get() == 10);
	CHECK(set.lower_bound(11)->get() == 20);
	CHECK(set.lower_bound(31) == nullptr);
}

TEST_CASE("[RBSet] Erase by value and by element") {
	RBSet<int> set;
	fill_scrambled(set, 1009);

	for (int i = 0; i < 1009; i += 2) {
		CHECK(set.erase(i));
	}
	CHECK_FALSE(set.erase(0));
	CHECK(set.size() == 504);
	check_sorted(set);

	while (set.front()) {
		set.erase(set.front());
	}
	CHECK(set.is_empty());
	CHECK(set.front() == nullptr);
	CHECK(set.back() == nullptr);

	set.insert(7);
	CHECK(set.size() == 1);
}

TEST_CASE("[RBSet] Erase from an empty set") {
	RBSet<int> set;
	CHECK_FALSE(set.erase(1));
	set.erase(static_cast<RBSet<int>::Element *>(nullptr));
	CHECK(set.is_empty());
}

TEST_CASE("[RBSet] The tree stays balanced") {
	RBSet<int> set;
	for (int i = 0; i < 4096; i++) {
		set.insert(i);
	}
	// A red-black tree is at most twice as deep as a perfect one: 2 * log2(4097).
	CHECK(set.calculate_depth() <= 24);
}

TEST_CASE("[RBSet] Clear") {
	RBSet<int> set;
	fill_scrambled(set, 101);
	set.clear();

	CHECK(set.is_empty());
	CHECK(set.front() == nullptr);
	set.insert(1);
	CHECK(set.size() == 1);
}

TEST_CASE("[RBSet] Copy and move") {
	RBSet<int> source;
	fill_scrambled(source, 101);

	RBSet<int> copy(source);
	CHECK(copy.size() == 101);
	check_sorted(copy);
	copy.erase(0);
	CHECK(source.has(0));

	RBSet<int> assigned;
	assigned.insert(500);
	assigned = source;
	CHECK(assigned.size() == 101);
	CHECK_FALSE(assigned.has(500));

	RBSet<int> moved(std::move(source));
	CHECK(moved.size() == 101);
	CHECK(source.is_empty());
	check_sorted(moved);

	RBSet<int> move_assigned;
	move_assigned = std::move(moved);
	CHECK(move_assigned.size() == 101);
	check_sorted(move_assigned);
}

} // namespace TestRBSet
