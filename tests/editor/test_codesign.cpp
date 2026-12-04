/**************************************************************************/
/*  test_codesign.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_codesign)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/plist.h"
#include "editor/export/codesign_requirements.h"
#include "editor/export/codesign_resources.h"
#include "tests/test_utils.h"

namespace TestCodesign {

static void append_words(PackedByteArray &r_bytes, const Vector<uint32_t> &in_words) {
	for (const uint32_t word : in_words) {
		for (int shift = 24; shift >= 0; shift -= 8) {
			r_bytes.push_back((word >> shift) & 0xFF);
		}
	}
}

TEST_CASE("[Editor][CodeSign] A requirement set reads as infix text") {
	PackedByteArray blob;
	// Set header and index, then one requirement: identifier "a.b" and anchor apple.
	append_words(blob, { 0xfade0c01, 52, 1, 3, 20 });
	append_words(blob, { 0xfade0c00, 32, 1, 6, 2, 3 });
	append_words(blob, { 0x612e6200, 3 });

	const Vector<String> lines = codesign_parse_requirements(blob);
	REQUIRE(lines.size() == 1);
	CHECK(lines[0] == "designated => (identifier \"a.b\" and anchor apple)");
}

// The date is 8 bytes, as Apple's csreq writes it.
TEST_CASE("[Editor][CodeSign] A date match counts from 2001") {
	PackedByteArray blob;
	// info[a] against one second past the epoch, or true.
	append_words(blob, { 0xfade0c01, 64, 1, 3, 20 });
	append_words(blob, { 0xfade0c00, 44, 1, 7, 0xA, 1 });
	append_words(blob, { 0x61000000, 9, 0, 1, 1 });

	const Vector<String> lines = codesign_parse_requirements(blob);
	REQUIRE(lines.size() == 1);
	CHECK(lines[0] == "designated => (info[a] = <2001-01-01 00:00:01 +0000> or true)");
}

TEST_CASE("[Editor][CodeSign] A damaged requirement set is refused without reading past it") {
	PackedByteArray blob;
	// An object identifier match whose key claims to be far longer than the blob.
	append_words(blob, { 0xfade0c01, 44, 1, 3, 20 });
	append_words(blob, { 0xfade0c00, 24, 1, 0xE, 0, 0xfffffff0 });

	MUTE_ERROR_PRINTING
	CHECK(codesign_parse_requirements(blob).is_empty());
	// A requirement that says it is longer than the set.
	blob.write[27] = 200;
	CHECK(codesign_parse_requirements(blob).is_empty());
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[Editor][CodeSign] A bundle seals its resources by the platform rules") {
	const String root = TestUtils::get_temp_path("codesign_bundle");
	DirAccess::make_dir_recursive_absolute(root.path_join("Resources/en.lproj"));
	DirAccess::make_dir_recursive_absolute(root.path_join("MacOS"));
	for (const char *name : { "Resources/a.txt", "Resources/en.lproj/b.txt", "Resources/.DS_Store", "MacOS/run.sh" }) {
		const Ref<FileAccess> file = FileAccess::open(root.path_join(name), FileAccess::WRITE);
		REQUIRE(file.is_valid());
		file->store_string("hello");
	}

	CodeSignResources resources(root, false);
	CHECK(resources.seal(String()));
	const String sealed = root.path_join("CodeResources.plist");
	REQUIRE(resources.save_to_file(sealed));

	PList plist;
	REQUIRE(plist.load_file(sealed));
	const Ref<PListNode> files = plist.get_root()->data_dict["files2"];
	REQUIRE(files.is_valid());
	CHECK_FALSE(files->data_dict.has("Resources/.DS_Store"));
	REQUIRE(files->data_dict.has("Resources/a.txt"));
	CHECK_FALSE(files->data_dict["Resources/a.txt"]->data_dict.has("optional"));
	CHECK(String(files->data_dict["Resources/a.txt"]->data_dict["hash2"]->data_string.get_data()).strip_edges() == "LPJNul+wow4m6DsqxbninhsWHlwfp0JecwQzYpOLmCQ=");
	REQUIRE(files->data_dict.has("Resources/en.lproj/b.txt"));
	CHECK(files->data_dict["Resources/en.lproj/b.txt"]->data_dict.has("optional"));
	// A script in a code folder is sealed by its hash, not by a signature it cannot have.
	REQUIRE(files->data_dict.has("MacOS/run.sh"));
	CHECK(files->data_dict["MacOS/run.sh"]->data_dict.has("hash2"));
}

} // namespace TestCodesign

#endif // TOOLS_ENABLED
