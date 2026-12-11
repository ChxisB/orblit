/**************************************************************************/
/*  visual_shader_particle_nodes.cpp                                      */

#include "visual_shader_particle_nodes.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/mesh.h"

// An unconnected port has no variable, so the node writes its default into the
// shader. A prefix such as "vec3" makes a constructor of a vector's text.
static String value_or_default(const VisualShaderNode *in_node, const String *in_input_vars, int in_port, const char *in_prefix = "") {
	if (!in_input_vars[in_port].is_empty()) {
		return in_input_vars[in_port];
	}
	return in_prefix + (String)in_node->get_input_port_default_value(in_port);
}

// VisualShaderNodeParticleEmitter

int VisualShaderNodeParticleEmitter::get_output_port_count() const {
	return 1;
}

VisualShaderNodeParticleEmitter::PortType VisualShaderNodeParticleEmitter::get_output_port_type(int in_port_arg) const {
	if (mode_2d) {
		return in_port_arg == 0 ? PORT_TYPE_VECTOR_2D : PORT_TYPE_SCALAR;
	}
	return in_port_arg == 0 ? PORT_TYPE_VECTOR_3D : PORT_TYPE_SCALAR;
}

String VisualShaderNodeParticleEmitter::get_output_port_name(int in_port_arg) const {
	if (in_port_arg == 0) {
		return "position";
	}
	return String();
}

bool VisualShaderNodeParticleEmitter::has_output_port_preview(int in_port_arg) const {
	return false;
}

void VisualShaderNodeParticleEmitter::set_mode_2d(bool in_enabled) {
	if (mode_2d == in_enabled) {
		return;
	}
	mode_2d = in_enabled;
	emit_changed();
}

bool VisualShaderNodeParticleEmitter::is_mode_2d() const {
	return mode_2d;
}

Vector<StringName> VisualShaderNodeParticleEmitter::get_editable_properties() const {
	return { "mode_2d" };
}

HashMap<StringName, String> VisualShaderNodeParticleEmitter::get_editable_properties_names() const {
	HashMap<StringName, String> names;
	names.insert("mode_2d", RTR("2D Mode"));
	return names;
}

bool VisualShaderNodeParticleEmitter::is_show_prop_names() const {
	return true;
}

void VisualShaderNodeParticleEmitter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mode_2d", "enabled"), &VisualShaderNodeParticleEmitter::set_mode_2d);
	ClassRegistry::bind_method(D_METHOD("is_mode_2d"), &VisualShaderNodeParticleEmitter::is_mode_2d);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "mode_2d"), "set_mode_2d", "is_mode_2d");
}

// VisualShaderNodeParticleSphereEmitter

VisualShaderNode::Shape VisualShaderNodeParticleSphereEmitter::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "radius" }, { PORT_TYPE_SCALAR, "inner_radius" } };
	return { "SphereEmitter", INPUTS, {} };
}

String VisualShaderNodeParticleSphereEmitter::generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const {
	String code;

	code += "vec2 __get_random_point_in_circle(inout uint seed, float radius, float inner_radius) {\n";
	code += "	return __get_random_unit_vec2(seed) * __randf_range(seed, inner_radius, radius);\n";
	code += "}\n\n";

	code += "vec3 __get_random_point_in_sphere(inout uint seed, float radius, float inner_radius) {\n";
	code += "	return __get_random_unit_vec3(seed) * __randf_range(seed, inner_radius, radius);\n";
	code += "}\n\n";

	return code;
}

String VisualShaderNodeParticleSphereEmitter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const char *function = mode_2d ? "__get_random_point_in_circle" : "__get_random_point_in_sphere";
	const String radius = value_or_default(this, in_input_vars, 0);
	const String inner_radius = value_or_default(this, in_input_vars, 1);
	return "	" + in_output_vars[0] + " = " + function + "(__seed, " + radius + ", " + inner_radius + ");\n";
}

VisualShaderNodeParticleSphereEmitter::VisualShaderNodeParticleSphereEmitter() {
	set_input_port_default_value(0, 10.0);
	set_input_port_default_value(1, 0.0);
}

// VisualShaderNodeParticleBoxEmitter

VisualShaderNode::Shape VisualShaderNodeParticleBoxEmitter::get_shape() const {
	static constexpr FixedPort INPUTS_2D[] = { { PORT_TYPE_VECTOR_2D, "extents" } };
	static constexpr FixedPort INPUTS_3D[] = { { PORT_TYPE_VECTOR_3D, "extents" } };
	return { "BoxEmitter", mode_2d ? Span<FixedPort>(INPUTS_2D) : Span<FixedPort>(INPUTS_3D), {} };
}

void VisualShaderNodeParticleBoxEmitter::set_mode_2d(bool in_enabled) {
	if (mode_2d == in_enabled) {
		return;
	}
	if (in_enabled) {
		set_input_port_default_value(0, Vector2(), get_input_port_default_value(0));
	} else {
		set_input_port_default_value(0, Vector3(), get_input_port_default_value(0));
	}
	mode_2d = in_enabled;
	emit_changed();
}

String VisualShaderNodeParticleBoxEmitter::generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const {
	String code;

	code += "vec2 __get_random_point_in_box2d(inout uint seed, vec2 extents) {\n";
	code += "	vec2 half_extents = extents / 2.0;\n";
	code += "	return vec2(__randf_range(seed, -half_extents.x, half_extents.x), __randf_range(seed, -half_extents.y, half_extents.y));\n";
	code += "}\n\n";

	code += "vec3 __get_random_point_in_box3d(inout uint seed, vec3 extents) {\n";
	code += "	vec3 half_extents = extents / 2.0;\n";
	code += "	return vec3(__randf_range(seed, -half_extents.x, half_extents.x), __randf_range(seed, -half_extents.y, half_extents.y), __randf_range(seed, -half_extents.z, half_extents.z));\n";
	code += "}\n\n";

	return code;
}

