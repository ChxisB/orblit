/**************************************************************************/
/*  test_case.h                                                           */

#pragma once

#include "core/math/random_number_generator.h"
#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"

class Stage;

// The base of a test. A method whose name starts with `test_` is one test.
// A failed assertion is recorded and the test goes on, because the engine is
// built without exceptions. A test passes when it recorded nothing.
// The runner runs each passing test twice and counts the objects that the
// second run left alive. It frees every entity a test adds to the stage root.
class TestCase : public RefCounted {
	ORBLIT_CLASS(TestCase, RefCounted);

	Stage *stage = nullptr;
	Ref<RandomNumberGenerator> random;
	Vector<String> failures;

	void record(const String &p_message, const String &p_detail);

protected:
	static void register_members();

	ORBLIT_VIRTUAL0(_before_each)
	ORBLIT_VIRTUAL0(_after_each)

public:
	static constexpr double STEP_DELTA = 1.0 / 60.0;

	TestCase();

	void before_each();
	void after_each();

	void attach(Stage *p_stage, uint64_t p_seed);
	Vector<String> get_failures() const;
	void clear_failures();

	Stage *get_stage() const;
	Ref<RandomNumberGenerator> get_random() const;
	void step(int p_frames);

	void assert_true(bool p_condition, const String &p_message = "");
	void assert_false(bool p_condition, const String &p_message = "");
	void assert_equal(const Variant &p_expected, const Variant &p_actual, const String &p_message = "");
	void assert_not_equal(const Variant &p_unexpected, const Variant &p_actual, const String &p_message = "");
	void assert_almost_equal(double p_expected, double p_actual, double p_tolerance = 0.00001, const String &p_message = "");
	void fail(const String &p_message);
};
