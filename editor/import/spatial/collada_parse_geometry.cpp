/**************************************************************************/
/*  collada_parse_geometry.cpp                                            */

#include "editor/import/spatial/collada_parse.h"
#include "editor/import/spatial/collada_reader.h"

// Meshes and splines.
namespace ColladaParse {
namespace {

void read_stride(XMLParser &in_parser, HashMap<String, ColladaSource> &r_sources, const String &in_current) {
	if (r_sources.has(in_current)) {
		r_sources[in_current].stride = static_cast<int>(in_parser.get_named_attribute_value("stride").to_int());
	}
}

// Several UV sets share one semantic, so each gets a number.
String numbered_semantic(const String &in_semantic, int &r_next_uv) {
	if (in_semantic != "TEXCOORD") {
		return in_semantic;
	}
	return "TEXCOORD" + itos(r_next_uv++);
}

void read_curve(XMLParser &in_parser, Collada::CurveData &r_curve) {
	String current_source;
	while (ColladaXml::next_element(in_parser, "spline")) {
		if (ColladaXml::read_number_source(in_parser, r_curve.sources, current_source)) {
			continue;
		}
		const String section = in_parser.get_node_name();
		if (section == "Name_array") {
			if (r_curve.sources.has(current_source)) {
				r_curve.sources[current_source].sarray = ColladaXml::read_string_array(in_parser);
			}
		} else if (section == "accessor") {
			read_stride(in_parser, r_curve.sources, current_source);
		} else if (section == "control_vertices") {
			ColladaXml::read_inputs(in_parser, "control_vertices", r_curve.control_vertices);
		} else if (section != "technique_common") {
			in_parser.skip_section();
		}
	}
}

void read_vertices(XMLParser &in_parser, Collada::MeshData &r_mesh) {
	Collada::MeshData::Vertices vertices;
	const String id = in_parser.get_named_attribute_value("id");
	int next_uv = 0;
	while (ColladaXml::next_element(in_parser, "vertices")) {
		if (in_parser.get_node_name() == "input") {
			const String semantic = numbered_semantic(in_parser.get_named_attribute_value("semantic"), next_uv);
			vertices.sources[semantic] = ColladaXml::read_source_ref(in_parser);
		}
	}
	r_mesh.vertices[id] = vertices;
}

void read_primitive_input(XMLParser &in_parser, Collada::MeshData::Primitives &r_prim, int &r_next_uv) {
	const String semantic = numbered_semantic(in_parser.get_named_attribute_value("semantic"), r_next_uv);
	const ColladaInput input = ColladaXml::read_offset_input(in_parser);
	r_prim.sources[semantic] = input;
	r_prim.vertex_size = MAX(r_prim.vertex_size, input.offset + 1);
}

// A <polygons> block lists one polygon per <p>, so the sizes are counted here.
void append_polygon(Collada::MeshData::Primitives &r_prim, const Vector<float> &in_values) {
	r_prim.polygons.push_back(static_cast<float>(in_values.size() / r_prim.vertex_size));
	r_prim.indices.append_array(in_values);
}

void read_primitives(XMLParser &in_parser, const String &in_kind, Collada::MeshData &r_mesh) {
	const bool polygons = in_kind == "polygons";
	if (polygons) {
		PRINT_WARNING("Primitive type \"polygons\" is not well supported (concave shapes may fail). To ensure that the geometry is properly imported, please re-export using \"triangles\" or \"polylist\".");
	}
	Collada::MeshData::Primitives prim;
	if (in_parser.has_attribute("material")) {
		prim.material = in_parser.get_named_attribute_value("material");
	}
	prim.count = static_cast<int>(in_parser.get_named_attribute_value("count").to_int());
	int next_uv = 0;
	while (ColladaXml::next_element(in_parser, in_kind)) {
		const String name = in_parser.get_node_name();
		if (name == "input") {
			read_primitive_input(in_parser, prim, next_uv);
		} else if (name == "vcount") {
			prim.polygons = ColladaXml::read_float_array(in_parser);
		} else if (name == "p") {
			const Vector<float> values = ColladaXml::read_float_array(in_parser);
			if (polygons) {
				CONTINUE_IF(prim.vertex_size == 0);
				append_polygon(prim, values);
			} else if (prim.vertex_size > 0) {
				prim.indices = values;
			}
		}
	}
	r_mesh.primitives.push_back(prim);
}

void read_mesh(XMLParser &in_parser, Collada::MeshData &r_mesh) {
	String current_source;
	while (ColladaXml::next_element(in_parser, "mesh")) {
		if (ColladaXml::read_number_source(in_parser, r_mesh.sources, current_source)) {
			continue;
		}
		const String section = in_parser.get_node_name();
		if (section == "accessor") {
			read_stride(in_parser, r_mesh.sources, current_source);
		} else if (section == "vertices") {
			read_vertices(in_parser, r_mesh);
		} else if (section == "triangles" || section == "polylist" || section == "polygons") {
			read_primitives(in_parser, section, r_mesh);
		} else if (section == "double_sided") {
			in_parser.read();
			r_mesh.double_sided = in_parser.get_node_data().to_int() != 0;
		} else if (section != "technique_common") {
			in_parser.skip_section();
		}
	}
}

void start_mesh(XMLParser &in_parser, Collada::State &state, const String &in_id, const String &in_name) {
	Collada::MeshData &mesh = state.mesh_data_map[in_id];
	mesh = Collada::MeshData();
	mesh.name = in_name;
	if (!in_parser.is_empty()) {
		read_mesh(in_parser, mesh);
	}
}

void start_curve(XMLParser &in_parser, Collada::State &state, const String &in_id, const String &in_name) {
	Collada::CurveData &curve = state.curve_data_map[in_id];
	curve = Collada::CurveData();
	curve.name = in_name;
	const String closed = in_parser.get_named_attribute_value_safe("closed").to_lower();
	curve.closed = closed == "true" || closed == "1";
	if (!in_parser.is_empty()) {
		read_curve(in_parser, curve);
	}
}

} // namespace

void read_geometry(XMLParser &in_parser, Collada &in_collada) {
	Collada::State &state = in_collada.state;
	const String id = in_parser.get_named_attribute_value("id");
	const String label = in_parser.get_named_attribute_value_safe("name");
	while (ColladaXml::next_element(in_parser, "geometry")) {
		const String kind = in_parser.get_node_name();
		if (kind != "mesh" && kind != "spline") {
			in_parser.skip_section();
			continue;
		}
		// Kept even without the scene flag, because tracks look meshes up by name.
		state.mesh_name_map[id] = label.is_empty() ? id : label;
		if (!(state.import_flags & Collada::IMPORT_FLAG_SCENE)) {
			in_parser.skip_section();
		} else if (kind == "mesh") {
			start_mesh(in_parser, state, id, label);
		} else {
			start_curve(in_parser, state, id, label);
		}
	}
}

} // namespace ColladaParse