String VisualShaderNodeParticleBoxEmitter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const char *function = mode_2d ? "__get_random_point_in_box2d" : "__get_random_point_in_box3d";
	return "	" + in_output_vars[0] + " = " + function + "(__seed, " + value_or_default(this, in_input_vars, 0) + ");\n";
}

VisualShaderNodeParticleBoxEmitter::VisualShaderNodeParticleBoxEmitter() {
	set_input_port_default_value(0, Vector3(1.0, 1.0, 1.0));
}

// VisualShaderNodeParticleRingEmitter

VisualShaderNode::Shape VisualShaderNodeParticleRingEmitter::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "radius" }, { PORT_TYPE_SCALAR, "inner_radius" }, { PORT_TYPE_SCALAR, "height" } };
	return { "RingEmitter", INPUTS, {} };
}

String VisualShaderNodeParticleRingEmitter::generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const {
	String code;

	code += "vec2 __get_random_point_on_ring2d(inout uint seed, float radius, float inner_radius) {\n";
	code += "	float angle = __rand_from_seed(seed) * TAU;\n";
	code += "	vec2 ring = vec2(sin(angle), cos(angle)) * __randf_range(seed, inner_radius, radius);\n";
	code += "	return vec2(ring.x, ring.y);\n";
	code += "}\n\n";

	code += "vec3 __get_random_point_on_ring3d(inout uint seed, float radius, float inner_radius, float height) {\n";
	code += "	float angle = __rand_from_seed(seed) * TAU;\n";
	code += "	vec2 ring = vec2(sin(angle), cos(angle)) * __randf_range(seed, inner_radius, radius);\n";
	code += "	return vec3(ring.x, __randf_range(seed, min(0.0, height), max(0.0, height)), ring.y);\n";
	code += "}\n\n";

	return code;
}

String VisualShaderNodeParticleRingEmitter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const char *function = mode_2d ? "__get_random_point_on_ring2d" : "__get_random_point_on_ring3d";
	String args = value_or_default(this, in_input_vars, 0) + ", " + value_or_default(this, in_input_vars, 1);
	if (!mode_2d) {
		args += ", " + value_or_default(this, in_input_vars, 2);
	}
	return "	" + in_output_vars[0] + " = " + function + "(__seed, " + args + ");\n";
}

VisualShaderNodeParticleRingEmitter::VisualShaderNodeParticleRingEmitter() {
	set_input_port_default_value(0, 10.0);
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, 0.0);
}

// VisualShaderNodeParticleMeshEmitter

VisualShaderNode::Shape VisualShaderNodeParticleMeshEmitter::get_shape() const {
	return { "MeshEmitter", {}, {} };
}

int VisualShaderNodeParticleMeshEmitter::get_output_port_count() const {
	return 6;
}

VisualShaderNodeParticleMeshEmitter::PortType VisualShaderNodeParticleMeshEmitter::get_output_port_type(int in_port_arg) const {
	switch (in_port_arg) {
		case 0: // position
		case 1: // normal
			return mode_2d ? PORT_TYPE_VECTOR_2D : PORT_TYPE_VECTOR_3D;
		case 2: // color
			return PORT_TYPE_VECTOR_3D;
		case 4: // uv
		case 5: // uv2
			return PORT_TYPE_VECTOR_2D;
		default: // alpha
			return PORT_TYPE_SCALAR;
	}
}

String VisualShaderNodeParticleMeshEmitter::get_output_port_name(int in_port_arg) const {
	static constexpr const char *NAMES[] = { "position", "normal", "color", "alpha", "uv", "uv2" };
	if (in_port_arg < 0 || in_port_arg >= get_output_port_count()) {
		return String();
	}
	return NAMES[in_port_arg];
}

Vector<VisualShaderNodeParticleMeshEmitter::Buffer> VisualShaderNodeParticleMeshEmitter::_get_read_buffers() const {
	const struct {
		bool is_read;
		Buffer buffer;
	} candidates[] = {
		{ is_output_port_connected(0), { "mesh_vx", position_texture } },
		{ is_output_port_connected(1), { "mesh_nm", normal_texture } },
		{ is_output_port_connected(2) || is_output_port_connected(3), { "mesh_col", color_texture } },
		{ is_output_port_connected(4), { "mesh_uv", uv_texture } },
		{ is_output_port_connected(5), { "mesh_uv2", uv2_texture } },
	};

	Vector<Buffer> buffers;
	for (const auto &candidate : candidates) {
		if (candidate.is_read) {
			buffers.push_back(candidate.buffer);
		}
	}
	return buffers;
}

String VisualShaderNodeParticleMeshEmitter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String code;
	for (const Buffer &buffer : _get_read_buffers()) {
		code += "uniform sampler2D " + make_unique_id(in_type_arg, in_id_arg, buffer.uniform) + ";\n";
	}
	return code;
}

String VisualShaderNodeParticleMeshEmitter::_fetch_code(int in_port, const String &in_uniform, const String &in_output_var) const {
	if (!is_output_port_connected(in_port)) {
		return String();
	}
	const char *components = get_output_port_type(in_port) == PORT_TYPE_VECTOR_3D ? "xyz" : "xy";
	return vformat("		%s = texelFetch(%s, ivec2(__scalar_ibuff, 0), 0).%s;\n", in_output_var, in_uniform, components);
}

