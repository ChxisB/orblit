/**************************************************************************/
/*  xml_parser.h                                                          */

#pragma once

#include "core/containers/vector.h"
#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/variant/type_info.h"

/*
  Based on irrXML (see their zlib license). Added mainly for compatibility with their Collada loader.
*/

class XMLParser : public RefCounted {
	ORBLIT_CLASS(XMLParser, RefCounted);

public:
	//! Enumeration of all supported source text file formats
	enum SourceFormat {
		SOURCE_ASCII,
		SOURCE_UTF8,
		SOURCE_UTF16_BE,
		SOURCE_UTF16_LE,
		SOURCE_UTF32_BE,
		SOURCE_UTF32_LE
	};

	enum NodeType {
		NODE_NONE,
		NODE_ELEMENT,
		NODE_ELEMENT_END,
		NODE_TEXT,
		NODE_COMMENT,
		NODE_CDATA,
		NODE_UNKNOWN
	};

private:
	char *data_copy = nullptr;
	const char *data = nullptr;
	const char *P = nullptr;
	uint64_t length = 0;
	uint64_t current_line = 0;
	String node_name;
	bool node_empty = false;
	NodeType node_type = NODE_NONE;
	uint64_t node_offset = 0;

	struct Attribute {
		String name;
		String value;
	};

	Vector<Attribute> attributes;

	bool _set_text(const char *in_start, const char *in_end_arg);
	void _parse_closing_xml_element();
	void _ignore_definition();
	bool _parse_cdata();
	void _parse_comment();
	void _parse_opening_xml_element();
	void _parse_current_node();

	_FORCE_INLINE_ void next_char() {
		if (*P == '\n') {
			current_line++;
		}
		P++;
	}

	static void register_members();

public:
	Error read();
	NodeType get_node_type();
	String get_node_name() const;
	String get_node_data() const;
	uint64_t get_node_offset() const;
	int get_attribute_count() const;
	String get_attribute_name(int in_idx_arg) const;
	String get_attribute_value(int in_idx_arg) const;
	bool has_attribute(const String &in_name_arg) const;
	String get_named_attribute_value(const String &in_name_arg) const;
	String get_named_attribute_value_safe(const String &in_name_arg) const; // do not print error if doesn't exist
	bool is_empty() const;
	int get_current_line() const;

	void skip_section();
	Error seek(uint64_t in_pos_arg);

	Error open(const String &in_path);
	Error open_buffer(const Vector<uint8_t> &in_buffer_arg);
	Error _open_buffer(const uint8_t *in_buffer_arg, size_t in_size_arg);

	void close();

	~XMLParser();
};

DECLARE_VARIANT_ENUM(XMLParser::NodeType);
