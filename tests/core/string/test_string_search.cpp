/**************************************************************************/
/*  test_string_search.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_string_search)

#include "core/string/ustring.h"
#include "tests/core/string/text_forms.h"

namespace TestStringSearch {

// A prefix test for one pair of texts, run with every text form of the prefix.
#define CHECK_BEGINS_WITH(m_text, m_prefix, m_expected) \
	FOR_EACH_TEXT_FORM(m_prefix, CHECK(String(m_text).begins_with(text) == m_expected))

#define CHECK_ENDS_WITH(m_text, m_suffix, m_expected) \
	FOR_EACH_TEXT_FORM(m_suffix, CHECK(String(m_text).ends_with(text) == m_expected))

// Sits at 2, 6 and 12 so the searches below can start before, between and after the matches.
const char *const RIVER = "Quiet River River";

TEST_CASE("[String] find returns the first match at or after the start") {
	const String river = RIVER;
	FOR_EACH_TEXT_FORM("iet", CHECK(river.find(text) == 2));
	FOR_EACH_TEXT_FORM("Quiet River River", CHECK(river.find(text) == 0));
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.find(text, 7) == 12));
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.find(text, 12) == 12));
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.find(text, 13) == -1));
}

TEST_CASE("[String] find finds nothing for an empty, absent or differently cased needle") {
	const String river = RIVER;
	FOR_EACH_TEXT_FORM("", CHECK(river.find(text) == -1));
	FOR_EACH_TEXT_FORM("", CHECK(river.find(text, 9) == -1));
	FOR_EACH_TEXT_FORM("Rapids of the Monster", CHECK(river.find(text) == -1));
	FOR_EACH_TEXT_FORM("RIVER", CHECK(river.find(text) == -1));
}

TEST_CASE("[String] find counts a negative start back from the last place the needle fits") {
	const String river = RIVER;
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.find(text, 1000) == -1));
	// A two character needle fits at index 15 at the latest, so -1 searches only that one place.
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.find(text, -1) == -1));
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.find(text, -3) == -1));
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.find(text, -4) == 12));
}

TEST_CASE("[String] rfind returns the last match") {
	const String river = RIVER;
	FOR_EACH_TEXT_FORM("ver", CHECK(river.rfind(text) == 14));
	FOR_EACH_TEXT_FORM("Quiet River River", CHECK(river.rfind(text) == 0));
	FOR_EACH_TEXT_FORM("", CHECK(river.rfind(text) == -1));
	FOR_EACH_TEXT_FORM("", CHECK(river.rfind(text, 15) == -1));
	FOR_EACH_TEXT_FORM("foo", CHECK(river.rfind(text) == -1));
	FOR_EACH_TEXT_FORM("RIVER", CHECK(river.rfind(text) == -1));
}

TEST_CASE("[String] rfind counts a start of -1 as the end and rejects one past it") {
	const String river = RIVER;
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.rfind(text, -1) == 12));
	FOR_EACH_TEXT_FORM("Ri", CHECK(river.rfind(text, 1000) == -1));
}

TEST_CASE("[String] find_char and rfind_char search for one character") {
	const String text = "banana band";
	CHECK(text.find_char('b') == 0);
	CHECK(text.find_char('b', 1) == 7);
	CHECK(text.find_char('b', 8) == -1);
	CHECK(text.find_char('n') == 2);
	CHECK(text.find_char('d', 4) == 10);
	CHECK(text.rfind_char('b') == 7);
	CHECK(text.rfind_char('b', 6) == 0);
	CHECK(text.rfind_char('n') == 9);
	CHECK(text.rfind_char('d', 9) == -1);
}

TEST_CASE("[String] findn and rfindn ignore case") {
	const String pond = "Quiet Pond Pond";
	FOR_EACH_TEXT_FORM("POND", CHECK(pond.findn(text) == 6));
	FOR_EACH_TEXT_FORM("pond", CHECK(pond.findn(text) == 6));
	FOR_EACH_TEXT_FORM("Pond", CHECK(pond.findn(text) == 6));
	FOR_EACH_TEXT_FORM("POND", CHECK(pond.findn(text, 7) == 11));
	FOR_EACH_TEXT_FORM("POND", CHECK(pond.findn(text, 1000) == -1));
	// A four character needle fits at index 11 at the latest, so -1 starts there.
	FOR_EACH_TEXT_FORM("POND", CHECK(pond.findn(text, -1) == 11));
	FOR_EACH_TEXT_FORM("POND", CHECK(pond.findn(text, -5) == 11));
	FOR_EACH_TEXT_FORM("POND", CHECK(pond.findn(text, -6) == 6));
	FOR_EACH_TEXT_FORM("", CHECK(pond.findn(text) == -1));
	FOR_EACH_TEXT_FORM("", CHECK(pond.findn(text, 3) == -1));
	FOR_EACH_TEXT_FORM("Rapids of the Monster", CHECK(pond.findn(text) == -1));

	FOR_EACH_TEXT_FORM("POND", CHECK(pond.rfindn(text) == 11));
	FOR_EACH_TEXT_FORM("pond", CHECK(pond.rfindn(text) == 11));
	FOR_EACH_TEXT_FORM("POND", CHECK(pond.rfindn(text, -1) == 11));
	FOR_EACH_TEXT_FORM("POND", CHECK(pond.rfindn(text, 1000) == -1));
	FOR_EACH_TEXT_FORM("", CHECK(pond.rfindn(text) == -1));
	FOR_EACH_TEXT_FORM("", CHECK(pond.rfindn(text, 13) == -1));
}

TEST_CASE("[String] findmk reports the earliest of several needles and which one matched") {
	const String text = "banana band";
	const Vector<String> needles({ "nan", "and", "ban" });
	int which = -1;

	CHECK(text.findmk(needles, 0, &which) == 0);
	CHECK(which == 2);
	CHECK(text.findmk(needles, 1, &which) == 2);
	CHECK(which == 0);
	CHECK(text.findmk(needles, 5, &which) == 7);
	CHECK(which == 2);
	CHECK(text.findmk(needles, 8, &which) == 8);
	CHECK(which == 1);
	CHECK(text.findmk(needles, -1, &which) == -1);
	CHECK(text.findmk(needles, 1000, &which) == -1);
}

TEST_CASE("[String] contains and containsn look for a substring") {
	const String path = "D:\\Games\\level_one\\notes.txt";
	CHECK(path.contains(":\\"));
	CHECK(path.contains("Games"));
	CHECK(path.contains(String("level_one\\notes")));
	CHECK(path.contains(String("\\notes.txt")));
	CHECK_FALSE(path.contains("://"));
	CHECK_FALSE(path.contains("Gamez"));
	CHECK_FALSE(path.contains(String("level_one\\ notes")));
	CHECK_FALSE(path.contains(String("\\note.txt")));

	CHECK(path.containsn("games"));
	CHECK(path.containsn(String("Level_One\\Notes")));
	CHECK(path.containsn(String("\\NOTES.txt")));
	CHECK_FALSE(path.containsn("gamez"));
	CHECK_FALSE(path.containsn(String("level_one\\ notes")));
}

TEST_CASE("[String] replace swaps every match and replace_first only the first") {
	const String text = "Safe travels, Maria!";
	FOR_EACH_TEXT_FORM_PAIR("travels", "journey", CHECK(text.replace(first, second) == "Safe journey, Maria!"));
	FOR_EACH_TEXT_FORM_PAIR("a", "A", CHECK(text.replace_first(first, second) == "SAfe travels, Maria!"));
	FOR_EACH_TEXT_FORM_PAIR("a", "A", CHECK(text.replace(first, second) == "SAfe trAvels, MAriA!"));
	// Matching ignores case, and every match is replaced.
	FOR_EACH_TEXT_FORM_PAIR("A", "o", CHECK(text.replacen(first, second) == "Sofe trovels, Morio!"));
}

TEST_CASE("[String] replace_char and replace_chars swap single characters") {
	const String text = "Cabbage";
	CHECK(text.replace_char('b', 'x') == "Caxxage");
	CHECK(text.replace_char('\0', 'x') == "Cabbage");
	CHECK(text.replace_chars(String("Cb"), 'x') == "xaxxage");
	CHECK(text.replace_chars("Cb", 'x') == "xaxxage");
	CHECK(text.replace_chars(String(), 'x') == "Cabbage");
	CHECK(text.replace_chars("", 'x') == "Cabbage");

	// A NUL is not a valid replacement.
	MUTE_ERROR_PRINTING
	CHECK(text.replace_char('b', '\0') == "Cabbage");
	CHECK(text.replace_chars(String("Cb"), '\0') == "Cabbage");
	CHECK(text.replace_chars("Cb", '\0') == "Cabbage");
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] insert places text at an index and clamps it to the string") {
	String sentence = "Where is Lisbon?";
	CHECK(sentence.insert(sentence.find("?"), " Portugal") == "Where is Lisbon Portugal?");

	const String word = "kayak";
	CHECK(word.insert(0, "X") == "Xkayak");
	CHECK(word.insert(5, "X") == "kayakX");
	CHECK(word.insert(100, "X") == "kayakX");
	CHECK(word.insert(-100, "X") == "kayak");
	CHECK(word.insert(2, "") == "kayak");

	const String empty;
	CHECK(empty.insert(0, "abc") == "abc");
	CHECK(empty.insert(100, "abc") == "abc");
	CHECK(empty.insert(-100, "abc") == "");
	CHECK(empty.insert(0, "") == "");
}

TEST_CASE("[String] erase removes a run of characters") {
	const String text = "Mount Fuji is a very tall peak!";
	CHECK(text.erase(text.find("very "), 5) == "Mount Fuji is a tall peak!");
}

TEST_CASE("[String] remove_char and remove_chars delete every listed character") {
	const String text = "Cabbage";
	CHECK(text.remove_char('b') == "Caage");
	CHECK(text.remove_char('\0') == "Cabbage");
	CHECK(text.remove_char('x') == "Cabbage");

	CHECK(text.remove_chars("Cb") == "aage");
	CHECK(text.remove_chars(String("Cb")) == "aage");
	CHECK(text.remove_chars("") == "Cabbage");
	CHECK(text.remove_chars(String()) == "Cabbage");
	CHECK(text.remove_chars("xy") == "Cabbage");
	CHECK(text.remove_chars(String("xy")) == "Cabbage");
}

TEST_CASE("[String] begins_with matches a prefix") {
	CHECK_BEGINS_WITH("res://foobar", "res://", true);
	CHECK_BEGINS_WITH("abc", "abc", true);
	CHECK_BEGINS_WITH("abc", "", true);
	CHECK_BEGINS_WITH("", "", true);
	CHECK_BEGINS_WITH("res", "res://", false);
	CHECK_BEGINS_WITH("abcdef", "foo", false);
	CHECK_BEGINS_WITH("abc", "ax", false);
	CHECK_BEGINS_WITH("", "abc", false);

	CHECK_FALSE(String("foo").begins_with(nullptr));
	CHECK_FALSE(String("").begins_with(nullptr));
}

TEST_CASE("[String] ends_with matches a suffix") {
	CHECK_ENDS_WITH("res://foobar", "foobar", true);
	CHECK_ENDS_WITH("abc", "abc", true);
	CHECK_ENDS_WITH("abc", "", true);
	CHECK_ENDS_WITH("", "", true);
	CHECK_ENDS_WITH("res", "res://", false);
	CHECK_ENDS_WITH("abcdef", "foo", false);
	CHECK_ENDS_WITH("abc", "ax", false);
	CHECK_ENDS_WITH("", "abc", false);

	CHECK_FALSE(String("foo").ends_with(nullptr));
	CHECK_FALSE(String("").ends_with(nullptr));
}

template <class Splitter>
void expect_slices(const String &in_text, Splitter in_splitter, const Vector<String> &in_expected) {
	CHECK(in_text.get_slice_count(in_splitter) == in_expected.size());
	for (int i = 0; i < in_expected.size(); i++) {
		CHECK(in_text.get_slice(in_splitter, i) == in_expected[i]);
	}
}

TEST_CASE("[String] get_slice picks the part between splitters") {
	const String trees = "oak,pine,elm,birch";
	const Vector<String> expected({ "oak", "pine", "elm", "birch" });
	FOR_EACH_TEXT_FORM(",", expect_slices(trees, text, expected));
}

#undef CHECK_BEGINS_WITH
#undef CHECK_ENDS_WITH

} // namespace TestStringSearch