String VisualShaderNodeParticleMeshEmitter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	{\n";
	code += "		int __scalar_ibuff = int(__rand_from_seed(__seed) * 65535.0) % " + itos(position_texture->get_width()) + ";\n";

	code += _fetch_code(0, make_unique_id(in_type_arg, in_id_arg, "mesh_vx"), in_output_vars[0]);
	code += _fetch_code(1, make_unique_id(in_type_arg, in_id_arg, "mesh_nm"), in_output_vars[1]);

	if (is_output_port_connected(2) || is_output_port_connected(3)) {
		code += vformat("		vec4 __vec4_buff = texelFetch(%s, ivec2(__scalar_ibuff, 0), 0);\n", make_unique_id(in_type_arg, in_id_arg, "mesh_col"));

		if (is_output_port_connected(2)) {
			code += "		" + in_output_vars[2] + " = __vec4_buff.rgb;\n";
		}
		if (is_output_port_connected(3)) {
			code += "		" + in_output_vars[3] + " = __vec4_buff.a;\n";
		}
	}

	code += _fetch_code(4, make_unique_id(in_type_arg, in_id_arg, "mesh_uv"), in_output_vars[4]);
	code += _fetch_code(5, make_unique_id(in_type_arg, in_id_arg, "mesh_uv2"), in_output_vars[5]);

	code += "	}\n";
	return code;
}

Vector<ShaderGraph::DefaultTextureParam> VisualShaderNodeParticleMeshEmitter::get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const {
	Vector<ShaderGraph::DefaultTextureParam> ret;
	for (const Buffer &buffer : _get_read_buffers()) {
		ShaderGraph::DefaultTextureParam dtp;
		dtp.name = make_unique_id(in_type_arg, in_id_arg, buffer.uniform);
		dtp.params.push_back(buffer.texture);
		ret.push_back(dtp);
	}
	return ret;
}

static Color to_pixel(const Vector2 &in_value) {
	return Color(in_value.x, in_value.y, 0);
}

static Color to_pixel(const Vector3 &in_value) {
	return Color(in_value.x, in_value.y, in_value.z);
}

static Color to_pixel(const Color &in_value) {
	return in_value;
}

// The texture is one row with a pixel per value. An empty list still gets a
// pixel, because the shader samples the texture whatever the mesh holds.
template <typename T>
static void fill_texture(const Vector<T> &in_values, Image::Format in_format, const Ref<ImageTexture> &out_texture) {
	Ref<Image> image;
	image.instantiate();
	image->initialize_data(MAX(in_values.size(), 1), 1, false, in_format);
	for (int i = 0; i < in_values.size(); i++) {
		image->set_pixel(i, 0, to_pixel(in_values[i]));
	}
	// An update keeps the texture's size, so a new size needs a new image.
	if (out_texture->get_width() != in_values.size() || in_values.is_empty()) {
		out_texture->set_image(image);
	} else {
		out_texture->update(image);
	}
}

// A surface may lack any of its arrays.
template <typename T>
static void append_elements(const Array &in_surface, Mesh::ArrayType in_type, Vector<T> &io_values) {
	if (in_surface.size() <= in_type) {
		return;
	}
	const Array values = in_surface[in_type];
	for (int i = 0; i < values.size(); i++) {
		io_values.push_back(values[i]);
	}
}

void VisualShaderNodeParticleMeshEmitter::_update_textures() {
	if (mesh.is_null()) {
		return;
	}

	Vector<Vector3> vertices;
	Vector<Vector3> normals;
	Vector<Color> colors;
	Vector<Vector2> uvs;
	Vector<Vector2> uvs2;

	for (int i = 0; i < mesh->get_surface_count(); i++) {
		if (!use_all_surfaces && i != surface_index) {
			continue;
		}
		const Array surface = mesh->surface_get_arrays(i);
		append_elements(surface, Mesh::ARRAY_VERTEX, vertices);
		append_elements(surface, Mesh::ARRAY_NORMAL, normals);
		append_elements(surface, Mesh::ARRAY_COLOR, colors);
		append_elements(surface, Mesh::ARRAY_TEX_UV, uvs);
		append_elements(surface, Mesh::ARRAY_TEX_UV2, uvs2);
	}

	fill_texture(vertices, Image::FORMAT_RGBF, position_texture);
	fill_texture(normals, Image::FORMAT_RGBF, normal_texture);
	fill_texture(colors, Image::FORMAT_RGBA8, color_texture);
	fill_texture(uvs, Image::FORMAT_RGBF, uv_texture);
	fill_texture(uvs2, Image::FORMAT_RGBF, uv2_texture);
}

void VisualShaderNodeParticleMeshEmitter::set_mesh(Ref<Mesh> in_mesh) {
	if (mesh == in_mesh) {
		return;
	}

	if (mesh.is_valid()) {
		mesh->disconnect_changed(member_callable(this, &VisualShaderNodeParticleMeshEmitter::_update_textures));
	}

	mesh = in_mesh;

	if (mesh.is_valid()) {
		mesh->connect_changed(member_callable(this, &VisualShaderNodeParticleMeshEmitter::_update_textures));
	}

	emit_changed();
}

Ref<Mesh> VisualShaderNodeParticleMeshEmitter::get_mesh() const {
	return mesh;
}

void VisualShaderNodeParticleMeshEmitter::set_use_all_surfaces(bool in_enabled) {
	if (use_all_surfaces == in_enabled) {
		return;
	}
	use_all_surfaces = in_enabled;
	emit_changed();
}

bool VisualShaderNodeParticleMeshEmitter::is_use_all_surfaces() const {
	return use_all_surfaces;
}

