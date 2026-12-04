/**************************************************************************/
/*  test_string_paths_and_urls.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_string_paths_and_urls)

#include "core/io/ip_address.h"
#include "core/string/ustring.h"

namespace TestStringPathsAndUrls {

// One row per path shape: Windows drive, Unix root, relative, mixed separators,
// trailing dot, the two engine schemes and a dot file.
struct PathRow {
	const char *path;
	const char *directory;
	const char *without_extension;
	const char *extension;
	const char *file_name;
	const char *simplified;
	bool absolute;
};

const PathRow PATH_ROWS[] = {
	{ "D:\\Studio\\game\\main.oscn", "D:\\Studio\\game", "D:\\Studio\\game\\main", "oscn", "main.oscn", "D:/Studio/game/main.oscn", true },
	{ "/srv/assets/mesh.glb", "/srv/assets", "/srv/assets/mesh", "glb", "mesh.glb", "/srv/assets/mesh.glb", true },
	{ "../shared/props/crate.res", "../shared/props", "../shared/props/crate", "res", "crate.res", "../shared/props/crate.res", false },
	{ "levels\\intro.cfg", "levels", "levels\\intro", "cfg", "intro.cfg", "levels/intro.cfg", false },
	{ "E:\\notes.", "E:\\", "E:\\notes", "", "notes.", "E:/notes.", true },
	{ "res://scene", "res://", "res://scene", "", "scene", "res://scene", true },
	{ "user://save", "user://", "user://save", "", "save", "user://save", true },
	{ "/.config", "/", "/", "config", ".config", "/.config", true },
};

TEST_CASE("[String] a path splits into directory, base name, extension and file name") {
	for (const PathRow &row : PATH_ROWS) {
		const String path = row.path;
		CHECK_MESSAGE((path.get_base_dir() == row.directory), row.path);
		CHECK_MESSAGE((path.get_basename() == row.without_extension), row.path);
		CHECK_MESSAGE((path.get_extension() == row.extension), row.path);
		CHECK_MESSAGE((path.get_file() == row.file_name), row.path);
	}
}

TEST_CASE("[String] a path is absolute when it starts at a root or a scheme") {
	for (const PathRow &row : PATH_ROWS) {
		const String path = row.path;
		CHECK_MESSAGE((path.is_absolute_path() == row.absolute), row.path);
		CHECK_MESSAGE((path.is_relative_path() == !row.absolute), row.path);
	}
}

TEST_CASE("[String] simplify_path uses forward slashes and joins back to the same path") {
	for (const PathRow &row : PATH_ROWS) {
		const String simplified = String(row.path).simplify_path();
		CHECK_MESSAGE((simplified == row.simplified), row.path);
		CHECK_MESSAGE((simplified.get_base_dir().path_join(row.file_name) == simplified), row.path);
	}
}

struct SimplifyRow {
	const char *path;
	const char *expected;
};

TEST_CASE("[String] simplify_path folds parent steps and keeps those that leave the root") {
	const SimplifyRow rows[] = {
		{ "res://assets/../assets/../logo.png", "res://logo.png" },
		{ "res://a/b/../../logo.png", "res://logo.png" },
		{ "res://../../logo.png", "res://../../logo.png" },
		{ "user://saves/./slot1", "user://saves/slot1" },
		{ "../a/../b", "../b" },
	};
	for (const SimplifyRow &row : rows) {
		CHECK_MESSAGE((String(row.path).simplify_path() == row.expected), row.path);
	}
}

struct ExtensionRow {
	const char *path;
	const char *extension;
	bool expected;
};

TEST_CASE("[String] has_extension ignores case and needs a dot inside the file name") {
	const ExtensionRow rows[] = {
		{ "res://icon.png", "png", true },
		{ "res://icon.PNG", "png", true },
		{ "res://icon.png", "webp", false },
		{ "res://icon.png/readme", "png", false },
		{ "res://icon.", "png", false },
		{ "res://icon", "png", false },
	};
	for (const ExtensionRow &row : rows) {
		CHECK_MESSAGE((String(row.path).has_extension(row.extension) == row.expected), row.path);
	}
}

TEST_CASE("[String] is_valid_filename rejects a scheme, wildcards and separators") {
	CHECK(String("notes.txt").is_valid_filename());
	CHECK_FALSE(String("web://.cfg").is_valid_filename());
	CHECK_FALSE(String("?bad*name.txt").is_valid_filename());
}

TEST_CASE("[String] uri_encode and uri_decode round trip text outside ASCII") {
	const String plain = "Mesh Pack: 'rock' & tree";
	const String encoded = "Mesh%20Pack%3A%20%27rock%27%20%26%20tree";
	CHECK(plain.uri_encode() == encoded);
	CHECK(encoded.uri_decode() == plain);

	const String encoded_senor = "Se%C3%B1or";
	const String senor = U"Señor";
	CHECK(encoded_senor.uri_decode() == senor);
	CHECK(senor.uri_encode() == encoded_senor);
	// Text that already holds a plain character next to an escape, as in a GTK bookmark.
	CHECK((encoded_senor + senor).uri_decode() == (senor + senor));
}

TEST_CASE("[String] uri_file_decode keeps the plus sign that uri_decode turns into a space") {
	const String tilde = "a+b%7Ec%7e";
	CHECK(tilde.uri_decode() == "a b~c~");
	CHECK(tilde.uri_file_decode() == "a+b~c~");
}

TEST_CASE("[String] xml_escape round trips with and without quote escaping") {
	const String markup = "\"Gap\" <mark@x&'y'>";
	CHECK(markup.xml_escape(true).xml_unescape() == markup);
	CHECK(markup.xml_escape(false).xml_unescape() == markup);
}

TEST_CASE("[String] xml_unescape reads named and numeric references") {
	CHECK(String("&quot;&amp;&apos;&lt;&gt;").xml_unescape() == "\"&'<>");
	CHECK(String("&#x4D;&#79;").xml_unescape() == "MO");
}

TEST_CASE("[String] xml_unescape never injects a NUL and leaves bad references as written") {
	const String with_null = "&#0;&x#0;Tail";
	CHECK(with_null.xml_unescape() == with_null);
	CHECK(with_null.xml_unescape().length() == with_null.length());

	for (const char *text : { "&#xFFFFFFFFF;", "&#4294967296;", "&#79", "&#x4D", "&#x4DJunk;", "&#79Junk;" }) {
		CHECK_MESSAGE((String(text).xml_unescape() == text), text);
	}
}

TEST_CASE("[String] xml_unescape accepts the largest 32-bit code point") {
	for (const char *text : { "&#xFFFFFFFF;", "&#4294967295;" }) {
		const String result = String(text).xml_unescape();
		CHECK_MESSAGE((result.length() == 1), text);
		CHECK_MESSAGE((result[0] == 0xFFFFFFFF), text);
	}
}

struct EscapeRow {
	char32_t character;
	const char *escaped;
};

TEST_CASE("[String] c_escape names each control and quote character") {
	const EscapeRow rows[] = {
		{ '\a', "\\a" },
		{ '\b', "\\b" },
		{ '\f', "\\f" },
		{ '\n', "\\n" },
		{ '\r', "\\r" },
		{ '\t', "\\t" },
		{ '\v', "\\v" },
		{ '\\', "\\\\" },
		{ '\'', "\\'" },
		{ '"', "\\\"" },
	};
	for (const EscapeRow &row : rows) {
		const String single = String::chr(row.character);
		INFO(row.escaped);
		CHECK(single.c_escape() == String(row.escaped));
		CHECK_MESSAGE((single.c_escape().c_unescape() == single), row.escaped);
	}
}

TEST_CASE("[String] the question mark is not a C escape in either direction") {
	CHECK(String("?").c_escape() == "?");
	CHECK(String("\\?").c_unescape() == "\\?");
}

struct UrlRow {
	const char *url;
	const char *scheme;
	const char *host;
	int port;
	const char *path;
	const char *fragment;
	Error error;
};

void expect_url(const UrlRow &in_row) {
	int port = -1;
	String scheme;
	String host;
	String path;
	String fragment;
	const Error error = String(in_row.url).parse_url(scheme, host, port, path, fragment);
	CHECK_MESSAGE((error == in_row.error), in_row.url);
	CHECK_MESSAGE((scheme == in_row.scheme), in_row.url);
	CHECK_MESSAGE((host == in_row.host), in_row.url);
	CHECK_MESSAGE((port == in_row.port), in_row.url);
	CHECK_MESSAGE((path == in_row.path), in_row.url);
	CHECK_MESSAGE((fragment == in_row.fragment), in_row.url);
}

TEST_CASE("[String][URL] parse_url reads every part of a full address") {
	expect_url({ "https://www.example.org:8443/docs/index.html#top", "https://", "www.example.org", 8443, "/docs/index.html", "top", Error::OK });
}

TEST_CASE("[String][URL] parse_url accepts a missing scheme, port or path") {
	const UrlRow rows[] = {
		{ "https://example.org", "https://", "example.org", 0, "", "", Error::OK },
		{ "https://example.org/", "https://", "example.org", 0, "/", "", Error::OK },
		{ "example.org/", "", "example.org", 0, "/", "", Error::OK },
		{ "http://example.org", "http://", "example.org", 0, "", "", Error::OK },
		{ "https://example.org:8443", "https://", "example.org", 8443, "", "", Error::OK },
		{ "https://example.org/blog", "https://", "example.org", 0, "/blog", "", Error::OK },
		{ "https://example.org/blog/", "https://", "example.org", 0, "/blog/", "", Error::OK },
		{ "https://docs.example.org/en/stable", "https://", "docs.example.org", 0, "/en/stable", "", Error::OK },
		{ "https://docs.example.org/en/stable/", "https://", "docs.example.org", 0, "/en/stable/", "", Error::OK },
	};
	for (const UrlRow &row : rows) {
		expect_url(row);
	}
}

TEST_CASE("[String][URL] parse_url lowercases the scheme and host and drops credentials") {
	const UrlRow rows[] = {
		{ "HTTPS://example.org/", "https://", "example.org", 0, "/", "", Error::OK },
		{ "https://EXAMPLE.ORG/", "https://", "example.org", 0, "/", "", Error::OK },
		{ "https://me:secret@example.org", "https://", "example.org", 0, "", "", Error::OK },
		{ "https://[FEDC:BA98:7654:3210:FEDC:BA98:7654:3210]/v6", "https://", "fedc:ba98:7654:3210:fedc:ba98:7654:3210", 0, "/v6", "", Error::OK },
	};
	for (const UrlRow &row : rows) {
		expect_url(row);
	}
}

TEST_CASE("[String][URL] parse_url does not mistake a scheme inside the fragment for the scheme") {
	expect_url({ "example.org/#goto=http://elsewhere/", "", "example.org", 0, "/", "goto=http://elsewhere/", Error::OK });
}

TEST_CASE("[String][URL] parse_url reports what it could read from a broken address") {
	const UrlRow rows[] = {
		{ "https_://example.org", "", "https_", 0, "//example.org", "", Error::ERR_INVALID_PARAMETER },
		{ "https://example.org:8443:433", "https://", "", 0, "", "", Error::ERR_INVALID_PARAMETER },
		{ "https://[FEDC:BA98:7654:3210:FEDC:BA98:7654:3210/v6", "https://", "", 0, "/v6", "", Error::ERR_INVALID_PARAMETER },
		{ "https:///blog", "https://", "", 0, "/blog", "", Error::ERR_INVALID_PARAMETER },
		{ "https://example.org:notaport", "https://", "example.org", 0, "", "", Error::ERR_INVALID_PARAMETER },
		{ "https://example.org:-8443", "https://", "example.org", -8443, "", "", Error::ERR_INVALID_PARAMETER },
		{ "https://example.org:99999", "https://", "example.org", 99999, "", "", Error::ERR_INVALID_PARAMETER },
	};
	for (const UrlRow &row : rows) {
		expect_url(row);
	}
}

TEST_CASE("[String][IP] valid addresses are accepted as text and as an IPAddress") {
	for (const char *text : {
				 "192.168.0.1",
				 "2001:0db8:85a3:0000:0000:8a2e:0370:7334",
				 "2001:0db8::0:8a2e:370:7334",
				 "::ffff:192.168.0.1",
				 "fe80::52e5:49ff:fe93:1baf",
		 }) {
		CHECK_MESSAGE(String(text).is_valid_ip_address(), text);
		CHECK_MESSAGE(IPAddress(text).is_valid(), text);
	}
	CHECK(IPAddress(0x0123, 0x4567, 0x89ab, 0xcdef, true).is_valid());
}

TEST_CASE("[String][IP] out of range numbers and extra hex digits are rejected") {
	for (const char *text : {
				 "192.368.0.1",
				 "2001:0db8:85j3:0000:0000:8a2e:0370:7334",
				 "2001:0db8:85f345:0000:0000:8a2e:0370:7334",
		 }) {
		CHECK_MESSAGE((!String(text).is_valid_ip_address()), text);
	}
}

} // namespace TestStringPathsAndUrls
