/**************************************************************************/
/*  collada.cpp                                                           */

#include "collada.h"

#include "core/config/project_settings.h"
#include "editor/import/spatial/collada_parse.h"
#include "editor/import/spatial/collada_reader.h"

namespace {

void read_up_axis(XMLParser &in_parser, Collada::State &state) {
	// In the order of Vector3::Axis.
	static const char *const AXES[] = { "X_UP", "Y_UP", "Z_UP" };
	in_parser.read();
	for (int i = 0; i < 3; i++) {
		if (in_parser.get_node_data() == AXES[i]) {
			state.up_axis = static_cast<Vector3::Axis>(i);
		}
	}
}

void read_asset(XMLParser &in_parser, Collada::State &state) {
	while (ColladaXml::next_element(in_parser, "asset")) {
		const String name = in_parser.get_node_name();
		if (name == "up_axis") {
			read_up_axis(in_parser, state);
		} else if (name == "unit") {
			state.unit_scale = static_cast<float>(in_parser.get_named_attribute_value("meter").to_float());
		}
	}
}

// A library element and the import flags it takes to be worth reading.
struct ColladaElementReader {
	const char *tag;
	void (*read)(XMLParser &, Collada &);
	int needs;
};

const ColladaElementReader ELEMENT_READERS[] = {
	{ "image", ColladaParse::read_image, 0 },
	{ "material", ColladaParse::read_material, Collada::IMPORT_FLAG_SCENE },
	{ "effect", ColladaParse::read_effect, Collada::IMPORT_FLAG_SCENE },
	{ "camera", ColladaParse::read_camera, Collada::IMPORT_FLAG_SCENE },
	{ "light", ColladaParse::read_light, Collada::IMPORT_FLAG_SCENE },
	{ "geometry", ColladaParse::read_geometry, 0 },
	{ "controller", ColladaParse::read_controller, 0 },
	{ "animation", ColladaParse::read_animation, Collada::IMPORT_FLAG_ANIMATION },
	{ "animation_clip", ColladaParse::read_animation_clip, Collada::IMPORT_FLAG_ANIMATION },
	{ "visual_scene", ColladaParse::read_visual_scene, 0 },
};

void read_library_element(XMLParser &in_parser, Collada &in_collada) {
	const String name = in_parser.get_node_name();
	for (const ColladaElementReader &element : ELEMENT_READERS) {
		if (name == element.tag && (element.needs & in_collada.state.import_flags) == element.needs) {
			element.read(in_parser, in_collada);
			return;
		}
	}
	in_parser.skip_section();
}

void read_library(XMLParser &in_parser, Collada &in_collada) {
	if (in_parser.is_empty()) {
		return;
	}
	const auto closes_library = [](const String &in_name) { return in_name.begins_with("library_"); };
	while (ColladaXml::next_element_until(in_parser, closes_library)) {
		read_library_element(in_parser, in_collada);
	}
}

void read_section(XMLParser &in_parser, Collada &in_collada) {
	const String section = in_parser.get_node_name();
	if (section == "asset") {
		read_asset(in_parser, in_collada.state);
	} else if (section.begins_with("library_")) {
		read_library(in_parser, in_collada);
	} else if (section == "scene") {
		ColladaParse::read_scene(in_parser, in_collada);
	} else {
		in_parser.skip_section();
	}
}

// Leaves the parser on the <COLLADA> element, past anything before it.
Error find_root_element(XMLParser &in_parser) {
	Error err = OK;
	while ((err = in_parser.read()) == OK) {
		if (in_parser.get_node_type() != XMLParser::NODE_ELEMENT) {
			continue;
		}
		if (in_parser.get_node_name() == "COLLADA") {
			break;
		}
		in_parser.skip_section();
	}
	return err;
}

void read_version(XMLParser &in_parser, Collada::State::Version &r_version) {
	const String text = in_parser.get_named_attribute_value("version");
	r_version.major = static_cast<int>(text.get_slicec('.', 0).to_int());
	r_version.minor = static_cast<int>(text.get_slicec('.', 1).to_int());
	r_version.rev = static_cast<int>(text.get_slicec('.', 2).to_int());
}

#ifndef NO_UP_AXIS_SWAP
// Trades the up axis with Y and flips the entries that cross it.
void swap_into_y_up(Transform3D &r_transform, int in_up) {
	Basis &basis = r_transform.basis;
	SWAP(basis.rows[1], basis.rows[in_up]);
	for (Vector3 &row : basis.rows) {
		SWAP(row[1], row[in_up]);
	}
	SWAP(r_transform.origin[1], r_transform.origin[in_up]);
	for (int i = 0; i < 2; i++) {
		basis[in_up][i] = -basis[in_up][i];
		basis[i][in_up] = -basis[i][in_up];
	}
	r_transform.origin[in_up] = -r_transform.origin[in_up];
}
#endif

} // namespace

String ColladaEffect::get_texture_path(const String &image, Collada &in_state_arg) const {
	RETURN_VALUE_IF(!in_state_arg.state.image_map.has(image), "");
	return in_state_arg.state.image_map[image].path;
}

Transform3D Collada::fix_transform(const Transform3D &in_transform) {
	Transform3D result = in_transform;
#ifndef NO_UP_AXIS_SWAP
	if (state.up_axis != Vector3::AXIS_Y) {
		swap_into_y_up(result, state.up_axis);
	}
#endif
	return result;
}

// The unit scale is applied to each value as it is read, so the root stays plain.
Transform3D Collada::get_root_transform() const {
	return Transform3D();
}

Error Collada::load(const String &in_path, int in_flags_arg) {
	Ref<XMLParser> reference;
	reference.instantiate();
	XMLParser &parser = *reference.ptr();
	Error err = parser.open(in_path);
	RETURN_VALUE_IF_MSG(err, err, "Cannot open Collada file '" + in_path + "'.");

	state.local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	state.import_flags = in_flags_arg;

	err = find_root_element(parser);
	RETURN_VALUE_IF_MSG(err != OK, ERR_FILE_CORRUPT, "Corrupted Collada file '" + in_path + "'.");
	read_version(parser, state.version);

	while (parser.read() == OK) {
		if (parser.get_node_type() == XMLParser::NODE_ELEMENT) {
			read_section(parser, *this);
		}
	}
	ColladaParse::arrange_skeletons(state);
	return OK;
}
