/**************************************************************************/
/*  collada_parse_materials.cpp                                           */

#include "core/config/project_settings.h"
#include "editor/import/spatial/collada_parse.h"
#include "editor/import/spatial/collada_reader.h"

// Images, materials, effects, cameras and lights.
namespace ColladaParse {
namespace {

// Paths in the file are relative to it, and the project wants its own.
String to_project_path(const Collada::State &state, const String &in_relative) {
	return ProjectSettings::get_singleton()->localize_path(state.local_path.get_base_dir().path_join(in_relative));
}

// Before 1.4 the path is an attribute, and only a relative one is usable.
String read_legacy_image_path(XMLParser &in_parser, const Collada::State &state) {
	const String path = in_parser.get_named_attribute_value("source").strip_edges();
	if (path.contains("://") || !path.is_relative_path()) {
		return String();
	}
	return to_project_path(state, path.uri_file_decode());
}

String resolve_image_path(const Collada::State &state, const String &in_path) {
	if (!in_path.contains("://") && in_path.is_relative_path()) {
		return to_project_path(state, in_path);
	}
	if (in_path.begins_with("file:///")) {
		return ProjectSettings::get_singleton()->localize_path(in_path.replace_first("file:///", ""));
	}
	return in_path;
}

String read_image_path(XMLParser &in_parser, const Collada::State &state) {
	String path;
	while (ColladaXml::next_element(in_parser, "image")) {
		const String name = in_parser.get_node_name();
		if (name == "init_from") {
			in_parser.read();
			path = resolve_image_path(state, in_parser.get_node_data().strip_edges().uri_file_decode());
		} else if (name == "data") {
			PRINT_ERROR("COLLADA Embedded image data not supported!");
		} else if (name == "extra") {
			in_parser.skip_section();
		}
	}
	return path;
}

// Keeps the old value when the file gives too few numbers.
void read_vector_value(XMLParser &in_parser, int in_parts, Variant &r_value) {
	const Vector<float> numbers = ColladaXml::read_float_array(in_parser);
	if (numbers.size() < in_parts) {
		return;
	}
	if (in_parts == 2) {
		r_value = Vector2(numbers[0], numbers[1]);
	} else if (in_parts == 3) {
		r_value = Vector3(numbers[0], numbers[1], numbers[2]);
	} else {
		r_value = Color(numbers[0], numbers[1], numbers[2], numbers[3]);
	}
}

// Samplers and surfaces name another thing inside one child element.
void read_named_text(XMLParser &in_parser, const char *in_block, const char *in_tag, Variant &r_value) {
	while (ColladaXml::next_element(in_parser, in_block)) {
		if (in_parser.get_node_name() != in_tag) {
			continue;
		}
		in_parser.read();
		if (in_parser.get_node_type() == XMLParser::NODE_TEXT) {
			r_value = in_parser.get_node_data();
		}
	}
}

void read_param_value(XMLParser &in_parser, Variant &r_value) {
	const String type = in_parser.get_node_name();
	if (type == "float") {
		in_parser.read();
		if (in_parser.get_node_type() == XMLParser::NODE_TEXT) {
			r_value = in_parser.get_node_data().to_float();
		}
	} else if (type == "float2") {
		read_vector_value(in_parser, 2, r_value);
	} else if (type == "float3") {
		read_vector_value(in_parser, 3, r_value);
	} else if (type == "float4") {
		read_vector_value(in_parser, 4, r_value);
	} else if (type == "sampler2D") {
		read_named_text(in_parser, "sampler2D", "source", r_value);
	} else if (type == "surface") {
		read_named_text(in_parser, "surface", "init_from", r_value);
	}
}

Variant read_param(XMLParser &in_parser) {
	Variant value;
	if (in_parser.is_empty()) {
		return value;
	}
	const String block = in_parser.get_node_name();
	while (ColladaXml::next_element(in_parser, block)) {
		read_param_value(in_parser, value);
	}
	return value;
}

bool is_shade_model(const String &in_name) {
	return in_name == "constant" || in_name == "lambert" || in_name == "phong" || in_name == "blinn";
}

// Elements whose children count as children of the effect.
bool is_effect_wrapper(const String &in_name) {
	return in_name == "profile_COMMON" || in_name == "technique" || in_name == "extra";
}

// Walks one <effect>. Params come before the shade model that names them.
struct ColladaEffectReader final {
	XMLParser &parser;
	Collada::Effect &effect;
	const String id;

