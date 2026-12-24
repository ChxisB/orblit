/**************************************************************************/
/*  collada_parse_controllers.cpp                                         */

#include "editor/import/spatial/collada_parse.h"
#include "editor/import/spatial/collada_reader.h"

// Skin and morph controllers.
namespace ColladaParse {
namespace {

bool is_name_array(const String &in_section) {
	return in_section == "Name_array" || in_section == "IDREF_array";
}

// Names given as IDREF point at nodes, so those nodes are joints.
void read_skin_names(XMLParser &in_parser, Collada::State &state, Collada::SkinControllerData::Source &r_source) {
	const bool idrefs = in_parser.get_node_name() == "IDREF_array";
	r_source.sarray = ColladaXml::read_string_array(in_parser);
	if (!idrefs) {
		return;
	}
	for (const String &name : r_source.sarray) {
		state.idref_joints.insert(name);
	}
}

Collada::SkinControllerData::Weights read_vertex_weights(XMLParser &in_parser) {
	Collada::SkinControllerData::Weights weights;
	weights.count = static_cast<int>(in_parser.get_named_attribute_value("count").to_int());
	while (ColladaXml::next_element(in_parser, "vertex_weights")) {
		const String name = in_parser.get_node_name();
		if (name == "input") {
			const String semantic = in_parser.get_named_attribute_value("semantic");
			weights.sources[semantic] = ColladaXml::read_offset_input(in_parser);
		} else if (name == "v") {
			weights.indices = ColladaXml::read_float_array(in_parser);
		} else if (name == "vcount") {
			weights.sets = ColladaXml::read_float_array(in_parser);
		}
	}
	return weights;
}

// Turns each inverse bind matrix into the rest pose of its bone.
void store_bone_rests(const Collada::State &state, Collada::SkinControllerData &skindata) {
	RETURN_IF(!skindata.joints.sources.has("JOINT"));
	RETURN_IF(!skindata.joints.sources.has("INV_BIND_MATRIX"));

	const String joint_arr = skindata.joints.sources["JOINT"];
	const String ibm = skindata.joints.sources["INV_BIND_MATRIX"];

	RETURN_IF(!skindata.sources.has(joint_arr));
	RETURN_IF(!skindata.sources.has(ibm));

	const Collada::SkinControllerData::Source &joint_source = skindata.sources[joint_arr];
	const Collada::SkinControllerData::Source &ibm_source = skindata.sources[ibm];

	RETURN_IF(joint_source.sarray.size() != ibm_source.array.size() / 16);

	for (int i = 0; i < joint_source.sarray.size(); i++) {
		Transform3D rest = ColladaXml::transform_from_array(ibm_source.array, i * 16).affine_inverse();
		rest.origin *= state.unit_scale;
		skindata.bone_rest_map[joint_source.sarray[i]] = rest;
	}
}

void read_skin(XMLParser &in_parser, Collada::State &state, const String &in_id) {
	Collada::SkinControllerData &skindata = state.skin_controller_data_map[in_id];
	skindata = Collada::SkinControllerData();
	skindata.base = ColladaXml::read_source_ref(in_parser);
	String current_source;
	while (ColladaXml::next_element(in_parser, "skin")) {
		if (ColladaXml::read_number_source(in_parser, skindata.sources, current_source)) {
			continue;
		}
		const String section = in_parser.get_node_name();
		if (section == "bind_shape_matrix") {
			skindata.bind_shape = ColladaXml::read_transform(in_parser);
			skindata.bind_shape.origin *= state.unit_scale;
		} else if (is_name_array(section) && skindata.sources.has(current_source)) {
			read_skin_names(in_parser, state, skindata.sources[current_source]);
		} else if (section == "joints") {
			// A second block replaces the first rather than adding to it.
			skindata.joints.sources.clear();
			ColladaXml::read_inputs(in_parser, "joints", skindata.joints.sources);
		} else if (section == "vertex_weights") {
			skindata.weights = read_vertex_weights(in_parser);
		}
	}
	store_bone_rests(state, skindata);
}

void read_morph(XMLParser &in_parser, Collada::State &state, const String &in_id) {
	Collada::MorphControllerData &morph = state.morph_controller_data_map[in_id];
	morph = Collada::MorphControllerData();
	morph.mesh = ColladaXml::read_source_ref(in_parser);
	morph.mode = in_parser.get_named_attribute_value("method");
	String current_source;
	while (ColladaXml::next_element(in_parser, "morph")) {
		if (ColladaXml::read_number_source(in_parser, morph.sources, current_source)) {
			continue;
		}
		const String section = in_parser.get_node_name();
		if (is_name_array(section) && morph.sources.has(current_source)) {
			morph.sources[current_source].sarray = ColladaXml::read_string_array(in_parser);
		} else if (section == "targets") {
			ColladaXml::read_inputs(in_parser, "targets", morph.targets);
		}
	}
}

} // namespace

void read_controller(XMLParser &in_parser, Collada &in_collada) {
	const String id = in_parser.get_named_attribute_value("id");
	if (in_parser.is_empty()) {
		return;
	}
	while (ColladaXml::next_element(in_parser, "controller")) {
		const String section = in_parser.get_node_name();
		if (section == "skin") {
			read_skin(in_parser, in_collada.state, id);
		} else if (section == "morph") {
			read_morph(in_parser, in_collada.state, id);
		}
	}
}

} // namespace ColladaParse