void VisualShaderNodeParticleMeshEmitter::set_surface_index(int in_surface_index) {
	if (mesh.is_valid()) {
		if (mesh->get_surface_count() > 0) {
			in_surface_index = CLAMP(in_surface_index, 0, mesh->get_surface_count() - 1);
		} else {
			in_surface_index = 0;
		}
	} else if (in_surface_index < 0) {
		in_surface_index = 0;
	}
	if (surface_index == in_surface_index) {
		return;
	}
	surface_index = in_surface_index;
	emit_changed();
}

int VisualShaderNodeParticleMeshEmitter::get_surface_index() const {
	return surface_index;
}

Vector<StringName> VisualShaderNodeParticleMeshEmitter::get_editable_properties() const {
	Vector<StringName> props = VisualShaderNodeParticleEmitter::get_editable_properties();

	props.push_back("mesh");
	props.push_back("use_all_surfaces");
	if (!use_all_surfaces) {
		props.push_back("surface_index");
	}

	return props;
}

HashMap<StringName, String> VisualShaderNodeParticleMeshEmitter::get_editable_properties_names() const {
	HashMap<StringName, String> names = VisualShaderNodeParticleEmitter::get_editable_properties_names();

	names.insert("mesh", RTR("Mesh"));
	names.insert("use_all_surfaces", RTR("Use All Surfaces"));
	if (!use_all_surfaces) {
		names.insert("surface_index", RTR("Surface Index"));
	}

	return names;
}

void VisualShaderNodeParticleMeshEmitter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &VisualShaderNodeParticleMeshEmitter::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &VisualShaderNodeParticleMeshEmitter::get_mesh);
	ClassRegistry::bind_method(D_METHOD("set_use_all_surfaces", "enabled"), &VisualShaderNodeParticleMeshEmitter::set_use_all_surfaces);
	ClassRegistry::bind_method(D_METHOD("is_use_all_surfaces"), &VisualShaderNodeParticleMeshEmitter::is_use_all_surfaces);
	ClassRegistry::bind_method(D_METHOD("set_surface_index", "surface_index"), &VisualShaderNodeParticleMeshEmitter::set_surface_index);
	ClassRegistry::bind_method(D_METHOD("get_surface_index"), &VisualShaderNodeParticleMeshEmitter::get_surface_index);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, Mesh::get_static_class_name()), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_all_surfaces"), "set_use_all_surfaces", "is_use_all_surfaces");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "surface_index"), "set_surface_index", "get_surface_index");
}

VisualShaderNodeParticleMeshEmitter::VisualShaderNodeParticleMeshEmitter() {
	connect_changed(member_callable(this, &VisualShaderNodeParticleMeshEmitter::_update_textures));

	position_texture.instantiate();
	normal_texture.instantiate();
	color_texture.instantiate();
	uv_texture.instantiate();
	uv2_texture.instantiate();

	simple_decl = false;
}

// VisualShaderNodeParticleMultiplyByAxisAngle

void VisualShaderNodeParticleMultiplyByAxisAngle::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_degrees_mode", "enabled"), &VisualShaderNodeParticleMultiplyByAxisAngle::set_degrees_mode);
	ClassRegistry::bind_method(D_METHOD("is_degrees_mode"), &VisualShaderNodeParticleMultiplyByAxisAngle::is_degrees_mode);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "degrees_mode"), "set_degrees_mode", "is_degrees_mode");
}

VisualShaderNode::Shape VisualShaderNodeParticleMultiplyByAxisAngle::get_shape() const {
	static constexpr FixedPort DEGREES[] = { { PORT_TYPE_VECTOR_3D, "position" }, { PORT_TYPE_VECTOR_3D, "axis" }, { PORT_TYPE_SCALAR, "angle (degrees)" } };
	static constexpr FixedPort RADIANS[] = { { PORT_TYPE_VECTOR_3D, "position" }, { PORT_TYPE_VECTOR_3D, "axis" }, { PORT_TYPE_SCALAR, "angle (radians)" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "position" } };
	return { "MultiplyByAxisAngle", degrees_mode ? Span<FixedPort>(DEGREES) : Span<FixedPort>(RADIANS), OUTPUTS };
}

bool VisualShaderNodeParticleMultiplyByAxisAngle::is_show_prop_names() const {
	return true;
}

String VisualShaderNodeParticleMultiplyByAxisAngle::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const String position = in_input_vars[0].is_empty() ? "vec3(0.0)" : in_input_vars[0];
	const String axis = value_or_default(this, in_input_vars, 1, "vec3");
	String angle = value_or_default(this, in_input_vars, 2);
	if (degrees_mode) {
		angle = "radians(" + angle + ")";
	}
	return "	" + in_output_vars[0] + " = __build_rotation_mat3(" + axis + ", " + angle + ") * " + position + ";\n";
}

void VisualShaderNodeParticleMultiplyByAxisAngle::set_degrees_mode(bool in_enabled) {
	degrees_mode = in_enabled;
	emit_changed();
}

bool VisualShaderNodeParticleMultiplyByAxisAngle::is_degrees_mode() const {
	return degrees_mode;
}

Vector<StringName> VisualShaderNodeParticleMultiplyByAxisAngle::get_editable_properties() const {
	return { "degrees_mode" };
}

bool VisualShaderNodeParticleMultiplyByAxisAngle::has_output_port_preview(int in_port_arg) const {
	return false;
}

VisualShaderNodeParticleMultiplyByAxisAngle::VisualShaderNodeParticleMultiplyByAxisAngle() {
	set_input_port_default_value(1, Vector3(1, 0, 0));
	set_input_port_default_value(2, 0.0);
}

// VisualShaderNodeParticleConeVelocity

VisualShaderNode::Shape VisualShaderNodeParticleConeVelocity::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "direction" }, { PORT_TYPE_SCALAR, "spread(degrees)" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "velocity" } };
	return { "ConeVelocity", INPUTS, OUTPUTS };
}

