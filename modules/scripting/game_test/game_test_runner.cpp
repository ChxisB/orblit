/**************************************************************************/
/*  game_test_runner.cpp                                                  */

#include "game_test_runner.h"

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/string/char_utils.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace {

constexpr int MAX_LEAK_CLASSES = 8;

using LiveObjects = HashMap<ObjectID, StringName>;

LiveObjects live_objects() {
	LiveObjects live;
	// The registry stays locked while the callback runs, so the callback only reads.
	ObjectRegistry::debug_objects(
			[](Object *in_object, void *in_live) {
				static_cast<LiveObjects *>(in_live)->insert(in_object->get_instance_id(), in_object->get_class_name());
			},
			&live);
	return live;
}

String describe_leaks(const LiveObjects &in_before) {
	HashMap<StringName, int> counts;
	for (const KeyValue<ObjectID, StringName> &live : live_objects()) {
		if (!in_before.has(live.key)) {
			counts[live.value]++;
		}
	}
	if (counts.is_empty()) {
		return String();
	}
	Vector<String> classes;
	for (const KeyValue<StringName, int> &count : counts) {
		if (classes.size() == MAX_LEAK_CLASSES) {
			classes.push_back("...");
			break;
		}
		classes.push_back(vformat("%s x%d", count.key, count.value));
	}
	return "Objects outlived the test: " + String(", ").join(classes);
}

Ref<TestCase> instantiate_native(const StringName &in_class) {
	return Ref<TestCase>(Object::cast_to<TestCase>(ClassRegistry::instantiate(in_class)));
}

Ref<TestCase> instantiate_script(const StringName &in_class) {
	Ref<Script> script = ResourceLoader::load(ScriptSystem::get_global_class_path(in_class));
	RETURN_VALUE_IF_MSG(script.is_null(), Ref<TestCase>(), vformat("The script of the test case %s did not load.", in_class));
	Ref<TestCase> test_case = instantiate_native(ScriptSystem::get_global_class_native_base(in_class));
	RETURN_VALUE_IF(test_case.is_null(), Ref<TestCase>());
	test_case->set_script(script);
	return test_case;
}

// A C# method keeps its own name in the engine, so `TestPasses` is a test as well as `test_passes`.
bool is_test_name(const String &in_name_arg) {
	if (in_name_arg.begins_with("test_")) {
		return true;
	}
	return in_name_arg.begins_with("Test") && in_name_arg.length() > 4 && is_ascii_upper_case(in_name_arg[4]);
}

Vector<String> test_names(const Ref<TestCase> &in_case) {
	List<MethodInfo> methods;
	in_case->get_method_list(&methods);
	Vector<String> names;
	for (const MethodInfo &method : methods) {
		if (is_test_name(method.name)) {
			names.push_back(method.name);
		}
	}
	names.sort();
	return names;
}

} //namespace

GameTestRunner::GameTestRunner(Stage *in_stage, const GameTestOptions &in_options) :
		stage(in_stage), options(in_options) {
	Window *root = stage->get_root();
	for (int i = 0; i < root->get_child_count(); i++) {
		kept_children.insert(root->get_child(i)->get_instance_id());
	}
}

void GameTestRunner::add_case(const String &in_name_arg, const Ref<TestCase> &in_case) {
	entries.push_back({ in_name_arg, in_case });
}

void GameTestRunner::discover() {
	LocalVector<StringName> natives;
	ClassRegistry::get_inheriters_from_class("TestCase", natives);
	for (const StringName &name : natives) {
		if (ClassRegistry::can_instantiate(name)) {
			add_case(name, instantiate_native(name));
		}
	}
	LocalVector<StringName> scripted;
	ScriptSystem::get_global_class_list(scripted);
	for (const StringName &name : scripted) {
		if (ClassRegistry::is_parent_class(ScriptSystem::get_global_class_native_base(name), "TestCase") && !ScriptSystem::is_global_class_abstract(name)) {
			Ref<TestCase> test_case = instantiate_script(name);
			if (test_case.is_valid()) {
				add_case(name, test_case);
			}
		}
	}
}

void GameTestRunner::clear_root() {
	Window *root = stage->get_root();
	for (int i = root->get_child_count() - 1; i >= 0; i--) {
		Entity *child = root->get_child(i);
		if (!kept_children.has(child->get_instance_id())) {
			root->remove_child(child);
			heap_delete(child);
		}
	}
	// One step lets the stage flush what the test queued for deletion.
	stage->physics_process(TestCase::STEP_DELTA);
}

Vector<String> GameTestRunner::run_once(Entry &in_entry, const String &in_test, uint64_t in_seed) {
	TestCase *test_case = in_entry.test_case.ptr();
	test_case->clear_failures();
	test_case->attach(stage, in_seed);
	test_case->before_each();
	Callable::CallError error;
	test_case->callp(in_test, nullptr, 0, error);
	if (error.error != Callable::CallError::CALL_OK) {
		test_case->fail(vformat("%s could not be called without arguments.", in_test));
	}
	test_case->after_each();
	clear_root();
	return test_case->get_failures();
}

GameTestResult GameTestRunner::run_test(Entry &in_entry, const String &in_test) {
	GameTestResult result{ in_entry.name, in_test, Vector<String>() };
	const uint64_t seed = options.seed ^ vformat("%s.%s", in_entry.name, in_test).hash64();
	result.failures = run_once(in_entry, in_test, seed);
	if (!result.passed()) {
		return result;
	}
	const LiveObjects before = live_objects();
	result.failures = run_once(in_entry, in_test, seed);
	if (result.passed()) {
		const String leaks = describe_leaks(before);
		if (!leaks.is_empty()) {
			result.failures.push_back(leaks);
		}
	}
	return result;
}

Vector<GameTestResult> GameTestRunner::run() {
	Vector<GameTestResult> results;
	for (Entry &entry : entries) {
		for (const String &test : test_names(entry.test_case)) {
			if (options.filter.is_empty() || vformat("%s.%s", entry.name, test).contains(options.filter)) {
				results.push_back(run_test(entry, test));
			}
		}
	}
	return results;
}
