/**************************************************************************/
/*  test_resource.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_resource)

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/io/resource.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/io/resource_uid.h"
#include "core/object/class_registry.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "scene/stage/entity.h"
#include "tests/test_utils.h"

namespace TestResource {

// A resource with six properties of different shapes: a plain object, an array, a dictionary,
// a packed array, and two single resources. The registered subclasses below differ only in the
// usage flags of those properties, which decide what a duplicate copies.
class DuplicateProbe : public Resource { // Open on purpose: the five registered probes derive from it.
	ORBLIT_CLASS(DuplicateProbe, Resource)

public:
	uint32_t property_usage = PROPERTY_USAGE_NONE;

	// A Variant, so that a duplicate sharing the object does not free it a second time.
	Variant object;
	Array list;
	Dictionary table;
	// A Variant, to tell whether a duplicate shares the packed array or holds its own.
	Variant bytes;
	Ref<Resource> single;
	Ref<Resource> single_scene_local;

	// Three resources a duplicate may treat as part of the probe and three it may treat as outside it.
	Ref<Resource> built_in[3];
	Ref<Resource> external[3];

	// Frees the one object that the probe and its duplicates share. Registered classes cannot be copied or moved.
	~DuplicateProbe() override {
		Object *shared = object.get_validated_object();
		heap_delete(shared);
	}

	void set_object(Object *in_object) { object = in_object; }
	Object *get_object() const { return object; }
	void set_list(const Array &in_list) { list = in_list; }
	Array get_list() const { return list; }
	void set_table(const Dictionary &in_table) { table = in_table; }
	Dictionary get_table() const { return table; }
	void set_bytes(const Variant &in_bytes) { bytes = in_bytes; }
	Variant get_bytes() const { return bytes; }
	void set_single(const Ref<Resource> &in_single) { single = in_single; }
	Ref<Resource> get_single() const { return single; }
	void set_single_scene_local(const Ref<Resource> &in_single) { single_scene_local = in_single; }
	Ref<Resource> get_single_scene_local() const { return single_scene_local; }

	// Fills every property. Keys and values mix plain values with resources, nested inside each
	// other, so the copying has to recurse through arrays and dictionaries.
	void fill() {
		static const char *const BUILT_IN_PATHS[3] = { "", "local://sub_1", "res://level.oscn::7" };
		static const char *const EXTERNAL_PATHS[3] = { "res://shared.ores", "D:/outside/project.ores", "/etc/elsewhere.ores" };
		for (int i = 0; i < 3; i++) {
			built_in[i].instantiate();
			built_in[i]->set_name(vformat("inner %d", i));
			built_in[i]->set_path_cache(BUILT_IN_PATHS[i]);
			external[i].instantiate();
			external[i]->set_name(vformat("outer %d", i));
			external[i]->set_path_cache(EXTERNAL_PATHS[i]);
		}
		object = heap_new(Object);

		Dictionary nested;
		nested[71] = StringName("Z");
		nested[true] = built_in[1];
		nested[built_in[2]] = external[1];
		nested[external[2]] = built_in[0];
		list.push_back("left");
		list.push_back(built_in[0]);
		list.push_back(external[0]);
		list.push_back(nested);

		Array row;
		row.push_back(StringName("Z"));
		row.push_back(built_in[1]);
		row.push_back(external[2]);
		table["key"] = row;
		table[12] = built_in[1];
		table[built_in[2]] = external[0];
		table[external[1]] = built_in[0];

		bytes = PackedByteArray{ 0x12, 0x34, 0x56 };
		single = built_in[0];
		single_scene_local = external[0];
	}

	void mark_external_as_scene_local() {
		for (const Ref<Resource> &resource : external) {
			resource->set_local_to_scene(true);
		}
	}

protected:
	static void register_members() {
		ClassRegistry::bind_method(D_METHOD("set_object", "object"), &DuplicateProbe::set_object);
		ClassRegistry::bind_method(D_METHOD("get_object"), &DuplicateProbe::get_object);
		ClassRegistry::bind_method(D_METHOD("set_list", "list"), &DuplicateProbe::set_list);
		ClassRegistry::bind_method(D_METHOD("get_list"), &DuplicateProbe::get_list);
		ClassRegistry::bind_method(D_METHOD("set_table", "table"), &DuplicateProbe::set_table);
		ClassRegistry::bind_method(D_METHOD("get_table"), &DuplicateProbe::get_table);
		ClassRegistry::bind_method(D_METHOD("set_bytes", "bytes"), &DuplicateProbe::set_bytes);
		ClassRegistry::bind_method(D_METHOD("get_bytes"), &DuplicateProbe::get_bytes);
		ClassRegistry::bind_method(D_METHOD("set_single", "single"), &DuplicateProbe::set_single);
		ClassRegistry::bind_method(D_METHOD("get_single"), &DuplicateProbe::get_single);
		ClassRegistry::bind_method(D_METHOD("set_single_scene_local", "single"), &DuplicateProbe::set_single_scene_local);
		ClassRegistry::bind_method(D_METHOD("get_single_scene_local"), &DuplicateProbe::get_single_scene_local);
	}

	// Each subclass exposes the same six properties under its own usage flags.
	static void add_probe_properties(const StringName &in_class, uint32_t in_usage) {
		struct Property {
			Variant::Type type;
			const char *name;
		};
		const Property properties[] = {
			{ Variant::OBJECT, "object" },
			{ Variant::ARRAY, "list" },
			{ Variant::DICTIONARY, "table" },
			{ Variant::PACKED_BYTE_ARRAY, "bytes" },
			{ Variant::OBJECT, "single" },
			{ Variant::OBJECT, "single_scene_local" },
		};
		for (const Property &property : properties) {
			ClassRegistry::add_property(in_class, PropertyInfo(property.type, property.name, PROPERTY_HINT_NONE, "", in_usage), StringName(String("set_") + property.name), StringName(String("get_") + property.name));
		}
	}
};

#define DEFINE_PROBE_CLASS(m_class, m_usage) \
	class m_class final : public DuplicateProbe { \
		ORBLIT_CLASS(m_class, DuplicateProbe) \
\
	public: \
		m_class() { \
			property_usage = m_usage; \
		} \
\
	protected: \
		static void register_members() { \
			add_probe_properties(get_static_class_name(), m_usage); \
		} \
	};

DEFINE_PROBE_CLASS(ProbeWithoutUsage, PROPERTY_USAGE_NONE)
DEFINE_PROBE_CLASS(ProbeAlwaysCopied, PROPERTY_USAGE_ALWAYS_DUPLICATE)
DEFINE_PROBE_CLASS(ProbeStored, PROPERTY_USAGE_STORAGE)
DEFINE_PROBE_CLASS(ProbeStoredAlwaysCopied, (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_ALWAYS_DUPLICATE))
DEFINE_PROBE_CLASS(ProbeStoredNeverCopied, (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_NEVER_DUPLICATE))

template <class Probe>
Ref<DuplicateProbe> make_probe() {
	// A class registers once per process.
	[[maybe_unused]] static const bool registered = [] {
		ClassRegistry::register_class<Probe>();
		return true;
	}();
	return Ref<DuplicateProbe>(heap_new(Probe));
}

LocalVector<Ref<DuplicateProbe>> make_probes() {
	LocalVector<Ref<DuplicateProbe>> probes;
	probes.push_back(make_probe<ProbeWithoutUsage>());
	probes.push_back(make_probe<ProbeAlwaysCopied>());
	probes.push_back(make_probe<ProbeStored>());
	probes.push_back(make_probe<ProbeStoredAlwaysCopied>());
	probes.push_back(make_probe<ProbeStoredNeverCopied>());
	return probes;
}

enum class Entry {
	RESOURCE_SHALLOW,
	RESOURCE_DEEP,
	RESOURCE_DEEP_BY_MODE,
	LOCAL_SCENE,
	VARIANT_SHALLOW,
	VARIANT_DEEP,
	VARIANT_DEEP_BY_MODE,
};

// The call that made a duplicate. The mode only matters for the entry points that take one.
struct Way {
	Entry entry;
	ResourceDeepDuplicateMode mode = RESOURCE_DEEP_DUPLICATE_MAX;
};

// Arrays, dictionaries and packed arrays are copied by every call except the shallow ones.
bool copies_containers(const Way &in_way) {
	return in_way.entry != Entry::RESOURCE_SHALLOW && in_way.entry != Entry::VARIANT_SHALLOW;
}

// Whether the call copies a resource that it reaches through a container, as opposed to a property.
bool copies_resource(const Way &in_way, const Ref<Resource> &in_orig) {
	switch (in_way.entry) {
		case Entry::RESOURCE_DEEP:
			return in_orig->is_built_in();
		case Entry::LOCAL_SCENE:
			return in_orig->is_local_to_scene();
		case Entry::RESOURCE_DEEP_BY_MODE:
		case Entry::VARIANT_DEEP_BY_MODE:
			return in_way.mode == RESOURCE_DEEP_DUPLICATE_ALL || (in_way.mode == RESOURCE_DEEP_DUPLICATE_INTERNAL && in_orig->is_built_in());
		case Entry::RESOURCE_SHALLOW:
		case Entry::VARIANT_SHALLOW:
		case Entry::VARIANT_DEEP:
			return false;
	}
	return false;
}

// Compares one duplicate with its original, given how the duplicate was made.
class DuplicateAudit final {
	Way way;
	uint32_t usage;
	// Each original may be copied once at most. Every later reference reuses that copy.
	HashMap<Resource *, Resource *> copy_of;

	bool expects_copy(const Ref<Resource> &in_orig, bool in_is_property) const {
		if (in_is_property && (usage & PROPERTY_USAGE_ALWAYS_DUPLICATE)) {
			return true;
		}
		if (in_is_property && (usage & PROPERTY_USAGE_NEVER_DUPLICATE)) {
			return false;
		}
		return copies_resource(way, in_orig);
	}

	void expect_empty(const DuplicateProbe &in_dupe) const {
		CHECK(in_dupe.object.get_type() == Variant::NIL);
		CHECK(in_dupe.list.is_empty());
		CHECK(in_dupe.table.is_empty());
		CHECK(in_dupe.bytes.get_type() == Variant::NIL);
		CHECK(in_dupe.single.is_null());
		CHECK(in_dupe.single_scene_local.is_null());
	}

public:
	DuplicateAudit(const Way &in_way, uint32_t in_usage) :
			way(in_way), usage(in_usage) {}

	void check_resource(const Ref<Resource> &in_dupe, const Ref<Resource> &in_orig, bool in_is_property) {
		if (!expects_copy(in_orig, in_is_property)) {
			CHECK(in_dupe == in_orig);
			return;
		}
		CHECK(in_dupe != in_orig);
		CHECK(in_dupe->get_name() == in_orig->get_name());
		if (copy_of.has(in_orig.ptr())) {
			CHECK(copy_of[in_orig.ptr()] == in_dupe.ptr());
		} else {
			copy_of[in_orig.ptr()] = in_dupe.ptr();
		}
	}

	// Walks both values side by side. Containers must be new instances with the same shape.
	void check_variants(const Variant &in_dupe, const Variant &in_orig) {
		CHECK(in_dupe.get_type() == in_orig.get_type());
		const Ref<Resource> dupe_resource = in_dupe;
		const Ref<Resource> orig_resource = in_orig;
		if (dupe_resource.is_valid()) {
			check_resource(dupe_resource, orig_resource, false);
		} else if (in_dupe.get_type() == Variant::ARRAY) {
			const Array dupe_list = in_dupe;
			const Array orig_list = in_orig;
			CHECK(!dupe_list.is_same_instance(orig_list));
			CHECK(dupe_list.size() == orig_list.size());
			for (int i = 0; i < dupe_list.size(); i++) {
				check_variants(dupe_list[i], orig_list[i]);
			}
		} else if (in_dupe.get_type() == Variant::DICTIONARY) {
			const Dictionary dupe_table = in_dupe;
			const Dictionary orig_table = in_orig;
			CHECK(!dupe_table.is_same_instance(orig_table));
			CHECK(dupe_table.size() == orig_table.size());
			for (int i = 0; i < dupe_table.size(); i++) {
				check_variants(dupe_table.get_key_at_index(i), orig_table.get_key_at_index(i));
				check_variants(dupe_table.get_value_at_index(i), orig_table.get_value_at_index(i));
			}
		} else {
			CHECK(in_dupe == in_orig);
		}
	}

	void check_probe(const DuplicateProbe &in_dupe, const DuplicateProbe &in_orig) {
		if (!(usage & PROPERTY_USAGE_STORAGE)) {
			expect_empty(in_dupe);
			return;
		}
		CHECK(&in_dupe != &in_orig);
		CHECK((Object *)in_dupe.object == (Object *)in_orig.object);
		if (copies_containers(way)) {
			check_variants(in_dupe.list, in_orig.list);
			check_variants(in_dupe.table, in_orig.table);
			CHECK(!in_dupe.bytes.identity_compare(in_orig.bytes));
		} else {
			CHECK(in_dupe.list.is_same_instance(in_orig.list));
			CHECK(in_dupe.table.is_same_instance(in_orig.table));
			CHECK(in_dupe.bytes.identity_compare(in_orig.bytes));
		}
		check_resource(in_dupe.single, in_orig.single, true);
		check_resource(in_dupe.single_scene_local, in_orig.single_scene_local, true);
	}
};

// Fills each probe, duplicates it with the given call and audits the result.
template <class Duplicate>
void expect_duplicates(const Way &in_way, Duplicate in_duplicate) {
	for (const Ref<DuplicateProbe> &orig : make_probes()) {
		INFO(orig->get_class());
		orig->fill();
		const Ref<Resource> dupe = in_duplicate(Ref<Resource>(orig));
		const DuplicateProbe *copy = Object::cast_to<DuplicateProbe>(dupe.ptr());
		CHECK(copy != nullptr);
		if (copy != nullptr) {
			DuplicateAudit(in_way, orig->property_usage).check_probe(*copy, *orig.ptr());
		}
	}
}

TEST_CASE("[Resource] The probe resources split into built-in and external") {
	Ref<DuplicateProbe> probe = make_probe<ProbeStored>();
	probe->fill();

	for (int i = 0; i < 3; i++) {
		CHECK(probe->built_in[i]->is_built_in());
		CHECK_FALSE(probe->external[i]->is_built_in());
	}
}

TEST_CASE("[Resource] Resource::duplicate() without deep shares everything") {
	expect_duplicates({ Entry::RESOURCE_SHALLOW }, [](const Ref<Resource> &in_res) {
		return in_res->duplicate(false);
	});
}

TEST_CASE("[Resource] Resource::duplicate() with deep copies the built-in resources") {
	expect_duplicates({ Entry::RESOURCE_DEEP }, [](const Ref<Resource> &in_res) {
		return in_res->duplicate(true);
	});
}

TEST_CASE("[Resource] Resource::duplicate_deep() follows its mode") {
	for (int i = 0; i < RESOURCE_DEEP_DUPLICATE_MAX; i++) {
		const ResourceDeepDuplicateMode mode = ResourceDeepDuplicateMode(i);
		INFO(vformat("mode %d", i));
		expect_duplicates({ Entry::RESOURCE_DEEP_BY_MODE, mode }, [mode](const Ref<Resource> &in_res) {
			return in_res->duplicate_deep(mode);
		});
	}
}

TEST_CASE("[Resource] Resource::duplicate_for_local_scene() copies the scene-local resources") {
	// Whether the probe itself is scene-local must not change what its contents do.
	for (int flags = 0; flags < 4; flags++) {
		const bool probe_is_local = flags & 1;
		const bool externals_are_local = flags & 2;
		INFO(vformat("probe local: %s, externals local: %s", probe_is_local ? "yes" : "no", externals_are_local ? "yes" : "no"));
		expect_duplicates({ Entry::LOCAL_SCENE }, [=](const Ref<Resource> &in_res) {
			if (probe_is_local) {
				in_res->set_local_to_scene(true);
			}
			if (externals_are_local) {
				Object::cast_to<DuplicateProbe>(in_res.ptr())->mark_external_as_scene_local();
			}
			HashMap<Ref<Resource>, Ref<Resource>> remap_cache;
			Entity stand_in_scene;
			return in_res->duplicate_for_local_scene(&stand_in_scene, remap_cache);
		});
	}
}

TEST_CASE("[Resource] Variant::duplicate() without deep shares the resources and copies nothing deeper") {
	expect_duplicates({ Entry::VARIANT_SHALLOW }, [](const Ref<Resource> &in_res) {
		return Variant(in_res).duplicate(false);
	});
}

TEST_CASE("[Resource] Variant::duplicate() with deep copies containers but not resources") {
	expect_duplicates({ Entry::VARIANT_DEEP }, [](const Ref<Resource> &in_res) {
		return Variant(in_res).duplicate(true);
	});
}

TEST_CASE("[Resource] Variant::duplicate_deep() follows its mode") {
	for (int i = 0; i < RESOURCE_DEEP_DUPLICATE_MAX; i++) {
		const ResourceDeepDuplicateMode mode = ResourceDeepDuplicateMode(i);
		INFO(vformat("mode %d", i));
		expect_duplicates({ Entry::VARIANT_DEEP_BY_MODE, mode }, [mode](const Ref<Resource> &in_res) {
			return Variant(in_res).duplicate_deep(mode);
		});
	}
}

// The variant walks the containers and hands each resource it finds to the resource's own copying.
// That handover happens many times for one array, and every use of a resource must still end up
// at the same single copy.
TEST_CASE("[Resource] A Variant keeps one copy per resource when the resource is not the root") {
	struct Call {
		const char *label;
		Variant (*duplicate)(const Array &);
		bool copies;
	};
	const Call calls[] = {
		{ "duplicate(false)", [](const Array &in_list) { return Variant(in_list).duplicate(false); }, false },
		{ "duplicate(true)", [](const Array &in_list) { return Variant(in_list).duplicate(true); }, false },
		{ "duplicate_deep(NONE)", [](const Array &in_list) { return Variant(in_list).duplicate_deep(RESOURCE_DEEP_DUPLICATE_NONE); }, false },
		{ "duplicate_deep(ALL)", [](const Array &in_list) { return Variant(in_list).duplicate_deep(RESOURCE_DEEP_DUPLICATE_ALL); }, true },
	};
	for (const Call &call : calls) {
		INFO(call.label);
		Ref<Resource> orig;
		orig.instantiate();
		orig->set_name("shared one");
		Dictionary self_map;
		self_map[orig] = orig;
		Array list;
		list.push_back(orig);
		list.push_back(self_map);

		const Array dupe_list = call.duplicate(list);
		const Ref<Resource> dupe_first = dupe_list[0];
		CHECK((dupe_first != orig) == call.copies);

		// All three uses of the resource, as element, key and value, lead to one object.
		const Dictionary dupe_map = dupe_list[1];
		CHECK(dupe_map.get_key_at_index(0) == dupe_first);
		CHECK(dupe_map.get_value_at_index(0) == dupe_first);
		if (call.copies) {
			CHECK(dupe_first->get_name() == "shared one");
			// A second call starts with an empty record, so it makes new copies.
			const Array second_list = call.duplicate(list);
			CHECK(second_list[0] != dupe_list[0]);
		}
	}
}

TEST_CASE("[Resource] Saving and loading") {
	Ref<Resource> resource = heap_new(Resource);
	resource->set_name("Round trip");
	resource->set_meta("Point", Vector2i(12, -7));
	const String awkward_text = "tab\there\nnew line\\back slash\nlast";
	resource->set_meta("text", awkward_text);
	Ref<Resource> sub_resource = heap_new(Resource);
	sub_resource->set_name("Held in a meta entry");
	resource->set_meta("held", sub_resource);

	for (const char *file : { "round_trip.oresb", "round_trip.ores" }) {
		INFO(file);
		const String path = TestUtils::get_temp_path(file);
		CHECK(ResourceSaver::save(resource, path) == OK);

		const Ref<Resource> loaded = ResourceLoader::load(path);
		REQUIRE_MESSAGE(loaded.is_valid(), "The saved file should load.");
		CHECK(loaded->get_name() == "Round trip");
		CHECK(loaded->get_meta("Point") == Vector2i(12, -7));
		CHECK(loaded->get_meta("text") == awkward_text);
		const Ref<Resource> loaded_held = loaded->get_meta("held");
		REQUIRE_MESSAGE(loaded_held.is_valid(), "The nested resource should load.");
		CHECK(loaded_held->get_name() == "Held in a meta entry");
	}
}

TEST_CASE("[Resource] A loop of references is cut where it closes") {
	Ref<Resource> first = heap_new(Resource);
	first->set_name("first");
	Ref<Resource> second = heap_new(Resource);
	second->set_name("second");
	Ref<Resource> third = heap_new(Resource);
	third->set_name("third");
	first->set_meta("link", second);
	second->set_meta("link", third);
	third->set_meta("link", second);

	for (const char *file : { "loop.oresb", "loop.ores" }) {
		INFO(file);
		const String path = TestUtils::get_temp_path(file);
		// The unsaved resources are not cached, which the saver reports. That is expected here.
		MUTE_ERROR_PRINTING;
		ResourceSaver::save(first, path);
		const Ref<Resource> loaded_first = ResourceLoader::load(path);
		UNMUTE_ERROR_PRINTING;

		REQUIRE_MESSAGE(loaded_first.is_valid(), "The saved file should load.");
		CHECK(loaded_first->get_name() == "first");
		const Ref<Resource> loaded_second = loaded_first->get_meta("link");
		REQUIRE_MESSAGE(loaded_second.is_valid(), "The second link should load.");
		CHECK(loaded_second->get_name() == "second");
		const Ref<Resource> loaded_third = loaded_second->get_meta("link");
		REQUIRE_MESSAGE(loaded_third.is_valid(), "The third link should load.");
		CHECK(loaded_third->get_name() == "third");
		CHECK_FALSE(loaded_third->has_meta("link"));
	}

	// The loop would keep all three alive for good.
	third->remove_meta("link");
}

TEST_CASE("[Resource] A cached resource keeps its cache path") {
	const String cached_path = "res://cached_probe.tres";
	Ref<Resource> resource;
	resource.instantiate();
	resource->set_path(cached_path);

	MUTE_ERROR_PRINTING;
	resource->set_path_cache("res://other_probe.tres");
	UNMUTE_ERROR_PRINTING;
	CHECK(resource->get_path() == cached_path);
	CHECK(ResourceCache::get_ref(cached_path) == resource);

	resource.unref();
	CHECK_FALSE(ResourceCache::has(cached_path));
}

TEST_CASE("[Resource] An uncached resource takes a raw path") {
	const String raw_path = "res://raw_probe.tres";
	Ref<Resource> resource;
	resource.instantiate();
	resource->set_path_cache(raw_path);
	CHECK(resource->get_path() == raw_path);
	CHECK_FALSE(ResourceCache::has(raw_path));
}

void load_each_path(void *in_paths) {
	for (const String &path : *static_cast<const Vector<String> *>(in_paths)) {
		// A load that starts inside a pool task spawns a second task and completes inline.
		ResourceLoader::load(path, "", ResourceLoader::CACHE_MODE_IGNORE);
	}
}

TEST_CASE("[ResourceLoader] Loads started from a pool task release their tokens") {
	Vector<String> paths;
	for (int i = 0; i < 24; i++) {
		Ref<Resource> resource;
		resource.instantiate();
		const String path = TestUtils::get_temp_path(vformat("from_pool_%d.ores", i));
		ResourceSaver::save(resource, path);
		paths.push_back(path);
	}
	const int objects_before = ObjectRegistry::get_object_count();

	const WorkerThreadPool::TaskID task = WorkerThreadPool::get_singleton()->add_native_task(&load_each_path, &paths);
	WorkerThreadPool::get_singleton()->wait_for_task_completion(task);

	// The tasks that the loads spawned finish on their own, so allow them time to let go of their tokens.
	const uint64_t give_up_at = OS::get_singleton()->get_ticks_msec() + 5000;
	while (ObjectRegistry::get_object_count() > objects_before && OS::get_singleton()->get_ticks_msec() < give_up_at) {
		OS::get_singleton()->delay_usec(10000);
	}
	CHECK(ObjectRegistry::get_object_count() == objects_before);
}

struct UncachedLoad {
	String path;
	Ref<Resource> loaded;
	Error error = FAILED;
};

void load_uncached(void *in_load) {
	UncachedLoad &load = *static_cast<UncachedLoad *>(in_load);
	load.loaded = ResourceLoader::load(load.path, "", ResourceLoader::CACHE_MODE_IGNORE, &load.error);
}

TEST_CASE("[ResourceLoader] An uncached load waits when the path is already listed") {
	Ref<Resource> resource;
	resource.instantiate();
	UncachedLoad uncached;
	uncached.path = TestUtils::get_temp_path("listed_then_uncached.ores");
	ResourceSaver::save(resource, uncached.path);

	// A requested load stays listed until it is collected.
	CHECK(ResourceLoader::load_threaded_request(uncached.path) == OK);
	const WorkerThreadPool::TaskID task = WorkerThreadPool::get_singleton()->add_native_task(&load_uncached, &uncached);
	WorkerThreadPool::get_singleton()->wait_for_task_completion(task);

	CHECK(uncached.error == OK);
	CHECK(uncached.loaded.is_valid());
	CHECK(ResourceLoader::load_threaded_get(uncached.path).is_valid());
}

// A template build has no editor hint, so its uid lookup never asks the loaders.
#ifdef TOOLS_ENABLED
class UidAskCounter final : public ResourceFormatLoader {
public:
	mutable int asked = 0;

	void get_recognized_extensions(List<String> *in_extensions) const override {
		in_extensions->push_back("uidcount");
	}

	ResourceUID::ID get_resource_uid(const String &in_path) const override {
		asked++;
		return ResourceUID::INVALID_ID;
	}
};

TEST_CASE("[ResourceLoader] A uid lookup asks only loaders that recognize the path") {
	const String uid_text = "uid://dm3rdgs30kfci";
	const ResourceUID::ID expected_uid = ResourceUID::get_singleton()->text_to_id(uid_text);
	Ref<UidAskCounter> counter;
	counter.instantiate();
	ResourceLoader::add_resource_format_loader(counter, true);

	// Both files have a uid beside them. Only one has an extension that a loader recognizes.
	const String recognized_path = TestUtils::get_temp_path("uid_probe.oshader");
	const String unknown_path = TestUtils::get_temp_path("uid_probe.notaresource");
	FileAccess::open(recognized_path + ".uid", FileAccess::WRITE)->store_line(uid_text);
	FileAccess::open(unknown_path + ".uid", FileAccess::WRITE)->store_line(uid_text);

	// Outside the editor the lookup reads only the uid cache, never the files.
	const bool was_editor = Engine::get_singleton()->is_editor_hint();
	Engine::get_singleton()->set_editor_hint(true);
	CHECK(ResourceLoader::get_resource_uid(TestUtils::get_temp_path("uid_probe.uidcount")) == ResourceUID::INVALID_ID);
	CHECK(counter->asked == 1);
	CHECK(ResourceLoader::get_resource_uid(recognized_path) == expected_uid);
	CHECK(ResourceLoader::get_resource_uid(unknown_path) == expected_uid);
	CHECK(counter->asked == 1);
	Engine::get_singleton()->set_editor_hint(was_editor);
	ResourceLoader::remove_resource_format_loader(counter);
}
#endif // TOOLS_ENABLED

} // namespace TestResource
