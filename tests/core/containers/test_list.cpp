/**************************************************************************/
/*  test_list.cpp                                                         */

#include "tests/test_macros.h"
#include "tests/test_tools.h"

TEST_FORCE_LINK(test_list)

#include "core/containers/list.h"
#include "core/containers/local_vector.h"
#include "core/containers/vector.h"

namespace TestList {

// Checks the size, the order and both link directions of a list in one go.
template <typename T>
static void check_sequence(const List<T> &in_list, const Vector<T> &in_expected) {
	CHECK(in_list.size() == in_expected.size());

	const typename List<T>::Element *node = in_list.front();
	for (int i = 0; i < in_expected.size(); i++) {
		INFO("Walking forwards, node ", i);
		if (!node) {
			FAIL_CHECK("The list ends too early.");
			break;
		}
		CHECK(node->get() == in_expected[i]);
		node = node->next();
	}
	CHECK(node == nullptr);

	node = in_list.back();
	for (int i = in_expected.size() - 1; i >= 0; i--) {
		INFO("Walking backwards, node ", i);
		if (!node) {
			FAIL_CHECK("The list ends too early.");
			break;
		}
		CHECK(node->get() == in_expected[i]);
		node = node->prev();
	}
	CHECK(node == nullptr);
}

template <typename T>
static void check_empty(const List<T> &in_list) {
	CHECK(in_list.size() == 0);
	CHECK(in_list.is_empty());
	CHECK(in_list.front() == nullptr);
	CHECK(in_list.back() == nullptr);
}

// The values 0 to count - 1 in order, with the node that holds each of them.
// A node's index in `nodes` is therefore also its value.
struct NumberedList {
	List<int> list;
	LocalVector<List<int>::Element *> nodes;

