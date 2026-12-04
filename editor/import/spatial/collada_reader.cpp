/**************************************************************************/
/*  collada_reader.cpp                                                    */

#include "editor/import/spatial/collada_reader.h"

namespace ColladaXml {

String uri_to_id(const String &in_uri) {
	return in_uri.trim_prefix("#");
}

String read_element_text(XMLParser &in_parser) {
	String text;
	if (in_parser.is_empty()) {
		return text;
	}
	while (in_parser.read() == OK) {
		if (in_parser.get_node_type() == XMLParser::NODE_TEXT) {
			text = in_parser.get_node_data();
		} else if (in_parser.get_node_type() == XMLParser::NODE_ELEMENT_END) {
			break;
		}
	}
	return text;
}

Vector<float> read_float_array(XMLParser &in_parser) {
	Vector<String> blanks;
	blanks.push_back(" ");
	blanks.push_back("\n");
	blanks.push_back("\r");
	blanks.push_back("\t");
	return read_element_text(in_parser).split_floats_mk(blanks, false);
}

Vector<String> read_string_array(XMLParser &in_parser) {
	return read_element_text(in_parser).split_spaces();
}

Transform3D read_transform(XMLParser &in_parser) {
	if (in_parser.is_empty()) {
		return Transform3D();
	}
	const Vector<String> array = read_string_array(in_parser);
	RETURN_VALUE_IF(array.size() != 16, Transform3D());
	Vector<float> numbers;
	for (const String &word : array) {
		numbers.push_back(static_cast<float>(word.to_float()));
	}
	return transform_from_array(numbers);
}

Transform3D transform_from_array(const Vector<float> &in_array, int in_ofs) {
	Transform3D transform;
	for (int row = 0; row < 3; row++) {
		const int at = in_ofs + row * 4;
		transform.basis.rows[row] = Vector3(in_array[at], in_array[at + 1], in_array[at + 2]);
		transform.origin[row] = in_array[at + 3];
	}
	return transform;
}

Vector<float> transform_to_array(const Transform3D &in_transform) {
	Vector<float> array;
	array.resize(16);
	float *out = array.ptrw();
	for (int row = 0; row < 3; row++) {
		for (int column = 0; column < 3; column++) {
			out[row * 4 + column] = static_cast<float>(in_transform.basis.rows[row][column]);
		}
		out[row * 4 + 3] = static_cast<float>(in_transform.origin[row]);
	}
	out[12] = 0;
	out[13] = 0;
	out[14] = 0;
	out[15] = 1;
	return array;
}

String read_source_ref(XMLParser &in_parser) {
	return uri_to_id(in_parser.get_named_attribute_value("source"));
}

ColladaInput read_offset_input(XMLParser &in_parser) {
	ColladaInput input;
	input.source = read_source_ref(in_parser);
	input.offset = static_cast<int>(in_parser.get_named_attribute_value("offset").to_int());
	return input;
}

void read_inputs(XMLParser &in_parser, const char *in_block, HashMap<String, String> &r_sources) {
	while (next_element(in_parser, in_block)) {
		if (in_parser.get_node_name() == "input") {
			const String semantic = in_parser.get_named_attribute_value("semantic");
			r_sources[semantic] = read_source_ref(in_parser);
		}
	}
}

bool read_number_source(XMLParser &in_parser, HashMap<String, ColladaSource> &r_sources, String &r_current) {
	const String name = in_parser.get_node_name();
	if (name == "source") {
		r_current = in_parser.get_named_attribute_value("id");
		r_sources[r_current] = ColladaSource();
		return true;
	}
	if (name != "float_array" && name != "array") {
		return false;
	}
	if (r_sources.has(r_current)) {
		r_sources[r_current].array = read_float_array(in_parser);
	}
	return true;
}

} // namespace ColladaXml
