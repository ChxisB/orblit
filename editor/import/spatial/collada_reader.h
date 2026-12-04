/**************************************************************************/
/*  collada_reader.h                                                      */

#pragma once

#include "core/containers/hash_map.h"
#include "core/io/xml_parser.h"
#include "editor/import/spatial/collada_document.h"

// The XML steps every Collada reader shares.
namespace ColladaXml {

// Moves to the next element. Answers false at a closing tag that in_is_end
// accepts, or at the end of the file.
template <typename Predicate>
[[nodiscard]] bool next_element_until(XMLParser &in_parser, Predicate in_is_end) {
	while (in_parser.read() == OK) {
		if (in_parser.get_node_type() == XMLParser::NODE_ELEMENT) {
			return true;
		}
		if (in_parser.get_node_type() == XMLParser::NODE_ELEMENT_END && in_is_end(in_parser.get_node_name())) {
			break;
		}
	}
	return false;
}

template <typename Tag>
[[nodiscard]] bool next_element(XMLParser &in_parser, const Tag &in_end_tag) {
	return next_element_until(in_parser, [&in_end_tag](const String &in_name) { return in_name == in_end_tag; });
}

// For an element whose content is not used. An empty element must not be passed.
template <typename Tag>
void skip_to_close(XMLParser &in_parser, const Tag &in_end_tag) {
	while (next_element(in_parser, in_end_tag)) {
	}
}

[[nodiscard]] String uri_to_id(const String &in_uri);
[[nodiscard]] String read_element_text(XMLParser &in_parser);
[[nodiscard]] Vector<float> read_float_array(XMLParser &in_parser);
[[nodiscard]] Vector<String> read_string_array(XMLParser &in_parser);
[[nodiscard]] Transform3D read_transform(XMLParser &in_parser);

// Matrices are written row by row, with the origin in the last column.
[[nodiscard]] Transform3D transform_from_array(const Vector<float> &in_array, int in_ofs = 0);
[[nodiscard]] Vector<float> transform_to_array(const Transform3D &in_transform);

// The id in the source attribute of the current element.
[[nodiscard]] String read_source_ref(XMLParser &in_parser);
// Reads where an <input> points and which index slot it takes.
[[nodiscard]] ColladaInput read_offset_input(XMLParser &in_parser);
// Reads the <input> children of a block as semantic to source id.
void read_inputs(XMLParser &in_parser, const char *in_block, HashMap<String, String> &r_sources);

// Starts a source or fills its numbers. Answers false for any other element.
[[nodiscard]] bool read_number_source(XMLParser &in_parser, HashMap<String, ColladaSource> &r_sources, String &r_current);

} // namespace ColladaXml