	explicit NumberedList(int in_count) {
		for (int value = 0; value < in_count; value++) {
			nodes.push_back(list.push_back(value));
		}
	}
};

TEST_CASE("[List] A braced list keeps its order") {
	const List<int> list{ 10, 11, 12, 13 };

	check_sequence(list, { 10, 11, 12, 13 });
	for (int i = 0; i < 4; i++) {
		CHECK(list.get(i) == 10 + i);
	}
}

TEST_CASE("[List] Nodes are pushed and popped at the back") {
	const char *names[] = { "red", "green", "blue" };
	List<String> list;
	for (const char *name : names) {
		CHECK(list.push_back(name)->get() == name);
	}
	check_sequence(list, { "red", "green", "blue" });

	for (int i = 2; i >= 0; i--) {
		CHECK(list.back()->get() == names[i]);
		list.pop_back();
	}
	check_empty(list);
}

TEST_CASE("[List] Nodes are pushed and popped at the front") {
	const char *names[] = { "red", "green", "blue" };
	List<String> list;
	for (const char *name : names) {
		CHECK(list.push_front(name)->get() == name);
	}
	check_sequence(list, { "blue", "green", "red" });

	for (int i = 2; i >= 0; i--) {
		CHECK(list.front()->get() == names[i]);
		list.pop_front();
	}
	check_empty(list);
}

TEST_CASE("[List] A node value can be replaced") {
	List<String> list;
	list.push_back("before");

	List<String>::Element *node = list.front();
	CHECK(node->get() == "before");
	node->set("after");
	check_sequence(list, { "after" });
}

TEST_CASE("[List] Insertion next to a node") {
	List<String> list{ "A", "B", "C" };
	List<String>::Element *middle = list.front()->next();

	SUBCASE("before a node") {
		list.insert_before(middle, "new");
		check_sequence(list, { "A", "new", "B", "C" });
	}
	SUBCASE("after a node") {
		list.insert_after(middle, "new");
		check_sequence(list, { "A", "B", "new", "C" });
	}
	SUBCASE("before nothing appends at the back") {
		list.insert_before(nullptr, "new");
		check_sequence(list, { "A", "B", "C", "new" });
	}
	SUBCASE("after nothing appends at the back") {
		list.insert_after(nullptr, "new");
		check_sequence(list, { "A", "B", "C", "new" });
	}
}

TEST_CASE("[List] Find returns the node that holds the value") {
	const NumberedList numbered(10);

	for (int value = 0; value < 10; value++) {
		CHECK(numbered.list.find(value) == numbered.nodes[value]);
	}
	CHECK(numbered.list.find(10) == nullptr);
}

TEST_CASE("[List] Erase by value removes the first match only") {
	NumberedList numbered(5);
	CHECK(numbered.list.erase(3));
	check_sequence(numbered.list, { 0, 1, 2, 4 });
	CHECK(numbered.nodes[2]->next() == numbered.nodes[4]);
	CHECK(numbered.nodes[4]->prev() == numbered.nodes[2]);

	CHECK_FALSE(numbered.list.erase(9000));
	CHECK(numbered.list.size() == 4);

	List<int> repeated{ 4, 7, 4, 9 };
	CHECK(repeated.erase(4));
	check_sequence(repeated, { 7, 4, 9 });
}

TEST_CASE("[List] Erasing something that is not there logs no error") {
	ErrorDetector detector;
	List<int> list;
	list.push_back(1);

	CHECK_FALSE(list.erase(2));
	CHECK_FALSE(list.erase(static_cast<List<int>::Element *>(nullptr)));
	CHECK_FALSE(detector.has_error);

	List<int> empty;
	CHECK_FALSE(empty.erase(1));
	CHECK_FALSE(detector.has_error);
}

TEST_CASE("[List] Erase by node and through the node itself") {
	NumberedList numbered(5);

	SUBCASE("a middle node") {
		CHECK(numbered.list.erase(numbered.nodes[2]));
		check_sequence(numbered.list, { 0, 1, 3, 4 });
	}
	SUBCASE("the first and the last node") {
		CHECK(numbered.list.erase(numbered.nodes[0]));
		CHECK(numbered.list.erase(numbered.nodes[4]));
		check_sequence(numbered.list, { 1, 2, 3 });
	}
	SUBCASE("Element::erase") {
		numbered.nodes[2]->erase();
		check_sequence(numbered.list, { 0, 1, 3, 4 });
	}
}

TEST_CASE("[List] Clearing a long list leaves it empty") {
	NumberedList numbered(100);
	CHECK(numbered.list.size() == 100);

	numbered.list.clear();
	check_empty(numbered.list);
}

TEST_CASE("[List] Reverse flips lists of every length") {
	List<int> nothing;
	nothing.reverse();
	check_empty(nothing);

	NumberedList four(4);
	four.list.reverse();
	check_sequence(four.list, { 3, 2, 1, 0 });

	NumberedList five(5);
	five.list.reverse();
	check_sequence(five.list, { 4, 3, 2, 1, 0 });

	List<int> single{ 7 };
	single.reverse();
	check_sequence(single, { 7 });
}

TEST_CASE("[List] Nodes move inside the list") {
	NumberedList numbered(4);

	SUBCASE("to the front") {
		numbered.list.move_to_front(numbered.nodes[3]);
		check_sequence(numbered.list, { 3, 0, 1, 2 });
	}
	SUBCASE("to the back") {
		numbered.list.move_to_back(numbered.nodes[0]);
		check_sequence(numbered.list, { 1, 2, 3, 0 });
	}
	SUBCASE("before another node") {
		numbered.list.move_before(numbered.nodes[3], numbered.nodes[1]);
		check_sequence(numbered.list, { 0, 3, 1, 2 });
	}
	SUBCASE("to the end where it already is") {
		numbered.list.move_to_front(numbered.nodes[0]);
		numbered.list.move_to_back(numbered.nodes[3]);
		check_sequence(numbered.list, { 0, 1, 2, 3 });
	}
}

template <typename T>
static void check_sorts_to(const Vector<T> &in_unsorted, const Vector<T> &in_sorted) {
	List<T> list;
	for (const T &value : in_unsorted) {
		list.push_back(value);
	}
	list.sort();
	check_sequence(list, in_sorted);
}

TEST_CASE("[List] Sorting orders every kind of input") {
	check_sorts_to<String>({ "pear", "apple", "fig", "cherry" }, { "apple", "cherry", "fig", "pear" });
	check_sorts_to<int>({}, {});
	check_sorts_to<int>({ 5 }, { 5 });
	check_sorts_to<float>({ 3.0f, 2.5f, 1.0f }, { 1.0f, 2.5f, 3.0f });
	check_sorts_to<int>({ 1, 2, 3, 4, 5 }, { 1, 2, 3, 4, 5 });
	check_sorts_to<int>({ 3, 1, 2, 3, 1, 2 }, { 1, 1, 2, 2, 3, 3 });
	check_sorts_to<int>({ 9, -3, 7, 0, 8, -3, 6, 4, 11, 2 }, { -3, -3, 0, 2, 4, 6, 7, 8, 9, 11 });
}

struct SwapCase {
	const char *label;
	int first;
	int second;
	Vector<int> expected;
};

TEST_CASE("[List] Swapping two nodes of a list of four") {
	const SwapCase cases[] = {
		{ "the first pair", 0, 1, { 1, 0, 2, 3 } },
		{ "the middle pair", 1, 2, { 0, 2, 1, 3 } },
		{ "the last pair", 2, 3, { 0, 1, 3, 2 } },
		{ "the first and the third", 0, 2, { 2, 1, 0, 3 } },
		{ "the second and the last", 1, 3, { 0, 3, 2, 1 } },
		{ "the front and the back", 0, 3, { 3, 1, 2, 0 } },
		{ "an adjacent pair given back to front", 1, 0, { 1, 0, 2, 3 } },
		{ "a distant pair given back to front", 3, 1, { 0, 3, 2, 1 } },
	};

	for (const SwapCase &swap_case : cases) {
		INFO("Swapping ", swap_case.label);
		NumberedList numbered(4);
		numbered.list.swap(numbered.nodes[swap_case.first], numbered.nodes[swap_case.second]);

		check_sequence(numbered.list, swap_case.expected);
		// The nodes trade places. Their values stay where they were stored.
		CHECK(numbered.nodes[swap_case.first]->get() == swap_case.first);
		CHECK(numbered.nodes[swap_case.second]->get() == swap_case.second);
	}
}

TEST_CASE("[List] Swapping the only two nodes") {
	NumberedList numbered(2);
	numbered.list.swap(numbered.list.front(), numbered.list.back());

	check_sequence(numbered.list, { 1, 0 });
	CHECK(numbered.list.front() == numbered.nodes[1]);
	CHECK(numbered.list.back() == numbered.nodes[0]);
}

TEST_CASE("[List] Swapping nodes that hold different types of value") {
	List<String> words;
	words.push_back("Still");
	List<String>::Element *second_word = words.push_back("waiting");
	List<String>::Element *third_word = words.push_back("for");
	words.push_back("Orblit.");
	words.swap(second_word, third_word);
	check_sequence(words, { "Still", "for", "waiting", "Orblit." });

	List<Variant> mixed;
	List<Variant>::Element *text_node = mixed.push_back(Variant("engine"));
	List<Variant>::Element *vector_node = mixed.push_back(Variant(Vector2(3, 4)));
	mixed.swap(text_node, vector_node);
	check_sequence(mixed, { Variant(Vector2(3, 4)), Variant("engine") });
}

struct LiveCounter {
	static inline int alive = 0;
	int id = 0;

