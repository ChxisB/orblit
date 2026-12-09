/**************************************************************************/
/*  test_resource.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_resource)

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/io/resource.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "scene/stage/entity.h"
#include "tests/test_utils.h"

#include <functional>

namespace TestResource {

enum TestDuplicateMode {
	TEST_MODE_RESOURCE_DUPLICATE_SHALLOW,
	TEST_MODE_RESOURCE_DUPLICATE_DEEP,
	TEST_MODE_RESOURCE_DUPLICATE_DEEP_WITH_MODE,
	TEST_MODE_RESOURCE_DUPLICATE_FOR_LOCAL_SCENE,
	TEST_MODE_VARIANT_DUPLICATE_SHALLOW,
	TEST_MODE_VARIANT_DUPLICATE_DEEP,
	TEST_MODE_VARIANT_DUPLICATE_DEEP_WITH_MODE,
};

class DuplicateGuineaPigData : public Object {
	ORBLIT_SOFTCLASS(DuplicateGuineaPigData, Object)

public:
	const Variant SENTINEL_1 = "A";
	const Variant SENTINEL_2 = 645;
	const Variant SENTINEL_3 = StringName("X");
	const Variant SENTINEL_4 = true;

	Ref<Resource> SUBRES_1 = heap_new(Resource);
	Ref<Resource> SUBRES_2 = heap_new(Resource);
	Ref<Resource> SUBRES_3 = heap_new(Resource);
	Ref<Resource> SUBRES_SL_1 = heap_new(Resource);
	Ref<Resource> SUBRES_SL_2 = heap_new(Resource);
	Ref<Resource> SUBRES_SL_3 = heap_new(Resource);

	Variant obj; // Variant helps with lifetime so duplicates pointing to the same don't try to double-free it.
	Array arr;
	Dictionary dict;
	Variant packed; // A PackedByteArray, but using Variant to be able to tell if the array is shared or not.
	Ref<Resource> subres;
	Ref<Resource> subres_sl;

	void set_defaults() {
		SUBRES_1->set_name("juan");
		SUBRES_2->set_name("you");
		SUBRES_3->set_name("tree");
		SUBRES_SL_1->set_name("maybe_scene_local");
		SUBRES_SL_2->set_name("perhaps_local_to_scene");
		SUBRES_SL_3->set_name("sometimes_locality_scenial");

		// To try some cases of internal and external.
		SUBRES_1->set_path_cache("");
		SUBRES_2->set_path_cache("local://hehe");
		SUBRES_3->set_path_cache("res://some.oscn::1");
		ASSERT_IN_DEV_BUILD(SUBRES_1->is_built_in());
		ASSERT_IN_DEV_BUILD(SUBRES_2->is_built_in());
		ASSERT_IN_DEV_BUILD(SUBRES_3->is_built_in());
		SUBRES_SL_1->set_path_cache("res://thing.oscnb");
		SUBRES_SL_2->set_path_cache("C:/not/really/possible/but/still/external");
		SUBRES_SL_3->set_path_cache("/this/neither");
		ASSERT_IN_DEV_BUILD(!SUBRES_SL_1->is_built_in());
		ASSERT_IN_DEV_BUILD(!SUBRES_SL_2->is_built_in());
		ASSERT_IN_DEV_BUILD(!SUBRES_SL_3->is_built_in());

		obj = heap_new(Object);

		// Construct enough cases to test deep recursion involving resources;
		// we mix some primitive values with recurses nested in different ways,
		// acting as array values and dictionary keys and values, some of those
		// being marked as scene-local when for subcases where scene-local is relevant.

		arr.push_back(SENTINEL_1);
		arr.push_back(SUBRES_1);
		arr.push_back(SUBRES_SL_1);
		{
			Dictionary d;
			d[SENTINEL_2] = SENTINEL_3;
			d[SENTINEL_4] = SUBRES_2;
			d[SUBRES_3] = SUBRES_SL_2;
			d[SUBRES_SL_3] = SUBRES_1;
			arr.push_back(d);
		}

		dict[SENTINEL_4] = SENTINEL_1;
		dict[SENTINEL_2] = SUBRES_2;
		dict[SUBRES_3] = SUBRES_SL_1;
		dict[SUBRES_SL_2] = SUBRES_1;
		{
			Array a;
			a.push_back(SENTINEL_3);
			a.push_back(SUBRES_2);
			a.push_back(SUBRES_SL_3);
			dict[SENTINEL_4] = a;
		}

		packed = PackedByteArray{ 0xaa, 0xbb, 0xcc };

		subres = SUBRES_1;
		subres_sl = SUBRES_SL_1;
	}

	void verify_empty() const {
		CHECK(obj.get_type() == Variant::NIL);
		CHECK(arr.size() == 0);
		CHECK(dict.size() == 0);
		CHECK(packed.get_type() == Variant::NIL);
		CHECK(subres.is_null());
	}

	void verify_duplication(const DuplicateGuineaPigData *in_orig, uint32_t in_property_usage, TestDuplicateMode in_test_mode, ResourceDeepDuplicateMode in_deep_mode) const {
		if (!(in_property_usage & PROPERTY_USAGE_STORAGE)) {
			verify_empty();
			return;
		}

		// To see if each resource involved is copied once at most,
		// and then the reference to the duplicate reused.
		HashMap<Resource *, Resource *> duplicates;

		auto _verify_resource = [&](const Ref<Resource> &in_dupe_res, const Ref<Resource> &in_orig_res, bool in_is_property = false) {
			bool expect_true_copy = (in_test_mode == TEST_MODE_RESOURCE_DUPLICATE_DEEP && in_orig_res->is_built_in()) ||
					(in_test_mode == TEST_MODE_RESOURCE_DUPLICATE_DEEP_WITH_MODE && in_deep_mode == RESOURCE_DEEP_DUPLICATE_INTERNAL && in_orig_res->is_built_in()) ||
					(in_test_mode == TEST_MODE_RESOURCE_DUPLICATE_DEEP_WITH_MODE && in_deep_mode == RESOURCE_DEEP_DUPLICATE_ALL) ||
					(in_test_mode == TEST_MODE_RESOURCE_DUPLICATE_FOR_LOCAL_SCENE && in_orig_res->is_local_to_scene()) ||
					(in_test_mode == TEST_MODE_VARIANT_DUPLICATE_DEEP_WITH_MODE && in_deep_mode == RESOURCE_DEEP_DUPLICATE_INTERNAL && in_orig_res->is_built_in()) ||
					(in_test_mode == TEST_MODE_VARIANT_DUPLICATE_DEEP_WITH_MODE && in_deep_mode == RESOURCE_DEEP_DUPLICATE_ALL);

			if (expect_true_copy) {
				if (in_deep_mode == RESOURCE_DEEP_DUPLICATE_NONE) {
					expect_true_copy = false;
				} else if (in_deep_mode == RESOURCE_DEEP_DUPLICATE_INTERNAL) {
					expect_true_copy = in_orig_res->is_built_in();
				}
			}

			if (in_is_property) {
				if ((in_property_usage & PROPERTY_USAGE_ALWAYS_DUPLICATE)) {
					expect_true_copy = true;
				} else if ((in_property_usage & PROPERTY_USAGE_NEVER_DUPLICATE)) {
					expect_true_copy = false;
				}
			}

			if (expect_true_copy) {
				CHECK(in_dupe_res != in_orig_res);
				CHECK(in_dupe_res->get_name() == in_orig_res->get_name());
				if (duplicates.has(in_orig_res.ptr())) {
					CHECK(duplicates[in_orig_res.ptr()] == in_dupe_res.ptr());
				} else {
					duplicates[in_orig_res.ptr()] = in_dupe_res.ptr();
				}
			} else {
				CHECK(in_dupe_res == in_orig_res);
			}
		};

		std::function<void(const Variant &in_a_arg, const Variant &in_b_arg)> _verify_deep_copied_variants = [&](const Variant &in_a_arg, const Variant &in_b_arg) {
			CHECK(in_a_arg.get_type() == in_b_arg.get_type());
			const Ref<Resource> &res_a = in_a_arg;
			const Ref<Resource> &res_b = in_b_arg;
			if (res_a.is_valid()) {
				_verify_resource(res_a, res_b);
			} else if (in_a_arg.get_type() == Variant::ARRAY) {
				const Array &arr_a = in_a_arg;
				const Array &arr_b = in_b_arg;
				CHECK(!arr_a.is_same_instance(arr_b));
				CHECK(arr_a.size() == arr_b.size());
				for (int i = 0; i < arr_a.size(); i++) {
					_verify_deep_copied_variants(arr_a[i], arr_b[i]);
				}
			} else if (in_a_arg.get_type() == Variant::DICTIONARY) {
				const Dictionary &dict_a = in_a_arg;
				const Dictionary &dict_b = in_b_arg;
				CHECK(!dict_a.is_same_instance(dict_b));
				CHECK(dict_a.size() == dict_b.size());
				for (int i = 0; i < dict_a.size(); i++) {
					_verify_deep_copied_variants(dict_a.get_key_at_index(i), dict_b.get_key_at_index(i));
					_verify_deep_copied_variants(dict_a.get_value_at_index(i), dict_b.get_value_at_index(i));
				}
			} else {
				CHECK(in_a_arg == in_b_arg);
			}
		};

		CHECK(this != in_orig);

		CHECK((Object *)obj == (Object *)in_orig->obj);

		bool expect_true_copy = in_test_mode == TEST_MODE_RESOURCE_DUPLICATE_DEEP ||
				in_test_mode == TEST_MODE_RESOURCE_DUPLICATE_DEEP_WITH_MODE ||
				in_test_mode == TEST_MODE_RESOURCE_DUPLICATE_FOR_LOCAL_SCENE ||
				in_test_mode == TEST_MODE_VARIANT_DUPLICATE_DEEP ||
				in_test_mode == TEST_MODE_VARIANT_DUPLICATE_DEEP_WITH_MODE;
		if (expect_true_copy) {
			_verify_deep_copied_variants(arr, in_orig->arr);
			_verify_deep_copied_variants(dict, in_orig->dict);
			CHECK(!packed.identity_compare(in_orig->packed));
		} else {
			CHECK(arr.is_same_instance(in_orig->arr));
			CHECK(dict.is_same_instance(in_orig->dict));
			CHECK(packed.identity_compare(in_orig->packed));
		}

		_verify_resource(subres, in_orig->subres, true);
		_verify_resource(subres_sl, in_orig->subres_sl, true);
	}

	void enable_scene_local_subresources() {
		SUBRES_SL_1->set_local_to_scene(true);
		SUBRES_SL_2->set_local_to_scene(true);
		SUBRES_SL_3->set_local_to_scene(true);
	}

	virtual ~DuplicateGuineaPigData() {
		Object *obj_ptr = obj.get_validated_object();
		heap_delete(obj_ptr);
	}
};

#define DEFINE_DUPLICATE_GUINEA_PIG(m_class_name, m_property_usage) \
	class m_class_name : public Resource { \
		ORBLIT_CLASS(m_class_name, Resource) \
\
		DuplicateGuineaPigData data; \
\
	public: \
		void set_obj(Object *in_obj) { \
			data.obj = in_obj; \
		} \
		Object *get_obj() const { \
			return data.obj; \
		} \
\
		void set_arr(const Array &in_arr) { \
			data.arr = in_arr; \
		} \
		Array get_arr() const { \
			return data.arr; \
		} \
\
		void set_dict(const Dictionary &in_dict_arg) { \
			data.dict = in_dict_arg; \
		} \
		Dictionary get_dict() const { \
			return data.dict; \
		} \
\
		void set_packed(const Variant &in_packed) { \
			data.packed = in_packed; \
		} \
		Variant get_packed() const { \
			return data.packed; \
		} \
\
		void set_subres(const Ref<Resource> &in_subres) { \
			data.subres = in_subres; \
		} \
		Ref<Resource> get_subres() const { \
			return data.subres; \
		} \
\
		void set_subres_sl(const Ref<Resource> &in_subres) { \
			data.subres_sl = in_subres; \
		} \
		Ref<Resource> get_subres_sl() const { \
			return data.subres_sl; \
		} \
\
		void set_defaults() { \
			data.set_defaults(); \
		} \
\
		Object *get_data() { \
			return &data; \
		} \
\
		void verify_duplication(const Ref<Resource> &in_orig, int in_test_mode, int in_deep_mode) const { \
			const DuplicateGuineaPigData *orig_data = Object::cast_to<DuplicateGuineaPigData>(in_orig->call("get_data")); \
			data.verify_duplication(orig_data, m_property_usage, (TestDuplicateMode)in_test_mode, (ResourceDeepDuplicateMode)in_deep_mode); \
		} \
\
	protected: \
		static void register_members() { \
			ClassRegistry::bind_method(D_METHOD("set_obj", "obj"), &m_class_name::set_obj); \
			ClassRegistry::bind_method(D_METHOD("get_obj"), &m_class_name::get_obj); \
\
			ClassRegistry::bind_method(D_METHOD("set_arr", "arr"), &m_class_name::set_arr); \
			ClassRegistry::bind_method(D_METHOD("get_arr"), &m_class_name::get_arr); \
\
			ClassRegistry::bind_method(D_METHOD("set_dict", "dict"), &m_class_name::set_dict); \
			ClassRegistry::bind_method(D_METHOD("get_dict"), &m_class_name::get_dict); \
\
			ClassRegistry::bind_method(D_METHOD("set_packed", "packed"), &m_class_name::set_packed); \
			ClassRegistry::bind_method(D_METHOD("get_packed"), &m_class_name::get_packed); \
\
			ClassRegistry::bind_method(D_METHOD("set_subres", "subres"), &m_class_name::set_subres); \
			ClassRegistry::bind_method(D_METHOD("get_subres"), &m_class_name::get_subres); \
\
			ClassRegistry::bind_method(D_METHOD("set_subres_sl", "subres"), &m_class_name::set_subres_sl); \
			ClassRegistry::bind_method(D_METHOD("get_subres_sl"), &m_class_name::get_subres_sl); \
\
			ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "obj", PROPERTY_HINT_NONE, "", m_property_usage), "set_obj", "get_obj"); \
			ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "arr", PROPERTY_HINT_NONE, "", m_property_usage), "set_arr", "get_arr"); \
			ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "dict", PROPERTY_HINT_NONE, "", m_property_usage), "set_dict", "get_dict"); \
			ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "packed", PROPERTY_HINT_NONE, "", m_property_usage), "set_packed", "get_packed"); \
			ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "subres", PROPERTY_HINT_NONE, "", m_property_usage), "set_subres", "get_subres"); \
			ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "subres_sl", PROPERTY_HINT_NONE, "", m_property_usage), "set_subres_sl", "get_subres_sl"); \
\
			ClassRegistry::bind_method(D_METHOD("set_defaults"), &m_class_name::set_defaults); \
			ClassRegistry::bind_method(D_METHOD("get_data"), &m_class_name::get_data); \
			ClassRegistry::bind_method(D_METHOD("verify_duplication", "orig", "test_mode", "deep_mode"), &m_class_name::verify_duplication); \
		} \
\
	public: \
		static Ref<m_class_name> register_and_instantiate() { \
			static bool registered = false; \
			if (!registered) { \
				ORBLIT_REGISTER_CLASS(m_class_name); \
				registered = true; \
			} \
			return heap_new(m_class_name); \
		} \
	};

DEFINE_DUPLICATE_GUINEA_PIG(DuplicateGuineaPig_None, PROPERTY_USAGE_NONE)
DEFINE_DUPLICATE_GUINEA_PIG(DuplicateGuineaPig_Always, PROPERTY_USAGE_ALWAYS_DUPLICATE)
DEFINE_DUPLICATE_GUINEA_PIG(DuplicateGuineaPig_Storage, PROPERTY_USAGE_STORAGE)
DEFINE_DUPLICATE_GUINEA_PIG(DuplicateGuineaPig_Storage_Always, (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_ALWAYS_DUPLICATE))
DEFINE_DUPLICATE_GUINEA_PIG(DuplicateGuineaPig_Storage_Never, (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_NEVER_DUPLICATE))

TEST_CASE("[Resource] Duplication") {
	auto _run_test = [](
							 TestDuplicateMode in_test_mode,
							 ResourceDeepDuplicateMode in_deep_mode,
							 Ref<Resource> (*in_duplicate_fn)(const Ref<Resource> &)) -> void {
		LocalVector<Ref<Resource>> resources = {
			DuplicateGuineaPig_None::register_and_instantiate(),
			DuplicateGuineaPig_Always::register_and_instantiate(),
			DuplicateGuineaPig_Storage::register_and_instantiate(),
			DuplicateGuineaPig_Storage_Always::register_and_instantiate(),
			DuplicateGuineaPig_Storage_Never::register_and_instantiate(),
		};

		for (const Ref<Resource> &orig : resources) {
			INFO(orig->get_class());

			orig->call("set_defaults");
			const Ref<Resource> &dupe = in_duplicate_fn(orig);
			dupe->call("verify_duplication", orig, in_test_mode, in_deep_mode);
		}
	};

	SUBCASE("Resource::duplicate(), shallow") {
		_run_test(
				TEST_MODE_RESOURCE_DUPLICATE_SHALLOW,
				RESOURCE_DEEP_DUPLICATE_MAX,
				[](const Ref<Resource> &in_res) -> Ref<Resource> {
					return in_res->duplicate(false);
				});
	}

	SUBCASE("Resource::duplicate(), deep") {
		_run_test(
				TEST_MODE_RESOURCE_DUPLICATE_DEEP,
				RESOURCE_DEEP_DUPLICATE_MAX,
				[](const Ref<Resource> &in_res) -> Ref<Resource> {
					return in_res->duplicate(true);
				});
	}

	SUBCASE("Resource::duplicate_deep()") {
		static int deep_mode = 0;
		for (deep_mode = 0; deep_mode < RESOURCE_DEEP_DUPLICATE_MAX; deep_mode++) {
			_run_test(
					TEST_MODE_RESOURCE_DUPLICATE_DEEP_WITH_MODE,
					(ResourceDeepDuplicateMode)deep_mode,
					[](const Ref<Resource> &in_res) -> Ref<Resource> {
						return in_res->duplicate_deep((ResourceDeepDuplicateMode)deep_mode);
					});
		}
	}

	SUBCASE("Resource::duplicate_for_local_scene()") {
		static int mark_main_as_local = 0;
		static int mark_some_subs_as_local = 0;
		for (mark_main_as_local = 0; mark_main_as_local < 2; ++mark_main_as_local) { // Whether main is local-to-scene shouldn't matter.
			for (mark_some_subs_as_local = 0; mark_some_subs_as_local < 2; ++mark_some_subs_as_local) {
				_run_test(
						TEST_MODE_RESOURCE_DUPLICATE_FOR_LOCAL_SCENE,
						RESOURCE_DEEP_DUPLICATE_MAX,
						[](const Ref<Resource> &in_res) -> Ref<Resource> {
							if (mark_main_as_local) {
								in_res->set_local_to_scene(true);
							}
							if (mark_some_subs_as_local) {
								Object::cast_to<DuplicateGuineaPigData>(in_res->call("get_data"))->enable_scene_local_subresources();
							}
							HashMap<Ref<Resource>, Ref<Resource>> remap_cache;
							Entity fake_scene;
							return in_res->duplicate_for_local_scene(&fake_scene, remap_cache);
						});
			}
		}
	}

	SUBCASE("Variant::duplicate(), shallow") {
		_run_test(
				TEST_MODE_VARIANT_DUPLICATE_SHALLOW,
				RESOURCE_DEEP_DUPLICATE_MAX,
				[](const Ref<Resource> &in_res) -> Ref<Resource> {
					return Variant(in_res).duplicate(false);
				});
	}

	SUBCASE("Variant::duplicate(), deep") {
		_run_test(
				TEST_MODE_VARIANT_DUPLICATE_DEEP,
				RESOURCE_DEEP_DUPLICATE_MAX,
				[](const Ref<Resource> &in_res) -> Ref<Resource> {
					return Variant(in_res).duplicate(true);
				});
	}

	SUBCASE("Variant::duplicate_deep()") {
		static int deep_mode = 0;
		for (deep_mode = 0; deep_mode < RESOURCE_DEEP_DUPLICATE_MAX; deep_mode++) {
			_run_test(
					TEST_MODE_VARIANT_DUPLICATE_DEEP_WITH_MODE,
					(ResourceDeepDuplicateMode)deep_mode,
					[](const Ref<Resource> &in_res) -> Ref<Resource> {
						return Variant(in_res).duplicate_deep((ResourceDeepDuplicateMode)deep_mode);
					});
		}
	}

	SUBCASE("Via Variant, resource not being the root") {
		// Variant controls the deep copy, recursing until resources are found, and then
		// it's Resource who controls the deep copy from it onwards.
		// Therefore, we have to test if Variant is able to track unique duplicates across
		// multiple times Resource takes over.
		// Since the other test cases already prove Resource's mechanism to have at most
		// one duplicate per resource involved, the test for Variant is simple.

		Ref<Resource> res;
		res.instantiate();
		res->set_name("risi");
		Array a;
		a.push_back(res);
		{
			Dictionary d;
			d[res] = res;
			a.push_back(d);
		}

		Array dupe_a;
		Ref<Resource> dupe_res;

		SUBCASE("Variant::duplicate(), shallow") {
			dupe_a = Variant(a).duplicate(false);
			// Ensure it's referencing the original.
			dupe_res = dupe_a[0];
			CHECK(dupe_res == res);
		}
		SUBCASE("Variant::duplicate(), deep") {
			dupe_a = Variant(a).duplicate(true);
			// Ensure it's referencing the original.
			dupe_res = dupe_a[0];
			CHECK(dupe_res == res);
		}
		SUBCASE("Variant::duplicate_deep(), no resources") {
			dupe_a = Variant(a).duplicate_deep(RESOURCE_DEEP_DUPLICATE_NONE);
			// Ensure it's referencing the original.
			dupe_res = dupe_a[0];
			CHECK(dupe_res == res);
		}
		SUBCASE("Variant::duplicate_deep(), with resources") {
			dupe_a = Variant(a).duplicate_deep(RESOURCE_DEEP_DUPLICATE_ALL);
			// Ensure it's a copy.
			dupe_res = dupe_a[0];
			CHECK(dupe_res != res);
			CHECK(dupe_res->get_name() == "risi");

			// Ensure the map is already gone so we get new instances.
			Array dupe_a_2 = Variant(a).duplicate_deep(RESOURCE_DEEP_DUPLICATE_ALL);
			CHECK(dupe_a_2[0] != dupe_a[0]);
		}

		// Ensure all the usages are of the same resource.
		CHECK(((Dictionary)dupe_a[1]).get_key_at_index(0) == dupe_res);
		CHECK(((Dictionary)dupe_a[1]).get_value_at_index(0) == dupe_res);
	}
}

TEST_CASE("[Resource] Saving and loading") {
	Ref<Resource> resource = heap_new(Resource);
	resource->set_name("Hello world");
	resource->set_meta("ExampleMetadata", Vector2i(40, 80));
	resource->set_meta("string", "The\nstring\nwith\nunnecessary\nline\n\t\\\nbreaks");
	Ref<Resource> child_resource = heap_new(Resource);
	child_resource->set_name("I'm a child resource");
	resource->set_meta("other_resource", child_resource);
	const String save_path_binary = TestUtils::get_temp_path("resource.oresb");
	const String save_path_text = TestUtils::get_temp_path("resource.ores");
	ResourceSaver::save(resource, save_path_binary);
	ResourceSaver::save(resource, save_path_text);

	const Ref<Resource> &loaded_resource_binary = ResourceLoader::load(save_path_binary);
	CHECK_MESSAGE(
			loaded_resource_binary->get_name() == "Hello world",
			"The loaded resource name should be equal to the expected value.");
	CHECK_MESSAGE(
			loaded_resource_binary->get_meta("ExampleMetadata") == Vector2i(40, 80),
			"The loaded resource metadata should be equal to the expected value.");
	CHECK_MESSAGE(
			loaded_resource_binary->get_meta("string") == "The\nstring\nwith\nunnecessary\nline\n\t\\\nbreaks",
			"The loaded resource metadata should be equal to the expected value.");
	const Ref<Resource> &loaded_child_resource_binary = loaded_resource_binary->get_meta("other_resource");
	CHECK_MESSAGE(
			loaded_child_resource_binary->get_name() == "I'm a child resource",
			"The loaded child resource name should be equal to the expected value.");

	const Ref<Resource> &loaded_resource_text = ResourceLoader::load(save_path_text);
	CHECK_MESSAGE(
			loaded_resource_text->get_name() == "Hello world",
			"The loaded resource name should be equal to the expected value.");
	CHECK_MESSAGE(
			loaded_resource_text->get_meta("ExampleMetadata") == Vector2i(40, 80),
			"The loaded resource metadata should be equal to the expected value.");
	CHECK_MESSAGE(
			loaded_resource_text->get_meta("string") == "The\nstring\nwith\nunnecessary\nline\n\t\\\nbreaks",
			"The loaded resource metadata should be equal to the expected value.");
	const Ref<Resource> &loaded_child_resource_text = loaded_resource_text->get_meta("other_resource");
	CHECK_MESSAGE(
			loaded_child_resource_text->get_name() == "I'm a child resource",
			"The loaded child resource name should be equal to the expected value.");
}

TEST_CASE("[Resource] Breaking circular references on save") {
	Ref<Resource> resource_a = heap_new(Resource);
	resource_a->set_name("A");
	Ref<Resource> resource_b = heap_new(Resource);
	resource_b->set_name("B");
	Ref<Resource> resource_c = heap_new(Resource);
	resource_c->set_name("C");
	resource_a->set_meta("next", resource_b);
	resource_b->set_meta("next", resource_c);
	resource_c->set_meta("next", resource_b);

	const String save_path_binary = TestUtils::get_temp_path("resource.oresb");
	const String save_path_text = TestUtils::get_temp_path("resource.ores");
	ResourceSaver::save(resource_a, save_path_binary);
	// Suppress expected errors caused by the resources above being uncached.
	MUTE_ERROR_PRINTING;
	ResourceSaver::save(resource_a, save_path_text);

	const Ref<Resource> &loaded_resource_a_binary = ResourceLoader::load(save_path_binary);
	UNMUTE_ERROR_PRINTING;
	CHECK_MESSAGE(
			loaded_resource_a_binary->get_name() == "A",
			"The loaded resource name should be equal to the expected value.");
	const Ref<Resource> &loaded_resource_b_binary = loaded_resource_a_binary->get_meta("next");
	CHECK_MESSAGE(
			loaded_resource_b_binary->get_name() == "B",
			"The loaded child resource name should be equal to the expected value.");
	const Ref<Resource> &loaded_resource_c_binary = loaded_resource_b_binary->get_meta("next");
	CHECK_MESSAGE(
			loaded_resource_c_binary->get_name() == "C",
			"The loaded child resource name should be equal to the expected value.");
	CHECK_MESSAGE(
			!loaded_resource_c_binary->has_meta("next"),
			"The loaded child resource circular reference should be NULL.");

	const Ref<Resource> &loaded_resource_a_text = ResourceLoader::load(save_path_text);
	CHECK_MESSAGE(
			loaded_resource_a_text->get_name() == "A",
			"The loaded resource name should be equal to the expected value.");
	const Ref<Resource> &loaded_resource_b_text = loaded_resource_a_text->get_meta("next");
	CHECK_MESSAGE(
			loaded_resource_b_text->get_name() == "B",
			"The loaded child resource name should be equal to the expected value.");
	const Ref<Resource> &loaded_resource_c_text = loaded_resource_b_text->get_meta("next");
	CHECK_MESSAGE(
			loaded_resource_c_text->get_name() == "C",
			"The loaded child resource name should be equal to the expected value.");
	CHECK_MESSAGE(
			!loaded_resource_c_text->has_meta("next"),
			"The loaded child resource circular reference should be NULL.");

	// Break circular reference to avoid memory leak
	resource_c->remove_meta("next");
}

TEST_CASE("[Resource] A cached resource keeps its cache path") {
	const String cached_path = "res://test_cached_resource.tres";
	Ref<Resource> resource;
	resource.instantiate();
	resource->set_path(cached_path);

	MUTE_ERROR_PRINTING;
	resource->set_path_cache("res://another_path.tres");
	UNMUTE_ERROR_PRINTING;
	CHECK(resource->get_path() == cached_path);
	CHECK(ResourceCache::get_ref(cached_path) == resource);

	resource.unref();
	CHECK_FALSE(ResourceCache::has(cached_path));
}

TEST_CASE("[Resource] An uncached resource takes a raw path") {
	Ref<Resource> resource;
	resource.instantiate();
	resource->set_path_cache("res://test_raw_path.tres");
	CHECK(resource->get_path() == "res://test_raw_path.tres");
	CHECK_FALSE(ResourceCache::has("res://test_raw_path.tres"));
}

struct PoolLoadJob {
	Vector<String> paths;
};

static void load_from_pool_task(void *in_userdata) {
	const PoolLoadJob &job = *static_cast<const PoolLoadJob *>(in_userdata);
	for (const String &path : job.paths) {
		// A load started inside a pool task spawns a second task and completes inline.
		ResourceLoader::load(path, "", ResourceLoader::CACHE_MODE_IGNORE);
	}
}

TEST_CASE("[ResourceLoader] Loads started from a pool task release their tokens") {
	PoolLoadJob job;
	for (int i = 0; i < 32; i++) {
		Ref<Resource> resource;
		resource.instantiate();
		const String path = TestUtils::get_temp_path(vformat("pool_load_%d.ores", i));
		ResourceSaver::save(resource, path);
		job.paths.push_back(path);
	}
	const int baseline = ObjectRegistry::get_object_count();

	const WorkerThreadPool::TaskID task = WorkerThreadPool::get_singleton()->add_native_task(&load_from_pool_task, &job);
	WorkerThreadPool::get_singleton()->wait_for_task_completion(task);

	// The spawned tasks finish on their own, so give them time to let go of their tokens.
	const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + 5000;
	while (ObjectRegistry::get_object_count() > baseline && OS::get_singleton()->get_ticks_msec() < deadline) {
		OS::get_singleton()->delay_usec(10000);
	}
	CHECK(ObjectRegistry::get_object_count() == baseline);
}

class UidCountingLoader final : public ResourceFormatLoader {
public:
	mutable int uid_asks = 0;

	void get_recognized_extensions(List<String> *in_extensions) const override {
		in_extensions->push_back("uidcount");
	}

	ResourceUID::ID get_resource_uid(const String &in_path) const override {
		uid_asks++;
		return ResourceUID::INVALID_ID;
	}
};

TEST_CASE("[ResourceLoader] A uid lookup asks only loaders that recognize the path") {
	Ref<UidCountingLoader> counter;
	counter.instantiate();
	ResourceLoader::add_resource_format_loader(counter, true);
	const String shader_path = TestUtils::get_temp_path("uid_lookup.oshader");
	const String stray_path = TestUtils::get_temp_path("uid_lookup.notaresource");
	FileAccess::open(shader_path + ".uid", FileAccess::WRITE)->store_line("uid://dm3rdgs30kfci");
	FileAccess::open(stray_path + ".uid", FileAccess::WRITE)->store_line("uid://dm3rdgs30kfci");

	// Outside the editor the lookup reads only the uid cache, never the files.
	const bool was_editor = Engine::get_singleton()->is_editor_hint();
	Engine::get_singleton()->set_editor_hint(true);
	CHECK(ResourceLoader::get_resource_uid(TestUtils::get_temp_path("uid_lookup.uidcount")) == ResourceUID::INVALID_ID);
	CHECK(counter->uid_asks == 1);
	CHECK(ResourceLoader::get_resource_uid(shader_path) == 8060368642360689600);
	CHECK(ResourceLoader::get_resource_uid(stray_path) == 8060368642360689600);
	CHECK(counter->uid_asks == 1);
	Engine::get_singleton()->set_editor_hint(was_editor);
	ResourceLoader::remove_resource_format_loader(counter);
}

} // namespace TestResource