bool VisualShaderNodeParticleConeVelocity::has_output_port_preview(int in_port_arg) const {
	return false;
}

String VisualShaderNodeParticleConeVelocity::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	{\n";
	code += "		float __radians = radians(" + value_or_default(this, in_input_vars, 1) + ");\n";
	code += "		float __scalar_buff1 = __rand_from_seed_m1_p1(__seed) * __radians;\n";
	code += "		float __scalar_buff2 = __rand_from_seed_m1_p1(__seed) * __radians;\n";
	code += "		vec3 __vec3_buff1 = " + value_or_default(this, in_input_vars, 0, "vec3") + ";\n";
	code += "		__scalar_buff1 += __vec3_buff1.z != 0.0 ? atan(__vec3_buff1.x, __vec3_buff1.z) : sign(__vec3_buff1.x) * (PI / 2.0);\n";
	code += "		__scalar_buff2 += __vec3_buff1.z != 0.0 ? atan(__vec3_buff1.y, abs(__vec3_buff1.z)) : (__vec3_buff1.x != 0.0 ? atan(__vec3_buff1.y, abs(__vec3_buff1.x)) : sign(__vec3_buff1.y) * (PI / 2.0));\n";
	code += "		__vec3_buff1 = vec3(sin(__scalar_buff1), 0.0, cos(__scalar_buff1));\n";
	code += "		vec3 __vec3_buff2 = vec3(0.0, sin(__scalar_buff2), cos(__scalar_buff2));\n";
	code += "		__vec3_buff2.z = __vec3_buff2.z / max(0.0001, sqrt(abs(__vec3_buff2.z)));\n";
	code += "		" + in_output_vars[0] + " = normalize(vec3(__vec3_buff1.x * __vec3_buff2.z, __vec3_buff2.y, __vec3_buff1.z * __vec3_buff2.z));\n";
	code += "	}\n";
	return code;
}

VisualShaderNodeParticleConeVelocity::VisualShaderNodeParticleConeVelocity() {
	set_input_port_default_value(0, Vector3(1, 0, 0));
	set_input_port_default_value(1, 45.0);

	simple_decl = false;
}

// VisualShaderNodeParticleRandomness

void VisualShaderNodeParticleRandomness::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "type"), &VisualShaderNodeParticleRandomness::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeParticleRandomness::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Scalar,Vector2,Vector3,Vector4"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

Vector<StringName> VisualShaderNodeParticleRandomness::get_editable_properties() const {
	return { "op_type" };
}

String VisualShaderNodeParticleRandomness::get_caption() const {
	return "ParticleRandomness";
}

int VisualShaderNodeParticleRandomness::get_output_port_count() const {
	return 1;
}

VisualShaderNodeParticleRandomness::PortType VisualShaderNodeParticleRandomness::_get_value_type() const {
	switch (op_type) {
		case OP_TYPE_VECTOR_2D:
			return PORT_TYPE_VECTOR_2D;
		case OP_TYPE_VECTOR_3D:
			return PORT_TYPE_VECTOR_3D;
		case OP_TYPE_VECTOR_4D:
			return PORT_TYPE_VECTOR_4D;
		default:
			return PORT_TYPE_SCALAR;
	}
}

VisualShaderNodeParticleRandomness::PortType VisualShaderNodeParticleRandomness::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? _get_value_type() : PORT_TYPE_SCALAR;
}

String VisualShaderNodeParticleRandomness::get_output_port_name(int in_port_arg) const {
	return "random";
}

int VisualShaderNodeParticleRandomness::get_input_port_count() const {
	return 3;
}

VisualShaderNodeParticleRandomness::PortType VisualShaderNodeParticleRandomness::get_input_port_type(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return PORT_TYPE_SCALAR_UINT;
		case 1: // min
		case 2: // max
			return _get_value_type();
		default:
			return PORT_TYPE_SCALAR;
	}
}

String VisualShaderNodeParticleRandomness::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "seed";
		case 1:
			return "min";
		case 2:
			return "max";
	}
	return String();
}

bool VisualShaderNodeParticleRandomness::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	return in_port_arg == 0; // seed
}

String VisualShaderNodeParticleRandomness::generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const {
	String code;

	code += "vec2 __randv2_range(inout uint seed, vec2 from, vec2 to) {\n";
	code += "	return vec2(__randf_range(seed, from.x, to.x), __randf_range(seed, from.y, to.y));\n";
	code += "}\n\n";

	code += "vec3 __randv3_range(inout uint seed, vec3 from, vec3 to) {\n";
	code += "	return vec3(__randf_range(seed, from.x, to.x), __randf_range(seed, from.y, to.y), __randf_range(seed, from.z, to.z));\n";
	code += "}\n\n";

	code += "vec4 __randv4_range(inout uint seed, vec4 from, vec4 to) {\n";
	code += "	return vec4(__randf_range(seed, from.x, to.x), __randf_range(seed, from.y, to.y), __randf_range(seed, from.z, to.z), __randf_range(seed, from.w, to.w));\n";
	code += "}\n\n";

	return code;
}

String VisualShaderNodeParticleRandomness::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *func[(int)OP_TYPE_MAX] = { "__randf_range", "__randv2_range", "__randv3_range", "__randv4_range" };
	const String seed = in_input_vars[0].is_empty() ? "__seed" : in_input_vars[0];
	return vformat("	%s = %s(%s, %s, %s);\n", in_output_vars[0], func[op_type], seed, value_or_default(this, in_input_vars, 1), value_or_default(this, in_input_vars, 2));
}

