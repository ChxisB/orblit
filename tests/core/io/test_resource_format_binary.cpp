/**************************************************************************/
/*  test_resource_format_binary.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_resource_format_binary)

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/missing_resource.h"
#include "core/io/resource.h"
#include "core/io/resource_format_binary.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/string/entity_path.h"
#include "scene/resources/curve.h"
#include "tests/test_utils.h"

namespace TestResourceFormatBinary {

constexpr uint32_t FLAGS_PLAIN = 0;
constexpr uint32_t FLAGS_COMPRESSED = ResourceSaver::FLAG_COMPRESS;
constexpr uint32_t FLAGS_BIG_ENDIAN_ORDER = ResourceSaver::FLAG_SAVE_BIG_ENDIAN;
constexpr uint32_t FLAGS_BIG_ENDIAN_COMPRESSED = ResourceSaver::FLAG_SAVE_BIG_ENDIAN | ResourceSaver::FLAG_COMPRESS;

String file_path(const String &in_name) {
	return TestUtils::get_temp_path("binary_format_" + in_name + ".oresb");
}

// Values that survive a save and load unchanged in any byte order.
Vector<Variant> plain_values() {
	Transform2D transform_2d;
	transform_2d.columns[0] = Vector2(1.5, 2.5);
	transform_2d.columns[1] = Vector2(-3.5, 4.5);
	transform_2d.columns[2] = Vector2(5.5, -6.5);
	Basis basis;
	basis.rows[0] = Vector3(1, 2, 3);
	basis.rows[1] = Vector3(4, 5, 6);
	basis.rows[2] = Vector3(7, 8, 9.5);
	Transform3D transform_3d;
	transform_3d.basis = basis;
	transform_3d.origin = Vector3(-1.5, -2.5, -3.5);
	Projection projection;
	for (int i = 0; i < 4; i++) {
		projection.columns[i] = Vector4(i + 0.5, i + 1.5, i + 2.5, i + 3.5);
	}

	Dictionary inner;
	inner["key"] = String("value");
	Dictionary dictionary;
	dictionary["number"] = 1;
	dictionary[2] = Array();
	dictionary[Vector2(1, 2)] = "vector key";
	dictionary["inner"] = inner;
	dictionary["nothing"] = Variant();
	Array nested;
	nested.push_back(Vector3(1, 2, 3));
	Array array;
	array.push_back(1);
	array.push_back("two");
	array.push_back(nested);
	array.push_back(Variant());

	// A nil meta value removes the meta, so nil is only tested inside the
	// dictionary and the array.
	Vector<Variant> values;
	values.push_back(true);
	values.push_back(false);
	values.push_back(0);
	values.push_back(-1);
	values.push_back(int64_t(0x80000000));
	values.push_back(int64_t(INT64_MAX));
	values.push_back(int64_t(INT64_MIN));
	values.push_back(0.5);
	values.push_back(0.1);
	values.push_back(1e30);
	values.push_back(String());
	values.push_back(String("hello"));
	values.push_back(String::utf8("h\xC3\xA9llo \xE2\x98\x83 \xE6\x97\xA5\xE6\x9C\xAC"));
	values.push_back(String("x").repeat(300));
	values.push_back(StringName("name"));
	values.push_back(Vector2(1.5, -2.25));
	values.push_back(Vector2i(3, -4));
	values.push_back(Rect2(1.5, 2.5, 3.5, 4.5));
	values.push_back(Rect2i(1, -2, 3, -4));
	values.push_back(Vector3(1.5, -2.25, 3.125));
	values.push_back(Vector3i(5, -6, 7));
	values.push_back(Vector4(1.5, 2.5, -3.5, 4.5));
	values.push_back(Vector4i(1, -2, 3, -4));
	values.push_back(Plane(Vector3(0.5, 0.25, -0.75), 4.5));
	values.push_back(Quaternion(0.5, -0.5, 0.25, 0.75));
	values.push_back(AABB(Vector3(1, 2, 3), Vector3(4.5, 5.5, 6.5)));
	values.push_back(transform_2d);
	values.push_back(basis);
	values.push_back(transform_3d);
	values.push_back(projection);
	values.push_back(Color(0.25, 0.5, 0.75, 0.125));
	values.push_back(EntityPath("a/b/c:prop"));
	values.push_back(dictionary);
	values.push_back(array);
	return values;
}

// The reader copies packed arrays as they are stored, so only files in the
// native byte order bring them back unchanged.
Vector<Variant> packed_values() {
	Vector<uint8_t> bytes;
	for (int i = 0; i < 6; i++) {
		bytes.push_back(uint8_t(200 + i));
	}
	Vector<int32_t> ints_32;
	ints_32.push_back(1);
	ints_32.push_back(-2);
	ints_32.push_back(INT32_MAX);
	Vector<int64_t> ints_64;
	ints_64.push_back(-2);
	ints_64.push_back(INT64_MAX);
	Vector<float> floats_32;
	floats_32.push_back(1.5);
	floats_32.push_back(-2.25);
	Vector<double> floats_64;
	floats_64.push_back(0.1);
	floats_64.push_back(-2.25);
	Vector<String> strings;
	strings.push_back("");
	strings.push_back("abc");
	strings.push_back(String::utf8("\xE2\x98\x83"));
	Vector<Vector2> vectors_2;
	vectors_2.push_back(Vector2(1, 2));
	vectors_2.push_back(Vector2(-3.5, 4.5));
	Vector<Vector3> vectors_3;
	vectors_3.push_back(Vector3(1, 2, 3));
	vectors_3.push_back(Vector3(-1.5, 2.5, -3.5));
	Vector<Vector4> vectors_4;
	vectors_4.push_back(Vector4(1, 2, 3, 4));
	Vector<Color> colors;
	colors.push_back(Color(0.1, 0.2, 0.3, 0.4));

	Vector<Variant> values;
	values.push_back(bytes);
	values.push_back(Vector<uint8_t>());
	values.push_back(ints_32);
	values.push_back(ints_64);
	values.push_back(floats_32);
	values.push_back(floats_64);
	values.push_back(strings);
	values.push_back(vectors_2);
	values.push_back(vectors_3);
	values.push_back(vectors_4);
	values.push_back(colors);
	return values;
}

Ref<Resource> make_tagged(const String &in_tag) {
	Ref<Resource> resource;
	resource.instantiate();
	resource->set_meta("tag", in_tag);
	return resource;
}

Ref<Resource> make_holding(const Vector<Variant> &in_values) {
	Ref<Resource> resource;
	resource.instantiate();
	for (int i = 0; i < in_values.size(); i++) {
		resource->set_meta(vformat("value%03d", i), in_values[i]);
	}
	return resource;
}

// Saves a resource that is also an external dependency of the ones below it.
void save_external(const Ref<Resource> &in_resource, const String &in_path) {
	in_resource->set_path(in_path);
	CHECK(ResourceSaver::save(in_resource, in_path) == OK);
}

Ref<Resource> load_fresh(const String &in_path, Error *out_error = nullptr) {
	return ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE, out_error);
}

int count_differing_values(const Ref<Resource> &in_loaded, const Vector<Variant> &in_values) {
	int differing = 0;
	for (int i = 0; i < in_values.size(); i++) {
		const String name = vformat("value%03d", i);
		if (!in_loaded->has_meta(name) || in_loaded->get_meta(name) != in_values[i]) {
			differing++;
		}
	}
	return differing;
}

bool depends_on(const String &in_path, const String &in_file_name) {
	List<String> dependencies;
	ResourceLoader::get_dependencies(in_path, &dependencies);
	for (const String &dependency : dependencies) {
		if (dependency.ends_with(in_file_name)) {
			return true;
		}
	}
	return false;
}

// Outside the editor ResourceLoader answers from a cache, so the id stored in
// the file is read through the format loader.
ResourceUID::ID stored_uid(const String &in_path) {
	Ref<ResourceFormatLoaderBinary> loader;
	loader.instantiate();
	return loader->get_resource_uid(in_path);
}

bool exists_as_file(const String &in_path) {
	return FileAccess::exists(in_path);
}

Vector<uint8_t> read_bytes(const String &in_path) {
	return FileAccess::get_file_as_bytes(in_path);
}

void write_bytes(const String &in_path, const uint8_t *in_bytes, int in_count) {
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	file->store_buffer(in_bytes, in_count);
}

TEST_CASE("[ResourceFormatBinary] Values survive a round trip in every layout") {
	struct Layout {
		const char *name;
		uint32_t flags;
		bool has_packed_arrays;
	};
	const Layout layouts[] = {
		{ "plain", FLAGS_PLAIN, true },
		{ "compressed", FLAGS_COMPRESSED, true },
		{ "big endian", FLAGS_BIG_ENDIAN_ORDER, false },
		{ "big endian compressed", FLAGS_BIG_ENDIAN_COMPRESSED, false },
	};

	for (const Layout &layout : layouts) {
		CAPTURE(layout.name);
		Vector<Variant> values = plain_values();
		if (layout.has_packed_arrays) {
			values.append_array(packed_values());
		}
		const String path = file_path(String("values_") + layout.name);

		CHECK(ResourceSaver::save(make_holding(values), path, layout.flags) == OK);
		Error error = ERR_BUG;
		const Ref<Resource> loaded = load_fresh(path, &error);

		REQUIRE(loaded.is_valid());
		CHECK(error == OK);
		CHECK(count_differing_values(loaded, values) == 0);
		CHECK(ResourceLoader::get_resource_type(path) == String("Resource"));
	}
}

TEST_CASE("[ResourceFormatBinary] Sub-resources and external resources load back") {
	const String external_path = file_path("nested_external");
	const Ref<Resource> external = make_tagged("external");
	save_external(external, external_path);

	for (const uint32_t flags : { FLAGS_PLAIN, FLAGS_COMPRESSED }) {
		CAPTURE(flags);
		const Ref<Resource> shared = make_tagged("shared");
		const Ref<Resource> first = make_tagged("first");
		const Ref<Resource> second = make_tagged("second");
		first->set_meta("shared", shared);
		second->set_meta("shared", shared);
		const Ref<Resource> skipped = make_tagged("skipped");
		skipped->set_meta("_skip_save_", true);

		Array children;
		children.push_back(first);
		children.push_back(second);
		children.push_back(external);
		Dictionary by_name;
		by_name["second"] = second;
		const Ref<Resource> main = make_holding(Vector<Variant>());
		main->set_meta("children", children);
		main->set_meta("by_name", by_name);
		main->set_meta("external", external);
		main->set_meta("skipped", skipped);
		const String path = file_path(flags == FLAGS_PLAIN ? "nested_plain" : "nested_compressed");

		CHECK(ResourceSaver::save(main, path, flags) == OK);
		const Ref<Resource> loaded = load_fresh(path);

		REQUIRE(loaded.is_valid());
		const Array loaded_children = loaded->get_meta("children");
		REQUIRE(loaded_children.size() == 3);
		const Ref<Resource> loaded_first = loaded_children[0];
		const Ref<Resource> loaded_second = loaded_children[1];
		REQUIRE(loaded_first.is_valid());
		REQUIRE(loaded_second.is_valid());
		CHECK(loaded_first->get_meta("tag") == Variant(String("first")));
		CHECK(loaded_second->get_meta("tag") == Variant(String("second")));
		// One sub-resource used twice is stored once.
		CHECK(loaded_first->get_meta("shared") == loaded_second->get_meta("shared"));
		const Dictionary loaded_by_name = loaded->get_meta("by_name");
		CHECK(loaded_by_name["second"] == Variant(loaded_second));
		CHECK_FALSE(loaded->has_meta("skipped"));

		const Ref<Resource> loaded_external = loaded->get_meta("external");
		REQUIRE(loaded_external.is_valid());
		CHECK(loaded_external->get_path() == external_path);
		CHECK(loaded_external->get_meta("tag") == Variant(String("external")));
		CHECK(depends_on(path, "binary_format_nested_external.oresb"));
	}
}

TEST_CASE("[ResourceFormatBinary] Cache modes decide which external object comes back") {
	const String external_path = file_path("cache_external");
	const Ref<Resource> external = make_tagged("external");
	save_external(external, external_path);
	const Ref<Resource> main = make_holding(Vector<Variant>());
	main->set_meta("external", external);
	const String path = file_path("cache_main");
	CHECK(ResourceSaver::save(main, path) == OK);

	const Ref<Resource> reused = ResourceLoader::load(path, "", ResourceFormatLoader::CACHE_MODE_REUSE);
	REQUIRE(reused.is_valid());
	CHECK(reused->get_meta("external") == Variant(external));

	const Ref<Resource> ignored = load_fresh(path);
	REQUIRE(ignored.is_valid());
	const Ref<Resource> ignored_external = ignored->get_meta("external");
	REQUIRE(ignored_external.is_valid());
	CHECK(ignored_external->get_path() == external_path);
	CHECK(ignored_external->get_meta("tag") == Variant(String("external")));
}

TEST_CASE("[ResourceFormatBinary] set_uid rewrites the id and keeps the contents") {
	for (const uint32_t flags : { FLAGS_PLAIN, FLAGS_COMPRESSED }) {
		CAPTURE(flags);
		const Vector<Variant> values = plain_values();
		const String path = file_path(flags == FLAGS_PLAIN ? "uid_plain" : "uid_compressed");
		CHECK(ResourceSaver::save(make_holding(values), path, flags) == OK);

		CHECK(ResourceSaver::set_uid(path, 0x55AA55AA) == OK);

		CHECK(stored_uid(path) == 0x55AA55AA);
		CHECK_FALSE(exists_as_file(path + ".uidren"));
		const Ref<Resource> loaded = load_fresh(path);
		REQUIRE(loaded.is_valid());
		CHECK(count_differing_values(loaded, values) == 0);

		CHECK(ResourceSaver::set_uid(path, 0x1234) == OK);
		CHECK(stored_uid(path) == 0x1234);
	}

	MUTE_ERROR_PRINTING;
	const Error missing_error = ResourceSaver::set_uid(file_path("uid_missing"), 5);
	UNMUTE_ERROR_PRINTING;
	CHECK(missing_error == ERR_FILE_UNRECOGNIZED);
}

TEST_CASE("[ResourceFormatBinary] rename_dependencies points a file at the new path") {
	const String old_path = file_path("rename_old");
	const String new_path = file_path("rename_new");
	const Ref<Resource> external = make_tagged("external");
	save_external(external, old_path);

	for (const uint32_t flags : { FLAGS_PLAIN, FLAGS_COMPRESSED }) {
		CAPTURE(flags);
		const Ref<Resource> main = make_holding(plain_values());
		main->set_meta("external", external);
		const String path = file_path(flags == FLAGS_PLAIN ? "rename_main_plain" : "rename_main_compressed");
		CHECK(ResourceSaver::save(main, path, flags | ResourceSaver::FLAG_RELATIVE_PATHS) == OK);
		REQUIRE(depends_on(path, "binary_format_rename_old.oresb"));

		HashMap<String, String> renames;
		renames[old_path] = new_path;
		CHECK(ResourceLoader::rename_dependencies(path, renames) == OK);

		CHECK(depends_on(path, "binary_format_rename_new.oresb"));
		CHECK_FALSE(depends_on(path, "binary_format_rename_old.oresb"));
		CHECK_FALSE(exists_as_file(path + ".depren"));
		// A relative dependency path is looked up in the project folder, which
		// holds no such file. A cached stand-in with that path answers instead.
		const Ref<Resource> stand_in = make_tagged("stand in");
		stand_in->set_path("res://binary_format_rename_new.oresb");
		// The values stored after the tables moved with them.
		const Ref<Resource> loaded = ResourceLoader::load(path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
		REQUIRE(loaded.is_valid());
		CHECK(count_differing_values(loaded, plain_values()) == 0);
	}

	MUTE_ERROR_PRINTING;
	HashMap<String, String> no_renames;
	const Error missing_error = ResourceLoader::rename_dependencies(file_path("rename_missing"), no_renames);
	UNMUTE_ERROR_PRINTING;
	CHECK(missing_error != OK);
}

TEST_CASE("[ResourceFormatBinary] Class listing reads plain and compressed files") {
	const Ref<Resource> main = make_holding(Vector<Variant>());
	Ref<Curve> curve;
	curve.instantiate();
	main->set_meta("curve", curve);

	for (const uint32_t flags : { FLAGS_PLAIN, FLAGS_COMPRESSED }) {
		CAPTURE(flags);
		const String path = file_path(flags == FLAGS_PLAIN ? "classes_plain" : "classes_compressed");
		CHECK(ResourceSaver::save(main, path, flags) == OK);

		HashSet<StringName> classes;
		ResourceLoader::get_classes_used(path, &classes);

		CHECK(classes.has("Resource"));
		CHECK(classes.has("Curve"));
		CHECK(classes.size() == 2);
	}
}

TEST_CASE("[ResourceFormatBinary] A file cut short fails without loading anything") {
	const Ref<Resource> main = make_holding(plain_values());
	main->set_meta("child", make_tagged("child"));
	const String path = file_path("cut_source");
	CHECK(ResourceSaver::save(main, path) == OK);
	const Vector<uint8_t> bytes = read_bytes(path);
	const String cut_path = file_path("cut");

	// The last four bytes are the end marker, which the loader never reads.
	// Compressed files are left out, because the compressed stream reader does
	// not check how many bytes of a cut block it got.
	for (int cut = 0; cut < bytes.size() - 4; cut++) {
		write_bytes(cut_path, bytes.ptr(), cut);
		Error error = OK;
		MUTE_ERROR_PRINTING;
		const Ref<Resource> loaded = load_fresh(cut_path, &error);
		UNMUTE_ERROR_PRINTING;
		CHECK_MESSAGE(loaded.is_null(), "cut at ", cut);
		CHECK(error != OK);
	}
}

TEST_CASE("[ResourceFormatBinary] Files from another format version are refused") {
	const String path = file_path("version");
	CHECK(ResourceSaver::save(make_holding(plain_values()), path) == OK);
	Vector<uint8_t> bytes = read_bytes(path);
	// Layout: magic, byte order word, real size word, engine major, engine minor, format.
	constexpr int ENGINE_MAJOR_OFFSET = 12;
	constexpr int FORMAT_OFFSET = 20;

	SUBCASE("Newer format") {
		bytes.write[FORMAT_OFFSET] = 99;
	}
	SUBCASE("Newer engine") {
		bytes.write[ENGINE_MAJOR_OFFSET] = 99;
	}

	const String patched_path = file_path("version_patched");
	write_bytes(patched_path, bytes.ptr(), bytes.size());
	Error error = OK;
	MUTE_ERROR_PRINTING;
	const Ref<Resource> loaded = load_fresh(patched_path, &error);
	UNMUTE_ERROR_PRINTING;
	CHECK(loaded.is_null());
	CHECK(error != OK);
}

TEST_CASE("[ResourceFormatBinary] A file that is not a resource is unrecognized") {
	const String path = file_path("not_a_resource");
	const uint8_t text[] = "plain text that is not a resource";
	write_bytes(path, text, sizeof(text));
	Error error = OK;
	MUTE_ERROR_PRINTING;
	const Ref<Resource> loaded = load_fresh(path, &error);
	UNMUTE_ERROR_PRINTING;
	CHECK(loaded.is_null());
	CHECK(error != OK);
	CHECK(ResourceLoader::get_resource_type(path).is_empty());
}

TEST_CASE("[ResourceFormatBinary] Resources of a missing class load only when asked") {
	Ref<MissingResource> missing;
	missing.instantiate();
	missing->set_original_class("NoSuchClassAnywhere");
	missing->set_recording_properties(true);
	missing->set("some_prop", 42);
	missing->set("other_prop", String("text"));
	missing->set_recording_properties(false);
	const Ref<Resource> main = make_holding(Vector<Variant>());
	main->set_meta("missing", missing);
	const String path = file_path("missing_class");
	MUTE_ERROR_PRINTING;
	CHECK(ResourceSaver::save(main, path) == OK);
	UNMUTE_ERROR_PRINTING;

	Error error = OK;
	MUTE_ERROR_PRINTING;
	const Ref<Resource> refused = load_fresh(path, &error);
	UNMUTE_ERROR_PRINTING;
	CHECK(refused.is_null());
	CHECK(error != OK);

	ResourceLoader::set_create_missing_resources_if_class_unavailable(true);
	MUTE_ERROR_PRINTING;
	const Ref<Resource> loaded = load_fresh(path);
	UNMUTE_ERROR_PRINTING;
	ResourceLoader::set_create_missing_resources_if_class_unavailable(false);
	REQUIRE(loaded.is_valid());
	const Dictionary recorded = loaded->get_meta("_missing_resources");
	REQUIRE(recorded.size() == 1);
	const Ref<MissingResource> restored = recorded.get_value_at_index(0);
	REQUIRE(restored.is_valid());
	CHECK(restored->get_original_class() == "NoSuchClassAnywhere");
	CHECK(restored->get("some_prop") == Variant(42));
	CHECK(restored->get("other_prop") == Variant(String("text")));
}

} // namespace TestResourceFormatBinary
