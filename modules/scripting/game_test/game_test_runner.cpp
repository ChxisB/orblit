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
			[](Object *p_object, void *p_live) {
				static_cast<LiveObjects *>(p_live)->insert(p_object->get_instance_id(), p_object->get_class_name());
			},
			&live);
	return live;
}

String describe_leaks(const LiveObjects &p_before) {
	HashMap<StringName, int> counts;
	for (const KeyValue<ObjectID, StringName> &live : live_objects()) {
		if (!p_before.has(live.key)) {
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

Ref<TestCase> instantiate_native(const StringName &p_class) {
	return Ref<TestCase>(Object::cast_to<TestCase>(ClassRegistry::instantiate(p_class)));
}

Ref<TestCase> instantiate_script(const StringName &p_class) {
	Ref<Script> script = ResourceLoader::load(ScriptSystem::get_global_class_path(p_class));
	ERR_FAIL_COND_V_MSG(script.is_null(), Ref<TestCase>(), vformat("The script of the test case %s did not load.", p_class));
	Ref<TestCase> test_case = instantiate_native(ScriptSystem::get_global_class_native_base(p_class));
	ERR_FAIL_COND_V(test_case.is_null(), Ref<TestCase>());
	test_case->set_script(script);
	return test_case;
}

// A C# method keeps its own name in the engine, so `TestPasses` is a test as well as `test_passes`.
bool is_test_name(const String &p_name) {
	if (p_name.begins_with("test_")) {
		return true;
	}
	return p_name.begins_with("Test") && p_name.length() > 4 && is_ascii_upper_case(p_name[4]);
}

Vector<String> test_names(const Ref<TestCase> &p_case) {
	List<MethodInfo> methods;
	p_case->get_method_list(&methods);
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

GameTestRunner::GameTestRunner(Stage *p_stage, const GameTestOptions &p_options) :
		stage(p_stage), options(p_options) {
	Window *root = stage->get_root();
	for (int i = 0; i < root->get_child_count(); i++) {
		kept_children.insert(root->get_child(i)->get_instance_id());
	}
}

void GameTestRunner::add_case(const String &p_name, const Ref<TestCase> &p_case) {
	entries.push_back({ p_name, p_case });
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
			memdelete(child);
		}
	}
	// One step lets the stage flush what the test queued for deletion.
	stage->physics_process(TestCase::STEP_DELTA);
}

Vector<String> GameTestRunner::run_once(Entry &p_entry, const String &p_test, uint64_t p_seed) {
	TestCase *test_case = p_entry.test_case.ptr();
	test_case->clear_failures();
	test_case->attach(stage, p_seed);
	test_case->before_each();
	Callable::CallError error;
	test_case->callp(p_test, nullptr, 0, error);
	if (error.error != Callable::CallError::CALL_OK) {
		test_case->fail(vformat("%s could not be called without arguments.", p_test));
	}
	test_case->after_each();
	clear_root();
	return test_case->get_failures();
}

GameTestResult GameTestRunner::run_test(Entry &p_entry, const String &p_test) {
	GameTestResult result{ p_entry.name, p_test, Vector<String>() };
	const uint64_t seed = options.seed ^ vformat("%s.%s", p_entry.name, p_test).hash64();
	result.failures = run_once(p_entry, p_test, seed);
	if (!result.passed()) {
		return result;
	}
	const LiveObjects before = live_objects();
	result.failures = run_once(p_entry, p_test, seed);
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
