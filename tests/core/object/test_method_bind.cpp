/**************************************************************************/
/*  test_method_bind.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_method_bind)

#include "core/object/class_registry.h"

namespace TestMethodBind {

class MethodBindTester : public Object {
	ORBLIT_CLASS(MethodBindTester, Object);

public:
	enum Test {
		TEST_METHOD,
		TEST_METHOD_ARGS,
		TEST_METHODC,
		TEST_METHODC_ARGS,
		TEST_METHODR,
		TEST_METHODR_ARGS,
		TEST_METHODRC,
		TEST_METHODRC_ARGS,
		TEST_METHOD_DEFARGS,
		TEST_METHOD_OBJECT_CAST,
		TEST_MAX,
	};

	enum class TestScoped {
		METHOD,
		METHOD_ARGS,
		METHODC,
		METHODC_ARGS,
		METHODR,
		METHODR_ARGS,
		METHODRC,
		METHODRC_ARGS,
		METHOD_DEFARGS,
		METHOD_OBJECT_CAST,
		MAX,
	};

	class ObjectSubclass : public Object {
		ORBLIT_SOFTCLASS(ObjectSubclass, Object);

	public:
		int value = 1;
	};

	int test_num = 0;

	bool test_valid[TEST_MAX];

	void test_method() {
		test_valid[TEST_METHOD] = true;
	}

	void test_method_args(int in_arg) {
		test_valid[TEST_METHOD_ARGS] = in_arg == test_num;
	}

	void test_methodc() {
		test_valid[TEST_METHODC] = true;
	}

	void test_methodc_args(int in_arg) {
		test_valid[TEST_METHODC_ARGS] = in_arg == test_num;
	}

	int test_methodr() {
		test_valid[TEST_METHODR] = true; //temporary
		return test_num;
	}

	int test_methodr_args(int in_arg) {
		test_valid[TEST_METHODR_ARGS] = true; //temporary
		return in_arg;
	}

	int test_methodrc() {
		test_valid[TEST_METHODRC] = true; //temporary
		return test_num;
	}

	int test_methodrc_args(int in_arg) {
		test_valid[TEST_METHODRC_ARGS] = true; //temporary
		return in_arg;
	}

	void test_method_default_args(int in_arg1, int in_arg2, int in_arg3, int in_arg4, int in_arg5) {
		test_valid[TEST_METHOD_DEFARGS] = in_arg1 == 1 && in_arg2 == 2 && in_arg3 == 3 && in_arg4 == 4 && in_arg5 == 5; //temporary
	}

	void test_method_object_cast(ObjectSubclass *in_object) {
		test_valid[TEST_METHOD_OBJECT_CAST] = in_object->value == 1;
	}

	static void register_members();

	virtual void run_tests() {
		for (int i = 0; i < TEST_MAX; i++) {
			test_valid[i] = false;
		}
		//regular
		test_num = static_cast<int>(Math::rand());
		call("test_method");
		test_num = static_cast<int>(Math::rand());
		call("test_method_args", test_num);
		test_num = static_cast<int>(Math::rand());
		call("test_methodc");
		test_num = static_cast<int>(Math::rand());
		call("test_methodc_args", test_num);
		//return
		test_num = static_cast<int>(Math::rand());
		test_valid[TEST_METHODR] = int(call("test_methodr")) == test_num && test_valid[TEST_METHODR];
		test_num = static_cast<int>(Math::rand());
		test_valid[TEST_METHODR_ARGS] = int(call("test_methodr_args", test_num)) == test_num && test_valid[TEST_METHODR_ARGS];
		test_num = static_cast<int>(Math::rand());
		test_valid[TEST_METHODRC] = int(call("test_methodrc")) == test_num && test_valid[TEST_METHODRC];
		test_num = static_cast<int>(Math::rand());
		test_valid[TEST_METHODRC_ARGS] = int(call("test_methodrc_args", test_num)) == test_num && test_valid[TEST_METHODRC_ARGS];

		call("test_method_default_args", 1, 2, 3, 4);

		ObjectSubclass *obj = heap_new(ObjectSubclass);
		call("test_method_object_cast", obj);
		heap_delete(obj);
	}
};

} // namespace TestMethodBind

// FIXME: Support binding enums/bitfields regardless of namespace scope.
DECLARE_VARIANT_ENUM(TestMethodBind::MethodBindTester::Test)
DECLARE_VARIANT_ENUM(TestMethodBind::MethodBindTester::TestScoped)

namespace TestMethodBind {

void MethodBindTester::register_members() {
	ClassRegistry::bind_method(D_METHOD("test_method"), &MethodBindTester::test_method);
	ClassRegistry::bind_method(D_METHOD("test_method_args"), &MethodBindTester::test_method_args);
	ClassRegistry::bind_method(D_METHOD("test_methodc"), &MethodBindTester::test_methodc);
	ClassRegistry::bind_method(D_METHOD("test_methodc_args"), &MethodBindTester::test_methodc_args);
	ClassRegistry::bind_method(D_METHOD("test_methodr"), &MethodBindTester::test_methodr);
	ClassRegistry::bind_method(D_METHOD("test_methodr_args"), &MethodBindTester::test_methodr_args);
	ClassRegistry::bind_method(D_METHOD("test_methodrc"), &MethodBindTester::test_methodrc);
	ClassRegistry::bind_method(D_METHOD("test_methodrc_args"), &MethodBindTester::test_methodrc_args);
	ClassRegistry::bind_method(D_METHOD("test_method_default_args"), &MethodBindTester::test_method_default_args, DEFVAL(9) /* wrong on purpose */, DEFVAL(4), DEFVAL(5));
	ClassRegistry::bind_method(D_METHOD("test_method_object_cast", "object"), &MethodBindTester::test_method_object_cast);

	BIND_ENUM_VALUE(TEST_METHOD);
	BIND_ENUM_VALUE(TEST_METHOD_ARGS);
	BIND_ENUM_VALUE(TEST_METHODC);
	BIND_ENUM_VALUE(TEST_METHODC_ARGS);
	BIND_ENUM_VALUE(TEST_METHODR);
	BIND_ENUM_VALUE(TEST_METHODR_ARGS);
	BIND_ENUM_VALUE(TEST_METHODRC);
	BIND_ENUM_VALUE(TEST_METHODRC_ARGS);
	BIND_ENUM_VALUE(TEST_METHOD_DEFARGS);
	BIND_ENUM_VALUE(TEST_METHOD_OBJECT_CAST);
	BIND_ENUM_VALUE(TEST_MAX);

	BIND_ENUM_CONSTANT_EXT(TestScoped::METHOD, TEST_SCOPED_METHOD);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHOD_ARGS, TEST_SCOPED_METHOD_ARGS);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHODC, TEST_SCOPED_METHODC);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHODC_ARGS, TEST_SCOPED_METHODC_ARGS);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHODR, TEST_SCOPED_METHODR);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHODR_ARGS, TEST_SCOPED_METHODR_ARGS);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHODRC, TEST_SCOPED_METHODRC);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHODRC_ARGS, TEST_SCOPED_METHODRC_ARGS);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHOD_DEFARGS, TEST_SCOPED_METHOD_DEFARGS);
	BIND_ENUM_CONSTANT_EXT(TestScoped::METHOD_OBJECT_CAST, TEST_SCOPED_METHOD_OBJECT_CAST);
	BIND_ENUM_CONSTANT_EXT(TestScoped::MAX, TEST_SCOPED_MAX);
}

