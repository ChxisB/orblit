/**************************************************************************/
/*  test_android_export_helpers.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_android_export_helpers)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/marshalls.h"
#include "core/io/zip_io.h"
#include "tests/test_utils.h"

#include "platform/android/export/android_apk_zip.h"
#include "platform/android/export/android_arsc.h"
#include "platform/android/export/android_axml.h"
#include "platform/android/export/android_command_line.h"
#include "platform/android/export/android_device_info.h"
#include "platform/android/export/android_gradle_args.h"
#include "platform/android/export/android_launcher_icons.h"
#include "platform/android/export/android_package_names.h"
#include "platform/android/export/android_permissions.h"
#include "platform/android/export/android_theme_xml.h"

namespace TestAndroidExportHelpers {

void put_u16(Vector<uint8_t> &io_bytes, uint32_t in_value) {
	io_bytes.push_back(in_value & 0xff);
	io_bytes.push_back((in_value >> 8) & 0xff);
}

void put_u32(Vector<uint8_t> &io_bytes, uint32_t in_value) {
	put_u16(io_bytes, in_value & 0xffff);
	put_u16(io_bytes, in_value >> 16);
}

// A compiled resource table with one UTF-16 string pool, followed by the given bytes.
Vector<uint8_t> make_table(const Vector<String> &in_strings, const Vector<uint8_t> &in_rest) {
	Vector<uint8_t> offsets;
	Vector<uint8_t> data;
	for (const String &text : in_strings) {
		put_u32(offsets, data.size());
		put_u16(data, text.length());
		for (int i = 0; i < text.length(); i++) {
			put_u16(data, text[i]);
		}
		put_u16(data, 0);
	}
	Vector<uint8_t> table;
	put_u16(table, 2);
	put_u16(table, 12);
	put_u32(table, 0);
	put_u32(table, 1);
	put_u16(table, 1);
	put_u16(table, 28);
	put_u32(table, 28 + offsets.size() + data.size());
	put_u32(table, in_strings.size());
	put_u32(table, 0);
	put_u32(table, 0);
	put_u32(table, 28 + offsets.size());
	put_u32(table, 0);
	table.append_array(offsets);
	table.append_array(data);
	table.append_array(in_rest);
	encode_uint32(table.size(), table.ptrw() + 4);
	return table;
}

Vector<uint8_t> bytes_of(const char *in_text) {
	Vector<uint8_t> bytes;
	for (const char *at = in_text; *at; at++) {
		bytes.push_back(*at);
	}
	return bytes;
}

struct ZipEntryInfo {
	String name;
	int64_t data_offset = 0;
	bool stored = false;
	Vector<uint8_t> content;
};

Vector<ZipEntryInfo> read_zip(const String &in_path) {
	Vector<ZipEntryInfo> entries;
	Ref<FileAccess> file;
	zlib_filefunc_def io = zipio_create_io(&file);
	unzFile zip = unzOpen2(in_path.utf8().get_data(), &io);
	REQUIRE(zip);
	for (int status = unzGoToFirstFile(zip); status == UNZ_OK; status = unzGoToNextFile(zip)) {
		unz_file_info info;
		char name[256];
		REQUIRE(unzGetCurrentFileInfo(zip, &info, name, sizeof(name), nullptr, 0, nullptr, 0) == UNZ_OK);
		ZipEntryInfo entry;
		entry.name = String::utf8(name);
		entry.stored = info.compression_method == 0;

		int method;
		int level;
		unzOpenCurrentFile2(zip, &method, &level, 1);
		entry.data_offset = unzGetCurrentFileZStreamPos64(zip);
		unzCloseCurrentFile(zip);

		unzOpenCurrentFile(zip);
		entry.content.resize(info.uncompressed_size);
		unzReadCurrentFile(zip, entry.content.ptrw(), entry.content.size());
		unzCloseCurrentFile(zip);
		entries.push_back(entry);
	}
	unzClose(zip);
	return entries;
}

TEST_CASE("[AndroidExport] Package names are checked segment by segment") {
	CHECK(android_check_package_name("com.example.app").problem == AndroidPackageProblem::NONE);
	CHECK(android_check_package_name("").problem == AndroidPackageProblem::MISSING);
	CHECK(android_check_package_name("single").problem == AndroidPackageProblem::NO_SEPARATOR);
	CHECK(android_check_package_name("com..app").problem == AndroidPackageProblem::EMPTY_SEGMENT);
	CHECK(android_check_package_name("com.example.").problem == AndroidPackageProblem::EMPTY_SEGMENT);
	CHECK(android_check_package_name("com.1app").problem == AndroidPackageProblem::DIGIT_FIRST);
	CHECK(android_check_package_name("com._app").problem == AndroidPackageProblem::UNDERSCORE_FIRST);

	const AndroidPackageCheck bad = android_check_package_name("com.a-b");
	CHECK(bad.problem == AndroidPackageProblem::BAD_CHARACTER);
	CHECK(bad.character == '-');
}

TEST_CASE("[AndroidExport] A project name becomes a package segment") {
	CHECK(android_package_basename("My Game 2") == "mygame2");
	CHECK(android_package_basename("123abc") == "abc");
	CHECK(android_package_basename("a_b") == "a_b");
	CHECK(android_package_basename("") == "noname");
	CHECK(android_package_basename("!!!") == "noname");
}

TEST_CASE("[AndroidExport] Extra arguments are split on spaces and blanks are dropped") {
	const Vector<String> arguments = android_split_extra_args("  --one   --two=2  ");
	REQUIRE(arguments.size() == 2);
	CHECK(arguments[0] == "--one");
	CHECK(arguments[1] == "--two=2");
	CHECK(android_split_extra_args("   ").is_empty());
}

TEST_CASE("[AndroidExport] The command line file holds a count and length prefixed arguments") {
	CHECK(android_encode_command_line(Vector<String>()).is_empty());

	Vector<String> arguments;
	arguments.push_back("ab");
	arguments.push_back("");
	arguments.push_back("xyz");
	const Vector<uint8_t> encoded = android_encode_command_line(arguments);
	// The count, then "ab" and "xyz" with their lengths. The empty argument is counted only.
	REQUIRE(encoded.size() == 4 + (4 + 2) + (4 + 3));
	CHECK(decode_uint32(encoded.ptr()) == 3);
	CHECK(decode_uint32(encoded.ptr() + 4) == 2);
	CHECK(encoded[8] == 'a');
	CHECK(decode_uint32(encoded.ptr() + 10) == 3);
	CHECK(encoded[16] == 'z');
}

#ifndef ANDROID_ENABLED
TEST_CASE("[AndroidExport] Attached devices are read from the adb listing") {
	const Vector<String> serials = android_parse_adb_devices("List of devices attached\nemulator-5554\tdevice\nR58M123\tdevice\nABC\toffline\n\n");
	REQUIRE(serials.size() == 2);
	CHECK(serials[0] == "emulator-5554");
	CHECK(serials[1] == "R58M123");
	CHECK(android_parse_adb_devices("List of devices attached\n\n").is_empty());

	CHECK(android_same_serials(serials, serials));
	Vector<String> other = serials;
	other.write[1] = "other";
	CHECK_FALSE(android_same_serials(serials, other));
	other.remove_at(1);
	CHECK_FALSE(android_same_serials(serials, other));
}

TEST_CASE("[AndroidExport] Device properties become a name and a tooltip") {
	const String getprop =
			"[ro.product.model]: [Pixel 7]\n"
			"[ro.product.brand]: [google]\n"
			"[ro.build.version.sdk]: [34]\n"
			"[ro.product.cpu.abi]: [arm64-v8a]\n"
			"[ro.opengles.version]: [196609]\n"
			"[ro.build.display.id]: [TQ3A.230901]\n";
	const AndroidDeviceProps props = android_parse_device_props("R58M123", getprop);
	CHECK(props.has_model);
	CHECK(props.name == "Google Pixel 7");
	CHECK(props.api_level == 34);
	CHECK(props.architecture == "arm64-v8a");
	CHECK(props.description == "Device ID: R58M123\nCPU: arm64-v8a\nOpenGL: 3.0.1\nBuild: TQ3A.230901\n");

	CHECK_FALSE(android_parse_device_props("x", "[ro.product.brand]: [acme]\n").has_model);
}
#endif // ANDROID_ENABLED

TEST_CASE("[AndroidExport] Gradle arguments carry the build settings") {
	AndroidGradleBuild build;
	build.export_format = EXPORT_FORMAT_AAB;
	build.debug = true;
	build.clean = true;
	build.project_dir = "/build";
	build.package_name = "com.example.app";
	build.sign = true;
	const List<String> args = android_gradle_build_args(build);
	const List<String>::Element *first = args.front();
	CHECK(first->get() == "validateJavaVersion");
	CHECK(first->next()->get() == "clean");
	CHECK(first->next()->next()->get() == "bundleStandardDebug");
	CHECK(first->next()->next()->next()->get() == "-p");
	CHECK(args.find("-Pexport_package_name=com.example.app") != nullptr);
	CHECK(args.find("-Pperform_signing=true") != nullptr);
	CHECK(args.find("-Penable_minification=false") != nullptr);

	build.export_format = EXPORT_FORMAT_AAR;
	const List<String> aar_args = android_gradle_build_args(build);
	CHECK(aar_args.find(":fusedDepsLib:assemble") != nullptr);

	AndroidGradleCopy copy;
	copy.export_format = EXPORT_FORMAT_AAB;
	copy.export_directory = "/out";
	copy.export_filename = "game.aab";
	const List<String> copy_args = android_gradle_copy_args(copy);
	CHECK(copy_args.front()->get() == "copyAndRenameBinary");
	CHECK(copy_args.find("-Pexport_format=aab") != nullptr);
	CHECK(copy_args.find("-Pexport_path=file:/out") != nullptr);
	CHECK(copy_args.find("-Pexport_build_type=release") != nullptr);
	CHECK(copy_args.find("-p") == nullptr);

	const List<String> keystore = android_gradle_keystore_args(false, "a.keystore", "alias", "secret");
	CHECK(keystore.size() == 3);
	CHECK(keystore.front()->get() == "-Prelease_keystore_file=a.keystore");

	CHECK(android_export_extension(EXPORT_FORMAT_AAR) == "aar");
	CHECK(android_export_extension(EXPORT_FORMAT_AAB) == "aab");
	CHECK(android_export_extension(EXPORT_FORMAT_APK) == "apk");
	CHECK(android_export_extension(99) == "apk");
}

TEST_CASE("[AndroidExport] The permission list keeps its size and order") {
	const Vector<String> &names = android_known_permissions();
	REQUIRE(names.size() == 145);
	CHECK(names[0] == "ACCESS_CHECKIN_PROPERTIES");
	CHECK(names[names.size() - 1] == "WRITE_USER_DICTIONARY");
	CHECK(names.find("INTERNET") >= 0);
	CHECK(names.find("MANAGE_EXTERNAL_STORAGE") >= 0);
	for (const String &name : names) {
		CHECK_FALSE(name.is_empty());
		CHECK(name == name.to_upper());
	}
}

TEST_CASE("[AndroidExport] Launcher icon slots go from the largest density to the fallback") {
	const Vector<AndroidIconSlot> main_slots = android_icon_slots(AndroidIconKind::MAIN);
	REQUIRE(main_slots.size() == 6);
	CHECK(main_slots[0].path == "res/mipmap-xxxhdpi-v4/icon.webp");
	CHECK(main_slots[0].dimensions == 192);
	CHECK(main_slots[4].path == "res/mipmap-mdpi-v4/icon.webp");
	CHECK(main_slots[4].dimensions == 48);
	CHECK(main_slots[5].path == "res/mipmap/icon.webp");
	CHECK(main_slots[5].dimensions == 192);

	const Vector<AndroidIconSlot> layer_slots = android_icon_slots(AndroidIconKind::MONOCHROME);
	REQUIRE(layer_slots.size() == 6);
	CHECK(layer_slots[0].path == "res/mipmap-xxxhdpi-v4/icon_monochrome.webp");
	CHECK(layer_slots[0].dimensions == 432);
	CHECK(layer_slots[3].dimensions == 162);

	CHECK(android_icon_xml(false).find("monochrome") == -1);
	CHECK(android_icon_xml(true).find("@mipmap/icon_monochrome") != -1);
	CHECK(android_icon_xml(true).ends_with("</adaptive-icon>"));
}

TEST_CASE("[AndroidExport] An icon is scaled to the requested edge") {
	Ref<Image> source = Image::create_empty(40, 20, false, Image::FORMAT_RGBA8);
	source->fill(Color(1, 0, 0));
	const Vector<uint8_t> scaled = android_render_icon(source, 16);
	REQUIRE_FALSE(scaled.is_empty());

	Ref<Image> decoded;
	decoded.instantiate();
	REQUIRE(decoded->load_webp_from_buffer(scaled) == OK);
	CHECK(decoded->get_width() == 16);
	CHECK(decoded->get_height() == 16);
}

TEST_CASE("[AndroidExport] Compressed asset formats are stored") {
	const Vector<uint8_t> plain = bytes_of("hello world");
	CHECK(android_should_compress_asset("data/notes.txt", plain));
	CHECK_FALSE(android_should_compress_asset("art/icon.PNG", plain));
	CHECK_FALSE(android_should_compress_asset("music/theme.ogg", plain));
	CHECK_FALSE(android_should_compress_asset("tex/wall.ctex", plain));
	CHECK_FALSE(android_should_compress_asset("data/level.tres", bytes_of("RSCC....")));
	CHECK(android_should_compress_asset("data/level.tres", bytes_of("RSC")));
	CHECK(android_should_compress_asset("data/empty.bin", Vector<uint8_t>()));
}

TEST_CASE("[AndroidExport] Stored entries are padded to their alignment") {
	CHECK(android_zip_padding(0, false) == 0);
	CHECK(android_zip_padding(1, false) == 3);
	CHECK(android_zip_padding(4, false) == 0);
	CHECK(android_zip_padding(5, true) == 16384 - 5);
	CHECK(android_zip_padding(16384, true) == 0);
	CHECK(android_zip_padding(16385, true) == 16383);
}

TEST_CASE("[AndroidExport] Temporary files are removed when the holder goes away") {
	const String kept = TestUtils::get_temp_path("android_temp_kept.bin");
	const String removed = TestUtils::get_temp_path("android_temp_removed.bin");
	for (const String &path : { kept, removed }) {
		const Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(file.is_valid());
		file->store_8(1);
	}
	{
		AndroidTempFiles temporary_files;
		temporary_files.add(removed);
		temporary_files.add(removed + ".missing");
	}
	CHECK_FALSE(FileAccess::exists(removed));
	CHECK(FileAccess::exists(kept));
	DirAccess::remove_file_or_error(kept);
}

TEST_CASE("[AndroidExport] Aligning an APK keeps every entry and pads the stored ones") {
	const String unaligned_path = TestUtils::get_temp_path("android_unaligned.apk");
	const String aligned_path = TestUtils::get_temp_path("android_aligned.apk");

	Vector<uint8_t> shared_object;
	for (int i = 0; i < 100; i++) {
		shared_object.push_back(i);
	}
	{
		Ref<FileAccess> file;
		zlib_filefunc_def io = zipio_create_io(&file);
		zipFile zip = zipOpen2(unaligned_path.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &io);
		REQUIRE(zip);
		android_zip_write(zip, "a.txt", bytes_of("abc"), 0);
		android_zip_write(zip, "lib/arm64-v8a/libgame.so", shared_object, 0);
		android_zip_write(zip, "notes.txt", bytes_of("some text that deflates well well well well well"), Z_DEFLATED);
		android_zip_write(zip, "b.bin", bytes_of("12345"), 0);
		zipClose(zip, nullptr);
	}

	REQUIRE(android_align_apk(unaligned_path, aligned_path) == OK);
	const Vector<ZipEntryInfo> entries = read_zip(aligned_path);
	REQUIRE(entries.size() == 4);
	CHECK(entries[0].name == "a.txt");
	CHECK(entries[0].content == bytes_of("abc"));
	CHECK(entries[1].name == "lib/arm64-v8a/libgame.so");
	CHECK(entries[1].content == shared_object);
	CHECK(entries[1].data_offset % 16384 == 0);
	CHECK(entries[2].name == "notes.txt");
	CHECK_FALSE(entries[2].stored);
	CHECK(entries[2].content == bytes_of("some text that deflates well well well well well"));
	CHECK(entries[3].name == "b.bin");
	CHECK(entries[3].content == bytes_of("12345"));
	CHECK(entries[3].data_offset % 4 == 0);

	CHECK(android_align_apk(TestUtils::get_temp_path("android_missing.apk"), aligned_path) == ERR_FILE_NOT_FOUND);
	DirAccess::remove_file_or_error(unaligned_path);
	DirAccess::remove_file_or_error(aligned_path);
}

TEST_CASE("[AndroidExport] Resource table strings are read and replaced") {
	Vector<String> strings;
	strings.push_back("ab");
	strings.push_back("c");
	strings.push_back(U"\u20ac uro");
	const Vector<uint8_t> rest = bytes_of("REST-OF-TABLE");
	Vector<uint8_t> table = make_table(strings, rest);

	Vector<String> read;
	REQUIRE(android_arsc_read_strings(table, read) == AndroidArscStatus::OK);
	CHECK(read == strings);

	Vector<String> replacement;
	// The pool keeps its string count, so a replacement has as many strings as the table had.
	replacement.push_back("one");
	replacement.push_back("two words");
	replacement.push_back("");
	REQUIRE(android_arsc_replace_strings(table, replacement) == AndroidArscStatus::OK);
	CHECK(decode_uint32(table.ptr() + 4) == (uint32_t)table.size());
	CHECK(decode_uint32(table.ptr() + 16) % 4 == 0);
	CHECK((uint32_t)table.size() >= 12 + decode_uint32(table.ptr() + 16) + rest.size());
	CHECK(table.slice(table.size() - rest.size()) == rest);

	REQUIRE(android_arsc_read_strings(table, read) == AndroidArscStatus::OK);
	CHECK(read == replacement);
}

TEST_CASE("[AndroidExport] A cut resource table is refused instead of read past its end") {
	const Vector<uint8_t> table = make_table(Vector<String>({ "abc", "def" }), Vector<uint8_t>());
	Vector<String> read;
	for (int cut : { 0, 10, 39, 42, 45, 50, (int)table.size() - 3 }) {
		CAPTURE(cut);
		Vector<uint8_t> shortened = table.slice(0, cut);
		CHECK(android_arsc_read_strings(shortened, read) == AndroidArscStatus::TRUNCATED);
		CHECK(android_arsc_replace_strings(shortened, read) == AndroidArscStatus::TRUNCATED);
	}

	Vector<uint8_t> utf16;
	put_u16(utf16, 3);
	put_u16(utf16, 'a');
	put_u16(utf16, 0x20ac);
	String text;
	CHECK_FALSE(android_arsc_read_string(utf16, 0, false, text));
	put_u16(utf16, 'c');
	CHECK(android_arsc_read_string(utf16, 0, false, text));
	CHECK(text == U"a\u20acc");

	Vector<uint8_t> utf8;
	utf8.push_back(2);
	utf8.push_back(4);
	utf8.push_back('a');
	utf8.push_back(0xC3);
	utf8.push_back(0xA9);
	CHECK_FALSE(android_arsc_read_string(utf8, 0, true, text));
	utf8.push_back('z');
	CHECK(android_arsc_read_string(utf8, 0, true, text));
	CHECK(text == U"a\u00e9z");
}

TEST_CASE("[AndroidExport] A damaged manifest is refused instead of read past its end") {
	const AndroidManifestPatch patch;
	for (int size : { 0, 4, 8, 20, 64 }) {
		CAPTURE(size);
		Vector<uint8_t> manifest;
		manifest.resize(size);
		manifest.fill(0);
		CHECK(android_patch_manifest(manifest, patch) == AndroidAxmlStatus::TRUNCATED);
	}

	// A chunk that claims to be larger than the file.
	Vector<uint8_t> oversized;
	put_u32(oversized, 0x00080003);
	put_u32(oversized, 16);
	put_u32(oversized, 0x00010001);
	put_u32(oversized, 0x7fffffff);
	CHECK(android_patch_manifest(oversized, patch) == AndroidAxmlStatus::TRUNCATED);
}

TEST_CASE("[AndroidExport] Custom theme attributes go to the theme they name") {
	Dictionary custom;
	custom["android:windowBackground"] = "@color/bg";
	custom["[splash]windowSplashScreenBackground"] = "#112233";
	custom["[splash]postSplashScreenTheme"] = "@style/Other";
	AndroidThemeAttributes attributes;
	attributes.main_theme["android:windowBackground"] = "@color/first";
	// Both skipped keys print a warning, which this test does not need to see.
	MUTE_ERROR_PRINTING
	android_add_custom_theme_attributes(custom, attributes);
	UNMUTE_ERROR_PRINTING
	// The export owns the first value, so the custom one is skipped. The reserved splash key is skipped as well.
	CHECK(String(attributes.main_theme["android:windowBackground"]) == "@color/first");
	CHECK(attributes.splash_theme.size() == 1);
	CHECK(String(attributes.splash_theme["windowSplashScreenBackground"]) == "#112233");
}

TEST_CASE("[AndroidExport] Theme items are replaced inside the two export themes only") {
	PackedStringArray lines;
	lines.push_back("<resources>");
	lines.push_back("\t<style name=\"OrblitAppMainTheme\" parent=\"Theme.AppCompat\">");
	lines.push_back("\t\t<item name=\"old\">1</item>");
	lines.push_back("\t</style>");
	lines.push_back("\t<style name=\"Other\" parent=\"x\">");
	lines.push_back("\t\t<item name=\"keep\">2</item>");
	lines.push_back("\t</style>");
	lines.push_back("\t<style name=\"OrblitAppSplashTheme\" parent=\"Theme.SplashScreen\">");
	lines.push_back("\t</style>");
	lines.push_back("</resources>");

	AndroidThemeAttributes attributes;
	attributes.main_theme["a"] = "A";
	attributes.splash_theme["b"] = "B";
	const PackedStringArray result = android_inject_theme_items(lines, attributes);
	const String joined = String("\n").join(result);
	CHECK(joined.find("name=\"old\"") == -1);
	CHECK(joined.find("<item name=\"keep\">2</item>") != -1);
	CHECK(joined.find("<item name=\"a\">A</item>") != -1);
	CHECK(joined.find("<item name=\"b\">B</item>") != -1);
	CHECK(joined.find("<item name=\"a\">A</item>") < joined.find("name=\"Other\""));
	CHECK(joined.find("<item name=\"b\">B</item>") > joined.find("OrblitAppSplashTheme"));
}

} // namespace TestAndroidExportHelpers

#endif // TOOLS_ENABLED
