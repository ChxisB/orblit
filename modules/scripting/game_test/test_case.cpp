/**************************************************************************/
/*  test_case.cpp                                                         */

#include "test_case.h"

#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

TestCase::TestCase() {
	random.instantiate();
}

void TestCase::record(const String &in_message, const String &in_detail) {
	failures.push_back(in_message.is_empty() ? in_detail : vformat("%s (%s)", in_message, in_detail));
}

void TestCase::before_each() {
	ORBLIT_VIRTUAL_CALL(_before_each);
}

void TestCase::after_each() {
	ORBLIT_VIRTUAL_CALL(_after_each);
}

void TestCase::attach(Stage *in_stage, uint64_t in_seed) {
	stage = in_stage;
	random->set_seed(in_seed);
}

Vector<String> TestCase::get_failures() const {
	return failures;
}

void TestCase::clear_failures() {
	failures.clear();
}

Stage *TestCase::get_stage() const {
	return stage;
}

Ref<RandomNumberGenerator> TestCase::get_random() const {
	return random;
}

void TestCase::step(int in_frames) {
	RETURN_IF_NULL_MSG(stage, "A test case steps only when a runner has attached it to a stage.");
	for (int i = 0; i < in_frames; i++) {
		stage->physics_process(STEP_DELTA);
		stage->process(STEP_DELTA);
	}
}

void TestCase::assert_true(bool in_condition, const String &in_message) {
	if (!in_condition) {
		record(in_message, "expected true");
	}
}

void TestCase::assert_false(bool in_condition, const String &in_message) {
	if (in_condition) {
		record(in_message, "expected false");
	}
}

void TestCase::assert_equal(const Variant &in_expected, const Variant &in_actual, const String &in_message) {
	if (in_expected != in_actual) {
		record(in_message, vformat("expected %s, got %s", in_expected.stringify(), in_actual.stringify()));
	}
}

void TestCase::assert_not_equal(const Variant &in_unexpected, const Variant &in_actual, const String &in_message) {
	if (in_unexpected == in_actual) {
		record(in_message, vformat("expected anything but %s", in_unexpected.stringify()));
	}
}

void TestCase::assert_almost_equal(double in_expected, double in_actual, double in_tolerance, const String &in_message) {
	if (!(Math::abs(in_expected - in_actual) <= in_tolerance)) {
		record(in_message, vformat("expected %s within %s, got %s", String::num(in_expected), String::num(in_tolerance), String::num(in_actual)));
	}
}

void TestCase::fail(const String &in_message) {
	failures.push_back(in_message);
}

void TestCase::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_stage"), &TestCase::get_stage);
	ClassRegistry::bind_method(D_METHOD("get_random"), &TestCase::get_random);
	ClassRegistry::bind_method(D_METHOD("step", "frames"), &TestCase::step, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("assert_true", "condition", "message"), &TestCase::assert_true, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("assert_false", "condition", "message"), &TestCase::assert_false, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("assert_equal", "expected", "actual", "message"), &TestCase::assert_equal, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("assert_not_equal", "unexpected", "actual", "message"), &TestCase::assert_not_equal, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("assert_almost_equal", "expected", "actual", "tolerance", "message"), &TestCase::assert_almost_equal, DEFVAL(0.00001), DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("fail", "message"), &TestCase::fail);

	ORBLIT_VIRTUAL_BIND(_before_each);
	ORBLIT_VIRTUAL_BIND(_after_each);
}