	// A texture names a sampler, which names a surface, which names an image.
	[[nodiscard]] bool find_texture(String &r_image) const {
		const String sampler = parser.get_named_attribute_value("texture");
		if (!effect.params.has(sampler)) {
			PRINT_ERROR("Couldn't find sampler: " + sampler + " in material:" + id);
			return false;
		}
		const String surface = effect.params[sampler];
		if (!effect.params.has(surface)) {
			PRINT_ERROR("Couldn't find surface: " + surface + " in material:" + id);
			return false;
		}
		const String image = effect.params[surface];
		r_image = image;
		return true;
	}

	// Reflective has no channel of its own and is read only to be passed over.
	[[nodiscard]] Collada::Effect::Channel *channel_named(const String &in_name) const {
		if (in_name == "diffuse") {
			return &effect.diffuse;
		}
		if (in_name == "specular") {
			return &effect.specular;
		}
		return in_name == "emission" ? &effect.emission : nullptr;
	}

	void read_channel(const String &in_what) {
		Collada::Effect::Channel *channel = channel_named(in_what);
		while (ColladaXml::next_element(parser, in_what)) {
			const String name = parser.get_node_name();
			if (name == "color") {
				read_channel_color(channel);
			} else if (name == "texture") {
				String image;
				if (find_texture(image) && channel) {
					channel->texture = image;
				}
			} else {
				parser.skip_section();
			}
		}
	}

	void read_channel_color(Collada::Effect::Channel *r_channel) {
		const Vector<float> numbers = ColladaXml::read_float_array(parser);
		if (numbers.size() >= 3 && r_channel) {
			// Files often give an alpha that would make the material see through.
			r_channel->color = Color(numbers[0], numbers[1], numbers[2], 1.0);
		}
	}

	void read_shade_model() {
		while (ColladaXml::next_element_until(parser, is_shade_model)) {
			const String name = parser.get_node_name();
			if (name == "emission" || name == "diffuse" || name == "specular" || name == "reflective") {
				read_channel(name);
			} else if (name == "shininess") {
				effect.shininess = read_param(parser);
			}
		}
	}

	void set_bump_texture(const String &in_image) {
		if (parser.has_attribute("bumptype") && parser.get_named_attribute_value("bumptype") != "NORMALMAP") {
			PRINT_WARNING("'bump' texture type is not NORMALMAP, only NORMALMAP is supported.");
		}
		effect.bump.texture = in_image;
	}

	void read_bump() {
		while (ColladaXml::next_element(parser, "bump")) {
			if (parser.get_node_name() != "texture") {
				parser.skip_section();
				continue;
			}
			String image;
			if (find_texture(image)) {
				set_bump_texture(image);
			}
		}
	}

	[[nodiscard]] bool read_flag() {
		parser.read();
		return parser.get_node_data().to_int() != 0;
	}

	void read_property(const String &in_name) {
		// Some exporters add the two flags beyond the standard.
		if (in_name == "double_sided" || in_name == "show_double_sided") {
			effect.double_sided = read_flag();
		} else if (in_name == "unshaded") {
			effect.unshaded = read_flag();
		} else if (in_name == "bump") {
			read_bump();
		} else {
			parser.skip_section();
		}
	}

