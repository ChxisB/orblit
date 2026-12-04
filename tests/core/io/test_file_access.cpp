/**************************************************************************/
/*  test_file_access.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_file_access)

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/file_access_packed_byte_array.h"
#include "tests/test_utils.h"

namespace TestFileAccess {

static Ref<FileAccess> open_test_file(const char *in_name) {
	return FileAccess::open(TestUtils::get_data_path(in_name), FileAccess::READ);
}

// Reads the next CSV row and compares it with the expected fields.
static void check_csv_row(const Ref<FileAccess> &in_file, const String &in_delimiter, const Vector<String> &in_expected) {
	const Vector<String> row = in_file->get_csv_line(in_delimiter);
	CHECK(row.size() == in_expected.size());
	for (int i = 0; i < MIN(row.size(), in_expected.size()); i++) {
		CAPTURE(i);
		CHECK(row[i] == in_expected[i]);
	}
}

TEST_CASE("[FileAccess] CSV rows are split at the delimiter and quotes are removed") {
	const Ref<FileAccess> file = open_test_file("testdata.csv");
	CHECK(file.is_valid());
	if (file.is_null()) {
		return;
	}

	// The first row uses the default delimiter.
	const Vector<String> header = file->get_csv_line();
	CHECK(header == Vector<String>({ "Header 1", "Header 2", "Header 3", "Header 4" }));

	check_csv_row(file, ",", { "GOOD_MORNING", "Good Morning", "Guten Morgen", "Bonjour" });
	// An empty quoted field stays empty. A field of two doubled quotes is two quote characters.
	check_csv_row(file, ",", { "GOOD_EVENING", "Good Evening", "", "\"\"" });
	check_csv_row(file, ",",
			{ "Without quotes",
					"With, comma",
					"With \"inner\" quotes",
					"With \"inner\", quotes\",\" and comma",
					"With \"inner\nsplit\" quotes and\nline breaks",
					// The backslash and the n are two characters, not a line break.
					"With \\nnewline chars" });
	check_csv_row(file, "~", { "Some other", "delimiter", "should still work, shouldn't it?" });
	check_csv_row(file, "\t", { "What about", "tab separated", "lines, good?" });
}

// One file per line ending style. The text is the whole file.
struct LineEndingFile {
	const char *name;
	const char *text;
	Error error_after_last_line;
};

TEST_CASE("[FileAccess] text files are read the same with every line ending") {
	const LineEndingFile files[] = {
		{ "line_endings_lf.test.txt", "Hello darkness\nMy old friend\nI've come to talk\nWith you again\n", OK },
		{ "line_endings_crlf.test.txt", "Hello darkness\r\nMy old friend\r\nI've come to talk\r\nWith you again\r\n", OK },
		{ "line_endings_cr.test.txt", "Hello darkness\rMy old friend\rI've come to talk\rWith you again\r", OK },
		// This file has no newline after the last line, so reading it ends at the end of the file.
		{ "line_endings_mixed.test.txt", "Hello darkness\nMy old friend\r\nI've come to talk\rWith you again", ERR_FILE_EOF },
	};
	const char *lines[] = { "Hello darkness", "My old friend", "I've come to talk", "With you again" };

	for (const LineEndingFile &entry : files) {
		CAPTURE(entry.name);
		const Ref<FileAccess> file = open_test_file(entry.name);
		CHECK(file.is_valid());
		if (file.is_null()) {
			continue;
		}

		CHECK(file->get_as_utf8_string() == entry.text);
		file->seek(0);
		for (const char *line : lines) {
			CHECK(file->get_line() == line);
		}
		CHECK(file->get_error() == entry.error_after_last_line);
	}
}

// Writes a value in the byte order given and checks the file is byte for byte
// the same as the stored reference file.
template <class Store>
static void check_written_matches(const char *in_reference_name, bool in_big_endian, Store in_store) {
	const String reference_path = TestUtils::get_data_path(in_reference_name);
	const String written_path = reference_path + ".written";

	const Ref<FileAccess> output = FileAccess::open(written_path, FileAccess::WRITE);
	CHECK(output.is_valid());
	if (output.is_null()) {
		return;
	}
	output->set_big_endian(in_big_endian);
	in_store(output);
	output->close();

	CHECK(FileAccess::get_sha256(written_path) == FileAccess::get_sha256(reference_path));
	DirAccess::remove_file_or_error(written_path);
}

TEST_CASE("[FileAccess] floats are stored and read in both byte orders") {
	// The reference files hold 3.1415f as 0x40490E56 (big endian) and 0x560E4940 (little endian).
	const float value = 3.1415f;
	const struct {
		const char *file_name;
		bool big_endian;
	} orders[] = { { "floating_point_little_endian.bin", false }, { "floating_point_big_endian.bin", true } };

	for (const auto &order : orders) {
		CAPTURE(order.file_name);
		const Ref<FileAccess> input = open_test_file(order.file_name);
		CHECK(input.is_valid());
		if (input.is_valid()) {
			input->set_big_endian(order.big_endian);
			CHECK(input->get_float() == value);
		}
		check_written_matches(order.file_name, order.big_endian, [&](const Ref<FileAccess> &in_output) { in_output->store_float(value); });
	}
}

TEST_CASE("[FileAccess] half precision floats are stored and read in both byte orders") {
	// 0.33325195f in IEEE 754 half precision has sign 0, exponent 01101 and
	// fraction 0101010101. That is 0x3555 big endian and 0x5535 little endian.
	const float value = 0.33325195f;
	const struct {
		const char *file_name;
		bool big_endian;
	} orders[] = { { "half_precision_floating_point_little_endian.bin", false }, { "half_precision_floating_point_big_endian.bin", true } };

	for (const auto &order : orders) {
		CAPTURE(order.file_name);
		const Ref<FileAccess> input = open_test_file(order.file_name);
		CHECK(input.is_valid());
		if (input.is_valid()) {
			input->set_big_endian(order.big_endian);
			CHECK(input->get_half() == value);
		}
		check_written_matches(order.file_name, order.big_endian, [&](const Ref<FileAccess> &in_output) { in_output->store_half(value); });
	}
}

TEST_CASE("[FileAccess] a compressed file of exactly one block is read in full and in part") {
	const Ref<FileAccess> file = FileAccess::open_compressed(TestUtils::get_data_path("exactly_4096_bytes_fastlz.bin"), FileAccess::READ, FileAccess::COMPRESSION_FASTLZ);
	CHECK(file.is_valid());
	if (file.is_null()) {
		return;
	}

	// The stored data is all zeros. Asking for more than there is returns only what exists.
	PackedByteArray expected;
	expected.resize_initialized(4096);
	CHECK(file->get_buffer(4096 * 2) == expected);
	CHECK(file->eof_reached());

	file->seek(0);
	expected.resize_initialized(4095);
	CHECK(file->get_buffer(4095) == expected);
	CHECK_FALSE(file->eof_reached());
}

TEST_CASE("[FileAccess] a cut compressed file fails to read its last block") {
	const String whole = TestUtils::get_temp_path("whole.gcmp");
	const String cut = TestUtils::get_temp_path("cut.gcmp");
	PackedByteArray data;
	data.resize_initialized(10000);
	FileAccess::open_compressed(whole, FileAccess::WRITE)->store_buffer(data);
	PackedByteArray bytes = FileAccess::get_file_as_bytes(whole);
	bytes.resize(bytes.size() - 8);
	FileAccess::open(cut, FileAccess::WRITE)->store_buffer(bytes);

	const Ref<FileAccess> file = FileAccess::open_compressed(cut, FileAccess::READ);
	CHECK(file.is_valid());
	if (file.is_null()) {
		return;
	}
	MUTE_ERROR_PRINTING;
	CHECK(file->get_buffer(data.ptrw(), data.size()) != (uint64_t)data.size());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[FileAccess] reading a byte array at its end gives nothing") {
	Ref<FileAccessPackedByteArray> file;
	file.instantiate();
	file->open_custom(PackedByteArray({ 1, 2 }));
	uint8_t out[4] = {};
	CHECK(file->get_buffer(out, 2) == 2);
	MUTE_ERROR_PRINTING;
	CHECK(file->get_buffer(out, 4) == 0);
	UNMUTE_ERROR_PRINTING;
}

// The line-ending test file opened for reading, with its length in characters.
struct OpenedTextFile {
	Ref<FileAccess> file = open_test_file("line_endings_lf.test.txt");
	String text;
	int64_t length = 0;

	OpenedTextFile() {
		if (file.is_valid()) {
			text = file->get_as_utf8_string();
			length = text.length();
		}
	}
};

TEST_CASE("[FileAccess] seek moves the cursor to an absolute position, even past the end") {
	OpenedTextFile opened;
	CHECK(opened.file.is_valid());
	if (opened.file.is_null()) {
		return;
	}

	for (const int64_t position : { int64_t(0), int64_t(5), opened.length + 10 }) {
		opened.file->seek(position);
		CHECK(opened.file->get_position() == position);
	}
}

TEST_CASE("[FileAccess] seek_end counts back from the end of the file") {
	OpenedTextFile opened;
	CHECK(opened.file.is_valid());
	if (opened.file.is_null()) {
		return;
	}

	for (const int64_t offset : { int64_t(0), int64_t(1), int64_t(-1) }) {
		opened.file->seek_end(offset);
		CHECK(opened.file->get_position() == opened.length + offset);
	}

	opened.file->seek_end(-1);
	CHECK(opened.file->get_8() == uint8_t(opened.text[opened.length - 1]));
}

TEST_CASE("[FileAccess] seek_end to a position before the start leaves the cursor where it was") {
	OpenedTextFile opened;
	CHECK(opened.file.is_valid());
	if (opened.file.is_null()) {
		return;
	}

	opened.file->seek(5);
	opened.file->seek_end(-opened.length - 10);
	CHECK(opened.file->get_position() == 5);
}

} // namespace TestFileAccess