	LiveCounter(int in_id) :
			id(in_id) { alive++; }
	LiveCounter(const LiveCounter &in_other) :
			id(in_other.id) { alive++; }
	LiveCounter &operator=(const LiveCounter &) = default;
	~LiveCounter() { alive--; }
	bool operator==(const LiveCounter &in_other) const { return id == in_other.id; }
};

TEST_CASE("[List] An erased value is destroyed at once, not when the node is reused") {
	List<LiveCounter> list;
	for (int i = 0; i < 20; i++) {
		list.push_back(LiveCounter(i));
	}
	CHECK(LiveCounter::alive == 20);

	list.pop_front();
	list.pop_back();
	CHECK(LiveCounter::alive == 18);

	list.clear();
	CHECK(LiveCounter::alive == 0);
}

TEST_CASE("[List] Queue use keeps the order after nodes are reused") {
	List<int> list;
	int next_in = 0;
	int next_out = 0;
	for (int i = 0; i < 5; i++) {
		list.push_back(next_in++);
	}
	for (int round = 0; round < 1000; round++) {
		CHECK(list.front()->get() == next_out);
		list.pop_front();
		next_out++;
		list.push_back(next_in++);
	}
	CHECK(list.size() == 5);

	// More erased nodes than the list keeps spare, then fill again.
	list.clear();
	for (int i = 0; i < 30; i++) {
		list.push_back(i);
	}
	for (int i = 0; i < 30; i++) {
		list.pop_front();
	}
	CHECK(list.is_empty());
	for (int i = 0; i < 30; i++) {
		list.push_front(i);
	}
	CHECK(list.size() == 30);
	CHECK(list.front()->get() == 29);
	CHECK(list.back()->get() == 0);
}

TEST_CASE("[List] Random access reaches both ends and the middle") {
	const NumberedList numbered(7);

	for (int i = 0; i < 7; i++) {
		CHECK(numbered.list.get(i) == i);
	}
}

TEST_CASE("[List] Assign from itself and from another list") {
	List<int> list{ 1, 2, 3 };
	List<int> &same = list;
	list = same;
	CHECK(list.size() == 3);

	List<int> other{ 9, 8 };
	list = other;
	CHECK(list.size() == 2);
	CHECK(list.get(0) == 9);
	CHECK(other.size() == 2);

	List<int> moved;
	moved = std::move(list);
	CHECK(moved.size() == 2);
	CHECK(list.is_empty());
}

TEST_CASE("[List] Transfer to back") {
	List<int> source{ 1, 2, 3 };
	List<int> target;

	source.front()->transfer_to_back(&target);
	source.front()->transfer_to_back(&target);

	CHECK(source.size() == 1);
	CHECK(source.front()->get() == 3);
	CHECK(target.size() == 2);
	CHECK(target.get(0) == 1);
	CHECK(target.get(1) == 2);

	target.front()->erase();
	CHECK(target.size() == 1);
	CHECK(target.front()->get() == 2);
}

TEST_CASE("[List] Erase of an element from another list is refused") {
	List<int> first{ 1 };
	List<int> second{ 2 };
	MUTE_ERROR_PRINTING
	CHECK_FALSE(first.erase(second.front()));
	UNMUTE_ERROR_PRINTING
	CHECK(first.size() == 1);
	CHECK(second.size() == 1);
}

} // namespace TestList
