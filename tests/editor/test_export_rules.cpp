/**************************************************************************/
/*  test_export_rules.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_export_rules)

#ifdef TOOLS_ENABLED

#include "editor/export/export_rules.h"

namespace TestExportRules {

TEST_CASE("[Editor][Export] Padding reaches the next multiple of the alignment") {
	CHECK(ExportRules::padding_to(16, 0) == 0);
	CHECK(ExportRules::padding_to(16, 1) == 15);
	CHECK(ExportRules::padding_to(16, 16) == 0);
	CHECK(ExportRules::padding_to(4096, 4097) == 4095);
	CHECK(ExportRules::padding_to(16, (uint64_t(1) << 31) + 5) == 11);
}

TEST_CASE("[Editor][Export] A typed list drops space and blank items") {
	const Vector<String> items = ExportRules::split_list(" a, b c ,, ,d");
	REQUIRE(items.size() == 3);
	CHECK(items[0] == "a");
	CHECK(items[1] == "b c");
	CHECK(items[2] == "d");
	CHECK(ExportRules::split_list("").is_empty());
}

TEST_CASE("[Editor][Export] A filter matches with and without the res prefix") {
	CHECK(ExportRules::matches_any("res://data/notes.txt", { "data/*.txt" }));
	CHECK(ExportRules::matches_any("res://data/notes.txt", { "res://data/*" }));
	CHECK(ExportRules::matches_any("res://data/NOTES.TXT", { "*.csv", "*.txt" }));
	CHECK_FALSE(ExportRules::matches_any("res://data/notes.txt", { "*.csv" }));
	CHECK_FALSE(ExportRules::matches_any("res://data/notes.txt", {}));
}

TEST_CASE("[Editor][Export] The seed follows the element type") {
	const uint8_t unsigned_byte[1] = { 0xFF };
	const char signed_byte[1] = { char(-1) };
	CHECK(ExportRules::mix_seed(0, uint64_t(7)) == 7);
	CHECK(ExportRules::mix_seed(1, uint64_t(0)) == 33);
	CHECK(ExportRules::mix_seed(0, unsigned_byte, 1) == 0xFF);
	if (char(-1) < 0) {
		CHECK(ExportRules::mix_seed(0, signed_byte, 1) == ~uint64_t(0));
	}
}

TEST_CASE("[Editor][Export] The same seed gives the same 16 byte vector") {
	const Vector<uint8_t> first = ExportRules::iv_from_seed(1234);
	CHECK(first.size() == 16);
	CHECK(first == ExportRules::iv_from_seed(1234));
	CHECK(first != ExportRules::iv_from_seed(1235));
}

TEST_CASE("[Editor][Export] A remap file names the target in quotes") {
	const Vector<uint8_t> content = ExportRules::remap_file("res://a \"b\".scn");
	const String text = String::utf8((const char *)content.ptr(), content.size());
	CHECK(text == "[remap]\n\npath=\"res://a \\\"b\\\".scn\"\n");
}

TEST_CASE("[Editor][Export] SSH and SCP share their options but not the port flag") {
	const Vector<String> options = ExportRules::ssh_options("-P", "2222");
	REQUIRE(options.size() == 9);
	CHECK(options[0] == "-P");
	CHECK(options[1] == "2222");
	CHECK(options.has("BatchMode=yes"));
}

} // namespace TestExportRules

#endif // TOOLS_ENABLED
