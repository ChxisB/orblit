/**************************************************************************/
/*  test_vector.cpp                                                       */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vector)

#include "core/containers/vector.h"

namespace TestVector {

String describe(const Vector<int> &in_vector) {
	String text = "[";
	for (int i = 0; i < in_vector.size(); i++) {
		text += (i == 0 ? "" : ", ") + itos(in_vector[i]);
	}
	return text + "]";
}

void expect_contents(const Vector<int> &in_actual, std::initializer_list<int> in_expected) {
	const Vector<int> expected(in_expected);
	CHECK_MESSAGE(in_actual == expected, vformat("Holds %s, expected %s.", describe(in_actual), describe(expected)));
}

// The low `in_width` bytes of `in_bits`, least significant byte first.
PackedByteArray little_endian_bytes(uint64_t in_bits, int in_width) {
	PackedByteArray bytes;
	for (int i = 0; i < in_width; i++) {
		bytes.push_back(uint8_t((in_bits >> (8 * i)) & 0xFF));
	}
	return bytes;
}

PackedByteArray join_bytes(std::initializer_list<PackedByteArray> in_parts) {
	PackedByteArray joined;
	for (const PackedByteArray &part : in_parts) {
		joined.append_array(part);
	}
	return joined;
}

// The characters of `in_text` followed by the zero byte that ends each packed string.
PackedByteArray terminated_text_bytes(const char *in_text) {
	PackedByteArray bytes;
	for (const char *letter = in_text; *letter != '\0'; letter++) {
		bytes.push_back(uint8_t(*letter));
	}
	bytes.push_back(0);
	return bytes;
}

// IEEE 754 bit patterns of the values the packed array rows use.
constexpr uint64_t kAllOnes = ~uint64_t(0);
constexpr uint64_t kSingleOne = 0x3F800000;
constexpr uint64_t kSingleMinusOne = 0xBF800000;
constexpr uint64_t kSingleLarge = 0x6B256FA6; // 200e24.
constexpr uint64_t kDoubleOne = 0x3FF0000000000000;
constexpr uint64_t kDoubleMinusOne = 0xBFF0000000000000;
constexpr uint64_t kDoubleLarge = 0x4564ADF4B7320335; // 200e24.

// Vector2, Vector3 and Vector4 hold `real_t` values, which are 4 or 8 bytes wide.
constexpr int kRealWidth = sizeof(real_t);
constexpr uint64_t kRealOne = kRealWidth == 8 ? kDoubleOne : kSingleOne;
constexpr uint64_t kRealMinusOne = kRealWidth == 8 ? kDoubleMinusOne : kSingleMinusOne;

PackedByteArray real_bytes(uint64_t in_bits) {
	return little_endian_bytes(in_bits, kRealWidth);
}

PackedByteArray four_bytes(uint64_t in_bits) {
	return little_endian_bytes(in_bits, 4);
}

PackedByteArray eight_bytes(uint64_t in_bits) {
	return little_endian_bytes(in_bits, 8);
}

TEST_CASE("[Vector] List initialization") {
	const Vector<int> vector{ 0, 1, 2, 3, 4 };
	expect_contents(vector, { 0, 1, 2, 3, 4 });
}

TEST_CASE("[Vector] Push back and append add at the end") {
	Vector<int> vector;
	for (int value = 0; value < 4; value++) {
		vector.push_back(value);
	}
	// `append` is another name for `push_back`.
	vector.append(4);
	expect_contents(vector, { 0, 1, 2, 3, 4 });
}

TEST_CASE("[Vector] Append array adds another vector's elements") {
	Vector<int> vector{ 1, 2 };
	const Vector<int> other{ 128, 129 };
	vector.append_array(other);
	expect_contents(vector, { 1, 2, 128, 129 });
}

TEST_CASE("[Vector] Insert places an element at an index") {
	Vector<int> vector;
	vector.insert(0, 2);
	expect_contents(vector, { 2 });
	vector.insert(0, 8);
	expect_contents(vector, { 8, 2 });
	vector.insert(2, 5);
	expect_contents(vector, { 8, 2, 5 });
	vector.insert(1, 5);
	expect_contents(vector, { 8, 5, 2, 5 });
	vector.insert(0, -2);
	expect_contents(vector, { -2, 8, 5, 2, 5 });
}

TEST_CASE("[Vector] Ordered insert keeps the elements sorted") {
	Vector<int> vector;
	for (const int value : { 2, 8, 5, 5, -2 }) {
		vector.ordered_insert(value);
	}
	expect_contents(vector, { -2, 2, 5, 5, 8 });
}

TEST_CASE("[Vector] Ordered insert and insert can be mixed") {
	Vector<int> vector;
	vector.ordered_insert(2);
	vector.ordered_insert(8);
	vector.insert(0, 5);
	vector.ordered_insert(5);
	vector.insert(1, -2);
	expect_contents(vector, { 5, -2, 2, 5, 8 });
}

TEST_CASE("[Vector] A large vector can be filled, edited and cleared") {
	constexpr int kCount = 1'000'000;
	constexpr int kFill = 0x60d07;
	Vector<int> vector;
	vector.resize(kCount);
	vector.fill(kFill);

	vector.write[200] = 0;
	CHECK(vector.size() == kCount);
	CHECK(vector[0] == kFill);
	CHECK(vector[200] == 0);
	CHECK(vector[kCount / 2 - 1] == kFill);
	CHECK(vector[kCount - 1] == kFill);

	vector.remove_at(200);
	CHECK(vector.size() == kCount - 1);
	CHECK(vector[200] == kFill);

	vector.clear();
	CHECK(vector.size() == 0);
}

TEST_CASE("[Vector] A copy or a duplicate leaves the original unchanged") {
	const Vector<int> original{ 0, 1, 2, 3, 4 };

	Vector<int> copy = Vector<int>(original);
	copy.remove_at(0);
	expect_contents(copy, { 1, 2, 3, 4 });
	expect_contents(original, { 0, 1, 2, 3, 4 });

	Vector<int> duplicate = original.duplicate();
	duplicate.remove_at(0);
	expect_contents(duplicate, { 1, 2, 3, 4 });
	expect_contents(original, { 0, 1, 2, 3, 4 });
}

TEST_CASE("[Vector] Get and set") {
	Vector<int> vector{ 0, 1, 2, 3, 4 };

	CHECK(vector.get(0) == 0);
	CHECK(vector.get(1) == 1);
	vector.set(2, 256);
	CHECK(vector.get(2) == 256);
	CHECK(vector.get(3) == 3);

	// Setting past the end is an error, but it must not crash or change anything.
	MUTE_ERROR_PRINTING;
	vector.set(6, 500);
	UNMUTE_ERROR_PRINTING;
	expect_contents(vector, { 0, 1, 256, 3, 4 });
}

TEST_CASE("[Vector] Packed arrays turn into bytes through a variant call") {
	struct Row {
		Variant packed;
		PackedByteArray expected;
	};
	const Row rows[] = {
		{ PackedInt32Array{ 0, -1, 2008 }, join_bytes({ four_bytes(0), four_bytes(kAllOnes), four_bytes(2008) }) },
		{ PackedInt32Array(), PackedByteArray() },
		{ PackedInt64Array{ 0, -1, 2008 }, join_bytes({ eight_bytes(0), eight_bytes(kAllOnes), eight_bytes(2008) }) },
		{ PackedInt64Array(), PackedByteArray() },
		{ PackedFloat32Array{ 0.0, -1.0, 200e24 }, join_bytes({ four_bytes(0), four_bytes(kSingleMinusOne), four_bytes(kSingleLarge) }) },
		{ PackedFloat32Array(), PackedByteArray() },
		{ PackedFloat64Array{ 0.0, -1.0, 200e24 }, join_bytes({ eight_bytes(0), eight_bytes(kDoubleMinusOne), eight_bytes(kDoubleLarge) }) },
		{ PackedFloat64Array(), PackedByteArray() },
		{ PackedStringArray{ "test", "string" }, join_bytes({ terminated_text_bytes("test"), terminated_text_bytes("string") }) },
		{ PackedStringArray(), PackedByteArray() },
		{ PackedStringArray{ "", "test" }, join_bytes({ terminated_text_bytes(""), terminated_text_bytes("test") }) },
		{ PackedVector2Array{ Vector2(), Vector2(1, -1) }, join_bytes({ real_bytes(0), real_bytes(0), real_bytes(kRealOne), real_bytes(kRealMinusOne) }) },
		{ PackedVector2Array(), PackedByteArray() },
		{ PackedVector3Array{ Vector3(), Vector3(1, 1, -1) }, join_bytes({ real_bytes(0), real_bytes(0), real_bytes(0), real_bytes(kRealOne), real_bytes(kRealOne), real_bytes(kRealMinusOne) }) },
		{ PackedVector3Array(), PackedByteArray() },
		// A default color is opaque black. Colors always use single precision.
		{ PackedColorArray{ Color(), Color(1, 1, 1) }, join_bytes({ four_bytes(0), four_bytes(0), four_bytes(0), four_bytes(kSingleOne), four_bytes(kSingleOne), four_bytes(kSingleOne), four_bytes(kSingleOne), four_bytes(kSingleOne) }) },
		{ PackedColorArray(), PackedByteArray() },
		{ PackedVector4Array{ Vector4(), Vector4(1, -1, 1, -1) }, join_bytes({ real_bytes(0), real_bytes(0), real_bytes(0), real_bytes(0), real_bytes(kRealOne), real_bytes(kRealMinusOne), real_bytes(kRealOne), real_bytes(kRealMinusOne) }) },
		{ PackedVector4Array(), PackedByteArray() },
	};

	for (const Row &row : rows) {
		Variant packed = row.packed;
		const String type_name = Variant::get_type_name(packed.get_type());
		Variant result;
		Callable::CallError error;
		packed.callp("to_byte_array", nullptr, 0, result, error);
		CHECK_MESSAGE(error.error == Callable::CallError::CALL_OK, vformat("The call on %s failed.", type_name));
		CHECK_MESSAGE(result.get_type() == Variant::PACKED_BYTE_ARRAY, vformat("The call on %s did not return bytes.", type_name));
		CHECK_MESSAGE(result.operator PackedByteArray() == row.expected, vformat("The bytes of %s do not match.", type_name));
	}
}

TEST_CASE("[Vector] Integers turn into little endian bytes") {
	const Vector<int> vector{ 0, -1, 2008, 999999999 };
	const PackedByteArray expected = join_bytes({ four_bytes(0), four_bytes(kAllOnes), four_bytes(2008), four_bytes(999999999) });
	CHECK(vector.to_byte_array() == expected);
}

TEST_CASE("[Vector] Slice takes a range counted from either end") {
	const Vector<int> vector{ 0, 1, 2, 3, 4 };

	struct Row {
		int begin;
		int end;
		Vector<int> expected;
	};
	const Row rows[] = {
		{ 0, 0, {} },
		{ 1, 3, { 1, 2 } },
		{ 1, -1, { 1, 2, 3 } },
		{ 2, -2, { 2 } },
		// An end past the last element stops at the last element.
		{ 2, 42, { 2, 3, 4 } },
	};
	for (const Row &row : rows) {
		const Vector<int> slice = vector.slice(row.begin, row.end);
		CHECK_MESSAGE(slice == row.expected, vformat("Slice from %d to %d holds %s.", row.begin, row.end, describe(slice)));
	}

	expect_contents(vector.slice(3), { 3, 4 });
	expect_contents(vector.slice(-2), { 3, 4 });

	// A start after the end is an error and gives an empty vector.
	MUTE_ERROR_PRINTING;
	const Vector<int> inverted = vector.slice(5, 1);
	UNMUTE_ERROR_PRINTING;
	CHECK(inverted.size() == 0);
}

TEST_CASE("[Vector] Find and has look values up") {
	const Vector<int> vector{ 3, 1, 4, 0, 2 };

	struct Row {
		int value;
		int index;
	};
	const Row rows[] = { { 3, 0 }, { 1, 1 }, { 4, 2 }, { 0, 3 }, { 2, 4 }, { -1, -1 }, { 5, -1 } };
	for (const Row &row : rows) {
		CHECK_MESSAGE(vector.find(row.value) == row.index, vformat("Value %d was found at %d, expected %d.", row.value, vector.find(row.value), row.index));
		CHECK_MESSAGE(vector.has(row.value) == (row.index != -1), vformat("has(%d) disagrees with find.", row.value));
	}
}

TEST_CASE("[Vector] Remove at shifts the later elements down") {
	Vector<int> vector{ 0, 1, 2, 3, 4 };

	vector.remove_at(0);
	expect_contents(vector, { 1, 2, 3, 4 });
	vector.remove_at(2);
	expect_contents(vector, { 1, 2, 4 });
	vector.remove_at(1);
	expect_contents(vector, { 1, 4 });
	vector.remove_at(0);
	expect_contents(vector, { 4 });
}

TEST_CASE("[Vector] Values removed by their found index are gone and the rest stay") {
	Vector<int> vector{ 0, 1, 2, 3, 4 };
	CHECK(vector.size() == 5);

	const int removal_order[] = { 0, 3, 2, 4 };
	int still_present = 5;
	for (const int removed : removal_order) {
		vector.remove_at(vector.find(removed));
		still_present--;
		CHECK(vector.size() == still_present);
		CHECK(vector.find(removed) == -1);
	}

	CHECK_MESSAGE(vector.find(1) != -1, "The one value never removed must remain.");
	vector.remove_at(0);
	CHECK(vector.is_empty());
}

TEST_CASE("[Vector] Erase removes the first matching value") {
	Vector<int> vector{ 1, 3, 0, 2, 4 };
	CHECK(vector.find(2) == 3);

	vector.erase(2);

	CHECK(vector.find(2) == -1);
	expect_contents(vector, { 1, 3, 0, 4 });
}

TEST_CASE("[Vector] Size follows resize, removal and clear") {
	Vector<int> vector;
	CHECK(vector.is_empty());
	CHECK(vector.size() == 0);

	vector.resize(10);
	CHECK(vector.size() == 10);
	vector.resize(5);
	CHECK(vector.size() == 5);

	for (int removed = 0; removed < 3; removed++) {
		vector.remove_at(0);
	}
	CHECK(vector.size() == 2);

	vector.clear();
	CHECK(vector.size() == 0);
	CHECK(vector.is_empty());

	for (int added = 1; added <= 4; added++) {
		vector.push_back(0);
		CHECK(vector.size() == added);
	}
}

TEST_CASE("[Vector] Sort puts integers in ascending order") {
	Vector<int> vector{ 2, 8, -4, 5 };
	vector.sort();
	expect_contents(vector, { -4, 2, 5, 8 });
}

TEST_CASE("[Vector] Custom sort can compare strings in natural order without case") {
	Vector<String> vector{ "world", "World", "Hello", "10Hello", "12Hello", "01Hello", "1Hello", ".Hello" };
	vector.sort_custom<NaturalNoCaseComparator>();

	const Vector<String> expected{ ".Hello", "01Hello", "1Hello", "10Hello", "12Hello", "Hello", "world", "World" };
	REQUIRE(vector.size() == expected.size());
	for (int i = 0; i < expected.size(); i++) {
		CHECK_MESSAGE(vector[i] == expected[i], vformat("Position %d holds %s, expected %s.", i, vector[i], expected[i]));
	}
}

TEST_CASE("[Vector] Binary search returns the index before or after equal values") {
	const Vector<int> vector{ 1, 2, 3, 5, 8 };

	struct Row {
		int value;
		bool before;
		int index;
	};
	// The value sits at index 1 for 2 and index 3 for 5, so "after" is one past it.
	const Row rows[] = { { 2, true, 1 }, { 2, false, 2 }, { 5, true, 3 }, { 5, false, 4 } };
	for (const Row &row : rows) {
		const int found = vector.bsearch(row.value, row.before);
		CHECK_MESSAGE(found == row.index, vformat("Searching %d (before: %s) gave %d, expected %d.", row.value, row.before, found, row.index));
	}
}

TEST_CASE("[Vector] Vectors compare by their elements") {
	const Vector<int> vector{ 2, 8, -4, 5 };
	Vector<int> other{ 2, 8, -4, 5 };

	CHECK(vector == other);

	other.push_back(10);
	CHECK(vector != other);
}

// An element that points back at the vector holding it. The vector must already hide
// its storage while it destroys its elements, so the pointer never sees freed memory.
// Only the destructor is written. Copy and move stay the defaults the vector needs.
struct BackPointerElement {
	Vector<BackPointerElement> *owner = nullptr;
	bool is_destructing = false;

	~BackPointerElement() {
		if (is_destructing) {
			CHECK_NE(owner, nullptr);
			CHECK_EQ(owner->ptr(), nullptr);
		}
	}
};

// Address sanitizer rightly reports use after poison here, so the case is left out of those builds.
#ifndef ASAN_ENABLED
TEST_CASE("[Vector] An element may point back at its vector while the vector is destroyed") {
	Vector<BackPointerElement> vector;
	vector.resize(1);
	vector.ptrw()[0] = BackPointerElement{ &vector };
	vector.ptrw()[0].is_destructing = true;
	// The vector leaves scope here and destroys the element.
}
#endif

} // namespace TestVector