void VisualShaderNodeParticleRandomness::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	const Variant zeros[] = { 0.0, Vector2(), Vector3(), Quaternion() };
	for (int port = 1; port <= 2; port++) {
		set_input_port_default_value(port, zeros[in_op_type], get_input_port_default_value(port));
	}
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeParticleRandomness::OpType VisualShaderNodeParticleRandomness::get_op_type() const {
	return op_type;
}

bool VisualShaderNodeParticleRandomness::has_output_port_preview(int in_port_arg) const {
	return false;
}

VisualShaderNodeParticleRandomness::VisualShaderNodeParticleRandomness() {
	set_input_port_default_value(1, -1.0);
	set_input_port_default_value(2, 1.0);
}

// VisualShaderNodeParticleAccelerator

void VisualShaderNodeParticleAccelerator::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mode", "mode"), &VisualShaderNodeParticleAccelerator::set_mode);
	ClassRegistry::bind_method(D_METHOD("get_mode"), &VisualShaderNodeParticleAccelerator::get_mode);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_ENUM, "Linear,Radial,Tangential"), "set_mode", "get_mode");

	BIND_ENUM_VALUE(MODE_LINEAR);
	BIND_ENUM_VALUE(MODE_RADIAL)
	BIND_ENUM_VALUE(MODE_TANGENTIAL);
	BIND_ENUM_VALUE(MODE_MAX);
}

Vector<StringName> VisualShaderNodeParticleAccelerator::get_editable_properties() const {
	return { "mode" };
}

VisualShaderNode::Shape VisualShaderNodeParticleAccelerator::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "amount" }, { PORT_TYPE_SCALAR, "randomness" }, { PORT_TYPE_VECTOR_3D, "axis" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "" } };
	return { "ParticleAccelerator", INPUTS, OUTPUTS };
}

String VisualShaderNodeParticleAccelerator::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const String amount = value_or_default(this, in_input_vars, 0, "vec3");
	const String strength = " * mix(1.0, __rand_from_seed(__seed), " + value_or_default(this, in_input_vars, 1) + ")";
	const String outward = "		vec3 __diff = TRANSFORM[3].xyz - EMISSION_TRANSFORM[3].xyz;\n"
						   "		vec3 __ndiff = normalize(__diff);\n\n";
	const String assign = "		" + in_output_vars[0] + " = ";

	String code = "	{\n";
	switch (mode) {
		case MODE_LINEAR:
			code += assign + "length(VELOCITY) > 0.0 ? normalize(VELOCITY) * " + amount + strength + " : vec3(0.0);\n";
			break;
		case MODE_RADIAL:
			code += outward + assign + "length(__diff) > 0.0 ? __ndiff * " + amount + strength + " : vec3(0.0);\n";
			break;
		case MODE_TANGENTIAL:
			code += outward + "		vec3 __vec3_buff1 = cross(__ndiff, normalize(" + value_or_default(this, in_input_vars, 2, "vec3") + "));\n";
			code += assign + "length(__vec3_buff1) > 0.0 ? normalize(__vec3_buff1) * (" + amount + strength + ") : vec3(0.0);\n";
			break;
		default:
			break;
	}
	code += "	}\n";
	return code;
}

void VisualShaderNodeParticleAccelerator::set_mode(Mode in_mode) {
	RETURN_IF_BAD_INDEX(int(in_mode), int(MODE_MAX));
	if (mode == in_mode) {
		return;
	}
	mode = in_mode;
	emit_changed();
}

VisualShaderNodeParticleAccelerator::Mode VisualShaderNodeParticleAccelerator::get_mode() const {
	return mode;
}

bool VisualShaderNodeParticleAccelerator::has_output_port_preview(int in_port_arg) const {
	return false;
}

VisualShaderNodeParticleAccelerator::VisualShaderNodeParticleAccelerator() {
	set_input_port_default_value(0, Vector3(1, 1, 1));
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, Vector3(0, -9.8, 0));

	simple_decl = false;
}

// VisualShaderNodeParticleOutput

String VisualShaderNodeParticleOutput::get_caption() const {
	switch (shader_type) {
		case VisualShader::TYPE_START:
			return "StartOutput";
		case VisualShader::TYPE_PROCESS:
			return "ProcessOutput";
		case VisualShader::TYPE_COLLIDE:
			return "CollideOutput";
		case VisualShader::TYPE_START_CUSTOM:
			return "CustomStartOutput";
		case VisualShader::TYPE_PROCESS_CUSTOM:
			return "CustomProcessOutput";
		default:
			PRINT_ERROR(vformat("Unexpected shader_type %d for VisualShaderNodeParticleOutput.", shader_type));
			return "";
	}
}

