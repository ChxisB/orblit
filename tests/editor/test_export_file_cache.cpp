/**************************************************************************/
/*  test_export_file_cache.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_export_file_cache)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/export/export_file_cache.h"
#include "tests/test_utils.h"

namespace TestExportFileCache {

static String write_temp(const String &in_name, const String &in_text) {
	const String path = TestUtils::get_temp_path(in_name);
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(in_text);
	return path;
}

TEST_CASE("[Editor][Export] The file cache keeps what an export used") {
	const String kept = write_temp("file_cache_kept.txt", "kept");
	const String unused = write_temp("file_cache_unused.txt", "unused");
	const String rewritten = write_temp("file_cache_rewritten.res", "binary");
	const String cache_path = TestUtils::get_temp_path("file_cache");

	ExportFileCache first;
	ExportFileCache::Entry entry = ExportFileCache::stamp(kept);
	entry.saved_path = rewritten;
	first.record(kept, entry);
	first.record(unused, ExportFileCache::stamp(unused));
	REQUIRE(first.save(cache_path));

	String saved;
	ExportFileCache second;
	REQUIRE(second.load(cache_path));
	CHECK(second.try_reuse(kept, saved));
	CHECK(saved == rewritten);
	REQUIRE(second.save(cache_path));

	ExportFileCache third;
	REQUIRE(third.load(cache_path));
	CHECK(third.try_reuse(kept, saved));
	CHECK_FALSE(third.try_reuse(unused, saved));

	DirAccess::remove_absolute(rewritten);
	CHECK_FALSE(third.try_reuse(kept, saved));
}

TEST_CASE("[Editor][Export] A newer time is forgiven only when the content is the same") {
	const String source = write_temp("file_cache_source.txt", "one");
	ExportFileCache cache;
	ExportFileCache::Entry entry = ExportFileCache::stamp(source);
	entry.source_modified_time = 0;
	cache.record(source, entry);

	String saved = "left alone";
	CHECK(cache.try_reuse(source, saved));
	CHECK(saved.is_empty());

	entry.source_md5 = "of other content";
	cache.record(source, entry);
	CHECK_FALSE(cache.try_reuse(source, saved));
}

TEST_CASE("[Editor][Export] There is no file cache before the first export") {
	ExportFileCache cache;
	CHECK_FALSE(cache.load(TestUtils::get_temp_path("no_such_file_cache")));
}

} // namespace TestExportFileCache

#endif // TOOLS_ENABLED
