/**************************************************************************/
/*  test_string.cpp                                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_string)

#include "core/string/ustring.h"
#include "tests/core/string/text_forms.h"
#include "tests/test_tools.h"

namespace TestString {

TEST_CASE("[String] == and != accept every text form") {
	const String phrase = "Moss Garden";
	FOR_EACH_TEXT_FORM("Moss Garden", CHECK(phrase == text));
	FOR_EACH_TEXT_FORM("Moss Garden", CHECK_FALSE(phrase != text));
	FOR_EACH_TEXT_FORM("Moss Gardens", CHECK(phrase != text));
	FOR_EACH_TEXT_FORM("moss garden", CHECK(phrase != text));
	FOR_EACH_TEXT_FORM("", CHECK(phrase != text));
}

TEST_CASE("[String] < orders by code point") {
	const String phrase = "Moss";
	FOR_EACH_TEXT_FORM("Mulch", CHECK(phrase < text));
	FOR_EACH_TEXT_FORM("Mop", CHECK_FALSE(phrase < text));
	FOR_EACH_TEXT_FORM("Moss", CHECK_FALSE(phrase < text));
	FOR_EACH_TEXT_FORM("Mossy", CHECK(phrase < text));
}

TEST_CASE("[String] A CharString equals only a CharString with the same bytes") {
	const CharString empty = "";
	const CharString phrase = "Moss Garden";
	CHECK_FALSE(empty == phrase);
	CHECK_FALSE(phrase == empty);
	CHECK(phrase == CharString("Moss Garden"));
	CHECK_FALSE(phrase == CharString("Moss Gardens"));
}

TEST_CASE("[String] += and + append strings, characters and literals") {
	String text;
	text += "Dig";
	text += ' ';
	text += 'a';
	text += String(" ");
	text = text + U"deep";
	text = text + " ";
	text = text + String("hole");
	CHECK(text == "Dig a deep hole");
}

TEST_CASE("[String] size counts the terminating null and length does not") {
	CHECK(String("Mellon").size() == 7);
	CHECK(String("Mellon").length() == 6);
	CHECK(String("Mellon1").size() == 8);
	CHECK(String("Mellon1").length() == 7);
	CHECK(String().size() == 0);
	CHECK(String().length() == 0);
}

TEST_CASE("[String] is_empty is true only without characters") {
	CHECK_FALSE(String("Mellon").is_empty());
	CHECK_FALSE(String(" ").is_empty());
	CHECK(String("").is_empty());
	CHECK(String().is_empty());
}

TEST_CASE("[String] chr builds a one character string") {
	CHECK(String::chr('H') == "H");
	CHECK(String::chr(0x3012)[0] == 0x3012);

	// A lone UTF-16 surrogate and a value past U+10FFFF cannot be stored.
	MUTE_ERROR_PRINTING
	CHECK(String::chr(0xd812)[0] == 0xfffd);
	CHECK(String::chr(0x20d812)[0] == 0xfffd);
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] [] reads and writes one character") {
	String text = "Kugar Sane";
	text[0] = 'S';
	text[6] = 'C';
	CHECK(text == "Sugar Cane");
	CHECK(text[1] == 'u');
	CHECK(text.unicode_at(1) == 'u');
}

TEST_CASE("[String] to_upper and to_lower change only the letters") {
	const String text = "MoMoNgA 42!";
	CHECK(text.to_upper() == "MOMONGA 42!");
	CHECK(text.to_lower() == "momonga 42!");
}

TEST_CASE("[String] casecmp_to cares about case and nocasecmp_to does not") {
	const String text = "MoMoNgA";
	CHECK(text.casecmp_to("momonga") != 0);
	CHECK(text.casecmp_to("MoMoNgA") == 0);
	CHECK(text.nocasecmp_to("momonga") == 0);
	CHECK(text.nocasecmp_to("momongb") < 0);
}

TEST_CASE("[String] naturalnocasecmp_to reads digit runs as numbers") {
	const String text = "img2.png";
	// Plain comparison puts "2" after "1", and the natural one puts 2 before 10.
	CHECK(text.nocasecmp_to("img10.png") > 0);
	CHECK(text.naturalnocasecmp_to("img10.png") < 0);
}

TEST_CASE("[String] filenocasecmp_to puts an underscore before letters and after a period") {
	const String underscored = "_img2.png";
	const String plain = "img2.png";
	CHECK(underscored.nocasecmp_to("img10.png") > 0);
	CHECK_MESSAGE(underscored.filenocasecmp_to("img10.png") < 0, "An underscore sorts before letters.");
	CHECK_MESSAGE(underscored.filenocasecmp_to(".img10.png") > 0, "An underscore sorts after a period.");
	CHECK(plain.filenocasecmp_to("img3.png") < 0);
}

TEST_CASE("[String] hex_encode_buffer writes two lowercase digits a byte") {
	static const uint8_t BYTES[] = { 0x45, 0xE3, 0x81, 0x8A, 0x8F, 0xE3 };
	CHECK(String::hex_encode_buffer(BYTES, 6) == U"45e3818a8fe3");
	CHECK(String::hex_encode_buffer(BYTES, 0) == "");
}

TEST_CASE("[String] substr takes a start and an optional length") {
	const String text = "Rolling Stone";
	CHECK(text.substr(3, 4) == "ling");
	CHECK(text.substr(3) == "ling Stone");
	CHECK(text.substr(0) == text);
}

TEST_CASE("[String] get_slice returns the whole text when the splitter is absent") {
	CHECK(String("abc").get_slice(",", 0) == "abc");
	// The index is not checked when no splitter is found. Callers rely on the whole text coming back.
	CHECK(String("abc").get_slice(",", 5) == "abc");
	CHECK(String("a,b").get_slice(",", 1) == "b");
	CHECK(String("a,b").get_slice(",", 5) == "");
	CHECK(String("a,b").get_slice(",", -1) == "");
	CHECK(String("a,b").get_slice("", 0) == "");
	CHECK(String("").get_slice(",", 0) == "");
	CHECK(String("abc").get_slicec(',', 0) == "abc");
	CHECK(String("abc").get_slicec(',', 1) == "");
}

TEST_CASE("[String] get_slice_count counts the parts between splitters") {
	CHECK(String("").get_slice_count(",") == 0);
	CHECK(String("abc").get_slice_count("") == 0);
	CHECK(String("abc").get_slice_count(",") == 1);
	CHECK(String("a,,b,").get_slice_count(",") == 4);
	CHECK(String("a,,b,").get_slice_count((const char *)nullptr) == 0);
}

TEST_CASE("[String] split and rsplit limits") {
	CHECK(String("a,b,c,d").split(",", true, 1) == Vector<String>({ "a", "b,c,d" }));
	CHECK(String("a,b,c,d").rsplit(",", true, 1) == Vector<String>({ "a,b,c", "d" }));
	CHECK(String("a,,b").split(",", false) == Vector<String>({ "a", "b" }));
	CHECK(String("a,,b").rsplit(",", false) == Vector<String>({ "a", "b" }));
	CHECK(String("abc").split("") == Vector<String>({ "a", "b", "c" }));
	CHECK(String("abc").rsplit("") == Vector<String>({ "a", "b", "c" }));
	CHECK(String("").split(",", true) == Vector<String>({ "" }));
	CHECK(String("").split(",", false).is_empty());
	// A null C string means no splitter, which cuts between characters.
	CHECK(String("abc").split((const char *)nullptr) == Vector<String>({ "a", "b", "c" }));
	CHECK(String("abc").rsplit((const char *)nullptr) == Vector<String>({ "a", "b", "c" }));
}

TEST_CASE("[String] split_spaces keeps the rest of the text at the limit") {
	CHECK(String("  a \t b\nc ").split_spaces() == Vector<String>({ "a", "b", "c" }));
	CHECK(String("a b c  ").split_spaces(1) == Vector<String>({ "a", "b c  " }));
	CHECK(String("   ").split_spaces().is_empty());
}

TEST_CASE("[String] split_floats and split_ints skip empty parts only on request") {
	CHECK(String("1.5,,2").split_floats(",", false) == Vector<double>({ 1.5, 2.0 }));
	CHECK(String("1.5,,2").split_floats(",", true) == Vector<double>({ 1.5, 0.0, 2.0 }));
	CHECK(String("1;2,3").split_floats_mk(Vector<String>({ ",", ";" })) == Vector<float>({ 1.0f, 2.0f, 3.0f }));
	CHECK(String("4,,6").split_ints(",", false) == Vector<int>({ 4, 6 }));
	CHECK(String("4,,6").split_ints(",", true) == Vector<int>({ 4, 0, 6 }));
	CHECK(String("7;8,9").split_ints_mk(Vector<String>({ ",", ";" })) == Vector<int>({ 7, 8, 9 }));
	CHECK(String("").split_ints(",").is_empty());
}

TEST_CASE("[String] join copes with empty parts") {
	CHECK(String(",").join(Vector<String>()) == "");
	CHECK(String(",").join(Vector<String>({ "a" })) == "a");
	CHECK(String(",").join(Vector<String>({ "", "", "a" })) == ",,a");
	CHECK(String("").join(Vector<String>({ "a", "b" })) == "ab");
}

TEST_CASE("[String] Natural and file name ordering") {
	CHECK(String("item2").naturalcasecmp_to("item10") == -1);
	CHECK(String("a01").naturalcasecmp_to("a1") == 0);
	CHECK(String("a").naturalcasecmp_to("A") == 1);
	CHECK(String("a").naturalnocasecmp_to("A") == 0);
	// A digit sorts before any other character.
	CHECK(String("1").naturalcasecmp_to("a") == -1);
	CHECK(String("a").naturalcasecmp_to("1") == 1);
	// Numbers longer than 64 bits are still ordered by value.
	CHECK(String("n99999999999999999999").naturalcasecmp_to("n100000000000000000000") == -1);
	// Two names made of one dot each compare as greater, because sorted lists depend on it.
	CHECK(String(".").naturalcasecmp_to(".") == 1);
	CHECK(String(".a").naturalcasecmp_to("a") == -1);
	CHECK(String("a").naturalcasecmp_to(".a") == 1);
	// An underscore sorts before everything except a dot.
	CHECK(String("_a").filecasecmp_to("b") == -1);
	CHECK(String("b").filecasecmp_to("_a") == 1);
	CHECK(String("_a").filecasecmp_to(".a") == 1);
	CHECK(String("_a").filecasecmp_to("_b") == -1);
	CHECK(String("File2").filenocasecmp_to("file10") == -1);
}

TEST_CASE("[String] Ordering by code point") {
	CHECK(String("").casecmp_to("") == 0);
	CHECK(String("").casecmp_to("a") == -1);
	CHECK(String("a").casecmp_to("") == 1);
	CHECK(String("a").casecmp_to("B") == 1);
	CHECK(String("a").nocasecmp_to("B") == -1);
	CHECK(String("ab").nocasecmp_to("AB") == 0);
	CHECK(String("ab").nocasecmp_to("ABC") == -1);
	CHECK(String("").operator<("") == false);
	CHECK(String("").operator<("a") == true);
	CHECK(String("a").operator<("") == false);
	CHECK(String("a") < String("b"));
	CHECK(String("a") < String("ab"));
	CHECK_FALSE(String("ab") < String("a"));
}

TEST_CASE("[String] Case conversion and numbered lines") {
	CHECK(String("").to_upper() == "");
	CHECK(String::utf8("abc é").to_upper() == String::utf8("ABC É"));
	CHECK(String::utf8("ABC É").to_lower() == String::utf8("abc é"));
	CHECK(String("hello_world-again").capitalize() == "Hello World Again");
	CHECK(String("hello_world-again").to_camel_case() == "helloWorldAgain");
	CHECK(String("hello_world-again").to_pascal_case() == "HelloWorldAgain");
	CHECK(String("a\nb\n").get_with_code_lines() == "   1 | a\n   2 | b\n   3 | ");
}

TEST_CASE("[String] replace and replacen handle overlaps and edges") {
	CHECK(String("aaa").replace("aa", "b") == "ba");
	CHECK(String("abab").replace("ab", "") == "");
	CHECK(String("abc").replace("", "x") == "abc");
	CHECK(String("").replace("a", "x") == "");
	CHECK(String("abc").replace("c", "xyz") == "abxyz");
	CHECK(String("abc").replace(String("a"), String("12")) == "12bc");
	CHECK(String("AbAB").replacen("ab", "x") == "xx");
	CHECK(String("AbAB").replacen(String("AB"), String("-")) == "--");
}

TEST_CASE("[String] replace_first replaces one match and reads C strings as Latin-1") {
	CHECK(String("abab").replace_first("ab", "X") == "Xab");
	CHECK(String("abab").replace_first(String("b"), String("")) == "aab");
	CHECK(String("abab").replace_first("z", "X") == "abab");
	CHECK(String("abc").replace_first("b", "\xe9") == String("a") + String::chr(0xe9) + "c");
}

TEST_CASE("[String] repeat and reverse") {
	CHECK(String("ab").repeat(5) == "ababababab");
	CHECK(String("ab").repeat(1) == "ab");
	CHECK(String("ab").repeat(0) == "");
	CHECK(String("").repeat(3) == "");
	CHECK(String("x").repeat(1000).length() == 1000);
	CHECK(String("abc").reverse() == "cba");
	CHECK(String("a").reverse() == "a");
	CHECK(String("").reverse() == "");
}

TEST_CASE("[String] findmk returns the first position and the first of several keys") {
	int key = -1;
	CHECK(String("xab").findmk(Vector<String>({ "b", "ab" }), 0, &key) == 1);
	CHECK(key == 1);
	CHECK(String("xab").findmk(Vector<String>({ "ab", "a" }), 0, &key) == 1);
	CHECK(key == 0);
	CHECK(String("xab").findmk(Vector<String>({ "ab" }), 2) == -1);
	CHECK(String("xab").findmk(Vector<String>({ "q" }), 0) == -1);
	CHECK(String("xab").findmk(Vector<String>(), 0) == -1);
	CHECK(String("xab").findmk(Vector<String>({ "a" }), -1) == -1);
	CHECK(String("").findmk(Vector<String>({ "" }), 0) == -1);
}

TEST_CASE("[String] bigrams, similarity and is_lowercase") {
	CHECK(String("abc").bigrams() == Vector<String>({ "ab", "bc" }));
	CHECK(String("a").bigrams().is_empty());
	CHECK(String("").bigrams().is_empty());
	CHECK(String("night").similarity("nacht") == doctest::Approx(0.25f));
	CHECK(String("same").similarity("same") == 1.0f);
	CHECK(String("a").similarity("b") == 0.0f);
	CHECK(String("abc").is_lowercase());
	CHECK(String("").is_lowercase());
	CHECK_FALSE(String("aBc").is_lowercase());
}

TEST_CASE("[String] ends_with a C string") {
	CHECK(String("hello").ends_with("llo"));
	CHECK(String("hello").ends_with(""));
	CHECK_FALSE(String("hello").ends_with("hello!"));
	CHECK_FALSE(String("hello").ends_with((const char *)nullptr));
	// Bytes above 127 never match, so encoded text needs the String overload.
	CHECK_FALSE(String::utf8("cr\xc3\xa8").ends_with("\xc3\xa8"));
	CHECK(String::utf8("cr\xc3\xa8").ends_with(String::utf8("\xc3\xa8")));
}

TEST_CASE("[String] escape tables for C, JSON, multi-line text and XML") {
	const String raw = String("a\\b\"c'd\n\t\a");
	CHECK(raw.c_escape() == "a\\\\b\\\"c\\'d\\n\\t\\a");
	CHECK(raw.json_escape() == "a\\\\b\\\"c'd\\n\\t\a");
	CHECK(raw.c_escape_multiline() == "a\\\\b\\\"c'd\n\t\a");
	CHECK(String("<a href=\"x\">'&'</a>").xml_escape() == "&lt;a href=\"x\"&gt;'&amp;'&lt;/a&gt;");
	CHECK(String("<a href=\"x\">'&'</a>").xml_escape(true) == "&lt;a href=&quot;x&quot;&gt;&apos;&amp;&apos;&lt;/a&gt;");
	CHECK(String("").c_escape() == "");
	CHECK(String("plain").json_escape() == "plain");
}

TEST_CASE("[String] c_unescape reads each escape in turn, the double backslash last") {
	CHECK(String("a\\tb\\\\c").c_unescape() == String("a\tb\\c"));
	CHECK(String("\\'\\\"").c_unescape() == "'\"");
	CHECK(String("no escapes").c_unescape() == "no escapes");
	// An escaped backslash followed by a letter is read as the escape of that letter.
	CHECK(String("\\\\n").c_unescape() == String("\\\n"));
	CHECK(String("a\\\\z\"c'd\n\t\a").c_escape().c_unescape() == String("a\\\\z\"c'd\n\t\a"));
}

TEST_CASE("[String] uri_decode and uri_file_decode treat plus signs and broken escapes") {
	CHECK(String("a+b%20c").uri_decode() == "a b c");
	CHECK(String("a+b%20c").uri_file_decode() == "a+b c");
	CHECK(String("%2B").uri_decode() == "+");
	CHECK(String("%41%42").uri_decode() == "AB");
	CHECK(String("%zz").uri_decode() == "%zz");
	// A percent sign that is followed by one hex digit and no second one is dropped.
	CHECK(String("%4g").uri_decode() == "4g");
	// Two characters must follow the percent sign.
	CHECK(String("100%").uri_decode() == "100%");
	CHECK(String("%4").uri_decode() == "%4");
	CHECK(String("").uri_decode() == "");
	CHECK(String::utf8("cr\xc3\xa8me").uri_encode() == "cr%C3%A8me");
	CHECK(String::utf8("cr\xc3\xa8me").uri_encode().uri_decode() == String::utf8("cr\xc3\xa8me"));
	CHECK(String("a b/c.d-e_f~g").uri_encode() == "a%20b%2Fc.d-e_f~g");
}

TEST_CASE("[String] xml_unescape numeric references and unknown entities") {
	CHECK(String("&#65;&#x41;&#x61;").xml_unescape() == "AAa");
	CHECK(String("&lt;&gt;&amp;&quot;&apos;").xml_unescape() == "<>&\"'");
	// A reference that is not valid stays as it is.
	CHECK(String("&#0;").xml_unescape() == "&#0;");
	CHECK(String("&#x;").xml_unescape() == "&#x;");
	CHECK(String("&#X41;").xml_unescape() == "&#X41;");
	CHECK(String("&#65").xml_unescape() == "&#65");
	CHECK(String("&#4294967296;").xml_unescape() == "&#4294967296;");
	CHECK(String("&#x100000000;").xml_unescape() == "&#x100000000;");
	CHECK(String("&unknown;").xml_unescape() == "&unknown;");
	// The result is not decoded a second time.
	CHECK(String("&amp;lt;").xml_unescape() == "&lt;");
	CHECK(String("&").xml_unescape() == "&");
	CHECK(String("").xml_unescape() == "");
}

TEST_CASE("[String] strip_edges, strip_escapes and pad_zeros on blank and signed text") {
	CHECK(String(" \t ").strip_edges() == "");
	CHECK(String(" \t ").strip_edges(true, false) == "");
	CHECK(String(" \t ").strip_edges(false, true) == "");
	CHECK(String(" a ").strip_edges(true, false) == "a ");
	CHECK(String(" a ").strip_edges(false, true) == " a");
	CHECK(String(" a ").strip_edges(false, false) == " a ");
	CHECK(String("a\x01 b\n").strip_escapes() == "a b");
	CHECK(String("\x01\x02").strip_escapes() == "");
	CHECK(String("-5").pad_zeros(3) == "-005");
	CHECK(String("5.25").pad_zeros(3) == "005.25");
	CHECK(String(".5").pad_zeros(3) == ".5");
	CHECK(String("").pad_zeros(3) == "");
	CHECK(String("12345").pad_zeros(3) == "12345");
}

TEST_CASE("[String] number and identifier checks on edge cases") {
	CHECK_FALSE(String("+").is_valid_int());
	CHECK_FALSE(String("-").is_valid_int());
	CHECK(String("-12").is_valid_int());
	CHECK_FALSE(String("").is_valid_int());
	CHECK_FALSE(String("1.5").is_valid_int());
	CHECK(String("-0xFF").is_valid_hex_number(true));
	CHECK_FALSE(String("0x").is_valid_hex_number(true));
	CHECK_FALSE(String("+0x").is_valid_hex_number(true));
	CHECK(String("ff").is_valid_hex_number(false));
	CHECK_FALSE(String("0xff").is_valid_hex_number(false));
	CHECK_FALSE(String("+").is_valid_hex_number(false));
	CHECK(String("_a1").is_valid_ascii_identifier());
	CHECK_FALSE(String("1a").is_valid_ascii_identifier());
	CHECK_FALSE(String("").is_valid_ascii_identifier());
	CHECK(String::utf8("cr\xc3\xa8me").is_valid_unicode_identifier());
	CHECK_FALSE(String("1a").is_valid_unicode_identifier());
	CHECK(String("1a b").validate_ascii_identifier() == "_1a_b");
	CHECK(String("ok_name").validate_ascii_identifier() == "ok_name");
	CHECK(String("").validate_unicode_identifier() == "_");
}

TEST_CASE("[String] is_valid_string rejects surrogates and code points beyond Unicode") {
	String text = "ab";
	CHECK(text.is_valid_string());
	text.resize_uninitialized(4);
	char32_t *chars = text.ptrw();
	chars[2] = 0xd800;
	chars[3] = 0;
	CHECK_FALSE(text.is_valid_string());
	chars[2] = 0x110000;
	CHECK_FALSE(text.is_valid_string());
	chars[2] = 0x10ffff;
	CHECK(text.is_valid_string());
}

TEST_CASE("[String] file names, extensions and quoting") {
	CHECK(String("a.txt").is_valid_filename());
	CHECK_FALSE(String(" a.txt").is_valid_filename());
	CHECK_FALSE(String("a.txt ").is_valid_filename());
	CHECK_FALSE(String("").is_valid_filename());
	CHECK_FALSE(String("a/b").is_valid_filename());
	CHECK_FALSE(String("a%b").is_valid_filename());
	CHECK(String(" a:b*c?.txt ").validate_filename() == "a_b_c_.txt");
	CHECK(String("dir/sub\\file.tar.gz").get_file() == "file.tar.gz");
	CHECK(String("dir/sub\\file.tar.gz").get_extension() == "gz");
	CHECK(String("dir/sub\\file.tar.gz").get_basename() == "dir/sub\\file.tar");
	CHECK(String("dir.d/file").get_extension() == "");
	CHECK(String("dir.d/file").get_basename() == "dir.d/file");
	CHECK(String(".hidden").get_extension() == "hidden");
	CHECK(String(".hidden").get_basename() == "");
	CHECK(String("noext").get_file() == "noext");
	CHECK(String("\"quoted\"").unquote() == "quoted");
	CHECK(String("'single'").unquote() == "single");
	CHECK(String("bare").unquote() == "bare");
	CHECK(String("plain_name").property_name_encode() == "plain_name");
	CHECK(String("with space").property_name_encode() == "\"with space\"");
	CHECK(String("a=b").property_name_encode() == "\"a=b\"");
	CHECK(String("q\"uote").property_name_encode() == "\"q\\\"uote\"");
}

TEST_CASE("[String] absolute path detection and size text") {
	CHECK(String("/").is_absolute_path());
	CHECK(String("\\x").is_absolute_path());
	CHECK(String("C:/x").is_absolute_path());
	CHECK(String("res://x").is_absolute_path());
	CHECK_FALSE(String("x/y").is_absolute_path());
	CHECK_FALSE(String("x").is_absolute_path());
	CHECK_FALSE(String("").is_absolute_path());
	CHECK(String::humanize_size(0) == "0 B");
	CHECK(String::humanize_size(1024) == "1024 B");
	CHECK(String::humanize_size(1025) == "1.00 KiB");
	CHECK(String::humanize_size(uint64_t(1) << 60) == "1024 PiB");
	CHECK(String::humanize_size(UINT64_MAX) == "16.00 EiB");
}

TEST_CASE("[String] buffers hold the bytes of each encoding") {
	CHECK(String("").to_utf8_buffer().is_empty());
	CHECK(String("").to_utf32_buffer().is_empty());
	CHECK(String("ab").to_ascii_buffer() == Vector<uint8_t>({ 'a', 'b' }));
	CHECK(String::utf8("\xc3\xa8").to_utf8_buffer() == Vector<uint8_t>({ 0xc3, 0xa8 }));
	CHECK(String::utf8("\xc3\xa8").to_utf16_buffer().size() == 2);
	CHECK(String("ab").to_utf32_buffer().size() == 8);
}

TEST_CASE("[String] append_latin1, append_ascii and append_utf32 replace what they cannot keep") {
	MUTE_ERROR_PRINTING
	const char latin1[] = { 'a', '\xe9', '\0', 'b' };
	String text = "x";
	text.append_latin1(Span<char>(latin1, 4));
	CHECK(text.length() == 5);
	CHECK(text[2] == 0xe9);
	CHECK(text[3] == 0xfffd);
	CHECK(text[4] == 'b');

	String ascii_text = "x";
	CHECK(ascii_text.append_ascii(Span<char>("ab", 2)) == OK);
	CHECK(ascii_text == "xab");
	const char mixed[] = { 'a', '\xe9', '\0' };
	CHECK(ascii_text.append_ascii(Span<char>(mixed, 3)) == ERR_INVALID_DATA);
	CHECK(ascii_text.length() == 6);
	CHECK(ascii_text[4] == 0xfffd);
	// A NUL is replaced too, but only a byte above 127 makes the call fail.
	const char only_nul[] = { '\0' };
	String nul_text;
	CHECK(nul_text.append_ascii(Span<char>(only_nul, 1)) == OK);
	CHECK(nul_text[0] == 0xfffd);

	const char32_t wide[] = { U'a', 0, 0xd800, 0xdfff, 0x110000, 0x10ffff };
	String wide_text = "x";
	CHECK(wide_text.append_utf32(Span<char32_t>(wide, 6)) == ERR_PARSE_ERROR);
	CHECK(wide_text.length() == 7);
	CHECK(wide_text[1] == U'a');
	for (int i = 2; i <= 5; i++) {
		CHECK(wide_text[i] == 0xfffd);
	}
	CHECK(wide_text[6] == 0x10ffff);
	CHECK(String("x").append_utf32(Span<char32_t>(wide, 0)) == OK);
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] ascii keeps Latin-1 only when it is allowed") {
	MUTE_ERROR_PRINTING
	const String text = String::chr(0xe9) + String::chr(0x20ac) + "a";
	const CharString strict = text.ascii();
	CHECK(strict.length() == 3);
	CHECK(strict[0] == ' ');
	CHECK(strict[1] == ' ');
	CHECK(strict[2] == 'a');
	const CharString extended = text.ascii(true);
	CHECK(uint8_t(extended[0]) == 0xe9);
	CHECK(extended[1] == ' ');
	CHECK(String().ascii().length() == 0);
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] num trims zeros and picks decimals from the size of the number") {
	CHECK(String::num(5.0, 3) == "5.0");
	CHECK(String::num(0.5, 0) == "0");
	CHECK(String::num(1.5, 0) == "2");
	CHECK(String::num(100.0, 0) == "100");
	CHECK(String::num(100.25, 1) == "100.2");
	CHECK(String::num(1234.5, 6) == "1234.5");
	CHECK(String::num(-7.0) == "-7.0");
	CHECK(String::num(1e15) == "1000000000000000.0");
	CHECK(String::num(Math::NaN) == "nan");
	CHECK(String::num(Math::INF) == "inf");
	CHECK(String::num(-Math::INF) == "-inf");
	// So large that the default decimals go below zero, which prints six decimals before trimming.
	CHECK(String::num(1e300).length() == 303);
	CHECK(String::num(1e300).ends_with(".0"));
}

TEST_CASE("[String] to_float reads the mantissa, exponent and end of a number") {
	const char32_t *end = nullptr;
	const String text = U"  -12.5e2xyz";
	CHECK(String::to_float(text.get_data(), &end) == -1250.0);
	CHECK(end == text.get_data() + 9);
	// More than 18 digits keep their place value.
	CHECK(String("123456789012345678901234567890").to_float() == 1.2345678901234568e29);
	// Leading zeros do not use up the 18 digits that are kept.
	CHECK(String("0.000000000000000000001").to_float() == 1e-21);
	CHECK(String("000000000000000000000000012.5").to_float() == 12.5);
	CHECK(String(".5").to_float() == 0.5);
	CHECK(String("5.").to_float() == 5.0);
	CHECK(String("1..2").to_float() == 1.0);
	CHECK(String("+.5e1").to_float() == 5.0);
	// Text without a digit gives zero and ends where it began. The sign still counts.
	const String no_digits = U" -abc";
	CHECK(String::to_float(no_digits.get_data(), &end) == 0.0);
	CHECK(end == no_digits.get_data());
	CHECK(std::signbit(String("-").to_float()));
	// An "e" without digits ends the number early. The decimal point is then not applied.
	const String dangling = U"1.5e+";
	CHECK(String::to_float(dangling.get_data(), &end) == 15.0);
	CHECK(end == dangling.get_data() + 3);
	// An exponent too long for an int still reads as huge.
	// An exponent this large prints the "Exponent too high" warning.
	MUTE_ERROR_PRINTING
	CHECK(String("1e99999999999999999999").to_float() == Math::INF);
	CHECK(String("1e-99999999999999999999").to_float() == 0.0);
	UNMUTE_ERROR_PRINTING
	const char *narrow_end = nullptr;
	CHECK(String::to_float("7.25 rest") == 7.25);
	const wchar_t *wide_end = nullptr;
	CHECK(String::to_float(L"8.5e1!", &wide_end) == 85.0);
	CHECK(*wide_end == L'!');
	(void)narrow_end;
}

TEST_CASE("[String] hashes follow djb2 and digests cover the UTF-8 bytes") {
	CHECK(String().hash() == 5381);
	CHECK(String("a").hash() == 5381 * 33 + 'a');
	CHECK(String("ab").hash64() == (uint64_t(5381) * 33 + 'a') * 33 + 'b');
	CHECK(String::hash("ab") == String("ab").hash());
	CHECK(String::hash("abc", 2) == String("ab").hash());
	CHECK(String::hash(U"ab") == String("ab").hash());
	CHECK(String::hash(U"abc", 2) == String("ab").hash());
	CHECK(String::hash(L"ab") == String("ab").hash());
	CHECK(String::hash(L"abc", 2) == String("ab").hash());
	CHECK(String::hash("abc", -1) == 5381);
	// A byte above 127 adds its unsigned value, not a negative one.
	CHECK(String::hash("\xe9") == 5381 * 33 + 0xe9);

	CHECK(String().md5_text() == "d41d8cd98f00b204e9800998ecf8427e");
	CHECK(String("abc").md5_text() == "900150983cd24fb0d6963f7d28e17f72");
	CHECK(String("abc").sha1_text() == "a9993e364706816aba3e25717850c26c9cd0d89d");
	CHECK(String("abc").sha256_text() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	CHECK(String("abc").md5_buffer().size() == 16);
	CHECK(String("abc").sha1_buffer().size() == 20);
	CHECK(String("abc").sha256_buffer().size() == 32);
	CHECK(String::hex_encode_buffer(String("abc").sha1_buffer().ptr(), 20) == String("abc").sha1_text());
	// The digest is taken over UTF-8, so a character beyond ASCII counts as two bytes.
	CHECK(String::utf8("\xc3\xa8").sha1_text() != String("e").sha1_text());
	// Windows wide characters are 16 bits.
	CHECK(String("abc").to_wchar_buffer() == (sizeof(wchar_t) == 2 ? String("abc").to_utf16_buffer() : String("abc").to_utf32_buffer()));
}

} // namespace TestString