// The ports of the stage this output ends, or none for any other stage.
Span<VisualShaderNode::FixedPort> VisualShaderNodeParticleOutput::_get_ports() const {
	static constexpr FixedPort START[] = { { PORT_TYPE_BOOLEAN, "Active" }, { PORT_TYPE_VECTOR_3D, "Velocity" }, { PORT_TYPE_VECTOR_3D, "Color" }, { PORT_TYPE_SCALAR, "Alpha" }, { PORT_TYPE_VECTOR_3D, "Position" }, { PORT_TYPE_SCALAR, "Scale" }, { PORT_TYPE_VECTOR_3D, "Rotation Axis" }, { PORT_TYPE_SCALAR, "Angle In Radians" } };
	static constexpr FixedPort PROCESS[] = { { PORT_TYPE_BOOLEAN, "Active" }, { PORT_TYPE_VECTOR_3D, "Velocity" }, { PORT_TYPE_VECTOR_3D, "Color" }, { PORT_TYPE_SCALAR, "Alpha" }, { PORT_TYPE_SCALAR, "Scale" }, { PORT_TYPE_VECTOR_3D, "Rotation Axis" }, { PORT_TYPE_SCALAR, "Angle In Radians" } };
	static constexpr FixedPort COLLIDE[] = { { PORT_TYPE_BOOLEAN, "Active" }, { PORT_TYPE_VECTOR_3D, "Velocity" }, { PORT_TYPE_VECTOR_3D, "Color" }, { PORT_TYPE_SCALAR, "Alpha" }, { PORT_TYPE_TRANSFORM, "Transform" } };
	static constexpr FixedPort CUSTOM[] = { { PORT_TYPE_VECTOR_3D, "Custom" }, { PORT_TYPE_SCALAR, "Custom Alpha" }, { PORT_TYPE_VECTOR_3D, "Velocity" }, { PORT_TYPE_VECTOR_3D, "Color" }, { PORT_TYPE_SCALAR, "Alpha" }, { PORT_TYPE_TRANSFORM, "Transform" } };

	switch (shader_type) {
		case VisualShader::TYPE_START:
			return START;
		case VisualShader::TYPE_PROCESS:
			return PROCESS;
		case VisualShader::TYPE_COLLIDE:
			return COLLIDE;
		case VisualShader::TYPE_START_CUSTOM:
		case VisualShader::TYPE_PROCESS_CUSTOM:
			return CUSTOM;
		default:
			return Span<FixedPort>();
	}
}

VisualShaderNode::FixedPort VisualShaderNodeParticleOutput::_get_port(int in_port) const {
	const Span<FixedPort> fixed_ports = _get_ports();
	if (in_port < 0 || uint64_t(in_port) >= fixed_ports.size()) {
		return { PORT_TYPE_SCALAR, "" };
	}
	return fixed_ports[in_port];
}

int VisualShaderNodeParticleOutput::get_input_port_count() const {
	const Span<FixedPort> fixed_ports = _get_ports();
	if (fixed_ports.is_empty()) {
		PRINT_ERROR(vformat("Unexpected shader_type %d for VisualShaderNodeParticleOutput.", shader_type));
	}
	return fixed_ports.size();
}

VisualShaderNodeParticleOutput::PortType VisualShaderNodeParticleOutput::get_input_port_type(int in_port_arg) const {
	return _get_port(in_port_arg).type;
}

String VisualShaderNodeParticleOutput::get_input_port_name(int in_port_arg) const {
	return _get_port(in_port_arg).name;
}

bool VisualShaderNodeParticleOutput::is_port_separator(int in_index) const {
	const bool is_custom = shader_type == VisualShader::TYPE_START_CUSTOM || shader_type == VisualShader::TYPE_PROCESS_CUSTOM;
	return get_input_port_name(in_index) == (is_custom ? "Velocity" : "Scale");
}

// Writes each connected input, in port order, to the built-in it drives.
static String assign_connected(const String &in_tab, const String *in_vars, Span<const char *> in_targets) {
	String code;
	for (uint64_t i = 0; i < in_targets.size(); i++) {
		if (!in_vars[i].is_empty()) {
			code += in_tab + in_targets[i] + " = " + in_vars[i] + ";\n";
		}
	}
	return code;
}

static String particle_restart_code(const String &in_tab, const String &in_position) {
	const String origin = in_position.is_empty() ? String("0.0, 0.0, 0.0") : in_position;
	String code;
	code += in_tab + "if (RESTART_POSITION) {\n";
	code += in_tab + "	TRANSFORM = mat4(vec4(1.0, 0.0, 0.0, 0.0), vec4(0.0, 1.0, 0.0, 0.0), vec4(0.0, 0.0, 1.0, 0.0), vec4(" + origin + ", 1.0));\n";
	code += in_tab + "	if (RESTART_VELOCITY) {\n";
	code += in_tab + "		VELOCITY = (EMISSION_TRANSFORM * vec4(VELOCITY, 0.0)).xyz;\n";
	code += in_tab + "	}\n";
	code += in_tab + "	TRANSFORM = EMISSION_TRANSFORM * TRANSFORM;\n";
	code += in_tab + "}\n";
	return code;
}

// in_vars starts at the scale port. The axis and angle ports follow it.
static String particle_turn_and_scale_code(const String &in_tab, const String *in_vars, const char *in_op) {
	const String &scale = in_vars[0];
	const String &axis = in_vars[1];
	const String &angle = in_vars[2];
	String code;
	if (!angle.is_empty()) {
		code += in_tab + "TRANSFORM " + in_op + " __build_rotation_mat4(" + (axis.is_empty() ? String("vec3(0, 1, 0)") : axis) + ", " + angle + ");\n";
	}
	if (!scale.is_empty()) {
		code += in_tab + "TRANSFORM " + in_op + " mat4(vec4(" + scale + ", 0, 0, 0), vec4(0, " + scale + ", 0, 0), vec4(0, 0, " + scale + ", 0), vec4(0, 0, 0, 1));\n";
	}
	return code;
}

// Port 4 is the first one after color and alpha. What it drives depends on the stage.
String VisualShaderNodeParticleOutput::_generate_transform_code(const String &in_tab, const String *in_input_vars) const {
	switch (shader_type) {
		case VisualShader::TYPE_START:
			return particle_restart_code(in_tab, in_input_vars[4]) + particle_turn_and_scale_code(in_tab, in_input_vars + 5, "*=");
		case VisualShader::TYPE_PROCESS:
			return particle_turn_and_scale_code(in_tab, in_input_vars + 4, "=");
		case VisualShader::TYPE_COLLIDE: {
			static constexpr const char *TARGETS[] = { "TRANSFORM" };
			return assign_connected(in_tab, in_input_vars + 4, TARGETS);
		}
		default:
			return String();
	}
}

