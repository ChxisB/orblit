/**************************************************************************/
/*  test_callable.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_callable)

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/object.h"

namespace TestCallable {

class TestClass : public Object {
	ORBLIT_CLASS(TestClass, Object);

protected:
	static void register_members() {
		ClassRegistry::bind_method(D_METHOD("test_func_1", "foo", "bar"), &TestClass::test_func_1);
		ClassRegistry::bind_method(D_METHOD("test_func_2", "foo", "bar", "baz"), &TestClass::test_func_2);
		ClassRegistry::bind_static_method("TestClass", D_METHOD("test_func_5", "foo", "bar"), &TestClass::test_func_5);
		ClassRegistry::bind_static_method("TestClass", D_METHOD("test_func_6", "foo", "bar", "baz"), &TestClass::test_func_6);

		{
			MethodInfo mi;
			mi.name = "test_func_7";
			mi.arguments.push_back(PropertyInfo(Variant::INT, "foo"));
			mi.arguments.push_back(PropertyInfo(Variant::INT, "bar"));

			ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "test_func_7", &TestClass::test_func_7, mi, varray(), false);
		}

		{
			MethodInfo mi;
			mi.name = "test_func_8";
			mi.arguments.push_back(PropertyInfo(Variant::INT, "foo"));
			mi.arguments.push_back(PropertyInfo(Variant::INT, "bar"));
			mi.arguments.push_back(PropertyInfo(Variant::INT, "baz"));

			ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "test_func_8", &TestClass::test_func_8, mi, varray(), false);
		}
	}

public:
	void test_func_1(int in_foo, int in_bar) {}
	void test_func_2(int in_foo, int in_bar, int in_baz) {}

	int test_func_3(int in_foo, int in_bar) const { return 0; }
	int test_func_4(int in_foo, int in_bar, int in_baz) const { return 0; }

	static void test_func_5(int in_foo, int in_bar) {}
	static void test_func_6(int in_foo, int in_bar, int in_baz) {}

	void test_func_7(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {}
	void test_func_8(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {}

	// A body no other method has, so the linker cannot fold it into one.
	int test_func_9(int in_foo, int in_bar) const { return in_foo * in_bar + 1; }
};

TEST_CASE("[Callable] Argument count") {
	TestClass *my_test = heap_new(TestClass);

	// Bound methods tests.

	// Test simple methods.
	Callable callable_1 = Callable(my_test, "test_func_1");
	CHECK_EQ(callable_1.get_argument_count(), 2);
	Callable callable_2 = Callable(my_test, "test_func_2");
	CHECK_EQ(callable_2.get_argument_count(), 3);
	Callable callable_3 = Callable(my_test, "test_func_5");
	CHECK_EQ(callable_3.get_argument_count(), 2);
	Callable callable_4 = Callable(my_test, "test_func_6");
	CHECK_EQ(callable_4.get_argument_count(), 3);

	// Test vararg methods.
	Callable callable_vararg_1 = Callable(my_test, "test_func_7");
	CHECK_MESSAGE(callable_vararg_1.get_argument_count() == 2, "vararg Callable should return the number of declared arguments");
	Callable callable_vararg_2 = Callable(my_test, "test_func_8");
	CHECK_MESSAGE(callable_vararg_2.get_argument_count() == 3, "vararg Callable should return the number of declared arguments");

	// Callable MP tests.

	// Test simple methods.
	Callable member_callable_1 = member_callable(my_test, &TestClass::test_func_1);
	CHECK_EQ(member_callable_1.get_argument_count(), 2);
	Callable member_callable_2 = member_callable(my_test, &TestClass::test_func_2);
	CHECK_EQ(member_callable_2.get_argument_count(), 3);
	Callable member_callable_3 = member_callable(my_test, &TestClass::test_func_3);
	CHECK_EQ(member_callable_3.get_argument_count(), 2);
	Callable member_callable_4 = member_callable(my_test, &TestClass::test_func_4);
	CHECK_EQ(member_callable_4.get_argument_count(), 3);

	// Test static methods.
	Callable member_callable_static_1 = static_callable(&TestClass::test_func_5);
	CHECK_EQ(member_callable_static_1.get_argument_count(), 2);
	Callable member_callable_static_2 = static_callable(&TestClass::test_func_6);
	CHECK_EQ(member_callable_static_2.get_argument_count(), 3);

	// Test bind.
	Callable member_callable_bind_1 = member_callable_2.bind(1);
	CHECK_MESSAGE(member_callable_bind_1.get_argument_count() == 2, "bind should subtract from the argument count");
	Callable member_callable_bind_2 = member_callable_2.bind(1, 2);
	CHECK_MESSAGE(member_callable_bind_2.get_argument_count() == 1, "bind should subtract from the argument count");

	// Test unbind.
	Callable member_callable_unbind_1 = member_callable_2.unbind(1);
	CHECK_MESSAGE(member_callable_unbind_1.get_argument_count() == 4, "unbind should add to the argument count");
	Callable member_callable_unbind_2 = member_callable_2.unbind(2);
	CHECK_MESSAGE(member_callable_unbind_2.get_argument_count() == 5, "unbind should add to the argument count");

	heap_delete(my_test);
}

TEST_CASE("[Callable] Method pointers to the same method match") {
	TestClass *my_test = heap_new(TestClass);

	const Callable first = member_callable(my_test, &TestClass::test_func_1);
	const Callable second = member_callable(my_test, &TestClass::test_func_1);
	const Callable other = member_callable(my_test, &TestClass::test_func_9);
	CHECK(first == second);
	CHECK(first.hash() == second.hash());
	CHECK(first != other);

	heap_delete(my_test);
}

TEST_CASE("[Callable] Variant callables tell equal containers apart") {
	Array first;
	Array second;
	const Callable on_first = Callable::create(first, "push_back");
	const Callable on_first_again = Callable::create(first, "push_back");
	const Callable on_second = Callable::create(second, "push_back");
	const Callable other_method = Callable::create(first, "push_front");

	CHECK(on_first.hash() == on_second.hash());
	CHECK(on_first == on_first_again);
	CHECK(on_first != on_second);
	CHECK(on_first != other_method);

	// A value type has no identity, so equal values match.
	const Callable on_text = Callable::create(String("a"), "to_upper");
	CHECK(on_text == Callable::create(String("a"), "to_upper"));
	CHECK(on_text != Callable::create(String("b"), "to_upper"));
}

class TestBoundUnboundArgumentCount : public Object {
	ORBLIT_CLASS(TestBoundUnboundArgumentCount, Object);

protected:
	static void register_members() {
		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "test_func", &TestBoundUnboundArgumentCount::test_func, MethodInfo("test_func"));
	}

public:
	Variant test_func(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
		Array result;
		result.resize(in_argcount);
		for (int i = 0; i < in_argcount; i++) {
			result[i] = *in_args[i];
		}
		return result;
	}

	static String get_output(const Callable &in_callable) {
		Array effective_args = { 7, 8, 9 };
		effective_args.resize(3 - in_callable.get_unbound_arguments_count());
		effective_args.append_array(in_callable.get_bound_arguments());

		return vformat(
				"%d %d %s %s %s",
				in_callable.get_unbound_arguments_count(),
				in_callable.get_bound_arguments_count(),
				in_callable.get_bound_arguments(),
				in_callable.call(7, 8, 9),
				effective_args);
	}
};

TEST_CASE("[Callable] Bound and unbound argument count") {
	String (*get_output)(const Callable &) = TestBoundUnboundArgumentCount::get_output;

	TestBoundUnboundArgumentCount *test_instance = heap_new(TestBoundUnboundArgumentCount);

	Callable test_func = Callable(test_instance, "test_func");

	CHECK(get_output(test_func) == "0 0 [] [7, 8, 9] [7, 8, 9]");
	CHECK(get_output(test_func.bind(1, 2)) == "0 2 [1, 2] [7, 8, 9, 1, 2] [7, 8, 9, 1, 2]");
	CHECK(get_output(test_func.bind(1, 2).unbind(1)) == "1 2 [1, 2] [7, 8, 1, 2] [7, 8, 1, 2]");
	CHECK(get_output(test_func.bind(1, 2).unbind(1).bind(3, 4)) == "0 3 [3, 1, 2] [7, 8, 9, 3, 1, 2] [7, 8, 9, 3, 1, 2]");
	CHECK(get_output(test_func.bind(1, 2).unbind(1).bind(3, 4).unbind(1)) == "1 3 [3, 1, 2] [7, 8, 3, 1, 2] [7, 8, 3, 1, 2]");

	CHECK(get_output(test_func.bind(1).bind(2).bind(3).unbind(1)) == "1 3 [3, 2, 1] [7, 8, 3, 2, 1] [7, 8, 3, 2, 1]");
	CHECK(get_output(test_func.bind(1).bind(2).unbind(1).bind(3)) == "0 2 [2, 1] [7, 8, 9, 2, 1] [7, 8, 9, 2, 1]");
	CHECK(get_output(test_func.bind(1).unbind(1).bind(2).bind(3)) == "0 2 [3, 1] [7, 8, 9, 3, 1] [7, 8, 9, 3, 1]");
	CHECK(get_output(test_func.unbind(1).bind(1).bind(2).bind(3)) == "0 2 [3, 2] [7, 8, 9, 3, 2] [7, 8, 9, 3, 2]");

	CHECK(get_output(test_func.unbind(1).unbind(1).unbind(1).bind(1, 2, 3)) == "0 0 [] [7, 8, 9] [7, 8, 9]");
	CHECK(get_output(test_func.unbind(1).unbind(1).bind(1, 2, 3).unbind(1)) == "1 1 [1] [7, 8, 1] [7, 8, 1]");
	CHECK(get_output(test_func.unbind(1).bind(1, 2, 3).unbind(1).unbind(1)) == "2 2 [1, 2] [7, 1, 2] [7, 1, 2]");
	CHECK(get_output(test_func.bind(1, 2, 3).unbind(1).unbind(1).unbind(1)) == "3 3 [1, 2, 3] [1, 2, 3] [1, 2, 3]");

	heap_delete(test_instance);
}

} // namespace TestCallable
