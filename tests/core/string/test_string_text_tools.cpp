/**************************************************************************/
/*  test_string_text_tools.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_string_text_tools)

#include "core/string/ustring.h"
#include "tests/core/string/text_forms.h"

namespace TestStringTextTools {

struct CapitalizeRow {
	const char32_t *input;
	const char32_t *expected;
};

TEST_CASE("[String] capitalize splits words at case changes, separators and digits") {
	const CapitalizeRow rows[] = {
		{ U"2D", U"2d" },
		{ U"2d", U"2d" },
		{ U"2db", U"2 Db" },
		{ U"mesh3d", U"Mesh 3d" },
		{ U"Entity2D Entity2d ENTITY2D ENTITY_2D entity_2d", U"Entity 2d Entity 2d Entity 2d Entity 2d Entity 2d" },
		{ U"Entity2DPosition", U"Entity 2d Position" },
		{ U"Level3Exits", U"Level 3 Exits" },
		{ U"bytes2var", U"Bytes 2 Var" },
		{ U"sha256sum", U"Sha 256 Sum" },
		{ U"PascalCase", U"Pascal Case" },
		{ U"PascalPascalCase", U"Pascal Pascal Case" },
		{ U"snake_case_here", U"Snake Case Here" },
		{ U"kebab-case-here", U"Kebab Case Here" },
		{ U"call(name)", U"Call(name)" },
		{ U"snake_case_call(snake_case_arg)", U"Snake Case Call(snake Case Arg)" },
		{ U"snake_case_call( snake_case_arg )", U"Snake Case Call( Snake Case Arg )" },
		{ U"kebab-case-call( kebab-case-arg )", U"Kebab Case Call( Kebab Case Arg )" },
		{ U"деревоЛист_ветка корень", U"Дерево Лист Ветка Корень" },
		{ U"δένδροΦύλλο_κλαδί ρίζα", U"Δένδρο Φύλλο Κλαδί Ρίζα" },
		{ U"ծառՏերև_ճյուղ արմատ", U"Ծառ Տերև Ճյուղ Արմատ" },
	};
	for (const CapitalizeRow &row : rows) {
		INFO(String(row.input));
		CHECK(String(row.input).capitalize() == row.expected);
	}
}

struct CaseRow {
	const char32_t *input;
	const char32_t *camel;
	const char32_t *pascal;
	const char32_t *snake;
	const char32_t *kebab;
};

TEST_CASE("[String] camel, pascal, snake and kebab case follow the same word splits") {
	const CaseRow rows[] = {
		{ U"2D", U"2d", U"2d", U"2d", U"2d" },
		{ U"2db", U"2Db", U"2Db", U"2_db", U"2-db" },
		{ U"Mesh3D", U"mesh3d", U"Mesh3d", U"mesh_3d", U"mesh-3d" },
		{ U"md5sum", U"md5Sum", U"Md5Sum", U"md_5_sum", U"md-5-sum" },
		{ U"ColorPickerButton", U"colorPickerButton", U"ColorPickerButton", U"color_picker_button", U"color-picker-button" },
		{ U"get_child_count", U"getChildCount", U"GetChildCount", U"get_child_count", U"get-child-count" },
		{ U"get_view_3d", U"getView3d", U"GetView3d", U"get_view_3d", U"get-view-3d" },
		{ U"_late_update", U"lateUpdate", U"LateUpdate", U"_late_update", U"-late-update" },
		{ U"HTTP2Client", U"http2Client", U"Http2Client", U"http_2_client", U"http-2-client" },
		{ U"camelCase", U"camelCase", U"CamelCase", U"camel_case", U"camel-case" },
		{ U"snake_case", U"snakeCase", U"SnakeCase", U"snake_case", U"snake-case" },
		{ U"kebab-case", U"kebabCase", U"KebabCase", U"kebab_case", U"kebab-case" },
		{ U"One TWO three", U"oneTwoThree", U"OneTwoThree", U"one_two_three", U"one-two-three" },
		{ U"деревоЛист_ветка корень", U"деревоЛистВеткаКорень", U"ДеревоЛистВеткаКорень", U"дерево_лист_ветка_корень", U"дерево-лист-ветка-корень" },
		{ U"δένδροΦύλλο_κλαδί ρίζα", U"δένδροΦύλλοΚλαδίΡίζα", U"ΔένδροΦύλλοΚλαδίΡίζα", U"δένδρο_φύλλο_κλαδί_ρίζα", U"δένδρο-φύλλο-κλαδί-ρίζα" },
	};
	for (const CaseRow &row : rows) {
		INFO(String(row.input));
		const String input = row.input;
		CHECK(input.to_camel_case() == row.camel);
		CHECK(input.to_pascal_case() == row.pascal);
		CHECK(input.to_snake_case() == row.snake);
		CHECK(input.to_kebab_case() == row.kebab);
	}
}

TEST_CASE("[String] to_lower and to_upper reach beyond ASCII") {
	CHECK(String(U"ДЕРЕВО КОРЕНЬ").to_lower() == U"дерево корень");
	CHECK(String(U"ΔΈΝΔΡΟ ΡΊΖΑ").to_lower() == U"δένδρο ρίζα");
	CHECK(String(U"ԾԱՌ ԱՐՄԱՏ").to_lower() == U"ծառ արմատ");
	CHECK(String(U"дерево корень").to_upper() == U"ДЕРЕВО КОРЕНЬ");
}

// Each row strips `chars` from the left and from the right of `text`.
struct StripRow {
	const char *text;
	const char *chars;
	const char *left;
	const char *right;
};

TEST_CASE("[String] lstrip and rstrip remove only listed characters from their own end") {
	const StripRow rows[] = {
		{ "abc", "", "abc", "abc" },
		{ "abc", "ab", "c", "abc" },
		{ "abc", "bc", "abc", "a" },
		{ "abca", "a", "bca", "abc" },
		{ "bababbababccc", "ab", "ccc", "bababbababccc" },
		{ "aaabcbcbcbbcbbc", "cb", "aaabcbcbcbbcbbc", "aaa" },
		{ "abcabcabc", "bca", "", "" },
		{ "", "", "", "" },
		{ "", "xyz", "", "" },
		// Characters in the list that the text lacks make no difference.
		{ "abc", "qwjkl", "abc", "abc" },
		{ "abc", "qwajkl", "bc", "abc" },
		{ "abc", "qwcjkl", "abc", "ab" },
		{ "abcabcabc", "qwbcajkl", "", "" },
		// "¿" shares its first UTF-8 byte with "µ" and its second with "ÿ".
		{ "¿", "µÿ", "¿", "¿" },
		{ "µ¿ÿ", "µÿ", "¿ÿ", "µ¿" },
		{ "µ¿ÿ", "qwaµÿjkl", "¿ÿ", "µ¿" },
	};
	for (const StripRow &row : rows) {
		INFO(row.text, " minus ", row.chars);
		const String text = String::utf8(row.text);
		const String chars = String::utf8(row.chars);
		CHECK(text.lstrip(chars) == String::utf8(row.left));
		CHECK(text.rstrip(chars) == String::utf8(row.right));
	}
}

TEST_CASE("[String] strip_edges removes whitespace from the chosen ends") {
	const String text = "\t  moss and stone \n ";
	CHECK(text.strip_edges(true, false) == "moss and stone \n ");
	CHECK(text.strip_edges(false, true) == "\t  moss and stone");
	CHECK(text.strip_edges(true, true) == "moss and stone");
	CHECK(text.strip_edges(false, false) == text);
}

TEST_CASE("[String] trim_prefix and trim_suffix remove a match at their own end only") {
	const String sample = "xxMiddleyy";
	FOR_EACH_TEXT_FORM("xx", CHECK(sample.trim_prefix(text) == "Middleyy"));
	FOR_EACH_TEXT_FORM("yy", CHECK(sample.trim_suffix(text) == "xxMiddle"));
	FOR_EACH_TEXT_FORM("xxMiddleyy", CHECK(sample.trim_prefix(text) == ""));
	FOR_EACH_TEXT_FORM("xxMiddleyy", CHECK(sample.trim_suffix(text) == ""));
	FOR_EACH_TEXT_FORM("", CHECK(sample.trim_prefix(text) == sample));
	FOR_EACH_TEXT_FORM("", CHECK(sample.trim_suffix(text) == sample));
	FOR_EACH_TEXT_FORM("Middle", CHECK(sample.trim_prefix(text) == sample));
	FOR_EACH_TEXT_FORM("Middle", CHECK(sample.trim_suffix(text) == sample));
	FOR_EACH_TEXT_FORM("yy", CHECK(sample.trim_prefix(text) == sample));
	FOR_EACH_TEXT_FORM("xx", CHECK(sample.trim_suffix(text) == sample));
	// The match is case sensitive.
	FOR_EACH_TEXT_FORM("XX", CHECK(sample.trim_prefix(text) == sample));
	FOR_EACH_TEXT_FORM("YY", CHECK(sample.trim_suffix(text) == sample));
}

TEST_CASE("[String] left and right keep a number of characters, or drop them when negative") {
	const String sample = "stoneware";
	CHECK(sample.left(5) == "stone");
	CHECK(sample.left(-5) == "ston");
	CHECK(sample.left(0) == "");
	CHECK(sample.left(100) == sample);
	CHECK(sample.right(5) == "eware");
	CHECK(sample.right(-5) == "ware");
	CHECK(sample.right(0) == "");
	CHECK(sample.right(100) == sample);
}

TEST_CASE("[String] the terminator is readable one past the last character") {
	const String empty;
	const String filled = "Orblit";
	String filled_copy = "Orblit";
	CHECK(empty[0] == 0);
	CHECK(filled[filled.length()] == 0);
	CHECK(filled_copy[filled_copy.length()] == 0);
}

TEST_CASE("[String] append_utf8 refuses a null pointer") {
	String text;
	CHECK(text.append_utf8(nullptr, -1) == ERR_INVALID_DATA);
	CHECK(text.is_empty());
}

TEST_CASE("[String] count is case sensitive and does not overlap matches") {
	FOR_EACH_TEXT_FORM("ab", CHECK(String("").count(text) == 0));
	FOR_EACH_TEXT_FORM("ab", CHECK(String("xab").count(text) == 1));
	FOR_EACH_TEXT_FORM("ab", CHECK(String("abx").count(text) == 1));
	FOR_EACH_TEXT_FORM("ab", CHECK(String("ababab").count(text) == 3));
	FOR_EACH_TEXT_FORM("ab", CHECK(String("ab-cd-ab-cd-ab").count(text) == 3));
	FOR_EACH_TEXT_FORM("abab", CHECK(String("ababab").count(text) == 1));
	FOR_EACH_TEXT_FORM("AB", CHECK(String("ab").count(text) == 0));
	FOR_EACH_TEXT_FORM("AB", CHECK(String("AB").count(text) == 1));
	FOR_EACH_TEXT_FORM("", CHECK(String("ab").count(text) == 0));
}

TEST_CASE("[String] count over a range reads from the start up to but not including the end") {
	const String sample = "abababab";
	FOR_EACH_TEXT_FORM("ab", CHECK(sample.count(text, 2, 6) == 2));
	FOR_EACH_TEXT_FORM("ab", CHECK(sample.count(text, 2, 4) == 1));
	FOR_EACH_TEXT_FORM("ab", CHECK(sample.count(text, 2, 8) == 3));
	FOR_EACH_TEXT_FORM("ab", CHECK(sample.count(text, 4) == 2));
	FOR_EACH_TEXT_FORM("ab", CHECK(sample.count(text, 2, 5) == 1));
}

TEST_CASE("[String] countn ignores case") {
	FOR_EACH_TEXT_FORM("test", CHECK(String("Test").countn(text) == 1));
	FOR_EACH_TEXT_FORM("TEST", CHECK(String("Test").countn(text) == 1));
	FOR_EACH_TEXT_FORM("tEst", CHECK(String("testTest-Testatest").countn(text) == 4));
	FOR_EACH_TEXT_FORM("tEsT", CHECK(String("testTest-TeStatest").countn(text, 4, 16) == 2));
}

TEST_CASE("[String] bigrams lists each pair of neighbors") {
	CHECK(String("wave").bigrams() == Vector<String>({ "wa", "av", "ve" }));
	CHECK(String("ab").bigrams() == Vector<String>({ "ab" }));
	CHECK(String("").bigrams().is_empty());
}

TEST_CASE("[String] indent prefixes each line except the empty ones") {
	CHECK(String("").indent("\t") == "");
	CHECK(String("one\ntwo").indent("\t") == "\tone\n\ttwo");
	CHECK(String("\tdeep\n\tdown").indent("\t") == "\t\tdeep\n\t\tdown");
	CHECK(String("gap\n\nline").indent("\t") == "\tgap\n\n\tline");
	CHECK(String("one\ntwo").indent("  ") == "  one\n  two");
}

TEST_CASE("[String] dedent strips the leading whitespace of every line") {
	// The blanks of the first line with text are what every other line may share.
	CHECK(String("    one\n  two\nthree").dedent() == "one\ntwo\nthree");
	CHECK(String("    one\n\t\ttwo\nthree").dedent() == "one\n\t\ttwo\nthree");
	CHECK(String("  one\n   \n  two").dedent() == "one\n\ntwo");
	CHECK(String("      aaa\n    bbb").dedent() == "aaa\nbbb");
	CHECK(String("").dedent() == "");
}

TEST_CASE("[String] lpad and rpad fill to a width, and the number pads work on each half") {
	const String word = "ok";
	CHECK(word.lpad(6, "-") == "----ok");
	CHECK(word.rpad(6, ".") == "ok....");
	CHECK(word.lpad(2, "-") == "ok");
	CHECK(word.rpad(1, ".") == "ok");

	const String number = "3.5";
	CHECK(number.pad_decimals(3) == "3.500");
	CHECK(number.pad_decimals(1) == "3.5");
	CHECK(number.pad_zeros(3) == "003.5");
	CHECK(number.pad_zeros(1) == "3.5");
}

TEST_CASE("[String] match reads * and ? as wildcards and matchn ignores case") {
	CHECK(String("img1.png").match("*.png"));
	CHECK(String("img1.png").match("img?.png"));
	CHECK(String("img1.png").match("*"));
	CHECK_FALSE(String("img12.png").match("img?.png"));
	CHECK_FALSE(String("img1.jpeg").match("*.png"));
	CHECK_FALSE(String("img1.Png").match("*.png"));
	CHECK(String("img1.Png").matchn("*.png"));
	CHECK(String("IMG1.PNG").matchn("img?.png"));
}

TEST_CASE("[String] is_subsequence_of finds letters in order with gaps allowed") {
	const String haystack = "a quiet river";
	CHECK(String("qr").is_subsequence_of(haystack));
	CHECK(String("quiet").is_subsequence_of(haystack));
	CHECK_FALSE(String("rq").is_subsequence_of(haystack));
	CHECK_FALSE(String("Qr").is_subsequence_of(haystack));
	CHECK(String("Qr").is_subsequence_ofn(haystack));
	CHECK(String("").is_subsequence_of(haystack));
}

TEST_CASE("[String] is_lowercase is false when any letter is upper case") {
	CHECK(String("abcd1234 !@#$%^&*()_-=+,.<>/\\|[]{};':\"`~").is_lowercase());
	CHECK(String("").is_lowercase());
	CHECK_FALSE(String("abc_ABC").is_lowercase());
	CHECK_FALSE(String("abcD").is_lowercase());
}

} // namespace TestStringTextTools
