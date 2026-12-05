/**************************************************************************/
/*  test_case.cpp                                                         */

#include "test_case.h"

#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

TestCase::TestCase() {
	random.instantiate();
}

void TestCase::record(const String &p_message, const String &p_detail) {
	failures.push_back(p_message.is_empty() ? p_detail : vformat("%s (%s)", p_message, p_detail));
}

void TestCase::before_each() {
	ORBLIT_VIRTUAL_CALL(_before_each);
}

void TestCase::after_each() {
	ORBLIT_VIRTUAL_CALL(_after_each);
}

void TestCase::attach(Stage *p_stage, uint64_t p_seed) {
	stage = p_stage;
	random->set_seed(p_seed);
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

void TestCase::step(int p_frames) {
	ERR_FAIL_NULL_MSG(stage, "A test case steps only when a runner has attached it to a stage.");
	for (int i = 0; i < p_frames; i++) {
		stage->physics_process(STEP_DELTA);
		stage->process(STEP_DELTA);
	}
}

void TestCase::assert_true(bool p_condition, const String &p_message) {
	if (!p_condition) {
		record(p_message, "expected true");
	}
}

void TestCase::assert_false(bool p_condition, const String &p_message) {
	if (p_condition) {
		record(p_message, "expected false");
	}
}

void TestCase::assert_equal(const Variant &p_expected, const Variant &p_actual, const String &p_message) {
	if (p_expected != p_actual) {
		record(p_message, vformat("expected %s, got %s", p_expected.stringify(), p_actual.stringify()));
	}
}

void TestCase::assert_not_equal(const Variant &p_unexpected, const Variant &p_actual, const String &p_message) {
	if (p_unexpected == p_actual) {
		record(p_message, vformat("expected anything but %s", p_unexpected.stringify()));
	}
}

void TestCase::assert_almost_equal(double p_expected, double p_actual, double p_tolerance, const String &p_message) {
	if (!(Math::abs(p_expected - p_actual) <= p_tolerance)) {
		record(p_message, vformat("expected %s within %s, got %s", String::num(p_expected), String::num(p_tolerance), String::num(p_actual)));
	}
}

void TestCase::fail(const String &p_message) {
	failures.push_back(p_message);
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
