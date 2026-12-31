/**************************************************************************/
/*  test_editor_file_system_units.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_file_system_units)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_uid.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_cache.h"
#include "editor/file_system/editor_file_system_import_info.h"
#include "editor/file_system/editor_file_system_import_writer.h"
#include "editor/file_system/editor_file_system_rules.h"
#include "editor/file_system/editor_file_system_support.h"
#include "tests/test_utils.h"

namespace TestEditorFileSystemUnits {

using namespace EditorFileSystemImportInfo;

String make_folder(const String &name) {
	const String folder = TestUtils::get_temp_path(name);
	DirAccess::make_dir_recursive_absolute(folder);
	return folder;
}

void write_text(const String &path, const String &text) {
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(text);
}

TEST_CASE("[Editor][FileSystem] The files on disk are found before a scan, without the folders a scan skips") {
	const String folder = make_folder("files_on_disk");
	for (const String &name : { String("levels"), String("build"), String("other"), String(".hidden") }) {
		DirAccess::make_dir_recursive_absolute(folder.path_join(name));
	}
	write_text(folder.path_join("main.oscn"), "");
	write_text(folder.path_join("levels/one.oscn"), "");
	write_text(folder.path_join("levels/notes.txt"), "");
	write_text(folder.path_join("build/.oignore"), "");
	write_text(folder.path_join("build/copy.oscn"), "");
	write_text(folder.path_join("other/project.orblit"), "");
	write_text(folder.path_join("other/main.oscn"), "");
	write_text(folder.path_join(".hidden/secret.oscn"), "");

	const String before = TestProjectSettingsInternalsAccessor::resource_path();
	TestProjectSettingsInternalsAccessor::resource_path() = folder;
	const Vector<String> found = EditorFileSystem::find_files_on_disk("oscn");
	TestProjectSettingsInternalsAccessor::resource_path() = before;

	REQUIRE(found.size() == 2);
	CHECK(found[0] == "res://main.oscn");
	CHECK(found[1] == "res://levels/one.oscn");
}

EditorFileSystemCacheEntry sample_entry() {
	EditorFileSystemCacheEntry entry;
	entry.type = "CompressedTexture2D";
	entry.resource_script_class = "Hero";
	entry.uid = 123456;
	entry.modification_time = 1700000000;
	entry.import_modification_time = 1700000100;
	entry.import_valid = true;
	entry.import_group_file = "res://group.bin";
	entry.import_md5 = "abc123";
	entry.import_dest_paths = { "res://.orblit/imported/a.ctex", "res://.orblit/imported/b.ctex" };
	entry.deps = { "res://x.png", "uid://abc::Texture2D::res://y.png" };
	entry.class_info.name = "Hero";
	entry.class_info.extends = "Entity";
	entry.class_info.icon_path = "res://icon.svg";
	entry.class_info.is_abstract = true;
	entry.class_info.is_tool = false;
	return entry;
}

TEST_CASE("[Editor][FileSystemCache] A file line reads back what it was written from") {
	const EditorFileSystemCacheEntry entry = sample_entry();
	const String line = EditorFileSystemCache::file_line("hero.png", entry);

	String path;
	EditorFileSystemCacheEntry read;
	REQUIRE(EditorFileSystemCache::read_file_line(line, "res://art/", path, read));
	CHECK(path == "res://art/hero.png");
	CHECK(read.type == StringName("CompressedTexture2D"));
	CHECK(read.resource_script_class == "Hero");
	CHECK(read.uid == 123456);
	CHECK(read.modification_time == 1700000000);
	CHECK(read.import_modification_time == 1700000100);
	CHECK(read.import_valid);
	CHECK(read.import_group_file == "res://group.bin");
	CHECK(read.import_md5 == "abc123");
	CHECK(read.import_dest_paths == entry.import_dest_paths);
	CHECK(read.class_info.name == "Hero");
	CHECK(read.class_info.extends == "Entity");
	CHECK(read.class_info.icon_path == "res://icon.svg");
	CHECK(read.class_info.is_abstract);
	CHECK_FALSE(read.class_info.is_tool);
}

TEST_CASE("[Editor][FileSystemCache] Dependencies that hold the column separator stay whole") {
	const EditorFileSystemCacheEntry entry = sample_entry();
	String path;
	EditorFileSystemCacheEntry read;
	REQUIRE(EditorFileSystemCache::read_file_line(EditorFileSystemCache::file_line("a.oscn", entry), "res://", path, read));
	REQUIRE(read.deps.size() == 2);
	CHECK(read.deps[1] == "uid://abc::Texture2D::res://y.png");
}

TEST_CASE("[Editor][FileSystemCache] A type without a script class has no slash in its column") {
	EditorFileSystemCacheEntry entry = sample_entry();
	entry.resource_script_class = "";
	const String line = EditorFileSystemCache::file_line("a.png", entry);
	CHECK(line.begins_with("a.png::CompressedTexture2D::123456::"));

	String path;
	EditorFileSystemCacheEntry read;
	REQUIRE(EditorFileSystemCache::read_file_line(line, "res://", path, read));
	CHECK(read.resource_script_class.is_empty());
}

TEST_CASE("[Editor][FileSystemCache] Short or damaged file lines are refused") {
	String path;
	EditorFileSystemCacheEntry read;
	CHECK_FALSE(EditorFileSystemCache::read_file_line("a.png::Type::1", "res://", path, read));
	// The columns are all there, but the class column lacks its seven parts.
	CHECK_FALSE(EditorFileSystemCache::read_file_line("a.png::Type::1::2::3::1::::<><>::", "res://", path, read));
}

TEST_CASE("[Editor][FileSystemCache] A directory line carries the path and the time") {
	const String line = EditorFileSystemCache::directory_line("res://art/", 42);
	CHECK(line == "::res://art/::42");
	CHECK(EditorFileSystemCache::is_directory_line(line));
	CHECK_FALSE(EditorFileSystemCache::is_directory_line("a.png::Type"));

	String path;
	REQUIRE(EditorFileSystemCache::read_directory_line(line, path));
	CHECK(path == "res://art/");
	CHECK_FALSE(EditorFileSystemCache::read_directory_line("::res://art/", path));
}

TEST_CASE("[Editor][FileSystemRules] Cached times are trusted only when both match") {
	using EditorFileSystemRules::FileTimes;
	CHECK_FALSE(EditorFileSystemRules::times_differ({ 10, 20 }, { 10, 20 }));
	CHECK(EditorFileSystemRules::times_differ({ 10, 20 }, { 11, 20 }));
	CHECK(EditorFileSystemRules::times_differ({ 10, 20 }, { 10, 21 }));
}

TEST_CASE("[Editor][FileSystemRules] Import extensions match the end of the name without regard to case") {
	HashSet<String> extensions;
	extensions.insert(".png");
	extensions.insert(".wav");
	CHECK(EditorFileSystemRules::has_import_extension("hero.PNG", extensions));
	CHECK(EditorFileSystemRules::has_import_extension("a/b/music.wav", extensions));
	CHECK_FALSE(EditorFileSystemRules::has_import_extension("notes.txt", extensions));
	CHECK_FALSE(EditorFileSystemRules::has_import_extension("png", extensions));
}

TEST_CASE("[Editor][FileSystemRules] A type the loaders cannot name falls back to the listed extensions") {
	HashSet<String> text_extensions;
	text_extensions.insert("md");
	HashSet<String> other_extensions;
	other_extensions.insert("bin");
	using EditorFileSystemRules::type_or_fallback;

	CHECK(type_or_fallback("Prefab", "md", text_extensions, other_extensions) == StringName("Prefab"));
	CHECK(type_or_fallback("", "md", text_extensions, other_extensions) == StringName("TextFile"));
	CHECK(type_or_fallback("", "bin", text_extensions, other_extensions) == StringName("OtherFile"));
	CHECK(type_or_fallback("", "xyz", text_extensions, other_extensions).is_empty());
}

TEST_CASE("[Editor][FileSystemRules] Missing outputs are noticed") {
	const String folder = make_folder("efs_rules_missing");
	write_text(folder.path_join("here.txt"), "x");
	CHECK_FALSE(EditorFileSystemRules::any_missing({ folder.path_join("here.txt") }));
	CHECK(EditorFileSystemRules::any_missing({ folder.path_join("here.txt"), folder.path_join("gone.txt") }));
	CHECK_FALSE(EditorFileSystemRules::any_missing({}));
}

struct Named {
	String name;
};

TEST_CASE("[Editor][FileSystemSupport] Sorted insertion ignores case and puts equal names last") {
	Named first{ "alpha" };
	Named third{ "Charlie" };
	Named second{ "bravo" };
	Named duplicate{ "ALPHA" };
	const auto name_of = [](const Named *item) { return item->name; };

	Vector<Named *> items;
	CHECK(EditorFileSystemSupport::insert_sorted(items, &third, third.name, name_of) == 0);
	CHECK(EditorFileSystemSupport::insert_sorted(items, &first, first.name, name_of) == 0);
	CHECK(EditorFileSystemSupport::insert_sorted(items, &second, second.name, name_of) == 1);
	CHECK(EditorFileSystemSupport::insert_sorted(items, &duplicate, duplicate.name, name_of) == 1);
	REQUIRE(items.size() == 4);
	CHECK(items[0] == &first);
	CHECK(items[1] == &duplicate);
	CHECK(items[2] == &second);
	CHECK(items[3] == &third);
}

TEST_CASE("[Editor][FileSystemSupport] Plain types and passive importers are named exactly") {
	CHECK(EditorFileSystemSupport::is_plain_type("TextFile"));
	CHECK(EditorFileSystemSupport::is_plain_type("OtherFile"));
	CHECK_FALSE(EditorFileSystemSupport::is_plain_type("Prefab"));
	CHECK(EditorFileSystemSupport::is_passive_importer("keep"));
	CHECK(EditorFileSystemSupport::is_passive_importer("skip"));
	CHECK_FALSE(EditorFileSystemSupport::is_passive_importer("texture"));
}

TEST_CASE("[Editor][FileSystemSupport] Binding an uid moves it to the new path") {
	ResourceUID *registry = ResourceUID::get_singleton();
	const ResourceUID::ID uid = registry->create_id_for_path("res://efs_support_a.txt");
	EditorFileSystemSupport::bind_uid(uid, "res://efs_support_a.txt");
	CHECK(registry->get_id_path(uid) == "res://efs_support_a.txt");
	EditorFileSystemSupport::bind_uid(uid, "res://efs_support_b.txt");
	CHECK(registry->get_id_path(uid) == "res://efs_support_b.txt");
	registry->remove_id(uid);
}

TEST_CASE("[Editor][FileSystemImportInfo] The settings file gives outputs, importer and sources") {
	const String folder = make_folder("efs_import_info_read");
	const String source = folder.path_join("hero.png");
	write_text(source + ".import", "[remap]\n\nimporter=\"texture\"\nimporter_version=3\ntype=\"CompressedTexture2D\"\nuid=\"uid://abc\"\n"
								   "path=\"res://.orblit/imported/hero.ctex\"\nmetadata={\n\"vram_texture\": false\n}\n\n"
								   "[deps]\n\nfiles=[\"res://.orblit/imported/extra.bin\"]\n\nsource_file=\"res://hero.png\"\n"
								   "dest_files=[\"res://.orblit/imported/hero.ctex\"]\n\n[params]\n\ncompress/mode=0\n");

	const ImportSummary summary = read_import_file(source);
	REQUIRE(summary.status == ReadStatus::READ);
	CHECK(summary.importer == "texture");
	CHECK(summary.version == 3);
	CHECK(summary.has_uid);
	CHECK(summary.source_file == "res://hero.png");
	REQUIRE(summary.output_paths.size() == 2);
	CHECK(summary.output_paths[0] == "res://.orblit/imported/hero.ctex");
	CHECK(summary.output_paths[1] == "res://.orblit/imported/extra.bin");
	CHECK(summary.dest_files == Vector<String>({ "res://.orblit/imported/hero.ctex" }));
	CHECK(summary.metadata.get_type() == Variant::DICTIONARY);
	CHECK(summary.lines_read > 0);
}

TEST_CASE("[Editor][FileSystemImportInfo] Reading stops at the parameters") {
	const String folder = make_folder("efs_import_info_params");
	const String source = folder.path_join("a.png");
	// A parameter named like an output must not be taken for one.
	write_text(source + ".import", "[remap]\n\nimporter=\"texture\"\nuid=\"uid://abc\"\n[params]\n\npath=\"res://not_an_output\"\n");

	const ImportSummary summary = read_import_file(source);
	REQUIRE(summary.status == ReadStatus::READ);
	CHECK(summary.output_paths.is_empty());
}

TEST_CASE("[Editor][FileSystemImportInfo] A missing, failed or broken settings file is told apart") {
	const String folder = make_folder("efs_import_info_status");
	CHECK(read_import_file(folder.path_join("none.png")).status == ReadStatus::MISSING);

	write_text(folder.path_join("failed.png.import"), "[remap]\n\nimporter=\"texture\"\nvalid=false\n");
	CHECK(read_import_file(folder.path_join("failed.png")).status == ReadStatus::INVALID);

	write_text(folder.path_join("broken.png.import"), "[remap]\n\nimporter=\"texture\"\nuid=\n");
	MUTE_ERROR_PRINTING
	CHECK(read_import_file(folder.path_join("broken.png")).status == ReadStatus::BROKEN);
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[Editor][FileSystemImportInfo] The hash file is written and read back") {
	const String folder = make_folder("efs_import_info_hash");
	const String source = folder.path_join("data.bin");
	const String output = folder.path_join("data.out");
	write_text(source, "source");
	write_text(output, "output");
	const String base_path = folder.path_join("data.bin-base");

	REQUIRE(EditorFileSystemImportWriter::write_hash_file(source, base_path, { output }) == OK);
	const HashSummary hashes = read_hash_file(base_path, 0);
	REQUIRE(hashes.status == ReadStatus::READ);
	CHECK(hashes.source_md5 == FileAccess::get_md5(source));
	CHECK(hashes.dest_md5 == FileAccess::get_multiple_md5({ output }));

	// Without outputs there is no output hash.
	REQUIRE(EditorFileSystemImportWriter::write_hash_file(source, base_path, {}) == OK);
	CHECK(read_hash_file(base_path, 0).dest_md5.is_empty());
	CHECK(read_hash_file(folder.path_join("other-base"), 0).status == ReadStatus::MISSING);
}

TEST_CASE("[Editor][FileSystemImportWriter] The remap header leaves out an unset version and type") {
	const String folder = make_folder("efs_import_writer_header");
	const String path = folder.path_join("header.import");
	{
		Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(file.is_valid());
		EditorFileSystemImportWriter::write_remap_header(file, { "texture", 4, "CompressedTexture2D", ResourceUID::INVALID_ID });
		EditorFileSystemImportWriter::write_remap_header(file, { "keep", 0, "", ResourceUID::INVALID_ID });
	}
	const Vector<String> lines = FileAccess::get_file_as_string(path).split("\n");
	REQUIRE(lines.size() >= 10);
	CHECK(lines[0] == "[remap]");
	CHECK(lines[1].is_empty());
	CHECK(lines[2] == "importer=\"texture\"");
	CHECK(lines[3] == "importer_version=4");
	CHECK(lines[4] == "type=\"CompressedTexture2D\"");
	CHECK(lines[5].begins_with("uid=\"uid://"));
	CHECK(lines[6] == "[remap]");
	CHECK(lines[8] == "importer=\"keep\"");
	CHECK(lines[9].begins_with("uid=\""));
}

TEST_CASE("[Editor][FileSystemImportWriter] A value is written as it reads back") {
	CHECK(EditorFileSystemImportWriter::format_value(5) == "5");
	CHECK(EditorFileSystemImportWriter::format_value("text") == "\"text\"");
	CHECK(EditorFileSystemImportWriter::format_value(Array()) == "[]");
}

} // namespace TestEditorFileSystemUnits

#endif // TOOLS_ENABLED
