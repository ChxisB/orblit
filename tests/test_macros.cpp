/**************************************************************************/
/*  test_macros.cpp                                                       */

#define DOCTEST_CONFIG_IMPLEMENT
#define DOCTEST_CONFIG_COLORS_ANSI
#include "test_macros.h"

HashMap<String, TestFunc> *test_commands = nullptr;

int register_test_command(String in_command, TestFunc in_function) {
	if (!test_commands) {
		test_commands = new HashMap<String, TestFunc>;
	}
	test_commands->insert(in_command, in_function);
	return 0;
}
