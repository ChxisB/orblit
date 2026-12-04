/**************************************************************************/
/*  test_regex.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_regex)

#include "core/string/regex.h"

namespace TestRegEx {

struct SearchWindow {
	int begin;
	int end;
	const char *expected;
};

struct SubstitutionCase {
	const char *pattern;
	const char *subject;
	const char *replacement;
	bool replace_all;
	int begin;
	int end;
	const char *expected;
};

// Writes every group of a match as `start-end:'text'`, so one string states
// both where the match is and what each group captured.
String describe_match(const Ref<RegExMatch> &match) {
	if (match.is_null()) {
		return "no match";
	}
	PackedStringArray groups;
	for (int group = 0; group <= match->get_group_count(); group++) {
		groups.push_back(vformat("%d-%d:'%s'", match->get_start(group), match->get_end(group), match->get_string(group)));
	}
	return String(" ").join(groups);
}

PackedStringArray describe_all(const Array &matches) {
	PackedStringArray descriptions;
	for (int i = 0; i < matches.size(); i++) {
		descriptions.push_back(describe_match(matches[i]));
	}
	return descriptions;
}

TEST_CASE("[RegEx] A pattern reports its groups after construction or compile") {
	const String pattern = "(?<vowel>[aeiou])";

	RegEx constructed(pattern);
	CHECK(constructed.is_valid());
	CHECK(constructed.get_pattern() == pattern);
	CHECK(constructed.get_group_count() == 1);
	CHECK(constructed.get_names() == PackedStringArray({ "vowel" }));

	RegEx compiled;
	CHECK_FALSE(compiled.is_valid());
	CHECK(compiled.compile(pattern) == OK);
	CHECK(compiled.is_valid());
	CHECK(compiled.get_pattern() == constructed.get_pattern());
	CHECK(compiled.get_group_count() == constructed.get_group_count());
	CHECK(compiled.get_names() == constructed.get_names());
}

TEST_CASE("[RegEx] An invalid pattern fails to compile and leaves the object unusable") {
	MUTE_ERROR_PRINTING;
	RegEx re;
	CHECK(re.compile("(unclosed", false) != OK);
	CHECK_FALSE(re.is_valid());

	CHECK(re.compile("fine") == OK);
	CHECK(re.compile("[bad", false) != OK);
	CHECK_FALSE(re.is_valid());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[RegEx] An empty pattern is valid") {
	RegEx re;
	CHECK(re.compile("") == OK);
	CHECK(re.is_valid());
}

TEST_CASE("[RegEx] Clearing drops the compiled pattern") {
	RegEx re("Robot");
	CHECK(re.is_valid());
	re.clear();
	CHECK_FALSE(re.is_valid());
}

TEST_CASE("[RegEx] Search respects the begin and end of its window") {
	// Vowel runs sit at 1-3 ("ea") and 6-7 ("i").
	const String subject = "Searching";
	const RegEx re("[aeiou]{1,2}");
	CHECK(describe_match(re.search(subject)) == "1-3:'ea'");

	const SearchWindow windows[] = {
		{ 1, 2, "1-2:'e'" },
		{ 2, 4, "2-3:'a'" },
		{ 6, 7, "6-7:'i'" },
		{ 0, 1, "no match" },
		{ 3, 5, "no match" },
		{ 7, 9, "no match" },
		{ 6, 2, "no match" },
	};
	for (const SearchWindow &window : windows) {
		CHECK_MESSAGE(describe_match(re.search(subject, window.begin, window.end)) == window.expected, vformat("Window %d to %d.", window.begin, window.end));
	}
}

TEST_CASE("[RegEx] Search all finds every match and follows a recompile") {
	const String subject = "Searching";
	RegEx re("[aeiou]{1,2}");
	CHECK(describe_all(re.search_all(subject)) == PackedStringArray({ "1-3:'ea'", "6-7:'i'" }));

	CHECK(re.compile("\\d") == OK);
	CHECK(re.is_valid());
	CHECK(re.search(subject).is_null());
	CHECK(re.search_all(subject).is_empty());
}

TEST_CASE("[RegEx] Search treats an end past the subject as the subject's end") {
	const String subject = "Banana";
	const RegEx re("an");
	CHECK(describe_match(re.search(subject, 0, 100)) == "1-3:'an'");
	CHECK(describe_all(re.search_all(subject, 0, 100)) == PackedStringArray({ "1-3:'an'", "3-5:'an'" }));
	CHECK(re.sub(subject, "", true, 0, 100) == "Ba");
}

TEST_CASE("[RegEx] Substitution") {
	const SubstitutionCase cases[] = {
		{ "(?<vowel>[aeiou])", "banana split", "$0$vowel", true, 0, -1, "baanaanaa spliit" },
		{ "Name: (.+)", "Name: Ada", "Hello ${1}", false, 0, -1, "Hello Ada" },
		{ "Anything", "Nothing to replace", "Something", false, 0, -1, "Nothing to replace" },
		{ "(x)(y){0}(z)", "xzxz", "${1}.${3}.", true, 0, -1, "x.z.x.z." },
		{ "o", "foo boo", "0", false, 0, -1, "f0o boo" },
		{ "o", "foo boo", "0", true, 0, -1, "f00 b00" },
		{ "(is_|has_)?ready", "ready is_ready has_ready", "$1done", true, 0, -1, "done is_done has_done" },
	};
	for (const SubstitutionCase &item : cases) {
		const RegEx re(item.pattern);
		CHECK_MESSAGE(re.is_valid(), item.pattern);
		CHECK_MESSAGE(re.sub(item.subject, item.replacement, item.replace_all, item.begin, item.end) == item.expected, vformat("Pattern %s on %s.", item.pattern, item.subject));
	}
}

TEST_CASE("[RegEx] Substitution limited to a window") {
	const SubstitutionCase cases[] = {
		{ "z", "zzzzz", "y", true, 0, 3, "yyyzz" },
		{ "z", "zzzzz", "y", true, 2, 5, "zzyyy" },
		{ "z", "zzzzz", "y", true, 0, 0, "zzzzz" },
		{ "z", "zzzzz", "y", true, 2, 2, "zzzzz" },
		{ "z", "zzzzz", "ww", true, 1, 4, "zwwwwwwz" },
		{ "z", "zzzzz", "", true, 0, 2, "zzz" },
	};
	for (const SubstitutionCase &item : cases) {
		const RegEx re(item.pattern);
		CHECK_MESSAGE(re.sub(item.subject, item.replacement, item.replace_all, item.begin, item.end) == item.expected, vformat("Window %d to %d with `%s`.", item.begin, item.end, item.replacement));
	}
}

TEST_CASE("[RegEx] Substitution treats a missing group as empty") {
	MUTE_ERROR_PRINTING;
	const RegEx re("(is_|has_)?ready");
	CHECK(re.sub("ready is_ready", "$5done", true) == "done done");
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[RegEx] Substitution with an empty subject, pattern or replacement") {
	const RegEx anything("");
	CHECK(anything.sub("", "") == "");
	CHECK(anything.sub("", "a") == "a");
	CHECK(anything.sub("gogogo", "") == "gogogo");

	const RegEx go("go");
	CHECK(go.sub("gogogo", "") == "gogo");
	CHECK(go.sub("gogogo", "", true) == "");
}

TEST_CASE("[RegEx] An uncompiled object returns empty results") {
	MUTE_ERROR_PRINTING;
	const RegEx re;
	CHECK(re.search("Robot").is_null());
	CHECK(re.search_all("Robot").is_empty());
	CHECK(re.sub("Robot", "") == "");
	CHECK(re.get_group_count() == 0);
	CHECK(re.get_names().is_empty());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[RegEx] A non-capturing group does not count as a group") {
	const RegEx re("^(?:wss?://)([a-z]+)\\.([a-z0-9]+)\\.([a-z]{2,4})");
	CHECK(re.get_group_count() == 3);

	const Ref<RegExMatch> match = re.search("ws://chat.orblit.dev/room/1");
	CHECK(describe_match(match) == "0-20:'ws://chat.orblit.dev' 5-9:'chat' 10-16:'orblit' 17-20:'dev'");
	CHECK(match->get_group_count() == 3);
}

TEST_CASE("[RegEx] Named groups are read by name or by number") {
	const String subject = "on 2026-12";
	const RegEx re("(?<year>\\d+)-(?<month>\\d+)");
	const Ref<RegExMatch> match = re.search(subject);

	CHECK(match->get_subject() == subject);
	CHECK(match->get_string("year") == "2026");
	CHECK(match->get_string("month") == "12");
	CHECK(match->get_string(1) == "2026");
	CHECK(match->get_start("month") == 8);
	CHECK(match->get_end("month") == 10);

	const Dictionary names = match->get_names();
	CHECK(names.size() == 2);
	CHECK(names["year"] == Variant(1));
	CHECK(names["month"] == Variant(2));
}

TEST_CASE("[RegEx] A group that did not take part reports nothing") {
	const RegEx re("(a)|(b)");
	const Ref<RegExMatch> match = re.search("b");

	CHECK(match->get_string(1) == "");
	CHECK(match->get_start(1) == -1);
	CHECK(match->get_end(1) == -1);
	CHECK(match->get_string(2) == "b");
}

TEST_CASE("[RegEx] An unknown group name reads as empty") {
	MUTE_ERROR_PRINTING;
	const RegEx re("(?<known>\\w+)");
	const Ref<RegExMatch> match = re.search("word");
	CHECK(match->get_string("missing") == "");
	CHECK(match->get_start("missing") == -1);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[RegEx] Nested optional groups in a number expression") {
	const String subject = "x = 3.5e2 - 17 + 0.25";

	// Not an exact pattern for numbers but enough to exercise nested groups.
	const RegEx re("([+-]?\\d+)(\\.\\d+([eE][+-]?\\d+)?)?");
	const Array matches = re.search_all(subject);

	CHECK(describe_all(matches) == PackedStringArray({
										   "4-9:'3.5e2' 4-5:'3' 5-9:'.5e2' 7-9:'e2'",
										   "12-14:'17' 12-14:'17' -1--1:'' -1--1:''",
										   "17-21:'0.25' 17-18:'0' 18-21:'.25' -1--1:''",
								   }));
}

TEST_CASE("[RegEx] The match strings are the whole match then each group") {
	const RegEx re("(\\d+)-(\\d+)");
	const Ref<RegExMatch> match = re.search("tel 555-0199");
	CHECK(match->get_strings() == PackedStringArray({ "555-0199", "555", "0199" }));
}

TEST_CASE("[RegEx] Match positions") {
	const RegEx whole("pattern");
	const Ref<RegExMatch> whole_match = whole.search("Whole pattern");
	CHECK(whole_match->get_start(0) == 6);
	CHECK(whole_match->get_end(0) == 13);

	const RegEx vowel("(?<vowel>[aeiou])");
	const Ref<RegExMatch> vowel_match = vowel.search("Whole pattern");
	CHECK(vowel_match->get_start("vowel") == 2);
	CHECK(vowel_match->get_end("vowel") == 3);
}

TEST_CASE("[RegEx] A pattern that can match nothing also matches at every gap") {
	// After a non-empty match the engine still tries an empty one at the same spot.
	const RegEx re("o*");
	CHECK(describe_all(re.search_all("foo bar")) == PackedStringArray({
															"0-0:''",
															"1-3:'oo'",
															"3-3:''",
															"4-4:''",
															"5-5:''",
															"6-6:''",
															"7-7:''",
													}));
}

TEST_CASE("[RegEx] Lookahead matches without consuming") {
	const RegEx re("a(?=n)");
	CHECK(describe_all(re.search_all("banana")) == PackedStringArray({ "1-2:'a'", "3-4:'a'" }));
}

TEST_CASE("[RegEx] Groups inside a lookahead keep their text") {
	const RegEx re("(?=(\\d+))");
	CHECK(describe_all(re.search_all("12")) == PackedStringArray({ "0-0:'' 0-2:'12'", "1-1:'' 1-2:'2'" }));
}

TEST_CASE("[RegEx] Lookbehind matches without consuming") {
	const RegEx re("(?<=n)a");
	CHECK(describe_all(re.search_all("banana")) == PackedStringArray({ "3-4:'a'", "5-6:'a'" }));

	const RegEx stepping("(?<=x)y");
	CHECK(describe_all(stepping.search_all("xyxyyxxyxy")) == PackedStringArray({ "1-2:'y'", "3-4:'y'", "7-8:'y'", "9-10:'y'" }));
}

TEST_CASE("[RegEx] Groups inside a lookbehind keep their text") {
	const RegEx re("(?<=(b))");
	CHECK(describe_all(re.search_all("xbxxbb")) == PackedStringArray({
														   "2-2:'' 1-2:'b'",
														   "5-5:'' 4-5:'b'",
														   "6-6:'' 5-6:'b'",
												   }));
}

} // namespace TestRegEx
