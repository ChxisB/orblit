/**************************************************************************/
/*  test_xml_parser.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_xml_parser)

#include "core/io/xml_parser.h"

namespace TestXMLParser {

static const char *node_type_name(XMLParser::NodeType in_type) {
	switch (in_type) {
		case XMLParser::NODE_ELEMENT:
			return "element";
		case XMLParser::NODE_ELEMENT_END:
			return "end";
		case XMLParser::NODE_TEXT:
			return "text";
		case XMLParser::NODE_COMMENT:
			return "comment";
		case XMLParser::NODE_CDATA:
			return "cdata";
		case XMLParser::NODE_UNKNOWN:
			return "unknown";
		case XMLParser::NODE_NONE:
			return "none";
	}
	return "none";
}

// Writes the node the parser is on as "kind:content". Text nodes show their
// text. Every other node shows its name. Element attributes follow in
// brackets as name=value pairs.
static String describe_current_node(XMLParser &in_parser) {
	const XMLParser::NodeType type = in_parser.get_node_type();
	String text = type == XMLParser::NODE_TEXT ? in_parser.get_node_data() : in_parser.get_node_name();
	// The parser keeps the attributes of the last element while it reads on, so only elements list them.
	if (type == XMLParser::NODE_ELEMENT && in_parser.get_attribute_count() > 0) {
		Vector<String> pairs;
		for (int i = 0; i < in_parser.get_attribute_count(); i++) {
			pairs.push_back(in_parser.get_attribute_name(i) + "=" + in_parser.get_attribute_value(i));
		}
		text += " [" + String(", ").join(pairs) + "]";
	}
	return String(node_type_name(type)) + ":" + text;
}

// Parses the whole input and lists the nodes in order, joined with "|".
static String parse_to_text(const String &in_xml) {
	XMLParser parser;
	CHECK(parser.open_buffer(in_xml.to_utf8_buffer()) == OK);

	Vector<String> nodes;
	while (parser.read() == OK) {
		nodes.push_back(describe_current_node(parser));
	}
	return String("|").join(nodes);
}

struct ParseCase {
	const char *title;
	const char *input;
	const char *expected;
};

template <size_t COUNT>
static void check_parse_cases(const ParseCase (&in_cases)[COUNT]) {
	for (const ParseCase &entry : in_cases) {
		CAPTURE(entry.title);
		CHECK(parse_to_text(entry.input) == entry.expected);
	}
}

TEST_CASE("[XMLParser] a document with a declaration, an attribute and entities") {
	// The declaration is a node of its own, of the unknown kind.
	// Entities in text are decoded, in names as well as in decimal and hex form.
	const String xml = "<?xml version = \"1.0\" encoding=\"UTF-8\" ?>"
					   "<top attr=\"attr value\">"
					   "Text&lt;&#65;&#x42;&gt;"
					   "</top>";
	CHECK(parse_to_text(xml) == "unknown:?xml version = \"1.0\" encoding=\"UTF-8\" ?|element:top [attr=attr value]|text:Text<AB>|end:top");

	XMLParser parser;
	CHECK(parser.open_buffer(xml.to_utf8_buffer()) == OK);
	CHECK(parser.read() == OK);
	CHECK(parser.read() == OK);
	CHECK(parser.has_attribute("attr"));
	CHECK_FALSE(parser.has_attribute("other"));
	CHECK(parser.get_named_attribute_value("attr") == "attr value");
	CHECK(parser.get_named_attribute_value_safe("other").is_empty());
}

TEST_CASE("[XMLParser] comments and doctypes are comment nodes") {
	const ParseCase cases[] = {
		{ "comment with an angle bracket inside", "<!-- example << --><next-tag></next-tag>", "comment: example << |element:next-tag|end:next-tag" },
		{ "doctype", "<!DOCTYPE greeting [<!ELEMENT greeting (#PCDATA)>]>", "comment:DOCTYPE greeting [<!ELEMENT greeting (#PCDATA)>]" },
		{ "comment that never ends", "<first></first><!-- foo", "element:first|end:first|comment: foo" },
		{ "comment start cut short", "<first></first><!-", "element:first|end:first|comment:-" },
	};
	check_parse_cases(cases);
}

TEST_CASE("[XMLParser] input that stops in the middle of a node still gives that node") {
	const ParseCase cases[] = {
		{ "declaration", "<first></first><?xml", "element:first|end:first|unknown:?xml" },
		{ "cdata start", "<first></first><![CD", "element:first|end:first|cdata:" },
		{ "cdata content", "<first></first><![CDATA[example", "element:first|end:first|cdata:example" },
		{ "cdata end", "<first></first><![CDATA[example]]", "element:first|end:first|cdata:example]]" },
		{ "start tag name", "<first></first><second", "element:first|end:first|element:second" },
		{ "end tag name", "<first></fir", "element:first|end:fir" },
		{ "text after the last tag", "<first></first>example", "element:first|end:first|text:example" },
	};
	check_parse_cases(cases);
}

TEST_CASE("[XMLParser] an attribute cut short is dropped unless its quoted value has started") {
	const ParseCase cases[] = {
		{ "name only", "<first></first><second attr1=\"foo\" attr2", "element:first|end:first|element:second [attr1=foo]" },
		{ "unquoted value", "<first></first><second attr1=\"foo\" attr2=bar", "element:first|end:first|element:second [attr1=foo]" },
		{ "quoted value", "<first></first><second attr1=\"foo\" attr2=\"bar", "element:first|end:first|element:second [attr1=foo, attr2=bar]" },
	};
	check_parse_cases(cases);
}

TEST_CASE("[XMLParser] CDATA content is kept as written") {
	CHECK(parse_to_text("<a><![CDATA[my cdata content goes here]]></a>") == "element:a|cdata:my cdata content goes here|end:a");
}

} // namespace TestXMLParser