String VisualShaderNodeParticleOutput::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	if (shader_type == VisualShader::TYPE_START_CUSTOM || shader_type == VisualShader::TYPE_PROCESS_CUSTOM) {
		static constexpr const char *TARGETS[] = { "CUSTOM.rgb", "CUSTOM.a", "VELOCITY", "COLOR.rgb", "COLOR.a", "TRANSFORM" };
		return assign_connected("	", in_input_vars, TARGETS);
	}

	// A connected "active" port skips the rest for a particle it turns off.
	const bool is_guarded = !in_input_vars[0].is_empty();
	String code;
	String tab = "	";
	if (is_guarded) {
		code += tab + "ACTIVE = " + in_input_vars[0] + ";\n";
		code += tab + "if(ACTIVE) {\n";
		tab += "	";
	}

	static constexpr const char *SHARED_TARGETS[] = { "VELOCITY", "COLOR.rgb", "COLOR.a" };
	code += assign_connected(tab, in_input_vars + 1, SHARED_TARGETS);
	code += _generate_transform_code(tab, in_input_vars);

	if (is_guarded) {
		code += "	}\n";
	}
	return code;
}

// EmitParticle

Vector<StringName> VisualShaderNodeParticleEmit::get_editable_properties() const {
	return { "flags" };
}

void VisualShaderNodeParticleEmit::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_flags", "flags"), &VisualShaderNodeParticleEmit::set_flags);
	ClassRegistry::bind_method(D_METHOD("get_flags"), &VisualShaderNodeParticleEmit::get_flags);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "flags", PROPERTY_HINT_FLAGS, "Position,RotScale,Velocity,Color,Custom"), "set_flags", "get_flags");

	BIND_ENUM_VALUE(EMIT_FLAG_POSITION);
	BIND_ENUM_VALUE(EMIT_FLAG_ROT_SCALE);
	BIND_ENUM_VALUE(EMIT_FLAG_VELOCITY);
	BIND_ENUM_VALUE(EMIT_FLAG_COLOR);
	BIND_ENUM_VALUE(EMIT_FLAG_CUSTOM);
}

VisualShaderNode::Shape VisualShaderNodeParticleEmit::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_BOOLEAN, "condition" }, { PORT_TYPE_TRANSFORM, "transform" }, { PORT_TYPE_VECTOR_3D, "velocity" }, { PORT_TYPE_VECTOR_3D, "color" }, { PORT_TYPE_SCALAR, "alpha" }, { PORT_TYPE_VECTOR_3D, "custom" }, { PORT_TYPE_SCALAR, "custom_alpha" } };
	return { "EmitParticle", INPUTS, {} };
}

void VisualShaderNodeParticleEmit::add_flag(EmitFlags p_flag) {
	flags |= p_flag;
	emit_changed();
}

bool VisualShaderNodeParticleEmit::has_flag(EmitFlags p_flag) const {
	return flags & p_flag;
}

void VisualShaderNodeParticleEmit::set_flags(EmitFlags in_flags_arg) {
	flags = (int)in_flags_arg;
	emit_changed();
}

VisualShaderNodeParticleEmit::EmitFlags VisualShaderNodeParticleEmit::get_flags() const {
	return EmitFlags(flags);
}

bool VisualShaderNodeParticleEmit::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeParticleEmit::is_generate_input_var(int in_port_arg) const {
	return in_port_arg != 0 || is_input_port_connected(0);
}

bool VisualShaderNodeParticleEmit::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	return in_port_arg >= 1 && in_port_arg <= 6;
}

String VisualShaderNodeParticleEmit::_get_flags_code() const {
	static constexpr struct {
		EmitFlags flag;
		const char *name;
	} FLAGS[] = {
		{ EMIT_FLAG_POSITION, "FLAG_EMIT_POSITION" },
		{ EMIT_FLAG_ROT_SCALE, "FLAG_EMIT_ROT_SCALE" },
		{ EMIT_FLAG_VELOCITY, "FLAG_EMIT_VELOCITY" },
		{ EMIT_FLAG_COLOR, "FLAG_EMIT_COLOR" },
		{ EMIT_FLAG_CUSTOM, "FLAG_EMIT_CUSTOM" },
	};

	Vector<String> names;
	for (const auto &entry : FLAGS) {
		if (has_flag(entry.flag)) {
			names.push_back(entry.name);
		}
	}
	return names.is_empty() ? String("uint(0)") : String("|").join(names);
}

String VisualShaderNodeParticleEmit::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const bool is_conditional = is_input_port_connected(0);
	if (!is_conditional && !get_input_port_default_value(0)) {
		return String();
	}

	// An unconnected port passes on the value of the emitting particle.
	static constexpr int VALUE_COUNT = 6;
	static constexpr const char *OWN_VALUES[VALUE_COUNT] = { "TRANSFORM", "VELOCITY", "COLOR.rgb", "COLOR.a", "CUSTOM.rgb", "CUSTOM.a" };
	String values[VALUE_COUNT];
	for (int i = 0; i < VALUE_COUNT; i++) {
		values[i] = in_input_vars[i + 1].is_empty() ? String(OWN_VALUES[i]) : in_input_vars[i + 1];
	}

	const String call = "emit_subparticle(" + values[0] + ", " + values[1] + ", vec4(" + values[2] + ", " + values[3] + "), vec4(" + values[4] + ", " + values[5] + "), " + _get_flags_code() + ");\n";
	if (!is_conditional) {
		return "	" + call;
	}
	return "	if (" + in_input_vars[0] + ") {\n		" + call + "	}\n";
}

VisualShaderNodeParticleEmit::VisualShaderNodeParticleEmit() {
	set_input_port_default_value(0, true);
}