TEST_CASE("[MethodBind] check all method binds") {
	MethodBindTester *mbt = heap_new(MethodBindTester);

	mbt->run_tests();

	CHECK(mbt->test_valid[MethodBindTester::TEST_METHOD]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHOD_ARGS]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHODC]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHODC_ARGS]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHODR]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHODR_ARGS]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHODRC]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHODRC_ARGS]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHOD_DEFARGS]);
	CHECK(mbt->test_valid[MethodBindTester::TEST_METHOD_OBJECT_CAST]);

	heap_delete(mbt);
}

TEST_CASE("[MethodBind] check bound enums") {
	MethodBindTester::initialize_class();
	const AHashMap<StringName, ClassDescriptor::Member> &property_map = MethodBindTester::get_class_descriptor_static().members();

#define BOUND_ENUM_LOOP(m_info, m_value, m_name) \
	CHECK(m_info->values.has(#m_name)); \
	if (m_info->values.has(#m_name)) { \
		CHECK(static_cast<int64_t>(m_value) == m_info->values[#m_name]); \
	}

	const ClassDescriptor::Member *member = property_map.getptr("Test");
	CHECK(member);
	CHECK(member->type == ClassDescriptor::Member::Type::ENUM);
	const ClassDescriptor::EnumInfo *enum_info_test = member->payload.enum_info;
	if (enum_info_test) {
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHOD, TEST_METHOD)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHOD_ARGS, TEST_METHOD_ARGS)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHODC, TEST_METHODC)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHODC_ARGS, TEST_METHODC_ARGS)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHODR, TEST_METHODR)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHODR_ARGS, TEST_METHODR_ARGS)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHODRC, TEST_METHODRC)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHODRC_ARGS, TEST_METHODRC_ARGS)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHOD_DEFARGS, TEST_METHOD_DEFARGS)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_METHOD_OBJECT_CAST, TEST_METHOD_OBJECT_CAST)
		BOUND_ENUM_LOOP(enum_info_test, MethodBindTester::TEST_MAX, TEST_MAX)
	}

	const ClassDescriptor::Member *property_scoped = property_map.getptr("TestScoped");
	CHECK(property_scoped);
	CHECK(property_scoped->type == ClassDescriptor::Member::Type::ENUM);
	const ClassDescriptor::EnumInfo *enum_info_test_scoped = property_scoped->payload.enum_info;
	if (enum_info_test_scoped) {
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHOD, TEST_SCOPED_METHOD)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHOD_ARGS, TEST_SCOPED_METHOD_ARGS)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHODC, TEST_SCOPED_METHODC)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHODC_ARGS, TEST_SCOPED_METHODC_ARGS)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHODR, TEST_SCOPED_METHODR)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHODR_ARGS, TEST_SCOPED_METHODR_ARGS)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHODRC, TEST_SCOPED_METHODRC)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHODRC_ARGS, TEST_SCOPED_METHODRC_ARGS)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHOD_DEFARGS, TEST_SCOPED_METHOD_DEFARGS)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::METHOD_OBJECT_CAST, TEST_SCOPED_METHOD_OBJECT_CAST)
		BOUND_ENUM_LOOP(enum_info_test_scoped, MethodBindTester::TestScoped::MAX, TEST_SCOPED_MAX)
	}

#undef BOUND_ENUM_LOOP
}

} // namespace TestMethodBind
