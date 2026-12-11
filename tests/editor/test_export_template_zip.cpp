/**************************************************************************/
/*  test_export_template_zip.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_export_template_zip)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/export/export_template_zip.h"
#include "tests/test_utils.h"

namespace TestExportTemplateZip {

static Vector<uint8_t> to_bytes(const String &in_text) {
	CharString utf8 = in_text.utf8();
	Vector<uint8_t> bytes;
	bytes.resize(utf8.length());
	memcpy(bytes.ptrw(), utf8.get_data(), utf8.length());
	return bytes;
}

// Writes an archive with a version file, a template, a folder entry and a macOS junk file.
static String make_archive() {
	const String path = TestUtils::get_temp_path("export_template_zip_test.zip");
	Ref<FileAccess> io_file;
	zlib_filefunc_def io = zipio_create_io(&io_file);
	zipFile zip = zipOpen2(path.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &io);

	const struct {
		const char *name;
		const char *content;
		uLong mode;
	} entries[] = {
		{ "templates/version.txt", "2.2.4.stable", 0100644 },
		{ "templates/ios/ios.zip", "ios bytes", 0100755 },
		{ "templates/ios/", "", 040755 },
		{ "__MACOSX/templates/._version.txt", "junk", 0100644 },
	};
	for (const auto &entry : entries) {
		zip_fileinfo info = {};
		info.external_fa = entry.mode << 16;
		zipOpenNewFileInZip(zip, entry.name, &info, nullptr, 0, nullptr, 0, nullptr, Z_DEFLATED, Z_DEFAULT_COMPRESSION);
		const Vector<uint8_t> bytes = to_bytes(entry.content);
		zipWriteInFileInZip(zip, bytes.ptr(), bytes.size());
		zipCloseFileInZip(zip);
	}
	zipClose(zip, nullptr);
	return path;
}

TEST_CASE("[Editor][TemplateZipReader] A missing file does not open") {
	TemplateZipReader reader(TestUtils::get_temp_path("no_such_archive.zip"));
	CHECK_FALSE(reader.is_open());
}

TEST_CASE("[Editor][TemplateZipReader] The entries are listed in order") {
	const String path = make_archive();
	TemplateZipReader reader(path);
	REQUIRE(reader.is_open());

	Vector<String> names;
	for (bool has_entry = reader.first(); has_entry; has_entry = reader.next()) {
		TemplateZipReader::Entry entry;
		REQUIRE(reader.get_entry(entry));
		names.push_back(entry.path);
	}
	REQUIRE(names.size() == 4);
	CHECK(names[0] == "templates/version.txt");
	CHECK(names[1] == "templates/ios/ios.zip");
	CHECK(names[2] == "templates/ios/");
	CHECK(names[3] == "__MACOSX/templates/._version.txt");

	CHECK(reader.count_entries() == 4);
	DirAccess::remove_absolute(path);
}

TEST_CASE("[Editor][TemplateZipReader] An entry is read with its size and mode") {
	const String path = make_archive();
	TemplateZipReader reader(path);
	REQUIRE(reader.first());
	REQUIRE(reader.next());

	TemplateZipReader::Entry entry;
	REQUIRE(reader.get_entry(entry));
	CHECK(entry.path == "templates/ios/ios.zip");
	CHECK(entry.size == 9);
	CHECK(((entry.attributes >> 16) & 0x01FF) == 0755);

	Vector<uint8_t> data;
	CHECK(reader.read(data) == 9);
	CHECK(String::utf8((const char *)data.ptr(), data.size()) == "ios bytes");
	DirAccess::remove_absolute(path);
}

TEST_CASE("[Editor][TemplateZipReader] An extracted file is written and gets the stored mode") {
	const String target = TestUtils::get_temp_path("export_template_zip_extracted.bin");
	CHECK(write_extracted_file(target, to_bytes("payload"), (uint64_t)0100755 << 16));

	Ref<FileAccess> file = FileAccess::open(target, FileAccess::READ);
	REQUIRE(file.is_valid());
	CHECK(file->get_as_text() == "payload");
	file.unref();
#ifndef WINDOWS_ENABLED
	CHECK(FileAccess::get_unix_permissions(target) == 0755);
#endif
	DirAccess::remove_absolute(target);

	CHECK_FALSE(write_extracted_file(TestUtils::get_temp_path("no_such_folder/file.bin"), to_bytes("x"), 0));
}

TEST_CASE("[ZipIO] Only a name with a \"..\" part leads outside the target folder") {
	CHECK_FALSE(orblit_unzip_name_escapes("templates/ios/ios.zip"));
	CHECK_FALSE(orblit_unzip_name_escapes("/leading/slash"));
	CHECK_FALSE(orblit_unzip_name_escapes("dots..in/a..name"));
	CHECK(orblit_unzip_name_escapes(".."));
	CHECK(orblit_unzip_name_escapes("../up"));
	CHECK(orblit_unzip_name_escapes("a/../../up"));
	CHECK(orblit_unzip_name_escapes("..\\up"));
}

} //namespace TestExportTemplateZip

#endif // TOOLS_ENABLED
