/**************************************************************************/
/*  game_test_report.cpp                                                  */

#include "game_test_report.h"

#include "core/containers/hash_map.h"

namespace GameTestReport {

int count_failed(const Vector<GameTestResult> &in_results) {
	int failed = 0;
	for (const GameTestResult &result : in_results) {
		failed += result.passed() ? 0 : 1;
	}
	return failed;
}

String to_text(const Vector<GameTestResult> &in_results, uint64_t in_seed) {
	String text = vformat("Seed: %s\n", String::num_uint64(in_seed));
	for (const GameTestResult &result : in_results) {
		text += vformat("%s %s.%s\n", result.passed() ? "PASS" : "FAIL", result.case_name, result.test_name);
		for (const String &failure : result.failures) {
			text += vformat("    %s\n", failure);
		}
	}
	const int failed = count_failed(in_results);
	return text + vformat("%d passed, %d failed\n", in_results.size() - failed, failed);
}

String to_junit(const Vector<GameTestResult> &in_results) {
	HashMap<String, Vector<const GameTestResult *>> suites;
	for (const GameTestResult &result : in_results) {
		suites[result.case_name].push_back(&result);
	}
	String xml = vformat("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<testsuites tests=\"%d\" failures=\"%d\">\n", in_results.size(), count_failed(in_results));
	for (const KeyValue<String, Vector<const GameTestResult *>> &suite : suites) {
		int failed = 0;
		String cases;
		for (const GameTestResult *result : suite.value) {
			cases += vformat("\t\t<testcase classname=\"%s\" name=\"%s\"", suite.key.xml_escape(true), result->test_name.xml_escape(true));
			if (result->passed()) {
				cases += "/>\n";
				continue;
			}
			failed++;
			cases += vformat(">\n\t\t\t<failure message=\"%s\">%s</failure>\n\t\t</testcase>\n", result->failures[0].xml_escape(true), String("\n").join(result->failures).xml_escape());
		}
		xml += vformat("\t<testsuite name=\"%s\" tests=\"%d\" failures=\"%d\">\n%s\t</testsuite>\n", suite.key.xml_escape(true), suite.value.size(), failed, cases);
	}
	return xml + "</testsuites>\n";
}

} //namespace GameTestReport