	void read_body() {
		const auto closes_body = [](const String &in_name) { return in_name == "effect" || is_effect_wrapper(in_name); };
		while (ColladaXml::next_element_until(parser, closes_body)) {
			const String name = parser.get_node_name();
			if (is_effect_wrapper(name) && !parser.is_empty()) {
				read_body();
			} else if (name == "newparam") {
				const String sid = parser.get_named_attribute_value("sid");
				effect.params[sid] = read_param(parser);
			} else if (is_shade_model(name)) {
				read_shade_model();
			} else {
				read_property(name);
			}
		}
	}
};

// The number an element of a camera sets, if it sets one.
float *camera_setting(Collada::CameraData &in_camera, const String &in_name) {
	if (in_name == "xfov") {
		return &in_camera.perspective.x_fov;
	}
	if (in_name == "yfov") {
		return &in_camera.perspective.y_fov;
	}
	if (in_name == "xmag") {
		return &in_camera.orthogonal.x_mag;
	}
	if (in_name == "ymag") {
		return &in_camera.orthogonal.y_mag;
	}
	if (in_name == "aspect_ratio") {
		return &in_camera.aspect;
	}
	if (in_name == "znear") {
		return &in_camera.z_near;
	}
	return in_name == "zfar" ? &in_camera.z_far : nullptr;
}

float *light_setting(Collada::LightData &in_light, const String &in_name) {
	if (in_name == "constant_attenuation") {
		return &in_light.constant_att;
	}
	if (in_name == "linear_attenuation") {
		return &in_light.linear_att;
	}
	if (in_name == "quadratic_attenuation") {
		return &in_light.quad_att;
	}
	if (in_name == "falloff_angle") {
		return &in_light.spot_angle;
	}
	return in_name == "falloff_exponent" ? &in_light.spot_exp : nullptr;
}

float read_number(XMLParser &in_parser) {
	in_parser.read();
	return static_cast<float>(in_parser.get_node_data().to_float());
}

void set_light_mode(Collada::LightData &r_light, const String &in_name) {
	static const char *const KINDS[] = { "ambient", "directional", "point", "spot" };
	for (int i = 0; i < 4; i++) {
		if (in_name == KINDS[i]) {
			r_light.mode = static_cast<Collada::LightData::Mode>(i);
		}
	}
}

void read_light_color(XMLParser &in_parser, Collada::LightData &r_light) {
	// This first step lands on the text, so the array reader starts past it and
	// standard files keep the default color. Kept, because changing it changes
	// how existing scenes import.
	in_parser.read();
	const Vector<float> numbers = ColladaXml::read_float_array(in_parser);
	if (numbers.size() >= 4) {
		r_light.color = Color(numbers[0], numbers[1], numbers[2], 1.0);
	}
}

} // namespace

void read_image(XMLParser &in_parser, Collada &in_collada) {
	Collada::State &state = in_collada.state;
	// Asked for even when skipping, so a missing id is always reported.
	const String id = in_parser.get_named_attribute_value("id");
	if (!(state.import_flags & Collada::IMPORT_FLAG_SCENE)) {
		in_parser.skip_section();
		return;
	}
	Collada::Image image;
	const bool legacy = state.version < Collada::State::Version(1, 4, 0);
	image.path = legacy ? read_legacy_image_path(in_parser, state) : read_image_path(in_parser, state);
	state.image_map[id] = image;
}

void read_material(XMLParser &in_parser, Collada &in_collada) {
	Collada::State &state = in_collada.state;
	Collada::Material material;
	const String id = in_parser.get_named_attribute_value("id");
	if (in_parser.has_attribute("name")) {
		material.name = in_parser.get_named_attribute_value("name");
	}
	if (state.version < Collada::State::Version(1, 4, 0)) {
		PRINT_ERROR("Collada Materials < 1.4 are not supported (yet)");
	} else {
		while (ColladaXml::next_element(in_parser, "material")) {
			if (in_parser.get_node_name() == "instance_effect") {
				material.instance_effect = ColladaXml::uri_to_id(in_parser.get_named_attribute_value("url"));
			}
		}
	}
	state.material_map[id] = material;
}

void read_effect(XMLParser &in_parser, Collada &in_collada) {
	const String id = in_parser.get_named_attribute_value("id");
	Collada::Effect effect;
	if (in_parser.has_attribute("name")) {
		effect.name = in_parser.get_named_attribute_value("name");
	}
	ColladaEffectReader{ in_parser, effect, id }.read_body();
	in_collada.state.effect_map[id] = effect;
}

void read_camera(XMLParser &in_parser, Collada &in_collada) {
	const String id = in_parser.get_named_attribute_value("id");
	Collada::CameraData &camera = in_collada.state.camera_data_map[id];
	camera = Collada::CameraData();
	while (ColladaXml::next_element(in_parser, "camera")) {
		const String name = in_parser.get_node_name();
		if (name == "perspective") {
			camera.mode = Collada::CameraData::MODE_PERSPECTIVE;
		} else if (name == "orthographic") {
			camera.mode = Collada::CameraData::MODE_ORTHOGONAL;
		} else if (float *setting = camera_setting(camera, name)) {
			*setting = read_number(in_parser);
		}
	}
}

void read_light(XMLParser &in_parser, Collada &in_collada) {
	const String id = in_parser.get_named_attribute_value("id");
	Collada::LightData &light = in_collada.state.light_data_map[id];
	light = Collada::LightData();
	while (ColladaXml::next_element(in_parser, "light")) {
		const String name = in_parser.get_node_name();
		if (name == "color") {
			read_light_color(in_parser, light);
		} else if (float *setting = light_setting(light, name)) {
			*setting = read_number(in_parser);
		} else {
			set_light_mode(light, name);
		}
	}
}

} // namespace ColladaParse
