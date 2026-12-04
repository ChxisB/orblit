/**************************************************************************/
/*  visual_shader_nodes.cpp                                               */

#include "visual_shader_nodes.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "systems/rendering/rendering_system.h"

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. For texture_streaming.

// Where an input of this type starts when a node changes type. Four numbers are held in a
// quaternion, so a four component input starts at the identity.
static Variant zero_of(VisualShaderNode::PortType in_type) {
	switch (in_type) {
		case VisualShaderNode::PORT_TYPE_SCALAR_INT:
		case VisualShaderNode::PORT_TYPE_SCALAR_UINT:
			return 0;
		case VisualShaderNode::PORT_TYPE_VECTOR_2D:
			return Vector2();
		case VisualShaderNode::PORT_TYPE_VECTOR_3D:
			return Vector3();
		case VisualShaderNode::PORT_TYPE_VECTOR_4D:
			return Quaternion();
		case VisualShaderNode::PORT_TYPE_BOOLEAN:
			return false;
		case VisualShaderNode::PORT_TYPE_TRANSFORM:
			return Transform3D();
		default:
			return 0.0;
	}
}

// The same, for an input that starts at one.
static Variant one_of(VisualShaderNode::PortType in_type) {
	switch (in_type) {
		case VisualShaderNode::PORT_TYPE_SCALAR_INT:
		case VisualShaderNode::PORT_TYPE_SCALAR_UINT:
			return 1;
		case VisualShaderNode::PORT_TYPE_VECTOR_2D:
			return Vector2(1, 1);
		case VisualShaderNode::PORT_TYPE_VECTOR_3D:
			return Vector3(1, 1, 1);
		case VisualShaderNode::PORT_TYPE_VECTOR_4D:
			return Quaternion(1, 1, 1, 1);
		case VisualShaderNode::PORT_TYPE_BOOLEAN:
			return true;
		case VisualShaderNode::PORT_TYPE_TRANSFORM:
			return Transform3D();
		default:
			return 1.0;
	}
}

// The old value is offered along with the new one, so that its numbers carry over.
static void retype_input(VisualShaderNode &io_node, int in_port, const Variant &in_start) {
	io_node.set_input_port_default_value(in_port, in_start, io_node.get_input_port_default_value(in_port));
}

static VisualShaderNode::PortType vector_type(VisualShaderNodeVectorBase::OpType in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D };
	return TYPES[in_op_type];
}

// A parameter lists its default value only while one is switched on.
static Vector<StringName> with_default_value(Vector<StringName> in_props, bool in_enabled) {
	in_props.push_back("default_value_enabled");
	if (in_enabled) {
		in_props.push_back("default_value");
	}
	return in_props;
}

// A connected lod port picks the mip level by hand.
static String sample_call(const String &in_sampler, const String &in_uv, const String &in_lod) {
	if (in_lod.is_empty()) {
		return "texture(" + in_sampler + ", " + in_uv + ")";
	}
	return "textureLod(" + in_sampler + ", " + in_uv + ", " + in_lod + ")";
}

VisualShaderNodeVectorBase::PortType VisualShaderNodeVectorBase::get_input_port_type(int in_port_arg) const {
	return vector_type(op_type);
}

VisualShaderNodeVectorBase::PortType VisualShaderNodeVectorBase::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 || get_output_port_count() > 1 ? vector_type(op_type) : PORT_TYPE_SCALAR;
}

void VisualShaderNodeVectorBase::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeVectorBase::OpType VisualShaderNodeVectorBase::get_op_type() const {
	return op_type;
}

void VisualShaderNodeVectorBase::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "type"), &VisualShaderNodeVectorBase::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeVectorBase::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Vector2,Vector3,Vector4"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

Vector<StringName> VisualShaderNodeVectorBase::get_editable_properties() const {
	return { "op_type" };
}

VisualShaderNode::Shape VisualShaderNodeFloatConstant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	return { "FloatConstant", {}, OUTPUTS };
}

String VisualShaderNodeFloatConstant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + vformat("%.6f", constant) + ";\n";
}

void VisualShaderNodeFloatConstant::set_constant(float in_constant) {
	if (Math::is_equal_approx(constant, in_constant)) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

float VisualShaderNodeFloatConstant::get_constant() const {
	return constant;
}

Vector<StringName> VisualShaderNodeFloatConstant::get_editable_properties() const {
	return { "constant" };
}

void VisualShaderNodeFloatConstant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeFloatConstant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeFloatConstant::get_constant);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "constant"), "set_constant", "get_constant");
}

VisualShaderNode::Shape VisualShaderNodeIntConstant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR_INT, "" } };
	return { "IntConstant", {}, OUTPUTS };
}

String VisualShaderNodeIntConstant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + itos(constant) + ";\n";
}

void VisualShaderNodeIntConstant::set_constant(int in_constant) {
	if (constant == in_constant) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

int VisualShaderNodeIntConstant::get_constant() const {
	return constant;
}

Vector<StringName> VisualShaderNodeIntConstant::get_editable_properties() const {
	return { "constant" };
}

void VisualShaderNodeIntConstant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeIntConstant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeIntConstant::get_constant);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "constant"), "set_constant", "get_constant");
}

VisualShaderNode::Shape VisualShaderNodeUIntConstant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR_UINT, "" } };
	return { "UIntConstant", {}, OUTPUTS };
}

String VisualShaderNodeUIntConstant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + itos(constant) + "u;\n";
}

void VisualShaderNodeUIntConstant::set_constant(int in_constant) {
	if (constant == in_constant) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

int VisualShaderNodeUIntConstant::get_constant() const {
	return constant;
}

Vector<StringName> VisualShaderNodeUIntConstant::get_editable_properties() const {
	return { "constant" };
}

void VisualShaderNodeUIntConstant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeUIntConstant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeUIntConstant::get_constant);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "constant"), "set_constant", "get_constant");
}

VisualShaderNode::Shape VisualShaderNodeBooleanConstant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_BOOLEAN, "" } };
	return { "BooleanConstant", {}, OUTPUTS };
}

String VisualShaderNodeBooleanConstant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + (constant ? "true" : "false") + ";\n";
}

void VisualShaderNodeBooleanConstant::set_constant(bool in_constant) {
	if (constant == in_constant) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

bool VisualShaderNodeBooleanConstant::get_constant() const {
	return constant;
}

Vector<StringName> VisualShaderNodeBooleanConstant::get_editable_properties() const {
	return { "constant" };
}

void VisualShaderNodeBooleanConstant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeBooleanConstant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeBooleanConstant::get_constant);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "constant"), "set_constant", "get_constant");
}

VisualShaderNode::Shape VisualShaderNodeColorConstant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_4D, "" } };
	return { "ColorConstant", {}, OUTPUTS };
}

String VisualShaderNodeColorConstant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + vformat("vec4(%.6f, %.6f, %.6f, %.6f)", constant.r, constant.g, constant.b, constant.a) + ";\n";
}

void VisualShaderNodeColorConstant::set_constant(const Color &in_constant) {
	if (constant.is_equal_approx(in_constant)) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

Color VisualShaderNodeColorConstant::get_constant() const {
	return constant;
}

Vector<StringName> VisualShaderNodeColorConstant::get_editable_properties() const {
	return { "constant" };
}

void VisualShaderNodeColorConstant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeColorConstant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeColorConstant::get_constant);

	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "constant"), "set_constant", "get_constant");
}

VisualShaderNode::Shape VisualShaderNodeVec2Constant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_2D, "" } };
	return { "Vector2Constant", {}, OUTPUTS };
}

String VisualShaderNodeVec2Constant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + vformat("vec2(%.6f, %.6f)", constant.x, constant.y) + ";\n";
}

void VisualShaderNodeVec2Constant::set_constant(const Vector2 &in_constant) {
	if (constant.is_equal_approx(in_constant)) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

Vector2 VisualShaderNodeVec2Constant::get_constant() const {
	return constant;
}

Vector<StringName> VisualShaderNodeVec2Constant::get_editable_properties() const {
	return { "constant" };
}

void VisualShaderNodeVec2Constant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeVec2Constant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeVec2Constant::get_constant);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "constant"), "set_constant", "get_constant");
}

VisualShaderNode::Shape VisualShaderNodeVec3Constant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "" } };
	return { "Vector3Constant", {}, OUTPUTS };
}

String VisualShaderNodeVec3Constant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + vformat("vec3(%.6f, %.6f, %.6f)", constant.x, constant.y, constant.z) + ";\n";
}

void VisualShaderNodeVec3Constant::set_constant(const Vector3 &in_constant) {
	if (constant.is_equal_approx(in_constant)) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

Vector3 VisualShaderNodeVec3Constant::get_constant() const {
	return constant;
}

Vector<StringName> VisualShaderNodeVec3Constant::get_editable_properties() const {
	return { "constant" };
}

void VisualShaderNodeVec3Constant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeVec3Constant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeVec3Constant::get_constant);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "constant"), "set_constant", "get_constant");
}

VisualShaderNode::Shape VisualShaderNodeVec4Constant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_4D, "" } };
	return { "Vector4Constant", {}, OUTPUTS };
}

String VisualShaderNodeVec4Constant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + vformat("vec4(%.6f, %.6f, %.6f, %.6f)", constant.x, constant.y, constant.z, constant.w) + ";\n";
}

void VisualShaderNodeVec4Constant::set_constant(const Quaternion &in_constant) {
	if (constant.is_equal_approx(in_constant)) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

Quaternion VisualShaderNodeVec4Constant::get_constant() const {
	return constant;
}

void VisualShaderNodeVec4Constant::_set_constant_v4(const Vector4 &in_constant) {
	set_constant(Quaternion(in_constant.x, in_constant.y, in_constant.z, in_constant.w));
}

Vector4 VisualShaderNodeVec4Constant::_get_constant_v4() const {
	return Vector4(constant.x, constant.y, constant.z, constant.w);
}

Vector<StringName> VisualShaderNodeVec4Constant::get_editable_properties() const {
	return { "constant_v4" };
}

void VisualShaderNodeVec4Constant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeVec4Constant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeVec4Constant::get_constant);

	ClassRegistry::bind_method(D_METHOD("_set_constant_v4", "constant"), &VisualShaderNodeVec4Constant::_set_constant_v4);
	ClassRegistry::bind_method(D_METHOD("_get_constant_v4"), &VisualShaderNodeVec4Constant::_get_constant_v4);

	ADD_PROPERTY(PropertyInfo(Variant::QUATERNION, "constant"), "set_constant", "get_constant");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR4, "constant_v4", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_INTERNAL), "_set_constant_v4", "_get_constant_v4");
}

VisualShaderNode::Shape VisualShaderNodeTransformConstant::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_TRANSFORM, "" } };
	return { "TransformConstant", {}, OUTPUTS };
}

String VisualShaderNodeTransformConstant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	Transform3D t = constant;
	t.basis.transpose();

	String code = "	" + in_output_vars[0] + " = mat4(";
	code += vformat("vec4(%.6f, %.6f, %.6f, 0.0), ", t.basis[0].x, t.basis[0].y, t.basis[0].z);
	code += vformat("vec4(%.6f, %.6f, %.6f, 0.0), ", t.basis[1].x, t.basis[1].y, t.basis[1].z);
	code += vformat("vec4(%.6f, %.6f, %.6f, 0.0), ", t.basis[2].x, t.basis[2].y, t.basis[2].z);
	code += vformat("vec4(%.6f, %.6f, %.6f, 1.0));\n", t.origin.x, t.origin.y, t.origin.z);
	return code;
}

void VisualShaderNodeTransformConstant::set_constant(const Transform3D &in_constant) {
	if (constant.is_equal_approx(in_constant)) {
		return;
	}
	constant = in_constant;
	emit_changed();
}

Transform3D VisualShaderNodeTransformConstant::get_constant() const {
	return constant;
}

Vector<StringName> VisualShaderNodeTransformConstant::get_editable_properties() const {
	return { "constant" };
}

void VisualShaderNodeTransformConstant::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant", "constant"), &VisualShaderNodeTransformConstant::set_constant);
	ClassRegistry::bind_method(D_METHOD("get_constant"), &VisualShaderNodeTransformConstant::get_constant);

	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM3D, "constant"), "set_constant", "get_constant");
}

VisualShaderNode::Shape VisualShaderNodeTexture::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "uv" }, { PORT_TYPE_SCALAR, "lod" }, { PORT_TYPE_SAMPLER, "sampler2D" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_4D, "color" } };
	return { "Texture2D", INPUTS, OUTPUTS };
}

bool VisualShaderNodeTexture::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
		if (in_port_arg == 0) {
			return true;
		}
	}
	return false;
}

Vector<ShaderGraph::DefaultTextureParam> VisualShaderNodeTexture::get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const {
	ShaderGraph::DefaultTextureParam dtp;
	dtp.name = make_unique_id(in_type_arg, in_id_arg, "tex");
	dtp.params.push_back(texture);
	Vector<ShaderGraph::DefaultTextureParam> ret;
	ret.push_back(dtp);
	return ret;
}

// The name of the uniform a source declares, or null for a source that declares none.
static const char *texture_uniform_name(VisualShaderNodeTexture::Source in_source) {
	switch (in_source) {
		case VisualShaderNodeTexture::SOURCE_TEXTURE:
			return "tex";
		case VisualShaderNodeTexture::SOURCE_SCREEN:
			return "screen_tex";
		case VisualShaderNodeTexture::SOURCE_DEPTH:
			return "depth_tex";
		case VisualShaderNodeTexture::SOURCE_3D_NORMAL:
			return "normal_roughness_tex";
		case VisualShaderNodeTexture::SOURCE_ROUGHNESS:
			return "roughness_tex";
		default:
			return nullptr;
	}
}

bool VisualShaderNodeTexture::_reads_scene_buffer() const {
	return source == SOURCE_DEPTH || source == SOURCE_3D_NORMAL || source == SOURCE_ROUGHNESS;
}

// Only some shaders have the thing a source reads.
bool VisualShaderNodeTexture::_is_source_readable(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	const bool fragment = in_type_arg == VisualShader::TYPE_FRAGMENT;
	switch (source) {
		case SOURCE_TEXTURE:
		case SOURCE_PORT:
			return true;
		case SOURCE_SCREEN:
			return fragment && (in_mode == Shader::MODE_SPATIAL || in_mode == Shader::MODE_CANVAS_ITEM);
		case SOURCE_2D_TEXTURE:
		case SOURCE_2D_NORMAL:
			return fragment && in_mode == Shader::MODE_CANVAS_ITEM;
		default:
			return fragment && in_mode == Shader::MODE_SPATIAL && _reads_scene_buffer();
	}
}

String VisualShaderNodeTexture::_get_uniform_hint() const {
	switch (source) {
		case SOURCE_TEXTURE:
			if (texture_type == TYPE_COLOR) {
				return " : source_color";
			}
			return texture_type == TYPE_NORMAL_MAP ? " : hint_normal" : "";
		case SOURCE_SCREEN:
			return " : hint_screen_texture";
		case SOURCE_DEPTH:
			return " : hint_depth_texture";
		default:
			return " : hint_normal_roughness_texture";
	}
}

String VisualShaderNodeTexture::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	const char *uniform_name = texture_uniform_name(source);
	if (uniform_name == nullptr || !_is_source_readable(in_mode, in_type_arg)) {
		return String();
	}
	return "uniform sampler2D " + make_unique_id(in_type_arg, in_id_arg, uniform_name) + _get_uniform_hint() + ";\n";
}

String VisualShaderNodeTexture::_get_sampler(VisualShader::Type in_type_arg, int in_id_arg, const String &in_port_sampler) const {
	switch (source) {
		case SOURCE_PORT:
			return in_port_sampler;
		case SOURCE_2D_TEXTURE:
			return "TEXTURE";
		case SOURCE_2D_NORMAL:
			return "NORMAL_TEXTURE";
		default:
			return make_unique_id(in_type_arg, in_id_arg, texture_uniform_name(source));
	}
}

// Depth and roughness are one channel, which is spread over the three color channels.
String VisualShaderNodeTexture::_assign_scene_buffer(const String &in_output_var, const String &in_read) const {
	const bool normal = source == SOURCE_3D_NORMAL;
	const String value = normal ? "_normal" : source == SOURCE_DEPTH ? "_depth"
																	 : "_roughness";
	const String color = normal ? value : value + ", " + value + ", " + value;
	String code = "	{\n";
	code += "		" + String(normal ? "vec3 " : "float ") + value + " = " + in_read + (normal ? ".rgb;\n" : ".r;\n");
	code += "		" + in_output_var + " = vec4(" + color + ", 1.0);\n";
	code += "	}\n";
	return code;
}

static String default_texture_uv(Shader::Mode in_mode, VisualShaderNodeTexture::Source in_source) {
	if (in_mode != Shader::MODE_CANVAS_ITEM && in_mode != Shader::MODE_SPATIAL) {
		return "vec2(0.0)";
	}
	return in_source == VisualShaderNodeTexture::SOURCE_SCREEN ? "SCREEN_UV" : "UV";
}

String VisualShaderNodeTexture::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const String &out = in_output_vars[0];
	const String black = "	" + out + " = vec4(0.0);\n";
	// The preview is a canvas shader, which has no scene buffers to read.
	if (!_is_source_readable(in_mode, in_type_arg) || (in_for_preview && _reads_scene_buffer())) {
		return black;
	}
	const String sampler = _get_sampler(in_type_arg, in_id_arg, in_input_vars[2]);
	if (sampler.is_empty()) {
		return black;
	}
	const String uv = in_input_vars[0].is_empty() ? default_texture_uv(in_mode, source) : in_input_vars[0];
	const String read = sample_call(sampler, uv, in_input_vars[1]);
	if (_reads_scene_buffer()) {
		return _assign_scene_buffer(out, read);
	}
	return "	" + out + " = " + read + ";\n";
}

void VisualShaderNodeTexture::set_source(Source in_source) {
	RETURN_IF_BAD_INDEX(int(in_source), int(SOURCE_MAX));
	if (source == in_source) {
		return;
	}
	// Only a texture of its own lets the output be declared where it is assigned.
	simple_decl = in_source == SOURCE_TEXTURE;
	source = in_source;
	emit_changed();
}

VisualShaderNodeTexture::Source VisualShaderNodeTexture::get_source() const {
	return source;
}

void VisualShaderNodeTexture::set_texture(Ref<Texture2D> in_texture) {
	texture = in_texture;
	emit_changed();
}

Ref<Texture2D> VisualShaderNodeTexture::get_texture() const {
	return texture;
}

void VisualShaderNodeTexture::set_texture_type(TextureType in_texture_type) {
	RETURN_IF_BAD_INDEX(int(in_texture_type), int(TYPE_MAX));
	if (texture_type == in_texture_type) {
		return;
	}
	texture_type = in_texture_type;
	emit_changed();
}

VisualShaderNodeTexture::TextureType VisualShaderNodeTexture::get_texture_type() const {
	return texture_type;
}

Vector<StringName> VisualShaderNodeTexture::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("source");
	if (source == SOURCE_TEXTURE) {
		props.push_back("texture");
		props.push_back("texture_type");
	}
	return props;
}

String VisualShaderNodeTexture::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	if (is_input_port_connected(2) && source != SOURCE_PORT) {
		return RTR("The sampler port is connected but not used. Consider changing the source to 'SamplerPort'.");
	}
	if (!_is_source_readable(in_mode, in_type_arg)) {
		return RTR("Invalid source for shader.");
	}
	if (_reads_scene_buffer() && get_output_port_for_preview() == 0) {
		return RTR("Invalid source for preview.");
	}
	return String();
}

void VisualShaderNodeTexture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_source", "value"), &VisualShaderNodeTexture::set_source);
	ClassRegistry::bind_method(D_METHOD("get_source"), &VisualShaderNodeTexture::get_source);

	ClassRegistry::bind_method(D_METHOD("set_texture", "value"), &VisualShaderNodeTexture::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &VisualShaderNodeTexture::get_texture);

	ClassRegistry::bind_method(D_METHOD("set_texture_type", "value"), &VisualShaderNodeTexture::set_texture_type);
	ClassRegistry::bind_method(D_METHOD("get_texture_type"), &VisualShaderNodeTexture::get_texture_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "source", PROPERTY_HINT_ENUM, "Texture,Screen,Texture2D,NormalMap2D,Depth,SamplerPort,Normal3D,Roughness"), "set_source", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_type", PROPERTY_HINT_ENUM, "Data,Color,Normal Map"), "set_texture_type", "get_texture_type");

	BIND_ENUM_VALUE(SOURCE_TEXTURE);
	BIND_ENUM_VALUE(SOURCE_SCREEN);
	BIND_ENUM_VALUE(SOURCE_2D_TEXTURE);
	BIND_ENUM_VALUE(SOURCE_2D_NORMAL);
	BIND_ENUM_VALUE(SOURCE_DEPTH);
	BIND_ENUM_VALUE(SOURCE_PORT);
	BIND_ENUM_VALUE(SOURCE_3D_NORMAL);
	BIND_ENUM_VALUE(SOURCE_ROUGHNESS);
	BIND_ENUM_VALUE(SOURCE_MAX);

	BIND_ENUM_VALUE(TYPE_DATA);
	BIND_ENUM_VALUE(TYPE_COLOR);
	BIND_ENUM_VALUE(TYPE_NORMAL_MAP);
	BIND_ENUM_VALUE(TYPE_MAX);
}

VisualShaderNode::Shape VisualShaderNodeCurveTexture::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	return { "CurveTexture", INPUTS, OUTPUTS };
}

void VisualShaderNodeCurveTexture::set_texture(Ref<CurveTexture> in_texture) {
	texture = in_texture;
	emit_changed();
}

Ref<CurveTexture> VisualShaderNodeCurveTexture::get_texture() const {
	return texture;
}

Vector<StringName> VisualShaderNodeCurveTexture::get_editable_properties() const {
	return { "texture" };
}

String VisualShaderNodeCurveTexture::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return "uniform sampler2D " + make_unique_id(in_type_arg, in_id_arg, "curve") + " : repeat_disable;\n";
}

String VisualShaderNodeCurveTexture::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	if (in_input_vars[0].is_empty()) {
		return "	" + in_output_vars[0] + " = 0.0;\n";
	}
	String id = make_unique_id(in_type_arg, in_id_arg, "curve");
	String code;
	code += "	" + in_output_vars[0] + " = texture(" + id + ", vec2(" + in_input_vars[0] + ")).r;\n";
	return code;
}

Vector<ShaderGraph::DefaultTextureParam> VisualShaderNodeCurveTexture::get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const {
	ShaderGraph::DefaultTextureParam dtp;
	dtp.name = make_unique_id(in_type_arg, in_id_arg, "curve");
	dtp.params.push_back(texture);
	Vector<ShaderGraph::DefaultTextureParam> ret;
	ret.push_back(dtp);
	return ret;
}

void VisualShaderNodeCurveTexture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &VisualShaderNodeCurveTexture::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &VisualShaderNodeCurveTexture::get_texture);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_texture", "get_texture");
}

bool VisualShaderNodeCurveTexture::is_use_prop_slots() const {
	return true;
}

VisualShaderNodeCurveTexture::VisualShaderNodeCurveTexture() {
	set_input_port_default_value(0, 0.0);
	simple_decl = true;
	allow_v_resize = false;
}

VisualShaderNode::Shape VisualShaderNodeCurveXYZTexture::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "" } };
	return { "CurveXYZTexture", INPUTS, OUTPUTS };
}

void VisualShaderNodeCurveXYZTexture::set_texture(Ref<CurveXYZTexture> in_texture) {
	texture = in_texture;
	emit_changed();
}

Ref<CurveXYZTexture> VisualShaderNodeCurveXYZTexture::get_texture() const {
	return texture;
}

Vector<StringName> VisualShaderNodeCurveXYZTexture::get_editable_properties() const {
	return { "texture" };
}

String VisualShaderNodeCurveXYZTexture::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return "uniform sampler2D " + make_unique_id(in_type_arg, in_id_arg, "curve3d") + ";\n";
}

String VisualShaderNodeCurveXYZTexture::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	if (in_input_vars[0].is_empty()) {
		return "	" + in_output_vars[0] + " = vec3(0.0);\n";
	}
	String id = make_unique_id(in_type_arg, in_id_arg, "curve3d");
	String code;
	code += "	" + in_output_vars[0] + " = texture(" + id + ", vec2(" + in_input_vars[0] + ")).rgb;\n";
	return code;
}

Vector<ShaderGraph::DefaultTextureParam> VisualShaderNodeCurveXYZTexture::get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const {
	ShaderGraph::DefaultTextureParam dtp;
	dtp.name = make_unique_id(in_type_arg, in_id_arg, "curve3d");
	dtp.params.push_back(texture);
	Vector<ShaderGraph::DefaultTextureParam> ret;
	ret.push_back(dtp);
	return ret;
}

void VisualShaderNodeCurveXYZTexture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &VisualShaderNodeCurveXYZTexture::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &VisualShaderNodeCurveXYZTexture::get_texture);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, CurveXYZTexture::get_static_class_name()), "set_texture", "get_texture");
}

bool VisualShaderNodeCurveXYZTexture::is_use_prop_slots() const {
	return true;
}

VisualShaderNodeCurveXYZTexture::VisualShaderNodeCurveXYZTexture() {
	set_input_port_default_value(0, 0.0);
	simple_decl = true;
	allow_v_resize = false;
}

int VisualShaderNodeSample3D::get_input_port_count() const {
	return 3;
}

VisualShaderNodeSample3D::PortType VisualShaderNodeSample3D::get_input_port_type(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return PORT_TYPE_VECTOR_3D;
		case 1:
			return PORT_TYPE_SCALAR;
		case 2:
			return PORT_TYPE_SAMPLER;
		default:
			return PORT_TYPE_SCALAR;
	}
}

String VisualShaderNodeSample3D::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "uvw";
		case 1:
			return "lod";
		default:
			return "";
	}
}

int VisualShaderNodeSample3D::get_output_port_count() const {
	return 1;
}

VisualShaderNodeSample3D::PortType VisualShaderNodeSample3D::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? PORT_TYPE_VECTOR_4D : PORT_TYPE_SCALAR;
}

String VisualShaderNodeSample3D::get_output_port_name(int in_port_arg) const {
	return "color";
}

bool VisualShaderNodeSample3D::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
		if (in_port_arg == 0) {
			return true;
		}
	}
	return false;
}

String VisualShaderNodeSample3D::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	String id;
	if (source == SOURCE_TEXTURE) {
		id = make_unique_id(in_type_arg, in_id_arg, "tex3d");
	} else { // SOURCE_PORT
		id = in_input_vars[2];
		if (id.is_empty()) {
			code += "	" + in_output_vars[0] + " = vec4(0.0);\n";
			return code;
		}
	}
	String default_uv;
	if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
		default_uv = "vec3(UV, 0.0)";
	} else {
		default_uv = "vec3(0.0)";
	}

	String uv = in_input_vars[0].is_empty() ? default_uv : in_input_vars[0];
	code += "	" + in_output_vars[0] + " = " + sample_call(id, uv, in_input_vars[1]) + ";\n";
	return code;
}

void VisualShaderNodeSample3D::set_source(Source in_source) {
	RETURN_IF_BAD_INDEX(int(in_source), int(SOURCE_MAX));
	if (source == in_source) {
		return;
	}
	source = in_source;
	emit_changed();
}

VisualShaderNodeSample3D::Source VisualShaderNodeSample3D::get_source() const {
	return source;
}

void VisualShaderNodeSample3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_source", "value"), &VisualShaderNodeSample3D::set_source);
	ClassRegistry::bind_method(D_METHOD("get_source"), &VisualShaderNodeSample3D::get_source);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "source", PROPERTY_HINT_ENUM, "Texture,SamplerPort"), "set_source", "get_source");

	BIND_ENUM_VALUE(SOURCE_TEXTURE);
	BIND_ENUM_VALUE(SOURCE_PORT);
	BIND_ENUM_VALUE(SOURCE_MAX);
}

String VisualShaderNodeSample3D::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	if (is_input_port_connected(2) && source != SOURCE_PORT) {
		return RTR("The sampler port is connected but not used. Consider changing the source to 'SamplerPort'.");
	}
	return String();
}

VisualShaderNodeSample3D::VisualShaderNodeSample3D() {
	simple_decl = false;
}

String VisualShaderNodeTexture2DArray::get_caption() const {
	return "Texture2DArray";
}

String VisualShaderNodeTexture2DArray::get_input_port_name(int in_port_arg) const {
	if (in_port_arg == 2) {
		return "sampler2DArray";
	}
	return VisualShaderNodeSample3D::get_input_port_name(in_port_arg);
}

Vector<ShaderGraph::DefaultTextureParam> VisualShaderNodeTexture2DArray::get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const {
	ShaderGraph::DefaultTextureParam dtp;
	dtp.name = make_unique_id(in_type_arg, in_id_arg, "tex3d");
	dtp.params.push_back(texture_array);
	Vector<ShaderGraph::DefaultTextureParam> ret;
	ret.push_back(dtp);
	return ret;
}

String VisualShaderNodeTexture2DArray::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	if (source == SOURCE_TEXTURE) {
		return "uniform sampler2DArray " + make_unique_id(in_type_arg, in_id_arg, "tex3d") + ";\n";
	}
	return String();
}

void VisualShaderNodeTexture2DArray::set_texture_array(Ref<TextureLayered> in_texture_array) {
	texture_array = in_texture_array;
	emit_changed();
}

Ref<TextureLayered> VisualShaderNodeTexture2DArray::get_texture_array() const {
	return texture_array;
}

Vector<StringName> VisualShaderNodeTexture2DArray::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("source");
	if (source == SOURCE_TEXTURE) {
		props.push_back("texture_array");
	}
	return props;
}

void VisualShaderNodeTexture2DArray::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture_array", "value"), &VisualShaderNodeTexture2DArray::set_texture_array);
	ClassRegistry::bind_method(D_METHOD("get_texture_array"), &VisualShaderNodeTexture2DArray::get_texture_array);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture_array", PROPERTY_HINT_RESOURCE_TYPE, "Texture2DArray,CompressedTexture2DArray,PlaceholderTexture2DArray,Texture2DArrayRD"), "set_texture_array", "get_texture_array");
}

String VisualShaderNodeTexture3D::get_caption() const {
	return "Texture3D";
}

String VisualShaderNodeTexture3D::get_input_port_name(int in_port_arg) const {
	if (in_port_arg == 2) {
		return "sampler3D";
	}
	return VisualShaderNodeSample3D::get_input_port_name(in_port_arg);
}

Vector<ShaderGraph::DefaultTextureParam> VisualShaderNodeTexture3D::get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const {
	ShaderGraph::DefaultTextureParam dtp;
	dtp.name = make_unique_id(in_type_arg, in_id_arg, "tex3d");
	dtp.params.push_back(texture);
	Vector<ShaderGraph::DefaultTextureParam> ret;
	ret.push_back(dtp);
	return ret;
}

String VisualShaderNodeTexture3D::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	if (source == SOURCE_TEXTURE) {
		return "uniform sampler3D " + make_unique_id(in_type_arg, in_id_arg, "tex3d") + ";\n";
	}
	return String();
}

void VisualShaderNodeTexture3D::set_texture(Ref<Texture3D> in_texture) {
	texture = in_texture;
	emit_changed();
}

Ref<Texture3D> VisualShaderNodeTexture3D::get_texture() const {
	return texture;
}

Vector<StringName> VisualShaderNodeTexture3D::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("source");
	if (source == SOURCE_TEXTURE) {
		props.push_back("texture");
	}
	return props;
}

void VisualShaderNodeTexture3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture", "value"), &VisualShaderNodeTexture3D::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &VisualShaderNodeTexture3D::get_texture);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture3D::get_static_class_name()), "set_texture", "get_texture");
}

VisualShaderNode::Shape VisualShaderNodeCubemap::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "uv" }, { PORT_TYPE_SCALAR, "lod" }, { PORT_TYPE_SAMPLER, "samplerCube" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_4D, "color" } };
	return { "Cubemap", INPUTS, OUTPUTS };
}

Vector<ShaderGraph::DefaultTextureParam> VisualShaderNodeCubemap::get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const {
	ShaderGraph::DefaultTextureParam dtp;
	dtp.name = make_unique_id(in_type_arg, in_id_arg, "cube");
	dtp.params.push_back(cube_map);
	Vector<ShaderGraph::DefaultTextureParam> ret;
	ret.push_back(dtp);
	return ret;
}

String VisualShaderNodeCubemap::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	if (source == SOURCE_TEXTURE) {
		String u = "uniform samplerCube " + make_unique_id(in_type_arg, in_id_arg, "cube");
		switch (texture_type) {
			case TYPE_DATA:
				break;
			case TYPE_COLOR:
				u += " : source_color";
				break;
			case TYPE_NORMAL_MAP:
				u += " : hint_normal";
				break;
			default:
				break;
		}
		return u + ";\n";
	}
	return String();
}

String VisualShaderNodeCubemap::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	String id;

	if (source == SOURCE_TEXTURE) {
		id = make_unique_id(in_type_arg, in_id_arg, "cube");
	} else { // SOURCE_PORT
		id = in_input_vars[2];
		if (id.is_empty()) {
			code += "	" + in_output_vars[0] + " = vec4(0.0);\n";
			return code;
		}
	}

	String default_uv;
	if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
		default_uv = "vec3(UV, 0.0)";
	} else {
		default_uv = "vec3(0.0)";
	}

	String uv = in_input_vars[0].is_empty() ? default_uv : in_input_vars[0];
	code += "	" + in_output_vars[0] + " = " + sample_call(id, uv, in_input_vars[1]) + ";\n";

	return code;
}

bool VisualShaderNodeCubemap::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
		if (in_port_arg == 0) {
			return true;
		}
	}
	return false;
}

void VisualShaderNodeCubemap::set_source(Source in_source) {
	RETURN_IF_BAD_INDEX(int(in_source), int(SOURCE_MAX));
	if (source == in_source) {
		return;
	}
	source = in_source;
	emit_changed();
}

VisualShaderNodeCubemap::Source VisualShaderNodeCubemap::get_source() const {
	return source;
}

void VisualShaderNodeCubemap::set_cube_map(Ref<TextureLayered> in_cube_map) {
	cube_map = in_cube_map;
	emit_changed();
}

Ref<TextureLayered> VisualShaderNodeCubemap::get_cube_map() const {
	return cube_map;
}

void VisualShaderNodeCubemap::set_texture_type(TextureType in_texture_type) {
	RETURN_IF_BAD_INDEX(int(in_texture_type), int(TYPE_MAX));
	if (texture_type == in_texture_type) {
		return;
	}
	texture_type = in_texture_type;
	emit_changed();
}

VisualShaderNodeCubemap::TextureType VisualShaderNodeCubemap::get_texture_type() const {
	return texture_type;
}

Vector<StringName> VisualShaderNodeCubemap::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("source");
	if (source == SOURCE_TEXTURE) {
		props.push_back("cube_map");
		props.push_back("texture_type");
	}
	return props;
}

String VisualShaderNodeCubemap::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	if (is_input_port_connected(2) && source != SOURCE_PORT) {
		return RTR("The sampler port is connected but not used. Consider changing the source to 'SamplerPort'.");
	}
	return String();
}

void VisualShaderNodeCubemap::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_source", "value"), &VisualShaderNodeCubemap::set_source);
	ClassRegistry::bind_method(D_METHOD("get_source"), &VisualShaderNodeCubemap::get_source);

	ClassRegistry::bind_method(D_METHOD("set_cube_map", "value"), &VisualShaderNodeCubemap::set_cube_map);
	ClassRegistry::bind_method(D_METHOD("get_cube_map"), &VisualShaderNodeCubemap::get_cube_map);

	ClassRegistry::bind_method(D_METHOD("set_texture_type", "value"), &VisualShaderNodeCubemap::set_texture_type);
	ClassRegistry::bind_method(D_METHOD("get_texture_type"), &VisualShaderNodeCubemap::get_texture_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "source", PROPERTY_HINT_ENUM, "Texture,SamplerPort"), "set_source", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "cube_map", PROPERTY_HINT_RESOURCE_TYPE, "Cubemap,CompressedCubemap,PlaceholderCubemap,TextureCubemapRD"), "set_cube_map", "get_cube_map");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_type", PROPERTY_HINT_ENUM, "Data,Color,Normal Map"), "set_texture_type", "get_texture_type");

	BIND_ENUM_VALUE(SOURCE_TEXTURE);
	BIND_ENUM_VALUE(SOURCE_PORT);
	BIND_ENUM_VALUE(SOURCE_MAX);

	BIND_ENUM_VALUE(TYPE_DATA);
	BIND_ENUM_VALUE(TYPE_COLOR);
	BIND_ENUM_VALUE(TYPE_NORMAL_MAP);
	BIND_ENUM_VALUE(TYPE_MAX);
}

VisualShaderNodeCubemap::VisualShaderNodeCubemap() {
	simple_decl = false;
}

VisualShaderNode::Shape VisualShaderNodeLinearSceneDepth::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "linear depth" } };
	return { "LinearSceneDepth", {}, OUTPUTS };
}

bool VisualShaderNodeLinearSceneDepth::has_output_port_preview(int in_port_arg) const {
	return false;
}

String VisualShaderNodeLinearSceneDepth::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return "uniform sampler2D " + make_unique_id(in_type_arg, in_id_arg, "depth_tex") + " : hint_depth_texture;\n";
}

String VisualShaderNodeLinearSceneDepth::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	{\n";

	code += "		float __log_depth = textureLod(" + make_unique_id(in_type_arg, in_id_arg, "depth_tex") + ", SCREEN_UV, 0.0).x;\n";
	if (!RenderingSystem::get_singleton()->is_low_end()) {
		code += "	vec4 __depth_view = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, __log_depth, 1.0);\n";
	} else {
		code += "	vec4 __depth_view = INV_PROJECTION_MATRIX * vec4(vec3(SCREEN_UV, __log_depth) * 2.0 - 1.0, 1.0);\n";
	}
	code += "		__depth_view.xyz /= __depth_view.w;\n";
	code += vformat("		%s = -__depth_view.z;\n", in_output_vars[0]);

	code += "	}\n";
	return code;
}

VisualShaderNodeLinearSceneDepth::VisualShaderNodeLinearSceneDepth() {
	simple_decl = false;
}

VisualShaderNode::Shape VisualShaderNodeWorldPositionFromDepth::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "screen uv" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "world position" } };
	return { "WorldPositionFromDepth", INPUTS, OUTPUTS };
}

bool VisualShaderNodeWorldPositionFromDepth::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_port_arg == 0) {
		return true;
	}
	return false;
}

bool VisualShaderNodeWorldPositionFromDepth::has_output_port_preview(int in_port_arg) const {
	return false;
}

String VisualShaderNodeWorldPositionFromDepth::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return "uniform sampler2D " + make_unique_id(in_type_arg, in_id_arg, "depth_tex") + " : hint_depth_texture, repeat_disable, filter_nearest;\n";
}

String VisualShaderNodeWorldPositionFromDepth::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	String uv = in_input_vars[0].is_empty() ? "SCREEN_UV" : in_input_vars[0];
	code += "	{\n";

	code += "		float __log_depth = textureLod(" + make_unique_id(in_type_arg, in_id_arg, "depth_tex") + ", " + uv + ", 0.0).x;\n";
	if (!RenderingSystem::get_singleton()->is_low_end()) {
		code += "		vec4 __ndc = vec4(" + uv + " * 2.0 - 1.0, __log_depth, 1.0);\n";
	} else {
		code += "		vec4 __ndc = vec4(vec3(" + uv + ", __log_depth) * 2.0 - 1.0, 1.0);\n";
	}
	code += "		vec4 __position_world = INV_VIEW_MATRIX * INV_PROJECTION_MATRIX * __ndc;\n";
	code += "		__position_world.xyz /= __position_world.w;\n";
	code += vformat("		%s = __position_world.xyz;\n", in_output_vars[0]);

	code += "	}\n";
	return code;
}

VisualShaderNodeWorldPositionFromDepth::VisualShaderNodeWorldPositionFromDepth() {
	simple_decl = false;
}

VisualShaderNode::Shape VisualShaderNodeScreenNormalWorldSpace::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "screen uv" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "screen normal" } };
	return { "ScreenNormalWorldSpace", INPUTS, OUTPUTS };
}

bool VisualShaderNodeScreenNormalWorldSpace::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_port_arg == 0) {
		return true;
	}
	return false;
}

bool VisualShaderNodeScreenNormalWorldSpace::has_output_port_preview(int in_port_arg) const {
	return false;
}

String VisualShaderNodeScreenNormalWorldSpace::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return "uniform sampler2D " + make_unique_id(in_type_arg, in_id_arg, "normal_rough_tex") + " : hint_normal_roughness_texture, repeat_disable, filter_nearest;\n";
}

String VisualShaderNodeScreenNormalWorldSpace::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	String uv = in_input_vars[0].is_empty() ? "SCREEN_UV" : in_input_vars[0];
	code += "	{\n";

	code += "		vec3 __normals = textureLod(" + make_unique_id(in_type_arg, in_id_arg, "normal_rough_tex") + ", " + uv + ", 0.0).xyz;\n";
	code += "		__normals = __normals * 2.0 - 1.0;\n";
	code += vformat("		%s = mat3(INV_VIEW_MATRIX) * __normals;\n", in_output_vars[0]);

	code += "	}\n";
	return code;
}

VisualShaderNodeScreenNormalWorldSpace::VisualShaderNodeScreenNormalWorldSpace() {
	simple_decl = false;
}

VisualShaderNode::Shape VisualShaderNodeFloatOp::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "a" }, { PORT_TYPE_SCALAR, "b" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "op" } };
	return { "FloatOp", INPUTS, OUTPUTS };
}

String VisualShaderNodeFloatOp::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code = "	" + in_output_vars[0] + " = ";
	switch (op) {
		case OP_ADD:
			code += in_input_vars[0] + " + " + in_input_vars[1] + ";\n";
			break;
		case OP_SUB:
			code += in_input_vars[0] + " - " + in_input_vars[1] + ";\n";
			break;
		case OP_MUL:
			code += in_input_vars[0] + " * " + in_input_vars[1] + ";\n";
			break;
		case OP_DIV:
			code += in_input_vars[0] + " / " + in_input_vars[1] + ";\n";
			break;
		case OP_MOD:
			code += "mod(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_POW:
			code += "pow(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_MAX:
			code += "max(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_MIN:
			code += "min(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_ATAN2:
			code += "atan(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_STEP:
			code += "step(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		default:
			break;
	}
	return code;
}

void VisualShaderNodeFloatOp::set_operator(Operator in_op) {
	RETURN_IF_BAD_INDEX(int(in_op), int(OP_ENUM_SIZE));
	if (op == in_op) {
		return;
	}
	op = in_op;
	emit_changed();
}

VisualShaderNodeFloatOp::Operator VisualShaderNodeFloatOp::get_operator() const {
	return op;
}

Vector<StringName> VisualShaderNodeFloatOp::get_editable_properties() const {
	return { "operator" };
}

void VisualShaderNodeFloatOp::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_operator", "op"), &VisualShaderNodeFloatOp::set_operator);
	ClassRegistry::bind_method(D_METHOD("get_operator"), &VisualShaderNodeFloatOp::get_operator);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operator", PROPERTY_HINT_ENUM, "Add,Subtract,Multiply,Divide,Remainder,Power,Max,Min,ATan2,Step"), "set_operator", "get_operator");

	BIND_ENUM_VALUE(OP_ADD);
	BIND_ENUM_VALUE(OP_SUB);
	BIND_ENUM_VALUE(OP_MUL);
	BIND_ENUM_VALUE(OP_DIV);
	BIND_ENUM_VALUE(OP_MOD);
	BIND_ENUM_VALUE(OP_POW);
	BIND_ENUM_VALUE(OP_MAX);
	BIND_ENUM_VALUE(OP_MIN);
	BIND_ENUM_VALUE(OP_ATAN2);
	BIND_ENUM_VALUE(OP_STEP);
	BIND_ENUM_VALUE(OP_ENUM_SIZE);
}

VisualShaderNodeFloatOp::VisualShaderNodeFloatOp() {
	set_input_port_default_value(0, 0.0);
	set_input_port_default_value(1, 0.0);
}

VisualShaderNode::Shape VisualShaderNodeIntOp::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR_INT, "a" }, { PORT_TYPE_SCALAR_INT, "b" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR_INT, "op" } };
	return { "IntOp", INPUTS, OUTPUTS };
}

String VisualShaderNodeIntOp::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code = "	" + in_output_vars[0] + " = ";
	switch (op) {
		case OP_ADD:
			code += in_input_vars[0] + " + " + in_input_vars[1] + ";\n";
			break;
		case OP_SUB:
			code += in_input_vars[0] + " - " + in_input_vars[1] + ";\n";
			break;
		case OP_MUL:
			code += in_input_vars[0] + " * " + in_input_vars[1] + ";\n";
			break;
		case OP_DIV:
			code += in_input_vars[0] + " / " + in_input_vars[1] + ";\n";
			break;
		case OP_MOD:
			code += in_input_vars[0] + " % " + in_input_vars[1] + ";\n";
			break;
		case OP_MAX:
			code += "max(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_MIN:
			code += "min(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_BITWISE_AND:
			code += in_input_vars[0] + " & " + in_input_vars[1] + ";\n";
			break;
		case OP_BITWISE_OR:
			code += in_input_vars[0] + " | " + in_input_vars[1] + ";\n";
			break;
		case OP_BITWISE_XOR:
			code += in_input_vars[0] + " ^ " + in_input_vars[1] + ";\n";
			break;
		case OP_BITWISE_LEFT_SHIFT:
			code += in_input_vars[0] + " << " + in_input_vars[1] + ";\n";
			break;
		case OP_BITWISE_RIGHT_SHIFT:
			code += in_input_vars[0] + " >> " + in_input_vars[1] + ";\n";
			break;
		default:
			break;
	}

	return code;
}

void VisualShaderNodeIntOp::set_operator(Operator in_op) {
	RETURN_IF_BAD_INDEX(int(in_op), OP_ENUM_SIZE);
	if (op == in_op) {
		return;
	}
	op = in_op;
	emit_changed();
}

VisualShaderNodeIntOp::Operator VisualShaderNodeIntOp::get_operator() const {
	return op;
}

Vector<StringName> VisualShaderNodeIntOp::get_editable_properties() const {
	return { "operator" };
}

void VisualShaderNodeIntOp::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_operator", "op"), &VisualShaderNodeIntOp::set_operator);
	ClassRegistry::bind_method(D_METHOD("get_operator"), &VisualShaderNodeIntOp::get_operator);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operator", PROPERTY_HINT_ENUM, "Add,Subtract,Multiply,Divide,Remainder,Max,Min,Bitwise AND,Bitwise OR,Bitwise XOR,Bitwise Left Shift,Bitwise Right Shift"), "set_operator", "get_operator");

	BIND_ENUM_VALUE(OP_ADD);
	BIND_ENUM_VALUE(OP_SUB);
	BIND_ENUM_VALUE(OP_MUL);
	BIND_ENUM_VALUE(OP_DIV);
	BIND_ENUM_VALUE(OP_MOD);
	BIND_ENUM_VALUE(OP_MAX);
	BIND_ENUM_VALUE(OP_MIN);
	BIND_ENUM_VALUE(OP_BITWISE_AND);
	BIND_ENUM_VALUE(OP_BITWISE_OR);
	BIND_ENUM_VALUE(OP_BITWISE_XOR);
	BIND_ENUM_VALUE(OP_BITWISE_LEFT_SHIFT);
	BIND_ENUM_VALUE(OP_BITWISE_RIGHT_SHIFT);
	BIND_ENUM_VALUE(OP_ENUM_SIZE);
}

VisualShaderNodeIntOp::VisualShaderNodeIntOp() {
	set_input_port_default_value(0, 0);
	set_input_port_default_value(1, 0);
}

VisualShaderNode::Shape VisualShaderNodeUIntOp::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR_UINT, "a" }, { PORT_TYPE_SCALAR_UINT, "b" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR_UINT, "op" } };
	return { "UIntOp", INPUTS, OUTPUTS };
}

String VisualShaderNodeUIntOp::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code = "	" + in_output_vars[0] + " = ";
	switch (op) {
		case OP_ADD:
			code += in_input_vars[0] + " + " + in_input_vars[1] + ";\n";
			break;
		case OP_SUB:
			code += in_input_vars[0] + " - " + in_input_vars[1] + ";\n";
			break;
		case OP_MUL:
			code += in_input_vars[0] + " * " + in_input_vars[1] + ";\n";
			break;
		case OP_DIV:
			code += in_input_vars[0] + " / " + in_input_vars[1] + ";\n";
			break;
		case OP_MOD:
			code += in_input_vars[0] + " % " + in_input_vars[1] + ";\n";
			break;
		case OP_MAX:
			code += "max(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_MIN:
			code += "min(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_BITWISE_AND:
			code += in_input_vars[0] + " & " + in_input_vars[1] + ";\n";
			break;
		case OP_BITWISE_OR:
			code += in_input_vars[0] + " | " + in_input_vars[1] + ";\n";
			break;
		case OP_BITWISE_XOR:
			code += in_input_vars[0] + " ^ " + in_input_vars[1] + ";\n";
			break;
		case OP_BITWISE_LEFT_SHIFT:
			code += in_input_vars[0] + " << " + in_input_vars[1] + ";\n";
			break;
		case OP_BITWISE_RIGHT_SHIFT:
			code += in_input_vars[0] + " >> " + in_input_vars[1] + ";\n";
			break;
		default:
			break;
	}

	return code;
}

void VisualShaderNodeUIntOp::set_operator(Operator in_op) {
	RETURN_IF_BAD_INDEX(int(in_op), OP_ENUM_SIZE);
	if (op == in_op) {
		return;
	}
	op = in_op;
	emit_changed();
}

VisualShaderNodeUIntOp::Operator VisualShaderNodeUIntOp::get_operator() const {
	return op;
}

Vector<StringName> VisualShaderNodeUIntOp::get_editable_properties() const {
	return { "operator" };
}

void VisualShaderNodeUIntOp::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_operator", "op"), &VisualShaderNodeUIntOp::set_operator);
	ClassRegistry::bind_method(D_METHOD("get_operator"), &VisualShaderNodeUIntOp::get_operator);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operator", PROPERTY_HINT_ENUM, "Add,Subtract,Multiply,Divide,Remainder,Max,Min,Bitwise AND,Bitwise OR,Bitwise XOR,Bitwise Left Shift,Bitwise Right Shift"), "set_operator", "get_operator");

	BIND_ENUM_VALUE(OP_ADD);
	BIND_ENUM_VALUE(OP_SUB);
	BIND_ENUM_VALUE(OP_MUL);
	BIND_ENUM_VALUE(OP_DIV);
	BIND_ENUM_VALUE(OP_MOD);
	BIND_ENUM_VALUE(OP_MAX);
	BIND_ENUM_VALUE(OP_MIN);
	BIND_ENUM_VALUE(OP_BITWISE_AND);
	BIND_ENUM_VALUE(OP_BITWISE_OR);
	BIND_ENUM_VALUE(OP_BITWISE_XOR);
	BIND_ENUM_VALUE(OP_BITWISE_LEFT_SHIFT);
	BIND_ENUM_VALUE(OP_BITWISE_RIGHT_SHIFT);
	BIND_ENUM_VALUE(OP_ENUM_SIZE);
}

VisualShaderNodeUIntOp::VisualShaderNodeUIntOp() {
	set_input_port_default_value(0, 0);
	set_input_port_default_value(1, 0);
}

String VisualShaderNodeVectorOp::get_caption() const {
	return "VectorOp";
}

int VisualShaderNodeVectorOp::get_input_port_count() const {
	return 2;
}

String VisualShaderNodeVectorOp::get_input_port_name(int in_port_arg) const {
	return in_port_arg == 0 ? "a" : "b";
}

int VisualShaderNodeVectorOp::get_output_port_count() const {
	return 1;
}

String VisualShaderNodeVectorOp::get_output_port_name(int in_port_arg) const {
	return "op";
}

String VisualShaderNodeVectorOp::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code = "	" + in_output_vars[0] + " = ";
	switch (op) {
		case OP_ADD:
			code += in_input_vars[0] + " + " + in_input_vars[1] + ";\n";
			break;
		case OP_SUB:
			code += in_input_vars[0] + " - " + in_input_vars[1] + ";\n";
			break;
		case OP_MUL:
			code += in_input_vars[0] + " * " + in_input_vars[1] + ";\n";
			break;
		case OP_DIV:
			code += in_input_vars[0] + " / " + in_input_vars[1] + ";\n";
			break;
		case OP_MOD:
			code += "mod(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_POW:
			code += "pow(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_MAX:
			code += "max(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_MIN:
			code += "min(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_CROSS:
			if (op_type == OP_TYPE_VECTOR_2D) { // Not supported.
				code += "vec2(0.0);\n";
			} else if (op_type == OP_TYPE_VECTOR_4D) { // Not supported.
				code += "vec4(0.0);\n";
			} else {
				code += "cross(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			}
			break;
		case OP_ATAN2:
			code += "atan(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_REFLECT:
			code += "reflect(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		case OP_STEP:
			code += "step(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
			break;
		default:
			break;
	}

	return code;
}

void VisualShaderNodeVectorOp::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	const Variant zero = zero_of(vector_type(in_op_type));
	retype_input(*this, 0, zero);
	retype_input(*this, 1, zero);
	op_type = in_op_type;
	emit_changed();
}

void VisualShaderNodeVectorOp::set_operator(Operator in_op) {
	RETURN_IF_BAD_INDEX(int(in_op), int(OP_ENUM_SIZE));
	if (op == in_op) {
		return;
	}
	op = in_op;
	emit_changed();
}

VisualShaderNodeVectorOp::Operator VisualShaderNodeVectorOp::get_operator() const {
	return op;
}

Vector<StringName> VisualShaderNodeVectorOp::get_editable_properties() const {
	Vector<StringName> props = VisualShaderNodeVectorBase::get_editable_properties();
	props.push_back("operator");
	return props;
}

String VisualShaderNodeVectorOp::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	bool invalid_type = false;

	if (op_type == OP_TYPE_VECTOR_2D || op_type == OP_TYPE_VECTOR_4D) {
		if (op == OP_CROSS) {
			invalid_type = true;
		}
	}

	if (invalid_type) {
		return RTR("Invalid operator for that type.");
	}

	return String();
}

void VisualShaderNodeVectorOp::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_operator", "op"), &VisualShaderNodeVectorOp::set_operator);
	ClassRegistry::bind_method(D_METHOD("get_operator"), &VisualShaderNodeVectorOp::get_operator);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operator", PROPERTY_HINT_ENUM, "Add,Subtract,Multiply,Divide,Remainder,Power,Max,Min,Cross,ATan2,Reflect,Step"), "set_operator", "get_operator");

	BIND_ENUM_VALUE(OP_ADD);
	BIND_ENUM_VALUE(OP_SUB);
	BIND_ENUM_VALUE(OP_MUL);
	BIND_ENUM_VALUE(OP_DIV);
	BIND_ENUM_VALUE(OP_MOD);
	BIND_ENUM_VALUE(OP_POW);
	BIND_ENUM_VALUE(OP_MAX);
	BIND_ENUM_VALUE(OP_MIN);
	BIND_ENUM_VALUE(OP_CROSS);
	BIND_ENUM_VALUE(OP_ATAN2);
	BIND_ENUM_VALUE(OP_REFLECT);
	BIND_ENUM_VALUE(OP_STEP);
	BIND_ENUM_VALUE(OP_ENUM_SIZE);
}

VisualShaderNodeVectorOp::VisualShaderNodeVectorOp() {
	switch (op_type) {
		case OP_TYPE_VECTOR_2D: {
			set_input_port_default_value(0, Vector2());
			set_input_port_default_value(1, Vector2());
		} break;
		case OP_TYPE_VECTOR_3D: {
			set_input_port_default_value(0, Vector3());
			set_input_port_default_value(1, Vector3());
		} break;
		case OP_TYPE_VECTOR_4D: {
			set_input_port_default_value(0, Quaternion());
			set_input_port_default_value(1, Quaternion());
		} break;
		default:
			break;
	}
}

VisualShaderNode::Shape VisualShaderNodeColorOp::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "a" }, { PORT_TYPE_VECTOR_3D, "b" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "op" } };
	return { "ColorOp", INPUTS, OUTPUTS };
}

// Each channel picks one of two formulas by how dark its base is.
static String blend_by_channel(const String *in_input_vars, const String &in_output_var, const char *in_dark, const char *in_light) {
	static const char *const AXES[] = { "x", "y", "z" };
	String code;
	for (const char *axis : AXES) {
		code += "	{\n";
		code += "		float base = " + in_input_vars[0] + "." + axis + ";\n";
		code += "		float blend = " + in_input_vars[1] + "." + axis + ";\n";
		code += "		if (base < 0.5) {\n";
		code += "			" + in_output_var + "." + axis + " = " + in_dark + ";\n";
		code += "		} else {\n";
		code += "			" + in_output_var + "." + axis + " = " + in_light + ";\n";
		code += "		}\n";
		code += "	}\n";
	}
	return code;
}

String VisualShaderNodeColorOp::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const String &a = in_input_vars[0];
	const String &b = in_input_vars[1];
	const String &out = in_output_vars[0];
	String formula;
	switch (op) {
		case OP_SCREEN:
			formula = "vec3(1.0) - (vec3(1.0) - " + a + ") * (vec3(1.0) - " + b + ")";
			break;
		case OP_DIFFERENCE:
			formula = "abs(" + a + " - " + b + ")";
			break;
		case OP_DARKEN:
			formula = "min(" + a + ", " + b + ")";
			break;
		case OP_LIGHTEN:
			formula = "max(" + a + ", " + b + ")";
			break;
		case OP_OVERLAY:
			return blend_by_channel(in_input_vars, out, "2.0 * base * blend", "1.0 - 2.0 * (1.0 - blend) * (1.0 - base)");
		case OP_DODGE:
			formula = "(" + a + ") / (vec3(1.0) - " + b + ")";
			break;
		case OP_BURN:
			formula = "vec3(1.0) - (vec3(1.0) - " + a + ") / (" + b + ")";
			break;
		case OP_SOFT_LIGHT:
			return blend_by_channel(in_input_vars, out, "(base * (blend + 0.5))", "(1.0 - (1.0 - base) * (1.0 - (blend - 0.5)))");
		case OP_HARD_LIGHT:
			return blend_by_channel(in_input_vars, out, "(base * (2.0 * blend))", "(1.0 - (1.0 - base) * (1.0 - 2.0 * (blend - 0.5)))");
		default:
			return String();
	}
	return "	" + out + " = " + formula + ";\n";
}

void VisualShaderNodeColorOp::set_operator(Operator in_op) {
	RETURN_IF_BAD_INDEX(int(in_op), int(OP_MAX));
	if (op == in_op) {
		return;
	}
	// The channel by channel blends take several statements, the rest take one.
	simple_decl = in_op != OP_OVERLAY && in_op != OP_SOFT_LIGHT && in_op != OP_HARD_LIGHT;
	op = in_op;
	emit_changed();
}

VisualShaderNodeColorOp::Operator VisualShaderNodeColorOp::get_operator() const {
	return op;
}

Vector<StringName> VisualShaderNodeColorOp::get_editable_properties() const {
	return { "operator" };
}

void VisualShaderNodeColorOp::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_operator", "op"), &VisualShaderNodeColorOp::set_operator);
	ClassRegistry::bind_method(D_METHOD("get_operator"), &VisualShaderNodeColorOp::get_operator);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operator", PROPERTY_HINT_ENUM, "Screen,Difference,Darken,Lighten,Overlay,Dodge,Burn,Soft Light,Hard Light"), "set_operator", "get_operator");

	BIND_ENUM_VALUE(OP_SCREEN);
	BIND_ENUM_VALUE(OP_DIFFERENCE);
	BIND_ENUM_VALUE(OP_DARKEN);
	BIND_ENUM_VALUE(OP_LIGHTEN);
	BIND_ENUM_VALUE(OP_OVERLAY);
	BIND_ENUM_VALUE(OP_DODGE);
	BIND_ENUM_VALUE(OP_BURN);
	BIND_ENUM_VALUE(OP_SOFT_LIGHT);
	BIND_ENUM_VALUE(OP_HARD_LIGHT);
	BIND_ENUM_VALUE(OP_MAX);
}

VisualShaderNodeColorOp::VisualShaderNodeColorOp() {
	set_input_port_default_value(0, Vector3());
	set_input_port_default_value(1, Vector3());
}

VisualShaderNode::Shape VisualShaderNodeTransformOp::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_TRANSFORM, "a" }, { PORT_TYPE_TRANSFORM, "b" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_TRANSFORM, "mult" } };
	return { "TransformOp", INPUTS, OUTPUTS };
}

String VisualShaderNodeTransformOp::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	switch (op) {
		case OP_AxB:
			return "	" + in_output_vars[0] + " = " + in_input_vars[0] + " * " + in_input_vars[1] + ";\n";
		case OP_BxA:
			return "	" + in_output_vars[0] + " = " + in_input_vars[1] + " * " + in_input_vars[0] + ";\n";
		case OP_AxB_COMP:
			return "	" + in_output_vars[0] + " = matrixCompMult(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
		case OP_BxA_COMP:
			return "	" + in_output_vars[0] + " = matrixCompMult(" + in_input_vars[1] + ", " + in_input_vars[0] + ");\n";
		case OP_ADD:
			return "	" + in_output_vars[0] + " = " + in_input_vars[0] + " + " + in_input_vars[1] + ";\n";
		case OP_A_MINUS_B:
			return "	" + in_output_vars[0] + " = " + in_input_vars[0] + " - " + in_input_vars[1] + ";\n";
		case OP_B_MINUS_A:
			return "	" + in_output_vars[0] + " = " + in_input_vars[1] + " - " + in_input_vars[0] + ";\n";
		case OP_A_DIV_B:
			return "	" + in_output_vars[0] + " = " + in_input_vars[0] + " / " + in_input_vars[1] + ";\n";
		case OP_B_DIV_A:
			return "	" + in_output_vars[0] + " = " + in_input_vars[1] + " / " + in_input_vars[0] + ";\n";
		default:
			return "";
	}
}

void VisualShaderNodeTransformOp::set_operator(Operator in_op) {
	RETURN_IF_BAD_INDEX(int(in_op), int(OP_MAX));
	if (op == in_op) {
		return;
	}
	op = in_op;
	emit_changed();
}

VisualShaderNodeTransformOp::Operator VisualShaderNodeTransformOp::get_operator() const {
	return op;
}

Vector<StringName> VisualShaderNodeTransformOp::get_editable_properties() const {
	return { "operator" };
}

void VisualShaderNodeTransformOp::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_operator", "op"), &VisualShaderNodeTransformOp::set_operator);
	ClassRegistry::bind_method(D_METHOD("get_operator"), &VisualShaderNodeTransformOp::get_operator);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operator", PROPERTY_HINT_ENUM, "A x B,B x A,A x B(per component),B x A(per component),A + B,A - B,B - A,A / B,B / A"), "set_operator", "get_operator");

	BIND_ENUM_VALUE(OP_AxB);
	BIND_ENUM_VALUE(OP_BxA);
	BIND_ENUM_VALUE(OP_AxB_COMP);
	BIND_ENUM_VALUE(OP_BxA_COMP);
	BIND_ENUM_VALUE(OP_ADD);
	BIND_ENUM_VALUE(OP_A_MINUS_B);
	BIND_ENUM_VALUE(OP_B_MINUS_A);
	BIND_ENUM_VALUE(OP_A_DIV_B);
	BIND_ENUM_VALUE(OP_B_DIV_A);
	BIND_ENUM_VALUE(OP_MAX);
}

VisualShaderNodeTransformOp::VisualShaderNodeTransformOp() {
	set_input_port_default_value(0, Transform3D());
	set_input_port_default_value(1, Transform3D());
}

VisualShaderNode::Shape VisualShaderNodeTransformVecMult::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_TRANSFORM, "a" }, { PORT_TYPE_VECTOR_3D, "b" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "" } };
	return { "TransformVectorMult", INPUTS, OUTPUTS };
}

String VisualShaderNodeTransformVecMult::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	if (op == OP_AxB) {
		return "	" + in_output_vars[0] + " = (" + in_input_vars[0] + " * vec4(" + in_input_vars[1] + ", 1.0)).xyz;\n";
	} else if (op == OP_BxA) {
		return "	" + in_output_vars[0] + " = (vec4(" + in_input_vars[1] + ", 1.0) * " + in_input_vars[0] + ").xyz;\n";
	} else if (op == OP_3x3_AxB) {
		return "	" + in_output_vars[0] + " = (" + in_input_vars[0] + " * vec4(" + in_input_vars[1] + ", 0.0)).xyz;\n";
	} else {
		return "	" + in_output_vars[0] + " = (vec4(" + in_input_vars[1] + ", 0.0) * " + in_input_vars[0] + ").xyz;\n";
	}
}

void VisualShaderNodeTransformVecMult::set_operator(Operator in_op) {
	RETURN_IF_BAD_INDEX(int(in_op), int(OP_MAX));
	if (op == in_op) {
		return;
	}
	op = in_op;
	emit_changed();
}

VisualShaderNodeTransformVecMult::Operator VisualShaderNodeTransformVecMult::get_operator() const {
	return op;
}

Vector<StringName> VisualShaderNodeTransformVecMult::get_editable_properties() const {
	return { "operator" };
}

void VisualShaderNodeTransformVecMult::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_operator", "op"), &VisualShaderNodeTransformVecMult::set_operator);
	ClassRegistry::bind_method(D_METHOD("get_operator"), &VisualShaderNodeTransformVecMult::get_operator);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operator", PROPERTY_HINT_ENUM, "A x B,B x A,A x B (3x3),B x A (3x3)"), "set_operator", "get_operator");

	BIND_ENUM_VALUE(OP_AxB);
	BIND_ENUM_VALUE(OP_BxA);
	BIND_ENUM_VALUE(OP_3x3_AxB);
	BIND_ENUM_VALUE(OP_3x3_BxA);
	BIND_ENUM_VALUE(OP_MAX);
}

VisualShaderNodeTransformVecMult::VisualShaderNodeTransformVecMult() {
	set_input_port_default_value(0, Transform3D());
	set_input_port_default_value(1, Vector3());
}

VisualShaderNode::Shape VisualShaderNodeFloatFunc::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	return { "FloatFunc", INPUTS, OUTPUTS };
}

String VisualShaderNodeFloatFunc::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *functions[FUNC_MAX] = {
		"sin($)",
		"cos($)",
		"tan($)",
		"asin($)",
		"acos($)",
		"atan($)",
		"sinh($)",
		"cosh($)",
		"tanh($)",
		"log($)",
		"exp($)",
		"sqrt($)",
		"abs($)",
		"sign($)",
		"floor($)",
		"round($)",
		"ceil($)",
		"fract($)",
		"min(max($, 0.0), 1.0)",
		"-($)",
		"acosh($)",
		"asinh($)",
		"atanh($)",
		"degrees($)",
		"exp2($)",
		"inversesqrt($)",
		"log2($)",
		"radians($)",
		"1.0 / ($)",
		"roundEven($)",
		"trunc($)",
		"1.0 - $"
	};
	return "	" + in_output_vars[0] + " = " + String(functions[func]).replace("$", in_input_vars[0]) + ";\n";
}

void VisualShaderNodeFloatFunc::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeFloatFunc::Function VisualShaderNodeFloatFunc::get_function() const {
	return func;
}

Vector<StringName> VisualShaderNodeFloatFunc::get_editable_properties() const {
	return { "function" };
}

void VisualShaderNodeFloatFunc::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeFloatFunc::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeFloatFunc::get_function);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Sin,Cos,Tan,ASin,ACos,ATan,SinH,CosH,TanH,Log,Exp,Sqrt,Abs,Sign,Floor,Round,Ceil,Fract,Saturate,Negate,ACosH,ASinH,ATanH,Degrees,Exp2,InverseSqrt,Log2,Radians,Reciprocal,RoundEven,Trunc,OneMinus"), "set_function", "get_function");

	BIND_ENUM_VALUE(FUNC_SIN);
	BIND_ENUM_VALUE(FUNC_COS);
	BIND_ENUM_VALUE(FUNC_TAN);
	BIND_ENUM_VALUE(FUNC_ASIN);
	BIND_ENUM_VALUE(FUNC_ACOS);
	BIND_ENUM_VALUE(FUNC_ATAN);
	BIND_ENUM_VALUE(FUNC_SINH);
	BIND_ENUM_VALUE(FUNC_COSH);
	BIND_ENUM_VALUE(FUNC_TANH);
	BIND_ENUM_VALUE(FUNC_LOG);
	BIND_ENUM_VALUE(FUNC_EXP);
	BIND_ENUM_VALUE(FUNC_SQRT);
	BIND_ENUM_VALUE(FUNC_ABS);
	BIND_ENUM_VALUE(FUNC_SIGN);
	BIND_ENUM_VALUE(FUNC_FLOOR);
	BIND_ENUM_VALUE(FUNC_ROUND);
	BIND_ENUM_VALUE(FUNC_CEIL);
	BIND_ENUM_VALUE(FUNC_FRACT);
	BIND_ENUM_VALUE(FUNC_SATURATE);
	BIND_ENUM_VALUE(FUNC_NEGATE);
	BIND_ENUM_VALUE(FUNC_ACOSH);
	BIND_ENUM_VALUE(FUNC_ASINH);
	BIND_ENUM_VALUE(FUNC_ATANH);
	BIND_ENUM_VALUE(FUNC_DEGREES);
	BIND_ENUM_VALUE(FUNC_EXP2);
	BIND_ENUM_VALUE(FUNC_INVERSE_SQRT);
	BIND_ENUM_VALUE(FUNC_LOG2);
	BIND_ENUM_VALUE(FUNC_RADIANS);
	BIND_ENUM_VALUE(FUNC_RECIPROCAL);
	BIND_ENUM_VALUE(FUNC_ROUNDEVEN);
	BIND_ENUM_VALUE(FUNC_TRUNC);
	BIND_ENUM_VALUE(FUNC_ONEMINUS);
	BIND_ENUM_VALUE(FUNC_MAX);
}

VisualShaderNodeFloatFunc::VisualShaderNodeFloatFunc() {
	set_input_port_default_value(0, 0.0);
}

VisualShaderNode::Shape VisualShaderNodeIntFunc::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR_INT, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR_INT, "" } };
	return { "IntFunc", INPUTS, OUTPUTS };
}

String VisualShaderNodeIntFunc::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *functions[FUNC_MAX] = {
		"abs($)",
		"-($)",
		"sign($)",
		"~($)"
	};

	return "	" + in_output_vars[0] + " = " + String(functions[func]).replace("$", in_input_vars[0]) + ";\n";
}

void VisualShaderNodeIntFunc::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeIntFunc::Function VisualShaderNodeIntFunc::get_function() const {
	return func;
}

Vector<StringName> VisualShaderNodeIntFunc::get_editable_properties() const {
	return { "function" };
}

void VisualShaderNodeIntFunc::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeIntFunc::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeIntFunc::get_function);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Abs,Negate,Sign,Bitwise NOT"), "set_function", "get_function");

	BIND_ENUM_VALUE(FUNC_ABS);
	BIND_ENUM_VALUE(FUNC_NEGATE);
	BIND_ENUM_VALUE(FUNC_SIGN);
	BIND_ENUM_VALUE(FUNC_BITWISE_NOT);
	BIND_ENUM_VALUE(FUNC_MAX);
}

VisualShaderNodeIntFunc::VisualShaderNodeIntFunc() {
	set_input_port_default_value(0, 0);
}

VisualShaderNode::Shape VisualShaderNodeUIntFunc::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR_UINT, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR_UINT, "" } };
	return { "UIntFunc", INPUTS, OUTPUTS };
}

String VisualShaderNodeUIntFunc::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *functions[FUNC_MAX] = {
		"-($)",
		"~($)"
	};

	return "	" + in_output_vars[0] + " = " + String(functions[func]).replace("$", in_input_vars[0]) + ";\n";
}

void VisualShaderNodeUIntFunc::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeUIntFunc::Function VisualShaderNodeUIntFunc::get_function() const {
	return func;
}

Vector<StringName> VisualShaderNodeUIntFunc::get_editable_properties() const {
	return { "function" };
}

void VisualShaderNodeUIntFunc::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeUIntFunc::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeUIntFunc::get_function);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Negate,Bitwise NOT"), "set_function", "get_function");

	BIND_ENUM_VALUE(FUNC_NEGATE);
	BIND_ENUM_VALUE(FUNC_BITWISE_NOT);
	BIND_ENUM_VALUE(FUNC_MAX);
}

VisualShaderNodeUIntFunc::VisualShaderNodeUIntFunc() {
	set_input_port_default_value(0, 0);
}

String VisualShaderNodeVectorFunc::get_caption() const {
	return "VectorFunc";
}

int VisualShaderNodeVectorFunc::get_input_port_count() const {
	return 1;
}

String VisualShaderNodeVectorFunc::get_input_port_name(int in_port_arg) const {
	return "";
}

int VisualShaderNodeVectorFunc::get_output_port_count() const {
	return 1;
}

String VisualShaderNodeVectorFunc::get_output_port_name(int in_port_arg) const {
	return "result";
}

String VisualShaderNodeVectorFunc::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *funcs[FUNC_MAX] = {
		"normalize($)",
		"", // FUNC_SATURATE
		"-($)",
		"1.0 / ($)",
		"abs($)",
		"acos($)",
		"acosh($)",
		"asin($)",
		"asinh($)",
		"atan($)",
		"atanh($)",
		"ceil($)",
		"cos($)",
		"cosh($)",
		"degrees($)",
		"exp($)",
		"exp2($)",
		"floor($)",
		"fract($)",
		"inversesqrt($)",
		"log($)",
		"log2($)",
		"radians($)",
		"round($)",
		"roundEven($)",
		"sign($)",
		"sin($)",
		"sinh($)",
		"sqrt($)",
		"tan($)",
		"tanh($)",
		"trunc($)",
		"" // FUNC_ONEMINUS
	};

	// These two need the width of the vector in their constants.
	const String vector = "vec" + itos(int(op_type) + 2);
	String formula = funcs[func];
	if (func == FUNC_SATURATE) {
		formula = "max(min($, " + vector + "(1.0)), " + vector + "(0.0))";
	} else if (func == FUNC_ONEMINUS) {
		formula = vector + "(1.0) - $";
	}
	return "	" + in_output_vars[0] + " = " + formula.replace("$", in_input_vars[0]) + ";\n";
}

void VisualShaderNodeVectorFunc::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	retype_input(*this, 0, zero_of(vector_type(in_op_type)));
	op_type = in_op_type;
	emit_changed();
}

void VisualShaderNodeVectorFunc::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeVectorFunc::Function VisualShaderNodeVectorFunc::get_function() const {
	return func;
}

Vector<StringName> VisualShaderNodeVectorFunc::get_editable_properties() const {
	Vector<StringName> props = VisualShaderNodeVectorBase::get_editable_properties();
	props.push_back("function");
	return props;
}

void VisualShaderNodeVectorFunc::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeVectorFunc::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeVectorFunc::get_function);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Normalize,Saturate,Negate,Reciprocal,Abs,ACos,ACosH,ASin,ASinH,ATan,ATanH,Ceil,Cos,CosH,Degrees,Exp,Exp2,Floor,Fract,InverseSqrt,Log,Log2,Radians,Round,RoundEven,Sign,Sin,SinH,Sqrt,Tan,TanH,Trunc,OneMinus"), "set_function", "get_function");

	BIND_ENUM_VALUE(FUNC_NORMALIZE);
	BIND_ENUM_VALUE(FUNC_SATURATE);
	BIND_ENUM_VALUE(FUNC_NEGATE);
	BIND_ENUM_VALUE(FUNC_RECIPROCAL);
	BIND_ENUM_VALUE(FUNC_ABS);
	BIND_ENUM_VALUE(FUNC_ACOS);
	BIND_ENUM_VALUE(FUNC_ACOSH);
	BIND_ENUM_VALUE(FUNC_ASIN);
	BIND_ENUM_VALUE(FUNC_ASINH);
	BIND_ENUM_VALUE(FUNC_ATAN);
	BIND_ENUM_VALUE(FUNC_ATANH);
	BIND_ENUM_VALUE(FUNC_CEIL);
	BIND_ENUM_VALUE(FUNC_COS);
	BIND_ENUM_VALUE(FUNC_COSH);
	BIND_ENUM_VALUE(FUNC_DEGREES);
	BIND_ENUM_VALUE(FUNC_EXP);
	BIND_ENUM_VALUE(FUNC_EXP2);
	BIND_ENUM_VALUE(FUNC_FLOOR);
	BIND_ENUM_VALUE(FUNC_FRACT);
	BIND_ENUM_VALUE(FUNC_INVERSE_SQRT);
	BIND_ENUM_VALUE(FUNC_LOG);
	BIND_ENUM_VALUE(FUNC_LOG2);
	BIND_ENUM_VALUE(FUNC_RADIANS);
	BIND_ENUM_VALUE(FUNC_ROUND);
	BIND_ENUM_VALUE(FUNC_ROUNDEVEN);
	BIND_ENUM_VALUE(FUNC_SIGN);
	BIND_ENUM_VALUE(FUNC_SIN);
	BIND_ENUM_VALUE(FUNC_SINH);
	BIND_ENUM_VALUE(FUNC_SQRT);
	BIND_ENUM_VALUE(FUNC_TAN);
	BIND_ENUM_VALUE(FUNC_TANH);
	BIND_ENUM_VALUE(FUNC_TRUNC);
	BIND_ENUM_VALUE(FUNC_ONEMINUS);
	BIND_ENUM_VALUE(FUNC_MAX);
}

VisualShaderNodeVectorFunc::VisualShaderNodeVectorFunc() {
	switch (op_type) {
		case OP_TYPE_VECTOR_2D: {
			set_input_port_default_value(0, Vector2());
		} break;
		case OP_TYPE_VECTOR_3D: {
			set_input_port_default_value(0, Vector3());
		} break;
		case OP_TYPE_VECTOR_4D: {
			set_input_port_default_value(0, Quaternion());
		} break;
		default:
			break;
	}
}

VisualShaderNode::Shape VisualShaderNodeColorFunc::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "" } };
	return { "ColorFunc", INPUTS, OUTPUTS };
}

String VisualShaderNodeColorFunc::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	const bool low_end = RenderingSystem::get_singleton()->is_low_end();
	// The steps work on the input as c and write their answer to $.
	String steps;
	switch (func) {
		case FUNC_GRAYSCALE:
			steps = R"(		float max1 = max(c.r, c.g);
		float max2 = max(max1, c.b);
		$ = vec3(max2, max2, max2);
)";
			break;
		case FUNC_HSV2RGB:
			steps = R"(		vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
		vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
		$ = c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
)";
			break;
		case FUNC_RGB2HSV:
			steps = R"(		vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
		vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
		vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
		float d = q.x - min(q.w, q.y);
		float e = 1.0e-10;
		$ = vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
)";
			break;
		case FUNC_SEPIA:
			steps = R"(		float r = (c.r * .393) + (c.g *.769) + (c.b * .189);
		float g = (c.r * .349) + (c.g *.686) + (c.b * .168);
		float b = (c.r * .272) + (c.g *.534) + (c.b * .131);
		$ = vec3(r, g, b);
)";
			break;
		case FUNC_LINEAR_TO_SRGB:
			steps = low_end ? R"(		$ = max(vec3(1.055) * pow(c, vec3(0.416666667)) - vec3(0.055), vec3(0.0));
)"
							: R"(		const vec3 a = vec3(0.055f);
		$ = mix((vec3(1.0f) + a) * pow(c.rgb, vec3(1.0f / 2.4f)) - a, 12.92f * c.rgb, lessThan(c.rgb, vec3(0.0031308f)));
)";
			break;
		case FUNC_SRGB_TO_LINEAR:
			steps = low_end ? R"(		$ = c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878);
)"
							: R"(		$ = mix(pow((c.rgb + vec3(0.055)) * (1.0 / (1.0 + 0.055)), vec3(2.4)), c.rgb * (1.0 / 12.92), lessThan(c.rgb, vec3(0.04045)));
)";
			break;
		default:
			return String();
	}
	return "	{\n		vec3 c = " + in_input_vars[0] + ";\n" + steps.replace("$", in_output_vars[0]) + "	}\n";
}

void VisualShaderNodeColorFunc::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeColorFunc::Function VisualShaderNodeColorFunc::get_function() const {
	return func;
}

Vector<StringName> VisualShaderNodeColorFunc::get_editable_properties() const {
	return { "function" };
}

void VisualShaderNodeColorFunc::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeColorFunc::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeColorFunc::get_function);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Grayscale,HSV2RGB,RGB2HSV,Sepia,LinearToSRGB,SRGBToLinear"), "set_function", "get_function");

	BIND_ENUM_VALUE(FUNC_GRAYSCALE);
	BIND_ENUM_VALUE(FUNC_HSV2RGB);
	BIND_ENUM_VALUE(FUNC_RGB2HSV);
	BIND_ENUM_VALUE(FUNC_SEPIA);
	BIND_ENUM_VALUE(FUNC_LINEAR_TO_SRGB);
	BIND_ENUM_VALUE(FUNC_SRGB_TO_LINEAR);
	BIND_ENUM_VALUE(FUNC_MAX);
}

VisualShaderNodeColorFunc::VisualShaderNodeColorFunc() {
	simple_decl = false;
	set_input_port_default_value(0, Vector3());
}

VisualShaderNode::Shape VisualShaderNodeTransformFunc::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_TRANSFORM, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_TRANSFORM, "" } };
	return { "TransformFunc", INPUTS, OUTPUTS };
}

String VisualShaderNodeTransformFunc::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *functions[FUNC_MAX] = {
		"inverse($)",
		"transpose($)"
	};

	String code;
	code += "	" + in_output_vars[0] + " = " + String(functions[func]).replace("$", in_input_vars[0]) + ";\n";
	return code;
}

void VisualShaderNodeTransformFunc::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeTransformFunc::Function VisualShaderNodeTransformFunc::get_function() const {
	return func;
}

Vector<StringName> VisualShaderNodeTransformFunc::get_editable_properties() const {
	return { "function" };
}

void VisualShaderNodeTransformFunc::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeTransformFunc::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeTransformFunc::get_function);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Inverse,Transpose"), "set_function", "get_function");

	BIND_ENUM_VALUE(FUNC_INVERSE);
	BIND_ENUM_VALUE(FUNC_TRANSPOSE);
	BIND_ENUM_VALUE(FUNC_MAX);
}

VisualShaderNodeTransformFunc::VisualShaderNodeTransformFunc() {
	set_input_port_default_value(0, Transform3D());
}

String VisualShaderNodeUVFunc::get_caption() const {
	return "UVFunc";
}

int VisualShaderNodeUVFunc::get_input_port_count() const {
	return 3;
}

VisualShaderNodeUVFunc::PortType VisualShaderNodeUVFunc::get_input_port_type(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return PORT_TYPE_VECTOR_2D; // uv
		case 1:
			return PORT_TYPE_VECTOR_2D; // scale
		case 2:
			return PORT_TYPE_VECTOR_2D; // offset & pivot
		default:
			break;
	}
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeUVFunc::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "uv";
		case 1:
			return "scale";
		case 2:
			switch (func) {
				case FUNC_PANNING:
					return "offset";
				case FUNC_SCALING:
					return "pivot";
				default:
					break;
			}
			break;
		default:
			break;
	}
	return "";
}

bool VisualShaderNodeUVFunc::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
		if (in_port_arg == 0) {
			return true;
		}
	}
	return false;
}

int VisualShaderNodeUVFunc::get_output_port_count() const {
	return 1;
}

VisualShaderNodeUVFunc::PortType VisualShaderNodeUVFunc::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? PORT_TYPE_VECTOR_2D : PORT_TYPE_SCALAR;
}

String VisualShaderNodeUVFunc::get_output_port_name(int in_port_arg) const {
	return "uv";
}

bool VisualShaderNodeUVFunc::is_show_prop_names() const {
	return true;
}

String VisualShaderNodeUVFunc::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;

	String uv;
	if (in_input_vars[0].is_empty()) {
		if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
			uv = "UV";
		} else {
			uv = "vec2(0.0)";
		}
	} else {
		uv = vformat("%s", in_input_vars[0]);
	}
	String scale = vformat("%s", in_input_vars[1]);
	String offset_pivot = vformat("%s", in_input_vars[2]);

	switch (func) {
		case FUNC_PANNING: {
			code += vformat("	%s = %s * %s + %s;\n", in_output_vars[0], offset_pivot, scale, uv);
		} break;
		case FUNC_SCALING: {
			code += vformat("	%s = (%s - %s) * %s + %s;\n", in_output_vars[0], uv, offset_pivot, scale, offset_pivot);
		} break;
		default:
			break;
	}
	return code;
}

void VisualShaderNodeUVFunc::set_function(VisualShaderNodeUVFunc::Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	if (in_func_arg == FUNC_PANNING) {
		set_input_port_default_value(2, Vector2(), get_input_port_default_value(2)); // offset
	} else { // FUNC_SCALING
		set_input_port_default_value(2, Vector2(0.5, 0.5), get_input_port_default_value(2)); // pivot
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeUVFunc::Function VisualShaderNodeUVFunc::get_function() const {
	return func;
}

Vector<StringName> VisualShaderNodeUVFunc::get_editable_properties() const {
	return { "function" };
}

void VisualShaderNodeUVFunc::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeUVFunc::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeUVFunc::get_function);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Panning,Scaling"), "set_function", "get_function");

	BIND_ENUM_VALUE(FUNC_PANNING);
	BIND_ENUM_VALUE(FUNC_SCALING);
	BIND_ENUM_VALUE(FUNC_MAX);
}

VisualShaderNodeUVFunc::VisualShaderNodeUVFunc() {
	set_input_port_default_value(1, Vector2(1.0, 1.0)); // scale
	set_input_port_default_value(2, Vector2()); // offset
}

VisualShaderNode::Shape VisualShaderNodeUVPolarCoord::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "uv" }, { PORT_TYPE_VECTOR_2D, "scale" }, { PORT_TYPE_SCALAR, "zoom strength" }, { PORT_TYPE_SCALAR, "repeat" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_2D, "uv" } };
	return { "UVPolarCoord", INPUTS, OUTPUTS };
}

bool VisualShaderNodeUVPolarCoord::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
		if (in_port_arg == 0) {
			return true;
		}
	}
	return false;
}

String VisualShaderNodeUVPolarCoord::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	{\n";

	String uv;
	if (in_input_vars[0].is_empty()) {
		if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
			uv = "UV";
		} else {
			uv = "vec2(0.0)";
		}
	} else {
		uv = vformat("%s", in_input_vars[0]);
	}
	String center = vformat("%s", in_input_vars[1]);
	String zoom = vformat("%s", in_input_vars[2]);
	String repeat = vformat("%s", in_input_vars[3]);

	if (in_mode == Shader::MODE_CANVAS_ITEM) {
		code += vformat("		vec2 __dir = %s - %s;\n", uv, center);
		code += "		float __radius = length(__dir) * 2.0;\n";
		code += "		float __angle = atan(__dir.y, __dir.x) * 1.0 / (PI * 2.0);\n";
		code += vformat("		%s = mod(vec2(__radius * %s, __angle * %s), 1.0);\n", in_output_vars[0], zoom, repeat);
	} else {
		code += vformat("		vec2 __dir = %s - %s;\n", uv, center);
		code += "		float __radius = length(__dir) * 2.0;\n";
		code += "		float __angle = atan(__dir.y, __dir.x) * 1.0 / (PI * 2.0);\n";
		code += vformat("		%s = vec2(__radius * %s, __angle * %s);\n", in_output_vars[0], zoom, repeat);
	}

	code += "	}\n";
	return code;
}

VisualShaderNodeUVPolarCoord::VisualShaderNodeUVPolarCoord() {
	set_input_port_default_value(1, Vector2(0.5, 0.5)); // center
	set_input_port_default_value(2, 1.0); // zoom
	set_input_port_default_value(3, 1.0); // repeat

	simple_decl = false;
}

VisualShaderNode::Shape VisualShaderNodeDotProduct::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "a" }, { PORT_TYPE_VECTOR_3D, "b" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "dot" } };
	return { "DotProduct", INPUTS, OUTPUTS };
}

String VisualShaderNodeDotProduct::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = dot(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
}

VisualShaderNodeDotProduct::VisualShaderNodeDotProduct() {
	set_input_port_default_value(0, Vector3());
	set_input_port_default_value(1, Vector3());
}

String VisualShaderNodeVectorLen::get_caption() const {
	return "VectorLen";
}

int VisualShaderNodeVectorLen::get_input_port_count() const {
	return 1;
}

String VisualShaderNodeVectorLen::get_input_port_name(int in_port_arg) const {
	return "";
}

int VisualShaderNodeVectorLen::get_output_port_count() const {
	return 1;
}

VisualShaderNodeVectorLen::PortType VisualShaderNodeVectorLen::get_output_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeVectorLen::get_output_port_name(int in_port_arg) const {
	return "length";
}

void VisualShaderNodeVectorLen::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	retype_input(*this, 0, zero_of(vector_type(in_op_type)));
	op_type = in_op_type;
	emit_changed();
}

String VisualShaderNodeVectorLen::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = length(" + in_input_vars[0] + ");\n";
}

VisualShaderNodeVectorLen::VisualShaderNodeVectorLen() {
	set_input_port_default_value(0, Vector3(0.0, 0.0, 0.0));
}

VisualShaderNode::Shape VisualShaderNodeDeterminant::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_TRANSFORM, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	return { "Determinant", INPUTS, OUTPUTS };
}

String VisualShaderNodeDeterminant::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = determinant(" + in_input_vars[0] + ");\n";
}

VisualShaderNodeDeterminant::VisualShaderNodeDeterminant() {
	set_input_port_default_value(0, Transform3D());
}

static VisualShaderNode::PortType derivative_func_value_type(int in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D };
	return TYPES[in_op_type];
}

String VisualShaderNodeDerivativeFunc::get_caption() const {
	return "DerivativeFunc";
}

int VisualShaderNodeDerivativeFunc::get_input_port_count() const {
	return 1;
}

VisualShaderNodeDerivativeFunc::PortType VisualShaderNodeDerivativeFunc::get_input_port_type(int in_port_arg) const {
	return derivative_func_value_type(op_type);
}

String VisualShaderNodeDerivativeFunc::get_input_port_name(int in_port_arg) const {
	return "p";
}

int VisualShaderNodeDerivativeFunc::get_output_port_count() const {
	return 1;
}

VisualShaderNodeDerivativeFunc::PortType VisualShaderNodeDerivativeFunc::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? derivative_func_value_type(op_type) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeDerivativeFunc::get_output_port_name(int in_port_arg) const {
	return "result";
}

String VisualShaderNodeDerivativeFunc::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *functions[FUNC_MAX] = {
		"fwidth$($)",
		"dFdx$($)",
		"dFdy$($)"
	};

	static const char *precisions[PRECISION_MAX] = {
		"",
		"Coarse",
		"Fine"
	};

	String code;
	if (OS::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
		code += "	" + in_output_vars[0] + " = " + String(functions[func]).replace_first("$", "").replace_first("$", in_input_vars[0]) + ";\n";
		return code;
	}

	code += "	" + in_output_vars[0] + " = " + String(functions[func]).replace_first("$", String(precisions[precision])).replace_first("$", in_input_vars[0]) + ";\n";
	return code;
}

String VisualShaderNodeDerivativeFunc::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	if (precision != PRECISION_NONE && OS::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
		String precision_str;
		switch (precision) {
			case PRECISION_COARSE: {
				precision_str = "Coarse";
			} break;
			case PRECISION_FINE: {
				precision_str = "Fine";
			} break;
			default: {
			} break;
		}

		return vformat(RTR("`%s` precision mode is not available for `gl_compatibility` profile.\nReverted to `None` precision."), precision_str);
	}

	return String();
}

void VisualShaderNodeDerivativeFunc::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	retype_input(*this, 0, zero_of(derivative_func_value_type(in_op_type)));
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeDerivativeFunc::OpType VisualShaderNodeDerivativeFunc::get_op_type() const {
	return op_type;
}

void VisualShaderNodeDerivativeFunc::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeDerivativeFunc::Function VisualShaderNodeDerivativeFunc::get_function() const {
	return func;
}

void VisualShaderNodeDerivativeFunc::set_precision(Precision in_precision) {
	RETURN_IF_BAD_INDEX(int(in_precision), int(PRECISION_MAX));
	if (precision == in_precision) {
		return;
	}
	precision = in_precision;
	emit_changed();
}

VisualShaderNodeDerivativeFunc::Precision VisualShaderNodeDerivativeFunc::get_precision() const {
	return precision;
}

Vector<StringName> VisualShaderNodeDerivativeFunc::get_editable_properties() const {
	return { "op_type", "function", "precision" };
}

void VisualShaderNodeDerivativeFunc::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "type"), &VisualShaderNodeDerivativeFunc::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeDerivativeFunc::get_op_type);

	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeDerivativeFunc::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeDerivativeFunc::get_function);

	ClassRegistry::bind_method(D_METHOD("set_precision", "precision"), &VisualShaderNodeDerivativeFunc::set_precision);
	ClassRegistry::bind_method(D_METHOD("get_precision"), &VisualShaderNodeDerivativeFunc::get_precision);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Scalar,Vector2,Vector3,Vector4"), "set_op_type", "get_op_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Sum,X,Y"), "set_function", "get_function");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "precision", PROPERTY_HINT_ENUM, "None,Coarse,Fine"), "set_precision", "get_precision");

	BIND_ENUM_VALUE(OP_TYPE_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_MAX);

	BIND_ENUM_VALUE(FUNC_SUM);
	BIND_ENUM_VALUE(FUNC_X);
	BIND_ENUM_VALUE(FUNC_Y);
	BIND_ENUM_VALUE(FUNC_MAX);

	BIND_ENUM_VALUE(PRECISION_NONE);
	BIND_ENUM_VALUE(PRECISION_COARSE);
	BIND_ENUM_VALUE(PRECISION_FINE);
	BIND_ENUM_VALUE(PRECISION_MAX);
}

VisualShaderNodeDerivativeFunc::VisualShaderNodeDerivativeFunc() {
	set_input_port_default_value(0, 0.0);
}

static VisualShaderNode::PortType clamp_value_type(int in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_SCALAR_INT, VisualShaderNode::PORT_TYPE_SCALAR_UINT, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D };
	return TYPES[in_op_type];
}

String VisualShaderNodeClamp::get_caption() const {
	return "Clamp";
}

int VisualShaderNodeClamp::get_input_port_count() const {
	return 3;
}

VisualShaderNodeClamp::PortType VisualShaderNodeClamp::get_input_port_type(int in_port_arg) const {
	return clamp_value_type(op_type);
}

String VisualShaderNodeClamp::get_input_port_name(int in_port_arg) const {
	if (in_port_arg == 0) {
		return "";
	} else if (in_port_arg == 1) {
		return "min";
	} else if (in_port_arg == 2) {
		return "max";
	}
	return "";
}

int VisualShaderNodeClamp::get_output_port_count() const {
	return 1;
}

VisualShaderNodeClamp::PortType VisualShaderNodeClamp::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? clamp_value_type(op_type) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeClamp::get_output_port_name(int in_port_arg) const {
	return "";
}

String VisualShaderNodeClamp::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = clamp(" + in_input_vars[0] + ", " + in_input_vars[1] + ", " + in_input_vars[2] + ");\n";
}

void VisualShaderNodeClamp::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	const Variant zero = zero_of(clamp_value_type(in_op_type));
	for (int i = 0; i < 3; i++) {
		retype_input(*this, i, zero);
	}
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeClamp::OpType VisualShaderNodeClamp::get_op_type() const {
	return op_type;
}

Vector<StringName> VisualShaderNodeClamp::get_editable_properties() const {
	return { "op_type" };
}

void VisualShaderNodeClamp::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "op_type"), &VisualShaderNodeClamp::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeClamp::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Float,Int,UInt,Vector2,Vector3,Vector4"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_FLOAT);
	BIND_ENUM_VALUE(OP_TYPE_INT);
	BIND_ENUM_VALUE(OP_TYPE_UINT);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

VisualShaderNodeClamp::VisualShaderNodeClamp() {
	set_input_port_default_value(0, 0.0);
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, 1.0);
}

String VisualShaderNodeFaceForward::get_caption() const {
	return "FaceForward";
}

int VisualShaderNodeFaceForward::get_input_port_count() const {
	return 3;
}

String VisualShaderNodeFaceForward::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "N";
		case 1:
			return "I";
		case 2:
			return "Nref";
		default:
			return "";
	}
}

int VisualShaderNodeFaceForward::get_output_port_count() const {
	return 1;
}

String VisualShaderNodeFaceForward::get_output_port_name(int in_port_arg) const {
	return "";
}

void VisualShaderNodeFaceForward::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	const Variant zero = zero_of(vector_type(in_op_type));
	retype_input(*this, 0, zero);
	retype_input(*this, 1, zero);
	retype_input(*this, 2, zero);
	op_type = in_op_type;
	emit_changed();
}

String VisualShaderNodeFaceForward::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = faceforward(" + in_input_vars[0] + ", " + in_input_vars[1] + ", " + in_input_vars[2] + ");\n";
}

VisualShaderNodeFaceForward::VisualShaderNodeFaceForward() {
	set_input_port_default_value(0, Vector3(0.0, 0.0, 0.0));
	set_input_port_default_value(1, Vector3(0.0, 0.0, 0.0));
	set_input_port_default_value(2, Vector3(0.0, 0.0, 0.0));
}

VisualShaderNode::Shape VisualShaderNodeOuterProduct::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "c" }, { PORT_TYPE_VECTOR_3D, "r" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_TRANSFORM, "" } };
	return { "OuterProduct", INPUTS, OUTPUTS };
}

String VisualShaderNodeOuterProduct::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = outerProduct(vec4(" + in_input_vars[0] + ", 0.0), vec4(" + in_input_vars[1] + ", 0.0));\n";
}

VisualShaderNodeOuterProduct::VisualShaderNodeOuterProduct() {
	set_input_port_default_value(0, Vector3(0.0, 0.0, 0.0));
	set_input_port_default_value(1, Vector3(0.0, 0.0, 0.0));
}

static VisualShaderNode::PortType step_value_type(int in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D, VisualShaderNode::PORT_TYPE_VECTOR_4D };
	return TYPES[in_op_type];
}

String VisualShaderNodeStep::get_caption() const {
	return "Step";
}

int VisualShaderNodeStep::get_input_port_count() const {
	return 2;
}

static VisualShaderNode::PortType step_input_type(VisualShaderNodeStep::OpType in_op_type, int in_port) {
	const bool scalar_form = in_op_type == VisualShaderNodeStep::OP_TYPE_VECTOR_2D_SCALAR || in_op_type == VisualShaderNodeStep::OP_TYPE_VECTOR_3D_SCALAR || in_op_type == VisualShaderNodeStep::OP_TYPE_VECTOR_4D_SCALAR;
	// Only x stays a vector.
	if (scalar_form && in_port != 1) {
		return VisualShaderNode::PORT_TYPE_SCALAR;
	}
	return step_value_type(in_op_type);
}

VisualShaderNodeStep::PortType VisualShaderNodeStep::get_input_port_type(int in_port_arg) const {
	return step_input_type(op_type, in_port_arg);
}

String VisualShaderNodeStep::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "edge";
		case 1:
			return "x";
	}
	return String();
}

int VisualShaderNodeStep::get_default_input_port(PortType in_type_arg) const {
	return 1;
}

int VisualShaderNodeStep::get_output_port_count() const {
	return 1;
}

VisualShaderNodeStep::PortType VisualShaderNodeStep::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? step_value_type(op_type) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeStep::get_output_port_name(int in_port_arg) const {
	return "";
}

void VisualShaderNodeStep::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	for (int i = 0; i < 2; i++) {
		retype_input(*this, i, zero_of(step_input_type(in_op_type, i)));
	}
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeStep::OpType VisualShaderNodeStep::get_op_type() const {
	return op_type;
}

String VisualShaderNodeStep::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = step(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
}

Vector<StringName> VisualShaderNodeStep::get_editable_properties() const {
	return { "op_type" };
}

void VisualShaderNodeStep::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "op_type"), &VisualShaderNodeStep::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeStep::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Scalar,Vector2,Vector2Scalar,Vector3,Vector3Scalar,Vector4,Vector4Scalar"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

VisualShaderNodeStep::VisualShaderNodeStep() {
	set_input_port_default_value(0, 0.0);
	set_input_port_default_value(1, 0.0);
}

static VisualShaderNode::PortType smooth_step_value_type(int in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D, VisualShaderNode::PORT_TYPE_VECTOR_4D };
	return TYPES[in_op_type];
}

String VisualShaderNodeSmoothStep::get_caption() const {
	return "SmoothStep";
}

int VisualShaderNodeSmoothStep::get_input_port_count() const {
	return 3;
}

static VisualShaderNode::PortType smooth_step_input_type(VisualShaderNodeSmoothStep::OpType in_op_type, int in_port) {
	const bool scalar_form = in_op_type == VisualShaderNodeSmoothStep::OP_TYPE_VECTOR_2D_SCALAR || in_op_type == VisualShaderNodeSmoothStep::OP_TYPE_VECTOR_3D_SCALAR || in_op_type == VisualShaderNodeSmoothStep::OP_TYPE_VECTOR_4D_SCALAR;
	// Only x stays a vector, so both edges are scalars.
	if (scalar_form && in_port != 2) {
		return VisualShaderNode::PORT_TYPE_SCALAR;
	}
	return smooth_step_value_type(in_op_type);
}

VisualShaderNodeSmoothStep::PortType VisualShaderNodeSmoothStep::get_input_port_type(int in_port_arg) const {
	return smooth_step_input_type(op_type, in_port_arg);
}

String VisualShaderNodeSmoothStep::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "edge0";
		case 1:
			return "edge1";
		case 2:
			return "x";
	}
	return String();
}

int VisualShaderNodeSmoothStep::get_default_input_port(PortType in_type_arg) const {
	return 2;
}

int VisualShaderNodeSmoothStep::get_output_port_count() const {
	return 1;
}

VisualShaderNodeSmoothStep::PortType VisualShaderNodeSmoothStep::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? smooth_step_value_type(op_type) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeSmoothStep::get_output_port_name(int in_port_arg) const {
	return "";
}

void VisualShaderNodeSmoothStep::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	for (int i = 0; i < 3; i++) {
		retype_input(*this, i, zero_of(smooth_step_input_type(in_op_type, i)));
	}
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeSmoothStep::OpType VisualShaderNodeSmoothStep::get_op_type() const {
	return op_type;
}

String VisualShaderNodeSmoothStep::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = smoothstep(" + in_input_vars[0] + ", " + in_input_vars[1] + ", " + in_input_vars[2] + ");\n";
}

Vector<StringName> VisualShaderNodeSmoothStep::get_editable_properties() const {
	return { "op_type" };
}

void VisualShaderNodeSmoothStep::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "op_type"), &VisualShaderNodeSmoothStep::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeSmoothStep::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Scalar,Vector2,Vector2Scalar,Vector3,Vector3Scalar,Vector4,Vector4Scalar"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

VisualShaderNodeSmoothStep::VisualShaderNodeSmoothStep() {
	set_input_port_default_value(0, 0.0); // edge0
	set_input_port_default_value(1, 1.0); // edge1
	set_input_port_default_value(2, 0.5); // x
}

String VisualShaderNodeVectorDistance::get_caption() const {
	return "Distance";
}

int VisualShaderNodeVectorDistance::get_input_port_count() const {
	return 2;
}

String VisualShaderNodeVectorDistance::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "a";
		case 1:
			return "b";
	}
	return String();
}

int VisualShaderNodeVectorDistance::get_output_port_count() const {
	return 1;
}

VisualShaderNodeVectorDistance::PortType VisualShaderNodeVectorDistance::get_output_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeVectorDistance::get_output_port_name(int in_port_arg) const {
	return "";
}

void VisualShaderNodeVectorDistance::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	const Variant zero = zero_of(vector_type(in_op_type));
	retype_input(*this, 0, zero);
	retype_input(*this, 1, zero);
	op_type = in_op_type;
	emit_changed();
}

String VisualShaderNodeVectorDistance::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = distance(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
}

VisualShaderNodeVectorDistance::VisualShaderNodeVectorDistance() {
	set_input_port_default_value(0, Vector3(0.0, 0.0, 0.0)); // a
	set_input_port_default_value(1, Vector3(0.0, 0.0, 0.0)); // b
}

String VisualShaderNodeVectorRefract::get_caption() const {
	return "Refract";
}

int VisualShaderNodeVectorRefract::get_input_port_count() const {
	return 3;
}

String VisualShaderNodeVectorRefract::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "I";
		case 1:
			return "N";
		case 2:
			return "eta";
	}
	return String();
}

VisualShaderNodeVectorRefract::PortType VisualShaderNodeVectorRefract::get_input_port_type(int in_port_arg) const {
	// The third input is the refraction index.
	return in_port_arg == 2 ? PORT_TYPE_SCALAR : vector_type(op_type);
}

int VisualShaderNodeVectorRefract::get_output_port_count() const {
	return 1;
}

String VisualShaderNodeVectorRefract::get_output_port_name(int in_port_arg) const {
	return "";
}

String VisualShaderNodeVectorRefract::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = refract(" + in_input_vars[0] + ", " + in_input_vars[1] + ", " + in_input_vars[2] + ");\n";
}

void VisualShaderNodeVectorRefract::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	const Variant zero = zero_of(vector_type(in_op_type));
	retype_input(*this, 0, zero);
	retype_input(*this, 1, zero);
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeVectorRefract::VisualShaderNodeVectorRefract() {
	set_input_port_default_value(0, Vector3(0.0, 0.0, 0.0));
	set_input_port_default_value(1, Vector3(0.0, 0.0, 0.0));
	set_input_port_default_value(2, 0.0);
}

static VisualShaderNode::PortType mix_value_type(int in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D, VisualShaderNode::PORT_TYPE_VECTOR_4D };
	return TYPES[in_op_type];
}

String VisualShaderNodeMix::get_caption() const {
	return "Mix";
}

int VisualShaderNodeMix::get_input_port_count() const {
	return 3;
}

static VisualShaderNode::PortType mix_input_type(VisualShaderNodeMix::OpType in_op_type, int in_port) {
	const bool scalar_form = in_op_type == VisualShaderNodeMix::OP_TYPE_VECTOR_2D_SCALAR || in_op_type == VisualShaderNodeMix::OP_TYPE_VECTOR_3D_SCALAR || in_op_type == VisualShaderNodeMix::OP_TYPE_VECTOR_4D_SCALAR;
	// Only the weight becomes a scalar.
	if (scalar_form && in_port == 2) {
		return VisualShaderNode::PORT_TYPE_SCALAR;
	}
	return mix_value_type(in_op_type);
}

VisualShaderNodeMix::PortType VisualShaderNodeMix::get_input_port_type(int in_port_arg) const {
	return mix_input_type(op_type, in_port_arg);
}

String VisualShaderNodeMix::get_input_port_name(int in_port_arg) const {
	if (in_port_arg == 0) {
		return "a";
	} else if (in_port_arg == 1) {
		return "b";
	} else {
		return "weight";
	}
}

int VisualShaderNodeMix::get_output_port_count() const {
	return 1;
}

VisualShaderNodeMix::PortType VisualShaderNodeMix::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? mix_value_type(op_type) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeMix::get_output_port_name(int in_port_arg) const {
	return "mix";
}

void VisualShaderNodeMix::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	for (int i = 0; i < 3; i++) {
		retype_input(*this, i, zero_of(mix_input_type(in_op_type, i)));
	}
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeMix::OpType VisualShaderNodeMix::get_op_type() const {
	return op_type;
}

String VisualShaderNodeMix::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = mix(" + in_input_vars[0] + ", " + in_input_vars[1] + ", " + in_input_vars[2] + ");\n";
}

Vector<StringName> VisualShaderNodeMix::get_editable_properties() const {
	return { "op_type" };
}

void VisualShaderNodeMix::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "op_type"), &VisualShaderNodeMix::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeMix::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Scalar,Vector2,Vector2Scalar,Vector3,Vector3Scalar,Vector4,Vector4Scalar"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

VisualShaderNodeMix::VisualShaderNodeMix() {
	set_input_port_default_value(0, 0.0); // a
	set_input_port_default_value(1, 1.0); // b
	set_input_port_default_value(2, 0.5); // weight
}

String VisualShaderNodeVectorCompose::get_caption() const {
	return "VectorCompose";
}

int VisualShaderNodeVectorCompose::get_input_port_count() const {
	switch (op_type) {
		case OP_TYPE_VECTOR_2D:
			return 2;
		case OP_TYPE_VECTOR_3D:
			return 3;
		case OP_TYPE_VECTOR_4D:
			return 4;
		default:
			break;
	}
	return 0;
}

VisualShaderNodeVectorCompose::PortType VisualShaderNodeVectorCompose::get_input_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeVectorCompose::get_input_port_name(int in_port_arg) const {
	switch (op_type) {
		case OP_TYPE_VECTOR_2D: {
			switch (in_port_arg) {
				case 0:
					return "x";
				case 1:
					return "y";
			}
		} break;
		case OP_TYPE_VECTOR_3D: {
			switch (in_port_arg) {
				case 0:
					return "x";
				case 1:
					return "y";
				case 2:
					return "z";
			}
		} break;
		case OP_TYPE_VECTOR_4D: {
			switch (in_port_arg) {
				case 0:
					return "x";
				case 1:
					return "y";
				case 2:
					return "z";
				case 3:
					return "w";
			}
		} break;
		default:
			break;
	}
	return String();
}

int VisualShaderNodeVectorCompose::get_output_port_count() const {
	return 1;
}

String VisualShaderNodeVectorCompose::get_output_port_name(int in_port_arg) const {
	return "vec";
}

void VisualShaderNodeVectorCompose::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	// Every component stays a number. Writing it back drops any other type it held.
	const int components = int(in_op_type) + 2;
	for (int i = 0; i < components; i++) {
		set_input_port_default_value(i, float(get_input_port_default_value(i)));
	}
	op_type = in_op_type;
	emit_changed();
}

String VisualShaderNodeVectorCompose::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	switch (op_type) {
		case OP_TYPE_VECTOR_2D: {
			code += "	" + in_output_vars[0] + " = vec2(" + in_input_vars[0] + ", " + in_input_vars[1] + ");\n";
		} break;
		case OP_TYPE_VECTOR_3D: {
			code += "	" + in_output_vars[0] + " = vec3(" + in_input_vars[0] + ", " + in_input_vars[1] + ", " + in_input_vars[2] + ");\n";
		} break;
		case OP_TYPE_VECTOR_4D: {
			code += "	" + in_output_vars[0] + " = vec4(" + in_input_vars[0] + ", " + in_input_vars[1] + ", " + in_input_vars[2] + ", " + in_input_vars[3] + ");\n";
		} break;
		default:
			break;
	}
	return code;
}

VisualShaderNodeVectorCompose::VisualShaderNodeVectorCompose() {
	set_input_port_default_value(0, 0.0);
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, 0.0);
}

VisualShaderNode::Shape VisualShaderNodeTransformCompose::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "x" }, { PORT_TYPE_VECTOR_3D, "y" }, { PORT_TYPE_VECTOR_3D, "z" }, { PORT_TYPE_VECTOR_3D, "origin" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_TRANSFORM, "xform" } };
	return { "TransformCompose", INPUTS, OUTPUTS };
}

String VisualShaderNodeTransformCompose::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = mat4(vec4(" + in_input_vars[0] + ", 0.0), vec4(" + in_input_vars[1] + ", 0.0), vec4(" + in_input_vars[2] + ", 0.0), vec4(" + in_input_vars[3] + ", 1.0));\n";
}

VisualShaderNodeTransformCompose::VisualShaderNodeTransformCompose() {
	set_input_port_default_value(0, Vector3());
	set_input_port_default_value(1, Vector3());
	set_input_port_default_value(2, Vector3());
	set_input_port_default_value(3, Vector3());
}

String VisualShaderNodeVectorDecompose::get_caption() const {
	return "VectorDecompose";
}

int VisualShaderNodeVectorDecompose::get_input_port_count() const {
	return 1;
}

String VisualShaderNodeVectorDecompose::get_input_port_name(int in_port_arg) const {
	return "vec";
}

int VisualShaderNodeVectorDecompose::get_output_port_count() const {
	switch (op_type) {
		case OP_TYPE_VECTOR_2D:
			return 2;
		case OP_TYPE_VECTOR_3D:
			return 3;
		case OP_TYPE_VECTOR_4D:
			return 4;
		default:
			break;
	}
	return 0;
}

VisualShaderNodeVectorDecompose::PortType VisualShaderNodeVectorDecompose::get_output_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeVectorDecompose::get_output_port_name(int in_port_arg) const {
	switch (op_type) {
		case OP_TYPE_VECTOR_2D: {
			switch (in_port_arg) {
				case 0:
					return "x";
				case 1:
					return "y";
			}
		} break;
		case OP_TYPE_VECTOR_3D: {
			switch (in_port_arg) {
				case 0:
					return "x";
				case 1:
					return "y";
				case 2:
					return "z";
			}
		} break;
		case OP_TYPE_VECTOR_4D: {
			switch (in_port_arg) {
				case 0:
					return "x";
				case 1:
					return "y";
				case 2:
					return "z";
				case 3:
					return "w";
			}
		} break;
		default:
			break;
	}
	return String();
}

void VisualShaderNodeVectorDecompose::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	retype_input(*this, 0, zero_of(vector_type(in_op_type)));
	op_type = in_op_type;
	emit_changed();
}

String VisualShaderNodeVectorDecompose::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	switch (op_type) {
		case OP_TYPE_VECTOR_2D: {
			code += "	" + in_output_vars[0] + " = " + in_input_vars[0] + ".x;\n";
			code += "	" + in_output_vars[1] + " = " + in_input_vars[0] + ".y;\n";
		} break;
		case OP_TYPE_VECTOR_3D: {
			code += "	" + in_output_vars[0] + " = " + in_input_vars[0] + ".x;\n";
			code += "	" + in_output_vars[1] + " = " + in_input_vars[0] + ".y;\n";
			code += "	" + in_output_vars[2] + " = " + in_input_vars[0] + ".z;\n";
		} break;
		case OP_TYPE_VECTOR_4D: {
			code += "	" + in_output_vars[0] + " = " + in_input_vars[0] + ".x;\n";
			code += "	" + in_output_vars[1] + " = " + in_input_vars[0] + ".y;\n";
			code += "	" + in_output_vars[2] + " = " + in_input_vars[0] + ".z;\n";
			code += "	" + in_output_vars[3] + " = " + in_input_vars[0] + ".w;\n";
		} break;
		default:
			break;
	}
	return code;
}

VisualShaderNodeVectorDecompose::VisualShaderNodeVectorDecompose() {
	set_input_port_default_value(0, Vector3(0.0, 0.0, 0.0));
}

String VisualShaderNodeTransformDecompose::get_caption() const {
	return "TransformDecompose";
}

int VisualShaderNodeTransformDecompose::get_input_port_count() const {
	return 1;
}

VisualShaderNodeTransformDecompose::PortType VisualShaderNodeTransformDecompose::get_input_port_type(int in_port_arg) const {
	return PORT_TYPE_TRANSFORM;
}

String VisualShaderNodeTransformDecompose::get_input_port_name(int in_port_arg) const {
	return "xform";
}

int VisualShaderNodeTransformDecompose::get_output_port_count() const {
	return 4;
}

VisualShaderNodeTransformDecompose::PortType VisualShaderNodeTransformDecompose::get_output_port_type(int in_port_arg) const {
	return PORT_TYPE_VECTOR_3D;
}

String VisualShaderNodeTransformDecompose::get_output_port_name(int in_port_arg) const {
	if (in_port_arg == 0) {
		return "x";
	} else if (in_port_arg == 1) {
		return "y";
	} else if (in_port_arg == 2) {
		return "z";
	} else {
		return "origin";
	}
}

String VisualShaderNodeTransformDecompose::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	" + in_output_vars[0] + " = " + in_input_vars[0] + "[0].xyz;\n";
	code += "	" + in_output_vars[1] + " = " + in_input_vars[0] + "[1].xyz;\n";
	code += "	" + in_output_vars[2] + " = " + in_input_vars[0] + "[2].xyz;\n";
	code += "	" + in_output_vars[3] + " = " + in_input_vars[0] + "[3].xyz;\n";
	return code;
}

VisualShaderNodeTransformDecompose::VisualShaderNodeTransformDecompose() {
	set_input_port_default_value(0, Transform3D());
}

VisualShaderNode::Shape VisualShaderNodeFloatParameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	return { "FloatParameter", {}, OUTPUTS };
}

String VisualShaderNodeFloatParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String range;
	if (hint == HINT_RANGE) {
		range = " : hint_range(" + rtos(hint_range_min) + ", " + rtos(hint_range_max) + ")";
	} else if (hint == HINT_RANGE_STEP) {
		range = " : hint_range(" + rtos(hint_range_min) + ", " + rtos(hint_range_max) + ", " + rtos(hint_range_step) + ")";
	}
	String rest = range + _instance_index_hint(!range.is_empty());
	if (default_value_enabled) {
		rest += " = " + rtos(default_value);
	}
	return _declare_uniform("float", rest);
}

String VisualShaderNodeFloatParameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

bool VisualShaderNodeFloatParameter::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeFloatParameter::is_use_prop_slots() const {
	return true;
}

void VisualShaderNodeFloatParameter::set_hint(Hint in_hint) {
	RETURN_IF_BAD_INDEX(int(in_hint), int(HINT_MAX));
	if (hint == in_hint) {
		return;
	}
	hint = in_hint;
	emit_changed();
}

VisualShaderNodeFloatParameter::Hint VisualShaderNodeFloatParameter::get_hint() const {
	return hint;
}

void VisualShaderNodeFloatParameter::set_min(float in_value) {
	if (Math::is_equal_approx(hint_range_min, in_value)) {
		return;
	}
	hint_range_min = in_value;
	emit_changed();
}

float VisualShaderNodeFloatParameter::get_min() const {
	return hint_range_min;
}

void VisualShaderNodeFloatParameter::set_max(float in_value) {
	if (Math::is_equal_approx(hint_range_max, in_value)) {
		return;
	}
	hint_range_max = in_value;
	emit_changed();
}

float VisualShaderNodeFloatParameter::get_max() const {
	return hint_range_max;
}

void VisualShaderNodeFloatParameter::set_step(float in_value) {
	if (Math::is_equal_approx(hint_range_step, in_value)) {
		return;
	}
	hint_range_step = in_value;
	emit_changed();
}

float VisualShaderNodeFloatParameter::get_step() const {
	return hint_range_step;
}

void VisualShaderNodeFloatParameter::set_default_value_enabled(bool in_enabled) {
	if (default_value_enabled == in_enabled) {
		return;
	}
	default_value_enabled = in_enabled;
	emit_changed();
}

bool VisualShaderNodeFloatParameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeFloatParameter::set_default_value(float in_value) {
	if (Math::is_equal_approx(default_value, in_value)) {
		return;
	}
	default_value = in_value;
	emit_changed();
}

float VisualShaderNodeFloatParameter::get_default_value() const {
	return default_value;
}

void VisualShaderNodeFloatParameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_hint", "hint"), &VisualShaderNodeFloatParameter::set_hint);
	ClassRegistry::bind_method(D_METHOD("get_hint"), &VisualShaderNodeFloatParameter::get_hint);

	ClassRegistry::bind_method(D_METHOD("set_min", "value"), &VisualShaderNodeFloatParameter::set_min);
	ClassRegistry::bind_method(D_METHOD("get_min"), &VisualShaderNodeFloatParameter::get_min);

	ClassRegistry::bind_method(D_METHOD("set_max", "value"), &VisualShaderNodeFloatParameter::set_max);
	ClassRegistry::bind_method(D_METHOD("get_max"), &VisualShaderNodeFloatParameter::get_max);

	ClassRegistry::bind_method(D_METHOD("set_step", "value"), &VisualShaderNodeFloatParameter::set_step);
	ClassRegistry::bind_method(D_METHOD("get_step"), &VisualShaderNodeFloatParameter::get_step);

	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeFloatParameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeFloatParameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeFloatParameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeFloatParameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "hint", PROPERTY_HINT_ENUM, "None,Range,Range+Step"), "set_hint", "get_hint");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min"), "set_min", "get_min");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max"), "set_max", "get_max");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "step"), "set_step", "get_step");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "default_value"), "set_default_value", "get_default_value");

	BIND_ENUM_VALUE(HINT_NONE);
	BIND_ENUM_VALUE(HINT_RANGE);
	BIND_ENUM_VALUE(HINT_RANGE_STEP);
	BIND_ENUM_VALUE(HINT_MAX);
}

bool VisualShaderNodeFloatParameter::is_qualifier_supported(Qualifier in_qual) const {
	return true; // all qualifiers are supported
}

bool VisualShaderNodeFloatParameter::is_convertible_to_constant() const {
	return true; // conversion is allowed
}

Vector<StringName> VisualShaderNodeFloatParameter::get_editable_properties() const {
	Vector<StringName> props = VisualShaderNodeParameter::get_editable_properties();
	props.push_back("hint");
	if (hint == HINT_RANGE || hint == HINT_RANGE_STEP) {
		props.push_back("min");
		props.push_back("max");
	}
	if (hint == HINT_RANGE_STEP) {
		props.push_back("step");
	}
	props.push_back("default_value_enabled");
	if (default_value_enabled) {
		props.push_back("default_value");
	}
	return props;
}

VisualShaderNode::Shape VisualShaderNodeIntParameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR_INT, "" } };
	return { "IntParameter", {}, OUTPUTS };
}

String VisualShaderNodeIntParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String range;
	if (hint == HINT_RANGE) {
		range = " : hint_range(" + itos(hint_range_min) + ", " + itos(hint_range_max) + ")";
	} else if (hint == HINT_RANGE_STEP) {
		range = " : hint_range(" + itos(hint_range_min) + ", " + itos(hint_range_max) + ", " + itos(hint_range_step) + ")";
	} else if (hint == HINT_ENUM) {
		Vector<String> quoted;
		for (const String &entry : hint_enum_names) {
			quoted.push_back("\"" + entry.c_escape() + "\"");
		}
		range = " : hint_enum(" + String(", ").join(quoted) + ")";
	}
	String rest = range + _instance_index_hint(!range.is_empty());
	if (default_value_enabled) {
		rest += " = " + itos(default_value);
	}
	return _declare_uniform("int", rest);
}

String VisualShaderNodeIntParameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

bool VisualShaderNodeIntParameter::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeIntParameter::is_use_prop_slots() const {
	return true;
}

void VisualShaderNodeIntParameter::set_hint(Hint in_hint) {
	RETURN_IF_BAD_INDEX(int(in_hint), int(HINT_MAX));
	if (hint == in_hint) {
		return;
	}
	hint = in_hint;
	emit_changed();
}

VisualShaderNodeIntParameter::Hint VisualShaderNodeIntParameter::get_hint() const {
	return hint;
}

void VisualShaderNodeIntParameter::set_min(int in_value) {
	if (hint_range_min == in_value) {
		return;
	}
	hint_range_min = in_value;
	emit_changed();
}

int VisualShaderNodeIntParameter::get_min() const {
	return hint_range_min;
}

void VisualShaderNodeIntParameter::set_max(int in_value) {
	if (hint_range_max == in_value) {
		return;
	}
	hint_range_max = in_value;
	emit_changed();
}

int VisualShaderNodeIntParameter::get_max() const {
	return hint_range_max;
}

void VisualShaderNodeIntParameter::set_step(int in_value) {
	if (hint_range_step == in_value) {
		return;
	}
	hint_range_step = in_value;
	emit_changed();
}

int VisualShaderNodeIntParameter::get_step() const {
	return hint_range_step;
}

void VisualShaderNodeIntParameter::set_enum_names(const PackedStringArray &in_names) {
	if (hint_enum_names == in_names) {
		return;
	}
	hint_enum_names = in_names;
	emit_changed();
}

PackedStringArray VisualShaderNodeIntParameter::get_enum_names() const {
	return hint_enum_names;
}

void VisualShaderNodeIntParameter::set_default_value_enabled(bool in_default_value_enabled) {
	if (default_value_enabled == in_default_value_enabled) {
		return;
	}
	default_value_enabled = in_default_value_enabled;
	emit_changed();
}

bool VisualShaderNodeIntParameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeIntParameter::set_default_value(int in_default_value) {
	if (default_value == in_default_value) {
		return;
	}
	default_value = in_default_value;
	emit_changed();
}

int VisualShaderNodeIntParameter::get_default_value() const {
	return default_value;
}

void VisualShaderNodeIntParameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_hint", "hint"), &VisualShaderNodeIntParameter::set_hint);
	ClassRegistry::bind_method(D_METHOD("get_hint"), &VisualShaderNodeIntParameter::get_hint);

	ClassRegistry::bind_method(D_METHOD("set_min", "value"), &VisualShaderNodeIntParameter::set_min);
	ClassRegistry::bind_method(D_METHOD("get_min"), &VisualShaderNodeIntParameter::get_min);

	ClassRegistry::bind_method(D_METHOD("set_max", "value"), &VisualShaderNodeIntParameter::set_max);
	ClassRegistry::bind_method(D_METHOD("get_max"), &VisualShaderNodeIntParameter::get_max);

	ClassRegistry::bind_method(D_METHOD("set_step", "value"), &VisualShaderNodeIntParameter::set_step);
	ClassRegistry::bind_method(D_METHOD("get_step"), &VisualShaderNodeIntParameter::get_step);

	ClassRegistry::bind_method(D_METHOD("set_enum_names", "names"), &VisualShaderNodeIntParameter::set_enum_names);
	ClassRegistry::bind_method(D_METHOD("get_enum_names"), &VisualShaderNodeIntParameter::get_enum_names);

	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeIntParameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeIntParameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeIntParameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeIntParameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "hint", PROPERTY_HINT_ENUM, "None,Range,Range + Step,Enum"), "set_hint", "get_hint");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "min"), "set_min", "get_min");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max"), "set_max", "get_max");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "step"), "set_step", "get_step");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "enum_names"), "set_enum_names", "get_enum_names");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "default_value"), "set_default_value", "get_default_value");

	BIND_ENUM_VALUE(HINT_NONE);
	BIND_ENUM_VALUE(HINT_RANGE);
	BIND_ENUM_VALUE(HINT_RANGE_STEP);
	BIND_ENUM_VALUE(HINT_ENUM);
	BIND_ENUM_VALUE(HINT_MAX);
}

bool VisualShaderNodeIntParameter::is_qualifier_supported(Qualifier in_qual) const {
	return true; // all qualifiers are supported
}

bool VisualShaderNodeIntParameter::is_convertible_to_constant() const {
	return true; // conversion is allowed
}

Vector<StringName> VisualShaderNodeIntParameter::get_editable_properties() const {
	Vector<StringName> props = VisualShaderNodeParameter::get_editable_properties();
	props.push_back("hint");
	if (hint == HINT_RANGE || hint == HINT_RANGE_STEP) {
		props.push_back("min");
		props.push_back("max");
	}
	if (hint == HINT_RANGE_STEP) {
		props.push_back("step");
	}
	if (hint == HINT_ENUM) {
		props.push_back("enum_names");
	}
	props.push_back("default_value_enabled");
	if (default_value_enabled) {
		props.push_back("default_value");
	}
	return props;
}

VisualShaderNode::Shape VisualShaderNodeUIntParameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR_UINT, "" } };
	return { "UIntParameter", {}, OUTPUTS };
}

String VisualShaderNodeUIntParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String rest = _instance_index_hint(false);
	if (default_value_enabled) {
		rest += " = " + itos(default_value);
	}
	return _declare_uniform("uint", rest);
}

String VisualShaderNodeUIntParameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

bool VisualShaderNodeUIntParameter::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeUIntParameter::is_use_prop_slots() const {
	return true;
}

void VisualShaderNodeUIntParameter::set_default_value_enabled(bool in_default_value_enabled) {
	if (default_value_enabled == in_default_value_enabled) {
		return;
	}
	default_value_enabled = in_default_value_enabled;
	emit_changed();
}

bool VisualShaderNodeUIntParameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeUIntParameter::set_default_value(int in_default_value) {
	if (default_value == in_default_value) {
		return;
	}
	default_value = in_default_value;
	emit_changed();
}

int VisualShaderNodeUIntParameter::get_default_value() const {
	return default_value;
}

void VisualShaderNodeUIntParameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeUIntParameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeUIntParameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeUIntParameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeUIntParameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "default_value"), "set_default_value", "get_default_value");
}

bool VisualShaderNodeUIntParameter::is_qualifier_supported(Qualifier in_qual) const {
	return true; // All qualifiers are supported.
}

bool VisualShaderNodeUIntParameter::is_convertible_to_constant() const {
	return true; // Conversion is allowed.
}

Vector<StringName> VisualShaderNodeUIntParameter::get_editable_properties() const {
	return with_default_value(VisualShaderNodeParameter::get_editable_properties(), default_value_enabled);
}

VisualShaderNode::Shape VisualShaderNodeBooleanParameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_BOOLEAN, "" } };
	return { "BooleanParameter", {}, OUTPUTS };
}

void VisualShaderNodeBooleanParameter::set_default_value_enabled(bool in_default_value_enabled) {
	if (default_value_enabled == in_default_value_enabled) {
		return;
	}
	default_value_enabled = in_default_value_enabled;
	emit_changed();
}

bool VisualShaderNodeBooleanParameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeBooleanParameter::set_default_value(bool in_default_value) {
	if (default_value == in_default_value) {
		return;
	}
	default_value = in_default_value;
	emit_changed();
}

bool VisualShaderNodeBooleanParameter::get_default_value() const {
	return default_value;
}

String VisualShaderNodeBooleanParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String rest = _instance_index_hint(false);
	if (default_value_enabled) {
		rest += default_value ? " = true" : " = false";
	}
	return _declare_uniform("bool", rest);
}

String VisualShaderNodeBooleanParameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

bool VisualShaderNodeBooleanParameter::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeBooleanParameter::is_use_prop_slots() const {
	return true;
}

void VisualShaderNodeBooleanParameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeBooleanParameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeBooleanParameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeBooleanParameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeBooleanParameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value"), "set_default_value", "get_default_value");
}

bool VisualShaderNodeBooleanParameter::is_qualifier_supported(Qualifier in_qual) const {
	return true; // all qualifiers are supported
}

bool VisualShaderNodeBooleanParameter::is_convertible_to_constant() const {
	return true; // conversion is allowed
}

Vector<StringName> VisualShaderNodeBooleanParameter::get_editable_properties() const {
	return with_default_value(VisualShaderNodeParameter::get_editable_properties(), default_value_enabled);
}

VisualShaderNode::Shape VisualShaderNodeColorParameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_4D, "color" } };
	return { "ColorParameter", {}, OUTPUTS };
}

void VisualShaderNodeColorParameter::set_default_value_enabled(bool in_enabled) {
	if (default_value_enabled == in_enabled) {
		return;
	}
	default_value_enabled = in_enabled;
	emit_changed();
}

bool VisualShaderNodeColorParameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeColorParameter::set_default_value(const Color &in_value) {
	if (default_value.is_equal_approx(in_value)) {
		return;
	}
	default_value = in_value;
	emit_changed();
}

Color VisualShaderNodeColorParameter::get_default_value() const {
	return default_value;
}

String VisualShaderNodeColorParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String rest = " : source_color" + _instance_index_hint(true);
	if (default_value_enabled) {
		rest += vformat(" = vec4(%.6f, %.6f, %.6f, %.6f)", default_value.r, default_value.g, default_value.b, default_value.a);
	}
	return _declare_uniform("vec4", rest);
}

String VisualShaderNodeColorParameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

bool VisualShaderNodeColorParameter::is_show_prop_names() const {
	return true;
}

void VisualShaderNodeColorParameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeColorParameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeColorParameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeColorParameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeColorParameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "default_value"), "set_default_value", "get_default_value");
}

bool VisualShaderNodeColorParameter::is_qualifier_supported(Qualifier in_qual) const {
	return true; // all qualifiers are supported
}

bool VisualShaderNodeColorParameter::is_convertible_to_constant() const {
	return true; // conversion is allowed
}

Vector<StringName> VisualShaderNodeColorParameter::get_editable_properties() const {
	return with_default_value(VisualShaderNodeParameter::get_editable_properties(), default_value_enabled);
}

VisualShaderNode::Shape VisualShaderNodeVec2Parameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_2D, "vector" } };
	return { "Vector2Parameter", {}, OUTPUTS };
}

void VisualShaderNodeVec2Parameter::set_default_value_enabled(bool in_enabled) {
	default_value_enabled = in_enabled;
	emit_changed();
}

bool VisualShaderNodeVec2Parameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeVec2Parameter::set_default_value(const Vector2 &in_value) {
	default_value = in_value;
	emit_changed();
}

Vector2 VisualShaderNodeVec2Parameter::get_default_value() const {
	return default_value;
}

String VisualShaderNodeVec2Parameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String rest = _instance_index_hint(false);
	if (default_value_enabled) {
		rest += vformat(" = vec2(%.6f, %.6f)", default_value.x, default_value.y);
	}
	return _declare_uniform("vec2", rest);
}

String VisualShaderNodeVec2Parameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

void VisualShaderNodeVec2Parameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeVec2Parameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeVec2Parameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeVec2Parameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeVec2Parameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "default_value"), "set_default_value", "get_default_value");
}

bool VisualShaderNodeVec2Parameter::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeVec2Parameter::is_use_prop_slots() const {
	return true;
}

bool VisualShaderNodeVec2Parameter::is_qualifier_supported(Qualifier in_qual) const {
	return true; // all qualifiers are supported
}

bool VisualShaderNodeVec2Parameter::is_convertible_to_constant() const {
	return true; // conversion is allowed
}

Vector<StringName> VisualShaderNodeVec2Parameter::get_editable_properties() const {
	return with_default_value(VisualShaderNodeParameter::get_editable_properties(), default_value_enabled);
}

VisualShaderNode::Shape VisualShaderNodeVec3Parameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "vector" } };
	return { "Vector3Parameter", {}, OUTPUTS };
}

void VisualShaderNodeVec3Parameter::set_default_value_enabled(bool in_enabled) {
	default_value_enabled = in_enabled;
	emit_changed();
}

bool VisualShaderNodeVec3Parameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeVec3Parameter::set_default_value(const Vector3 &in_value) {
	default_value = in_value;
	emit_changed();
}

Vector3 VisualShaderNodeVec3Parameter::get_default_value() const {
	return default_value;
}

String VisualShaderNodeVec3Parameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String rest = _instance_index_hint(false);
	if (default_value_enabled) {
		rest += vformat(" = vec3(%.6f, %.6f, %.6f)", default_value.x, default_value.y, default_value.z);
	}
	return _declare_uniform("vec3", rest);
}

String VisualShaderNodeVec3Parameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

void VisualShaderNodeVec3Parameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeVec3Parameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeVec3Parameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeVec3Parameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeVec3Parameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "default_value"), "set_default_value", "get_default_value");
}

bool VisualShaderNodeVec3Parameter::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeVec3Parameter::is_use_prop_slots() const {
	return true;
}

bool VisualShaderNodeVec3Parameter::is_qualifier_supported(Qualifier in_qual) const {
	return true; // all qualifiers are supported
}

bool VisualShaderNodeVec3Parameter::is_convertible_to_constant() const {
	return true; // conversion is allowed
}

Vector<StringName> VisualShaderNodeVec3Parameter::get_editable_properties() const {
	return with_default_value(VisualShaderNodeParameter::get_editable_properties(), default_value_enabled);
}

VisualShaderNode::Shape VisualShaderNodeVec4Parameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_4D, "vector" } };
	return { "Vector4Parameter", {}, OUTPUTS };
}

void VisualShaderNodeVec4Parameter::set_default_value_enabled(bool in_enabled) {
	default_value_enabled = in_enabled;
	emit_changed();
}

bool VisualShaderNodeVec4Parameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeVec4Parameter::set_default_value(const Vector4 &in_value) {
	default_value = in_value;
	emit_changed();
}

Vector4 VisualShaderNodeVec4Parameter::get_default_value() const {
	return default_value;
}

String VisualShaderNodeVec4Parameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String rest = _instance_index_hint(false);
	if (default_value_enabled) {
		rest += vformat(" = vec4(%.6f, %.6f, %.6f, %.6f)", default_value.x, default_value.y, default_value.z, default_value.w);
	}
	return _declare_uniform("vec4", rest);
}

String VisualShaderNodeVec4Parameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

void VisualShaderNodeVec4Parameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeVec4Parameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeVec4Parameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeVec4Parameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeVec4Parameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR4, "default_value"), "set_default_value", "get_default_value");
}

bool VisualShaderNodeVec4Parameter::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeVec4Parameter::is_use_prop_slots() const {
	return true;
}

bool VisualShaderNodeVec4Parameter::is_qualifier_supported(Qualifier in_qual) const {
	return true; // All qualifiers are supported.
}

bool VisualShaderNodeVec4Parameter::is_convertible_to_constant() const {
	return true; // Conversion is allowed.
}

Vector<StringName> VisualShaderNodeVec4Parameter::get_editable_properties() const {
	return with_default_value(VisualShaderNodeParameter::get_editable_properties(), default_value_enabled);
}

VisualShaderNode::Shape VisualShaderNodeTransformParameter::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_TRANSFORM, "" } };
	return { "TransformParameter", {}, OUTPUTS };
}

void VisualShaderNodeTransformParameter::set_default_value_enabled(bool in_enabled) {
	default_value_enabled = in_enabled;
	emit_changed();
}

bool VisualShaderNodeTransformParameter::is_default_value_enabled() const {
	return default_value_enabled;
}

void VisualShaderNodeTransformParameter::set_default_value(const Transform3D &in_value) {
	default_value = in_value;
	emit_changed();
}

Transform3D VisualShaderNodeTransformParameter::get_default_value() const {
	return default_value;
}

String VisualShaderNodeTransformParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String rest;
	if (default_value_enabled) {
		Vector3 row0 = default_value.basis.rows[0];
		Vector3 row1 = default_value.basis.rows[1];
		Vector3 row2 = default_value.basis.rows[2];
		Vector3 origin = default_value.origin;
		rest = " = mat4(" + vformat("vec4(%.6f, %.6f, %.6f, 0.0)", row0.x, row0.y, row0.z) + vformat(", vec4(%.6f, %.6f, %.6f, 0.0)", row1.x, row1.y, row1.z) + vformat(", vec4(%.6f, %.6f, %.6f, 0.0)", row2.x, row2.y, row2.z) + vformat(", vec4(%.6f, %.6f, %.6f, 1.0)", origin.x, origin.y, origin.z) + ")";
	}
	return _declare_uniform("mat4", rest);
}

String VisualShaderNodeTransformParameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

void VisualShaderNodeTransformParameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_default_value_enabled", "enabled"), &VisualShaderNodeTransformParameter::set_default_value_enabled);
	ClassRegistry::bind_method(D_METHOD("is_default_value_enabled"), &VisualShaderNodeTransformParameter::is_default_value_enabled);

	ClassRegistry::bind_method(D_METHOD("set_default_value", "value"), &VisualShaderNodeTransformParameter::set_default_value);
	ClassRegistry::bind_method(D_METHOD("get_default_value"), &VisualShaderNodeTransformParameter::get_default_value);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "default_value_enabled"), "set_default_value_enabled", "is_default_value_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM3D, "default_value"), "set_default_value", "get_default_value");
}

bool VisualShaderNodeTransformParameter::is_show_prop_names() const {
	return true;
}

bool VisualShaderNodeTransformParameter::is_use_prop_slots() const {
	return true;
}

bool VisualShaderNodeTransformParameter::is_qualifier_supported(Qualifier in_qual) const {
	if (in_qual == Qualifier::QUAL_INSTANCE || in_qual == Qualifier::QUAL_INSTANCE_INDEX) {
		return false;
	}
	return true;
}

bool VisualShaderNodeTransformParameter::is_convertible_to_constant() const {
	return true; // conversion is allowed
}

Vector<StringName> VisualShaderNodeTransformParameter::get_editable_properties() const {
	return with_default_value(VisualShaderNodeParameter::get_editable_properties(), default_value_enabled);
}

// Each list follows the order of its enum. An empty entry writes no hint.
static const char *const SAMPLER_DEFAULT_HINTS[VisualShaderNodeTextureParameter::COLOR_DEFAULT_MAX] = { "", "hint_default_black", "hint_default_transparent" };
static const char *const SAMPLER_FILTER_HINTS[VisualShaderNodeTextureParameter::FILTER_MAX] = { "", "filter_nearest", "filter_linear", "filter_nearest_mipmap", "filter_linear_mipmap", "filter_nearest_mipmap_anisotropic", "filter_linear_mipmap_anisotropic" };
static const char *const SAMPLER_REPEAT_HINTS[VisualShaderNodeTextureParameter::REPEAT_MAX] = { "", "repeat_enable", "repeat_disable" };
static const char *const SAMPLER_SOURCE_HINTS[VisualShaderNodeTextureParameter::SOURCE_MAX] = { "", "hint_screen_texture", "hint_depth_texture", "hint_normal_roughness_texture" };

// The names a warning uses, in the same order.
static const char *const SAMPLER_TYPE_NAMES[VisualShaderNodeTextureParameter::TYPE_MAX] = { "Data", "Color", "Normal Map", "Anisotropic" };
static const char *const SAMPLER_DEFAULT_NAMES[VisualShaderNodeTextureParameter::COLOR_DEFAULT_MAX] = { "White", "Black", "Transparent" };
static const char *const SAMPLER_SOURCE_NAMES[VisualShaderNodeTextureParameter::SOURCE_MAX] = { "None", "Screen", "Depth", "NormalRoughness" };

static void append_hint(String &r_hints, const char *in_hint) {
	if (in_hint[0] != 0) {
		r_hints += r_hints.is_empty() ? " : " : ", ";
		r_hints += in_hint;
	}
}

String VisualShaderNodeTextureParameter::_get_sampler_hints() const {
	String hints;
	switch (texture_type) {
		case TYPE_COLOR:
			append_hint(hints, "source_color");
			[[fallthrough]];
		case TYPE_DATA:
			append_hint(hints, SAMPLER_DEFAULT_HINTS[color_default]);
			break;
		case TYPE_NORMAL_MAP:
			append_hint(hints, "hint_normal");
			break;
		case TYPE_ANISOTROPY:
			append_hint(hints, "hint_anisotropy");
			break;
		default:
			break;
	}
	append_hint(hints, SAMPLER_FILTER_HINTS[texture_filter]);
	append_hint(hints, SAMPLER_REPEAT_HINTS[texture_repeat]);
	append_hint(hints, SAMPLER_SOURCE_HINTS[texture_source]);
	return hints;
}

int VisualShaderNodeTextureParameter::get_input_port_count() const {
	return 0;
}

VisualShaderNodeTextureParameter::PortType VisualShaderNodeTextureParameter::get_input_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeTextureParameter::get_input_port_name(int in_port_arg) const {
	return "";
}

int VisualShaderNodeTextureParameter::get_output_port_count() const {
	return 1;
}

VisualShaderNodeTextureParameter::PortType VisualShaderNodeTextureParameter::get_output_port_type(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return PORT_TYPE_SAMPLER;
		default:
			return PORT_TYPE_SCALAR;
	}
}

String VisualShaderNodeTextureParameter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "";
}

void VisualShaderNodeTextureParameter::set_texture_type(TextureType in_texture_type) {
	RETURN_IF_BAD_INDEX(int(in_texture_type), int(TYPE_MAX));
	if (texture_type == in_texture_type) {
		return;
	}
	texture_type = in_texture_type;
	emit_changed();
}

VisualShaderNodeTextureParameter::TextureType VisualShaderNodeTextureParameter::get_texture_type() const {
	return texture_type;
}

void VisualShaderNodeTextureParameter::set_color_default(ColorDefault in_color_default) {
	RETURN_IF_BAD_INDEX(int(in_color_default), int(COLOR_DEFAULT_MAX));
	if (color_default == in_color_default) {
		return;
	}
	color_default = in_color_default;
	emit_changed();
}

VisualShaderNodeTextureParameter::ColorDefault VisualShaderNodeTextureParameter::get_color_default() const {
	return color_default;
}

void VisualShaderNodeTextureParameter::set_texture_filter(TextureFilter in_filter) {
	RETURN_IF_BAD_INDEX(int(in_filter), int(FILTER_MAX));
	if (texture_filter == in_filter) {
		return;
	}
	texture_filter = in_filter;
	emit_changed();
}

VisualShaderNodeTextureParameter::TextureFilter VisualShaderNodeTextureParameter::get_texture_filter() const {
	return texture_filter;
}

void VisualShaderNodeTextureParameter::set_texture_repeat(TextureRepeat in_repeat) {
	RETURN_IF_BAD_INDEX(int(in_repeat), int(REPEAT_MAX));
	if (texture_repeat == in_repeat) {
		return;
	}
	texture_repeat = in_repeat;
	emit_changed();
}

VisualShaderNodeTextureParameter::TextureRepeat VisualShaderNodeTextureParameter::get_texture_repeat() const {
	return texture_repeat;
}

void VisualShaderNodeTextureParameter::set_texture_source(TextureSource in_source) {
	RETURN_IF_BAD_INDEX(int(in_source), int(SOURCE_MAX));
	if (texture_source == in_source) {
		return;
	}
	texture_source = in_source;
	emit_changed();
}

VisualShaderNodeTextureParameter::TextureSource VisualShaderNodeTextureParameter::get_texture_source() const {
	return texture_source;
}

Vector<StringName> VisualShaderNodeTextureParameter::get_editable_properties() const {
	Vector<StringName> props = VisualShaderNodeParameter::get_editable_properties();
	props.push_back("texture_type");
	if (texture_type == TYPE_DATA || texture_type == TYPE_COLOR) {
		props.push_back("color_default");
	}
	props.push_back("texture_filter");
	props.push_back("texture_repeat");
	props.push_back("texture_source");
	return props;
}

bool VisualShaderNodeTextureParameter::is_show_prop_names() const {
	return true;
}

// A screen source decides what the sampler reads, so a type or default color of its own clashes.
String VisualShaderNodeTextureParameter::_get_source_clash() const {
	if (texture_source == SOURCE_NONE) {
		return String();
	}
	const String source_name = SAMPLER_SOURCE_NAMES[texture_source];
	if (texture_type == TYPE_NORMAL_MAP || texture_type == TYPE_ANISOTROPY) {
		return vformat(RTR("'%s' type is incompatible with '%s' source."), SAMPLER_TYPE_NAMES[texture_type], source_name);
	}
	if (color_default != COLOR_DEFAULT_WHITE) {
		return vformat(RTR("'%s' default color is incompatible with '%s' source."), SAMPLER_DEFAULT_NAMES[color_default], source_name);
	}
	return String();
}

String VisualShaderNodeTextureParameter::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	const String warning = VisualShaderNodeParameter::get_warning(in_mode, in_type_arg);
	const String clash = _get_source_clash();
	if (warning.is_empty() || clash.is_empty()) {
		return warning + clash;
	}
	return warning + "\n" + clash;
}

HashMap<StringName, String> VisualShaderNodeTextureParameter::get_editable_properties_names() const {
	HashMap<StringName, String> names;
	names.insert("texture_type", RTR("Type"));
	names.insert("color_default", RTR("Default Color"));
	names.insert("texture_filter", RTR("Filter"));
	names.insert("texture_repeat", RTR("Repeat"));
	names.insert("texture_source", RTR("Source"));
	return names;
}

void VisualShaderNodeTextureParameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture_type", "type"), &VisualShaderNodeTextureParameter::set_texture_type);
	ClassRegistry::bind_method(D_METHOD("get_texture_type"), &VisualShaderNodeTextureParameter::get_texture_type);

	ClassRegistry::bind_method(D_METHOD("set_color_default", "color"), &VisualShaderNodeTextureParameter::set_color_default);
	ClassRegistry::bind_method(D_METHOD("get_color_default"), &VisualShaderNodeTextureParameter::get_color_default);

	ClassRegistry::bind_method(D_METHOD("set_texture_filter", "filter"), &VisualShaderNodeTextureParameter::set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_texture_filter"), &VisualShaderNodeTextureParameter::get_texture_filter);

	ClassRegistry::bind_method(D_METHOD("set_texture_repeat", "repeat"), &VisualShaderNodeTextureParameter::set_texture_repeat);
	ClassRegistry::bind_method(D_METHOD("get_texture_repeat"), &VisualShaderNodeTextureParameter::get_texture_repeat);

	ClassRegistry::bind_method(D_METHOD("set_texture_source", "source"), &VisualShaderNodeTextureParameter::set_texture_source);
	ClassRegistry::bind_method(D_METHOD("get_texture_source"), &VisualShaderNodeTextureParameter::get_texture_source);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_type", PROPERTY_HINT_ENUM, "Data,Color,Normal Map,Anisotropic"), "set_texture_type", "get_texture_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "color_default", PROPERTY_HINT_ENUM, "White,Black,Transparent"), "set_color_default", "get_color_default");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Default,Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic"), "set_texture_filter", "get_texture_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_repeat", PROPERTY_HINT_ENUM, "Default,Enabled,Disabled"), "set_texture_repeat", "get_texture_repeat");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_source", PROPERTY_HINT_ENUM, "None,Screen,Depth,NormalRoughness"), "set_texture_source", "get_texture_source");

	BIND_ENUM_VALUE(TYPE_DATA);
	BIND_ENUM_VALUE(TYPE_COLOR);
	BIND_ENUM_VALUE(TYPE_NORMAL_MAP);
	BIND_ENUM_VALUE(TYPE_ANISOTROPY);
	BIND_ENUM_VALUE(TYPE_MAX);

	BIND_ENUM_VALUE(COLOR_DEFAULT_WHITE);
	BIND_ENUM_VALUE(COLOR_DEFAULT_BLACK);
	BIND_ENUM_VALUE(COLOR_DEFAULT_TRANSPARENT);
	BIND_ENUM_VALUE(COLOR_DEFAULT_MAX);

	BIND_ENUM_VALUE(FILTER_DEFAULT);
	BIND_ENUM_VALUE(FILTER_NEAREST);
	BIND_ENUM_VALUE(FILTER_LINEAR);
	BIND_ENUM_VALUE(FILTER_NEAREST_MIPMAP);
	BIND_ENUM_VALUE(FILTER_LINEAR_MIPMAP);
	BIND_ENUM_VALUE(FILTER_NEAREST_MIPMAP_ANISOTROPIC);
	BIND_ENUM_VALUE(FILTER_LINEAR_MIPMAP_ANISOTROPIC);
	BIND_ENUM_VALUE(FILTER_MAX);

	BIND_ENUM_VALUE(REPEAT_DEFAULT);
	BIND_ENUM_VALUE(REPEAT_ENABLED);
	BIND_ENUM_VALUE(REPEAT_DISABLED);
	BIND_ENUM_VALUE(REPEAT_MAX);

	BIND_ENUM_VALUE(SOURCE_NONE);
	BIND_ENUM_VALUE(SOURCE_SCREEN);
	BIND_ENUM_VALUE(SOURCE_DEPTH);
	BIND_ENUM_VALUE(SOURCE_NORMAL_ROUGHNESS);
	BIND_ENUM_VALUE(SOURCE_MAX);
}

bool VisualShaderNodeTextureParameter::is_qualifier_supported(Qualifier in_qual) const {
	return in_qual == Qualifier::QUAL_NONE || in_qual == Qualifier::QUAL_GLOBAL;
}

bool VisualShaderNodeTextureParameter::is_convertible_to_constant() const {
	return false; // conversion is not allowed
}

String VisualShaderNodeTexture2DParameter::get_caption() const {
	return "Texture2DParameter";
}

String VisualShaderNodeTexture2DParameter::get_output_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "sampler2D";
		default:
			return "";
	}
}

String VisualShaderNodeTexture2DParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return _declare_uniform("sampler2D", _get_sampler_hints());
}

String VisualShaderNodeTextureParameterTriplanar::get_caption() const {
	return "TextureParameterTriplanar";
}

int VisualShaderNodeTextureParameterTriplanar::get_input_port_count() const {
	return 2;
}

VisualShaderNodeTextureParameterTriplanar::PortType VisualShaderNodeTextureParameterTriplanar::get_input_port_type(int in_port_arg) const {
	if (in_port_arg == 0 || in_port_arg == 1) {
		return PORT_TYPE_VECTOR_3D;
	}
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeTextureParameterTriplanar::get_input_port_name(int in_port_arg) const {
	if (in_port_arg == 0) {
		return "weights";
	} else if (in_port_arg == 1) {
		return "pos";
	}
	return "";
}

int VisualShaderNodeTextureParameterTriplanar::get_output_port_count() const {
	return 2;
}

VisualShaderNodeTextureParameterTriplanar::PortType VisualShaderNodeTextureParameterTriplanar::get_output_port_type(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return PORT_TYPE_VECTOR_4D;
		case 1:
			return PORT_TYPE_SAMPLER;
		default:
			return PORT_TYPE_SCALAR;
	}
}

String VisualShaderNodeTextureParameterTriplanar::get_output_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "color";
		case 1:
			return "sampler2D";
		default:
			return "";
	}
}

String VisualShaderNodeTextureParameterTriplanar::generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const {
	static const char *DECLARATIONS = R"(	vec4 triplanar_texture(sampler2D p_sampler, vec3 p_weights, vec3 p_triplanar_pos) {
		vec4 samp = vec4(0.0);
		samp += texture(p_sampler, p_triplanar_pos.xy) * p_weights.z;
		samp += texture(p_sampler, p_triplanar_pos.xz) * p_weights.y;
		samp += texture(p_sampler, p_triplanar_pos.zy * vec2(-1.0, 1.0)) * p_weights.x;
		return samp;
	}

	uniform vec3 triplanar_scale = vec3(1.0, 1.0, 1.0);
	uniform vec3 triplanar_offset;
	uniform float triplanar_sharpness = 0.5;

	varying vec3 triplanar_power_normal;
	varying vec3 triplanar_pos;
)";
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	// Texture streaming feedback for triplanar.
	// Keep in sync with base material shader.
	static const char *STREAMING_LOD_FUNCTION = R"(
	float triplanar_streaming_lod(vec3 p_pos_ddx, vec3 p_pos_ddy, vec3 p_weights) {
		vec2 uv_ddx;
		vec2 uv_ddy;
		if (p_weights.x >= p_weights.y && p_weights.x >= p_weights.z) {
			uv_ddx = p_pos_ddx.zy;
			uv_ddy = p_pos_ddy.zy;
		} else if (p_weights.y >= p_weights.z) {
			uv_ddx = p_pos_ddx.xz;
			uv_ddy = p_pos_ddy.xz;
		} else {
			uv_ddx = p_pos_ddx.xy;
			uv_ddy = p_pos_ddy.xy;
		}
		float uv_ddx_sq = dot(uv_ddx, uv_ddx);
		float uv_ddy_sq = dot(uv_ddy, uv_ddy);
		const float MAX_ANISOTROPY = 16.0;
		float footprint_sq = max(min(uv_ddx_sq, uv_ddy_sq), max(uv_ddx_sq, uv_ddy_sq) / (MAX_ANISOTROPY * MAX_ANISOTROPY));
		return 0.5 * log2(max(footprint_sq, 1e-30)) + 12.0;
	}
)";
#endif

	String code = "// " + get_caption() + "\n" + DECLARATIONS;
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	if (in_mode == Shader::MODE_SPATIAL && GET_PROJECT_SETTING_CACHED(bool, "rendering/textures/streaming/enabled")) {
		code += STREAMING_LOD_FUNCTION;
	}
#endif
	return code;
}

String VisualShaderNodeTextureParameterTriplanar::generate_global_per_func(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	static const char *VERTEX_SETUP = R"(	{
		triplanar_power_normal = pow(abs(NORMAL), vec3(triplanar_sharpness));
		triplanar_power_normal /= dot(triplanar_power_normal, vec3(1.0));
		triplanar_pos = VERTEX * triplanar_scale + triplanar_offset;
		triplanar_pos *= vec3(1.0, -1.0, 1.0);
	}
)";

	if (in_type_arg != VisualShader::TYPE_VERTEX) {
		return String();
	}
	return "// " + get_caption() + "\n" + VERTEX_SETUP;
}

String VisualShaderNodeTextureParameterTriplanar::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return _declare_uniform("sampler2D", _get_sampler_hints());
}

String VisualShaderNodeTextureParameterTriplanar::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String id = get_parameter_name();

	const String weights = in_input_vars[0].is_empty() ? String("triplanar_power_normal") : in_input_vars[0];
	const String pos = in_input_vars[1].is_empty() ? String("triplanar_pos") : in_input_vars[1];
	String code = "	" + in_output_vars[0] + " = triplanar_texture(" + id + ", " + weights + ", " + pos + ");\n";

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	bool streaming_enabled = GET_PROJECT_SETTING_CACHED(bool, "rendering/textures/streaming/enabled");
	if (!in_for_preview && in_mode == Shader::MODE_SPATIAL && in_type_arg == VisualShader::TYPE_FRAGMENT && streaming_enabled) {
		code += "	STREAMING_LOD = triplanar_streaming_lod(dFdx(" + pos + "), dFdy(" + pos + "), " + weights + ");\n";
	}
#endif

	return code;
}

bool VisualShaderNodeTextureParameterTriplanar::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	return in_port_arg == 0 || in_port_arg == 1;
}

String VisualShaderNodeTexture2DArrayParameter::get_caption() const {
	return "Texture2DArrayParameter";
}

String VisualShaderNodeTexture2DArrayParameter::get_output_port_name(int in_port_arg) const {
	return "sampler2DArray";
}

String VisualShaderNodeTexture2DArrayParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return _declare_uniform("sampler2DArray", _get_sampler_hints());
}

String VisualShaderNodeTexture3DParameter::get_caption() const {
	return "Texture3DParameter";
}

String VisualShaderNodeTexture3DParameter::get_output_port_name(int in_port_arg) const {
	return "sampler3D";
}

String VisualShaderNodeTexture3DParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return _declare_uniform("sampler3D", _get_sampler_hints());
}

String VisualShaderNodeCubemapParameter::get_caption() const {
	return "CubemapParameter";
}

String VisualShaderNodeCubemapParameter::get_output_port_name(int in_port_arg) const {
	return "samplerCube";
}

String VisualShaderNodeCubemapParameter::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return _declare_uniform("samplerCube", _get_sampler_hints());
}

VisualShaderNode::Shape VisualShaderNodeIf::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "a" }, { PORT_TYPE_SCALAR, "b" }, { PORT_TYPE_SCALAR, "tolerance" }, { PORT_TYPE_VECTOR_3D, "a == b" }, { PORT_TYPE_VECTOR_3D, "a > b" }, { PORT_TYPE_VECTOR_3D, "a < b" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "result" } };
	return { "If", INPUTS, OUTPUTS };
}

String VisualShaderNodeIf::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	if(abs(" + in_input_vars[0] + " - " + in_input_vars[1] + ") < " + in_input_vars[2] + ")\n"; // abs(a - b) < tolerance eg. a == b
	code += "	{\n";
	code += "		" + in_output_vars[0] + " = " + in_input_vars[3] + ";\n";
	code += "	}\n";
	code += "	else if(" + in_input_vars[0] + " < " + in_input_vars[1] + ")\n"; // a < b
	code += "	{\n";
	code += "		" + in_output_vars[0] + " = " + in_input_vars[5] + ";\n";
	code += "	}\n";
	code += "	else\n"; // a > b (or a >= b if abs(a - b) < tolerance is false)
	code += "	{\n";
	code += "		" + in_output_vars[0] + " = " + in_input_vars[4] + ";\n";
	code += "	}\n";
	return code;
}

VisualShaderNodeIf::VisualShaderNodeIf() {
	simple_decl = false;
	set_input_port_default_value(0, 0.0);
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, CMP_EPSILON);
	set_input_port_default_value(3, Vector3(0.0, 0.0, 0.0));
	set_input_port_default_value(4, Vector3(0.0, 0.0, 0.0));
	set_input_port_default_value(5, Vector3(0.0, 0.0, 0.0));
}

static VisualShaderNode::PortType switch_value_type(int in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_SCALAR_INT, VisualShaderNode::PORT_TYPE_SCALAR_UINT, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D, VisualShaderNode::PORT_TYPE_BOOLEAN, VisualShaderNode::PORT_TYPE_TRANSFORM };
	return TYPES[in_op_type];
}

String VisualShaderNodeSwitch::get_caption() const {
	return "Switch";
}

int VisualShaderNodeSwitch::get_input_port_count() const {
	return 3;
}

VisualShaderNodeSwitch::PortType VisualShaderNodeSwitch::get_input_port_type(int in_port_arg) const {
	// The condition, then the value for true and the value for false.
	if (in_port_arg == 0) {
		return PORT_TYPE_BOOLEAN;
	}
	return in_port_arg == 1 || in_port_arg == 2 ? switch_value_type(op_type) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeSwitch::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "value";
		case 1:
			return "true";
		case 2:
			return "false";
		default:
			return "";
	}
}

int VisualShaderNodeSwitch::get_output_port_count() const {
	return 1;
}

VisualShaderNodeSwitch::PortType VisualShaderNodeSwitch::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? switch_value_type(op_type) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeSwitch::get_output_port_name(int in_port_arg) const {
	return "result";
}

void VisualShaderNodeSwitch::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	const PortType type = switch_value_type(in_op_type);
	retype_input(*this, 1, one_of(type));
	// Four zeros, not the identity, so that false is the opposite of true.
	retype_input(*this, 2, type == PORT_TYPE_VECTOR_4D ? Variant(Quaternion(0, 0, 0, 0)) : zero_of(type));
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeSwitch::OpType VisualShaderNodeSwitch::get_op_type() const {
	return op_type;
}

Vector<StringName> VisualShaderNodeSwitch::get_editable_properties() const {
	return { "op_type" };
}

void VisualShaderNodeSwitch::register_members() { // static
	ClassRegistry::bind_method(D_METHOD("set_op_type", "type"), &VisualShaderNodeSwitch::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeSwitch::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Float,Int,UInt,Vector2,Vector3,Vector4,Boolean,Transform"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_FLOAT);
	BIND_ENUM_VALUE(OP_TYPE_INT);
	BIND_ENUM_VALUE(OP_TYPE_UINT);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_BOOLEAN);
	BIND_ENUM_VALUE(OP_TYPE_TRANSFORM);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

String VisualShaderNodeSwitch::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	bool use_mix = false;
	switch (op_type) {
		case OP_TYPE_FLOAT: {
			use_mix = true;
		} break;
		case OP_TYPE_VECTOR_2D: {
			use_mix = true;
		} break;
		case OP_TYPE_VECTOR_3D: {
			use_mix = true;
		} break;
		case OP_TYPE_VECTOR_4D: {
			use_mix = true;
		} break;
		default: {
		} break;
	}

	String code;
	if (use_mix) {
		code += "	" + in_output_vars[0] + " = mix(" + in_input_vars[2] + ", " + in_input_vars[1] + ", float(" + in_input_vars[0] + "));\n";
	} else {
		code += "	if (" + in_input_vars[0] + ") {\n";
		code += "		" + in_output_vars[0] + " = " + in_input_vars[1] + ";\n";
		code += "	} else {\n";
		code += "		" + in_output_vars[0] + " = " + in_input_vars[2] + ";\n";
		code += "	}\n";
	}
	return code;
}

VisualShaderNodeSwitch::VisualShaderNodeSwitch() {
	simple_decl = false;
	set_input_port_default_value(0, false);
	set_input_port_default_value(1, 1.0);
	set_input_port_default_value(2, 0.0);
}

VisualShaderNode::Shape VisualShaderNodeFresnel::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "normal" }, { PORT_TYPE_VECTOR_3D, "view" }, { PORT_TYPE_BOOLEAN, "invert" }, { PORT_TYPE_SCALAR, "power" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "result" } };
	return { "Fresnel", INPUTS, OUTPUTS };
}

bool VisualShaderNodeFresnel::is_generate_input_var(int in_port_arg) const {
	if (in_port_arg == 2) {
		return false;
	}
	return true;
}

String VisualShaderNodeFresnel::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String normal;
	String view;
	if (in_input_vars[0].is_empty()) {
		if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
			normal = "NORMAL";
		} else {
			normal = "vec3(0.0)";
		}
	} else {
		normal = in_input_vars[0];
	}
	if (in_input_vars[1].is_empty()) {
		if (in_mode == Shader::MODE_SPATIAL && !in_for_preview) {
			view = "VIEW";
		} else {
			view = "vec3(0.0)";
		}
	} else {
		view = in_input_vars[1];
	}

	if (is_input_port_connected(2)) {
		return "	" + in_output_vars[0] + " = " + in_input_vars[2] + " ? (pow(clamp(dot(" + normal + ", " + view + "), 0.0, 1.0), " + in_input_vars[3] + ")) : (pow(1.0 - clamp(dot(" + normal + ", " + view + "), 0.0, 1.0), " + in_input_vars[3] + "));\n";
	} else {
		if (get_input_port_default_value(2)) {
			return "	" + in_output_vars[0] + " = pow(clamp(dot(" + normal + ", " + view + "), 0.0, 1.0), " + in_input_vars[3] + ");\n";
		} else {
			return "	" + in_output_vars[0] + " = pow(1.0 - clamp(dot(" + normal + ", " + view + "), 0.0, 1.0), " + in_input_vars[3] + ");\n";
		}
	}
}

bool VisualShaderNodeFresnel::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_port_arg == 0) {
		if (in_mode == Shader::MODE_CANVAS_ITEM || in_mode == Shader::MODE_SPATIAL) {
			return true;
		}
	} else if (in_port_arg == 1) {
		if (in_mode == Shader::MODE_SPATIAL) {
			return true;
		}
	}
	return false;
}

VisualShaderNodeFresnel::VisualShaderNodeFresnel() {
	set_input_port_default_value(2, false);
	set_input_port_default_value(3, 1.0);
}

VisualShaderNode::Shape VisualShaderNodeIs::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_BOOLEAN, "" } };
	return { "Is", INPUTS, OUTPUTS };
}

String VisualShaderNodeIs::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *functions[FUNC_MAX] = {
		"isinf($)",
		"isnan($)"
	};

	String code;
	code += "	" + in_output_vars[0] + " = " + String(functions[func]).replace("$", in_input_vars[0]) + ";\n";
	return code;
}

void VisualShaderNodeIs::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeIs::Function VisualShaderNodeIs::get_function() const {
	return func;
}

Vector<StringName> VisualShaderNodeIs::get_editable_properties() const {
	return { "function" };
}

void VisualShaderNodeIs::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeIs::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeIs::get_function);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "Inf,NaN"), "set_function", "get_function");

	BIND_ENUM_VALUE(FUNC_IS_INF);
	BIND_ENUM_VALUE(FUNC_IS_NAN);
	BIND_ENUM_VALUE(FUNC_MAX);
}

VisualShaderNodeIs::VisualShaderNodeIs() {
	set_input_port_default_value(0, 0.0);
}

String VisualShaderNodeCompare::get_caption() const {
	return "Compare";
}

int VisualShaderNodeCompare::get_input_port_count() const {
	if (comparison_type == CTYPE_SCALAR && (func == FUNC_EQUAL || func == FUNC_NOT_EQUAL)) {
		return 3;
	}
	return 2;
}

static VisualShaderNode::PortType compare_port_type(VisualShaderNodeCompare::ComparisonType in_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_SCALAR_INT, VisualShaderNode::PORT_TYPE_SCALAR_UINT, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D, VisualShaderNode::PORT_TYPE_BOOLEAN, VisualShaderNode::PORT_TYPE_TRANSFORM };
	return TYPES[in_type];
}

static bool compares_vectors(VisualShaderNodeCompare::ComparisonType in_type) {
	return in_type == VisualShaderNodeCompare::CTYPE_VECTOR_2D || in_type == VisualShaderNodeCompare::CTYPE_VECTOR_3D || in_type == VisualShaderNodeCompare::CTYPE_VECTOR_4D;
}

// Booleans and transforms have no order and no numbers to convert.
static bool is_equality_only(VisualShaderNodeCompare::ComparisonType in_type) {
	return in_type == VisualShaderNodeCompare::CTYPE_BOOLEAN || in_type == VisualShaderNodeCompare::CTYPE_TRANSFORM;
}

VisualShaderNodeCompare::PortType VisualShaderNodeCompare::get_input_port_type(int in_port_arg) const {
	return compare_port_type(comparison_type);
}

String VisualShaderNodeCompare::get_input_port_name(int in_port_arg) const {
	if (in_port_arg == 0) {
		return "a";
	} else if (in_port_arg == 1) {
		return "b";
	} else if (in_port_arg == 2) {
		return "tolerance";
	}
	return "";
}

int VisualShaderNodeCompare::get_output_port_count() const {
	return 1;
}

VisualShaderNodeCompare::PortType VisualShaderNodeCompare::get_output_port_type(int in_port_arg) const {
	return PORT_TYPE_BOOLEAN;
}

String VisualShaderNodeCompare::get_output_port_name(int in_port_arg) const {
	if (in_port_arg == 0) {
		return "result";
	}
	return "";
}

String VisualShaderNodeCompare::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	if (is_equality_only(comparison_type) && func > FUNC_NOT_EQUAL) {
		return RTR("Invalid comparison function for that type.");
	}
	return "";
}

String VisualShaderNodeCompare::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	static const char *operators[FUNC_MAX] = {
		"==",
		"!=",
		">",
		">=",
		"<",
		"<=",
	};

	static const char *functions[FUNC_MAX] = {
		"equal($)",
		"notEqual($)",
		"greaterThan($)",
		"greaterThanEqual($)",
		"lessThan($)",
		"lessThanEqual($)",
	};

	static const char *conditions[COND_MAX] = {
		"all($)",
		"any($)",
	};

	const String &out = in_output_vars[0];
	const String &first = in_input_vars[0];
	const String &second = in_input_vars[1];
	if (compares_vectors(comparison_type)) {
		const String size = itos(int(comparison_type) - int(CTYPE_VECTOR_2D) + 2);
		String code = "	{\n";
		code += "		bvec" + size + " _bv = " + String(functions[func]).replace("$", first + ", " + second) + ";\n";
		code += "		" + out + " = " + String(conditions[condition]).replace("$", "_bv") + ";\n";
		code += "	}\n";
		return code;
	}
	if (is_equality_only(comparison_type) && func > FUNC_NOT_EQUAL) {
		return "	" + out + " = false;\n";
	}
	// Floats are equal when they are within the tolerance of each other.
	if (comparison_type == CTYPE_SCALAR && (func == FUNC_EQUAL || func == FUNC_NOT_EQUAL)) {
		const String negation = func == FUNC_NOT_EQUAL ? "!" : "";
		return "	" + out + " = " + negation + "(abs(" + first + " - " + second + ") < " + in_input_vars[2] + ");";
	}
	return "	" + out + " = " + first + " " + operators[func] + " " + second + ";\n";
}

void VisualShaderNodeCompare::set_comparison_type(ComparisonType in_comparison_type) {
	RETURN_IF_BAD_INDEX(int(in_comparison_type), int(CTYPE_MAX));
	if (comparison_type == in_comparison_type) {
		return;
	}
	const Variant zero = zero_of(compare_port_type(in_comparison_type));
	for (int port = 0; port < 2; port++) {
		if (is_equality_only(in_comparison_type)) {
			set_input_port_default_value(port, zero);
		} else {
			retype_input(*this, port, zero);
		}
	}
	// A vector result needs a block of its own for the per component answers.
	simple_decl = !compares_vectors(in_comparison_type);
	comparison_type = in_comparison_type;
	emit_changed();
}

VisualShaderNodeCompare::ComparisonType VisualShaderNodeCompare::get_comparison_type() const {
	return comparison_type;
}

void VisualShaderNodeCompare::set_function(Function in_func_arg) {
	RETURN_IF_BAD_INDEX(int(in_func_arg), int(FUNC_MAX));
	if (func == in_func_arg) {
		return;
	}
	func = in_func_arg;
	emit_changed();
}

VisualShaderNodeCompare::Function VisualShaderNodeCompare::get_function() const {
	return func;
}

void VisualShaderNodeCompare::set_condition(Condition in_condition) {
	RETURN_IF_BAD_INDEX(int(in_condition), int(COND_MAX));
	if (condition == in_condition) {
		return;
	}
	condition = in_condition;
	emit_changed();
}

VisualShaderNodeCompare::Condition VisualShaderNodeCompare::get_condition() const {
	return condition;
}

Vector<StringName> VisualShaderNodeCompare::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("type");
	props.push_back("function");
	if (compares_vectors(comparison_type)) {
		props.push_back("condition");
	}
	return props;
}

void VisualShaderNodeCompare::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_comparison_type", "type"), &VisualShaderNodeCompare::set_comparison_type);
	ClassRegistry::bind_method(D_METHOD("get_comparison_type"), &VisualShaderNodeCompare::get_comparison_type);

	ClassRegistry::bind_method(D_METHOD("set_function", "func"), &VisualShaderNodeCompare::set_function);
	ClassRegistry::bind_method(D_METHOD("get_function"), &VisualShaderNodeCompare::get_function);

	ClassRegistry::bind_method(D_METHOD("set_condition", "condition"), &VisualShaderNodeCompare::set_condition);
	ClassRegistry::bind_method(D_METHOD("get_condition"), &VisualShaderNodeCompare::get_condition);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "type", PROPERTY_HINT_ENUM, "Float,Int,UInt,Vector2,Vector3,Vector4,Boolean,Transform"), "set_comparison_type", "get_comparison_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "function", PROPERTY_HINT_ENUM, "a == b,a != b,a > b,a >= b,a < b,a <= b"), "set_function", "get_function");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "condition", PROPERTY_HINT_ENUM, "All,Any"), "set_condition", "get_condition");

	BIND_ENUM_VALUE(CTYPE_SCALAR);
	BIND_ENUM_VALUE(CTYPE_SCALAR_INT);
	BIND_ENUM_VALUE(CTYPE_SCALAR_UINT);
	BIND_ENUM_VALUE(CTYPE_VECTOR_2D);
	BIND_ENUM_VALUE(CTYPE_VECTOR_3D);
	BIND_ENUM_VALUE(CTYPE_VECTOR_4D);
	BIND_ENUM_VALUE(CTYPE_BOOLEAN);
	BIND_ENUM_VALUE(CTYPE_TRANSFORM);
	BIND_ENUM_VALUE(CTYPE_MAX);

	BIND_ENUM_VALUE(FUNC_EQUAL);
	BIND_ENUM_VALUE(FUNC_NOT_EQUAL);
	BIND_ENUM_VALUE(FUNC_GREATER_THAN);
	BIND_ENUM_VALUE(FUNC_GREATER_THAN_EQUAL);
	BIND_ENUM_VALUE(FUNC_LESS_THAN);
	BIND_ENUM_VALUE(FUNC_LESS_THAN_EQUAL);
	BIND_ENUM_VALUE(FUNC_MAX);

	BIND_ENUM_VALUE(COND_ALL);
	BIND_ENUM_VALUE(COND_ANY);
	BIND_ENUM_VALUE(COND_MAX);
}

VisualShaderNodeCompare::VisualShaderNodeCompare() {
	set_input_port_default_value(0, 0.0);
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, CMP_EPSILON);
}

static VisualShaderNode::PortType multiply_add_value_type(int in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D };
	return TYPES[in_op_type];
}

String VisualShaderNodeMultiplyAdd::get_caption() const {
	return "MultiplyAdd";
}

int VisualShaderNodeMultiplyAdd::get_input_port_count() const {
	return 3;
}

VisualShaderNodeMultiplyAdd::PortType VisualShaderNodeMultiplyAdd::get_input_port_type(int in_port_arg) const {
	return multiply_add_value_type(op_type);
}

String VisualShaderNodeMultiplyAdd::get_input_port_name(int in_port_arg) const {
	if (in_port_arg == 0) {
		return "a";
	} else if (in_port_arg == 1) {
		return "b(*)";
	} else if (in_port_arg == 2) {
		return "c(+)";
	}
	return "";
}

int VisualShaderNodeMultiplyAdd::get_output_port_count() const {
	return 1;
}

VisualShaderNodeMultiplyAdd::PortType VisualShaderNodeMultiplyAdd::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? multiply_add_value_type(op_type) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeMultiplyAdd::get_output_port_name(int in_port_arg) const {
	return "";
}

String VisualShaderNodeMultiplyAdd::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	if (OS::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
		return "	" + in_output_vars[0] + " = (" + in_input_vars[0] + " * " + in_input_vars[1] + ") + " + in_input_vars[2] + ";\n";
	}
	return "	" + in_output_vars[0] + " = fma(" + in_input_vars[0] + ", " + in_input_vars[1] + ", " + in_input_vars[2] + ");\n";
}

void VisualShaderNodeMultiplyAdd::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	const PortType type = multiply_add_value_type(in_op_type);
	Variant zero = zero_of(type);
	Variant one = one_of(type);
	// This node holds four components as a Vector4.
	if (type == PORT_TYPE_VECTOR_4D) {
		zero = Vector4();
		one = Vector4(1, 1, 1, 1);
	}
	retype_input(*this, 0, zero);
	retype_input(*this, 1, one);
	retype_input(*this, 2, zero);
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeMultiplyAdd::OpType VisualShaderNodeMultiplyAdd::get_op_type() const {
	return op_type;
}

Vector<StringName> VisualShaderNodeMultiplyAdd::get_editable_properties() const {
	return { "op_type" };
}

void VisualShaderNodeMultiplyAdd::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "type"), &VisualShaderNodeMultiplyAdd::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeMultiplyAdd::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Scalar,Vector2,Vector3,Vector4"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

VisualShaderNodeMultiplyAdd::VisualShaderNodeMultiplyAdd() {
	set_input_port_default_value(0, 0.0);
	set_input_port_default_value(1, 1.0);
	set_input_port_default_value(2, 0.0);
}

VisualShaderNode::Shape VisualShaderNodeBillboard::get_shape() const {
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_TRANSFORM, "model_view_matrix" } };
	return { "GetBillboardMatrix", {}, OUTPUTS };
}

String VisualShaderNodeBillboard::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	// Facing the camera drops the model's own scale. This puts it back.
	static const char *MODEL_SCALE = "mat4(vec4(length(MODEL_MATRIX[0].xyz), 0.0, 0.0, 0.0), vec4(0.0, length(MODEL_MATRIX[1].xyz), 0.0, 0.0), vec4(0.0, 0.0, length(MODEL_MATRIX[2].xyz), 0.0), vec4(0.0, 0.0, 0.0, 1.0))";

	const String &out = in_output_vars[0];
	String steps;
	String result = "__mvm";
	switch (billboard_type) {
		case BILLBOARD_TYPE_ENABLED:
			steps = "		mat4 __mvm = VIEW_MATRIX * mat4(INV_VIEW_MATRIX[0], INV_VIEW_MATRIX[1], INV_VIEW_MATRIX[2], MODEL_MATRIX[3]);\n";
			if (keep_scale) {
				steps += String("		__mvm = __mvm * ") + MODEL_SCALE + ";\n";
			}
			break;
		case BILLBOARD_TYPE_FIXED_Y:
			steps = "		mat4 __mvm = VIEW_MATRIX * mat4(INV_VIEW_MATRIX[0], MODEL_MATRIX[1], vec4(normalize(cross(INV_VIEW_MATRIX[0].xyz, MODEL_MATRIX[1].xyz)), 0.0), MODEL_MATRIX[3]);\n";
			steps += String("		__mvm = __mvm * ") + (keep_scale ? "mat4(vec4(length(MODEL_MATRIX[0].xyz), 0.0, 0.0, 0.0), vec4(0.0, 1.0, 0.0, 0.0), vec4(0.0, 0.0, length(MODEL_MATRIX[2].xyz), 0.0), vec4(0.0, 0.0, 0.0, 1.0))" : "mat4(vec4(1.0, 0.0, 0.0, 0.0), vec4(0.0, 1.0 / length(MODEL_MATRIX[1].xyz), 0.0, 0.0), vec4(0.0, 0.0, 1.0, 0.0), vec4(0.0, 0.0, 0.0, 1.0))") + ";\n";
			break;
		case BILLBOARD_TYPE_PARTICLES:
			steps = "		mat4 __wm = mat4(normalize(INV_VIEW_MATRIX[0]), normalize(INV_VIEW_MATRIX[1]), normalize(INV_VIEW_MATRIX[2]), MODEL_MATRIX[3]);\n";
			steps += "		__wm = __wm * mat4(vec4(cos(INSTANCE_CUSTOM.x), -sin(INSTANCE_CUSTOM.x), 0.0, 0.0), vec4(sin(INSTANCE_CUSTOM.x), cos(INSTANCE_CUSTOM.x), 0.0, 0.0), vec4(0.0, 0.0, 1.0, 0.0), vec4(0.0, 0.0, 0.0, 1.0));\n";
			if (keep_scale) {
				steps += String("		__wm = __wm * ") + MODEL_SCALE + ";\n";
			}
			result = "VIEW_MATRIX * __wm";
			break;
		default:
			return "	" + out + " = mat4(1.0);\n";
	}
	return "	{\n" + steps + "		" + out + " = " + result + ";\n	}\n";
}

bool VisualShaderNodeBillboard::is_show_prop_names() const {
	return true;
}

void VisualShaderNodeBillboard::set_billboard_type(BillboardType in_billboard_type) {
	RETURN_IF_BAD_INDEX(int(in_billboard_type), int(BILLBOARD_TYPE_MAX));
	if (billboard_type == in_billboard_type) {
		return;
	}
	billboard_type = in_billboard_type;
	simple_decl = bool(billboard_type == BILLBOARD_TYPE_DISABLED);
	set_disabled(simple_decl);
	emit_changed();
}

VisualShaderNodeBillboard::BillboardType VisualShaderNodeBillboard::get_billboard_type() const {
	return billboard_type;
}

void VisualShaderNodeBillboard::set_keep_scale_enabled(bool in_enabled) {
	keep_scale = in_enabled;
	emit_changed();
}

bool VisualShaderNodeBillboard::is_keep_scale_enabled() const {
	return keep_scale;
}

Vector<StringName> VisualShaderNodeBillboard::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("billboard_type");
	if (billboard_type == BILLBOARD_TYPE_ENABLED || billboard_type == BILLBOARD_TYPE_FIXED_Y || billboard_type == BILLBOARD_TYPE_PARTICLES) {
		props.push_back("keep_scale");
	}
	return props;
}

void VisualShaderNodeBillboard::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_billboard_type", "billboard_type"), &VisualShaderNodeBillboard::set_billboard_type);
	ClassRegistry::bind_method(D_METHOD("get_billboard_type"), &VisualShaderNodeBillboard::get_billboard_type);

	ClassRegistry::bind_method(D_METHOD("set_keep_scale_enabled", "enabled"), &VisualShaderNodeBillboard::set_keep_scale_enabled);
	ClassRegistry::bind_method(D_METHOD("is_keep_scale_enabled"), &VisualShaderNodeBillboard::is_keep_scale_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "billboard_type", PROPERTY_HINT_ENUM, "Disabled,Enabled,Y-Billboard,Particles"), "set_billboard_type", "get_billboard_type");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "keep_scale"), "set_keep_scale_enabled", "is_keep_scale_enabled");

	BIND_ENUM_VALUE(BILLBOARD_TYPE_DISABLED);
	BIND_ENUM_VALUE(BILLBOARD_TYPE_ENABLED);
	BIND_ENUM_VALUE(BILLBOARD_TYPE_FIXED_Y);
	BIND_ENUM_VALUE(BILLBOARD_TYPE_PARTICLES);
	BIND_ENUM_VALUE(BILLBOARD_TYPE_MAX);
}

VisualShaderNodeBillboard::VisualShaderNodeBillboard() {
	simple_decl = false;
}

VisualShaderNode::Shape VisualShaderNodeDistanceFade::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "min" }, { PORT_TYPE_SCALAR, "max" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "amount" } };
	return { "DistanceFade", INPUTS, OUTPUTS };
}

bool VisualShaderNodeDistanceFade::has_output_port_preview(int in_port_arg) const {
	return false;
}

String VisualShaderNodeDistanceFade::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += vformat("	%s = clamp(smoothstep(%s, %s, length(VERTEX)), 0.0, 1.0);\n", in_output_vars[0], in_input_vars[0], in_input_vars[1]);
	return code;
}

VisualShaderNodeDistanceFade::VisualShaderNodeDistanceFade() {
	set_input_port_default_value(0, 0.0);
	set_input_port_default_value(1, 10.0);
}

VisualShaderNode::Shape VisualShaderNodeProximityFade::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_SCALAR, "distance" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "fade" } };
	return { "ProximityFade", INPUTS, OUTPUTS };
}

bool VisualShaderNodeProximityFade::has_output_port_preview(int in_port_arg) const {
	return false;
}

String VisualShaderNodeProximityFade::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return "uniform sampler2D " + make_unique_id(in_type_arg, in_id_arg, "depth_tex") + " : hint_depth_texture;\n";
}

String VisualShaderNodeProximityFade::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	{\n";

	code += "		float __depth_tex = texture(" + make_unique_id(in_type_arg, in_id_arg, "depth_tex") + ", SCREEN_UV).r;\n";
	if (!RenderingSystem::get_singleton()->is_low_end()) {
		code += "		vec4 __depth_world_pos = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, __depth_tex, 1.0);\n";
	} else {
		code += "		vec4 __depth_world_pos = INV_PROJECTION_MATRIX * vec4(vec3(SCREEN_UV, __depth_tex) * 2.0 - 1.0, 1.0);\n";
	}
	code += "		__depth_world_pos.xyz /= __depth_world_pos.w;\n";
	code += vformat("		%s = clamp(1.0 - smoothstep(__depth_world_pos.z + %s, __depth_world_pos.z, VERTEX.z), 0.0, 1.0);\n", in_output_vars[0], in_input_vars[0]);

	code += "	}\n";
	return code;
}

VisualShaderNodeProximityFade::VisualShaderNodeProximityFade() {
	set_input_port_default_value(0, 1.0);

	simple_decl = false;
}

VisualShaderNode::Shape VisualShaderNodeRandomRange::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "seed" }, { PORT_TYPE_SCALAR, "min" }, { PORT_TYPE_SCALAR, "max" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "value" } };
	return { "RandomRange", INPUTS, OUTPUTS };
}

String VisualShaderNodeRandomRange::generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const {
	String code;

	code += "\n\n";
	code += "// 3D Noise with friendly permission by Inigo Quilez\n";
	code += "vec3 hash_noise_range( vec3 p ) {\n";
	code += "	p *= mat3(vec3(127.1, 311.7, -53.7), vec3(269.5, 183.3, 77.1), vec3(-301.7, 27.3, 215.3));\n";
	code += "	return 2.0 * fract(fract(p)*4375.55) -1.;\n";
	code += "}\n";
	code += "\n";

	return code;
}

String VisualShaderNodeRandomRange::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;

	code += vformat("	%s = mix(%s, %s, hash_noise_range(%s).x);\n", in_output_vars[0], in_input_vars[1], in_input_vars[2], in_input_vars[0]);

	return code;
}

VisualShaderNodeRandomRange::VisualShaderNodeRandomRange() {
	set_input_port_default_value(0, Vector3(1.0, 1.0, 1.0));
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, 1.0);
}

static VisualShaderNode::PortType remap_value_type(int in_op_type) {
	static constexpr VisualShaderNode::PortType TYPES[] = { VisualShaderNode::PORT_TYPE_SCALAR, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_2D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_3D, VisualShaderNode::PORT_TYPE_VECTOR_4D, VisualShaderNode::PORT_TYPE_VECTOR_4D };
	return TYPES[in_op_type];
}

String VisualShaderNodeRemap::get_caption() const {
	return "Remap";
}

int VisualShaderNodeRemap::get_input_port_count() const {
	return 5;
}

static VisualShaderNode::PortType remap_input_type(VisualShaderNodeRemap::OpType in_op_type, int in_port) {
	const bool scalar_form = in_op_type == VisualShaderNodeRemap::OP_TYPE_VECTOR_2D_SCALAR || in_op_type == VisualShaderNodeRemap::OP_TYPE_VECTOR_3D_SCALAR || in_op_type == VisualShaderNodeRemap::OP_TYPE_VECTOR_4D_SCALAR;
	// Only the value stays a vector, so the four range ends are scalars.
	if (scalar_form && in_port != 0) {
		return VisualShaderNode::PORT_TYPE_SCALAR;
	}
	return remap_value_type(in_op_type);
}

VisualShaderNodeRemap::PortType VisualShaderNodeRemap::get_input_port_type(int in_port_arg) const {
	return remap_input_type(op_type, in_port_arg);
}

String VisualShaderNodeRemap::get_input_port_name(int in_port_arg) const {
	switch (in_port_arg) {
		case 0:
			return "value";
		case 1:
			return "input min";
		case 2:
			return "input max";
		case 3:
			return "output min";
		case 4:
			return "output max";
		default:
			break;
	}

	return "";
}

int VisualShaderNodeRemap::get_output_port_count() const {
	return 1;
}

VisualShaderNodeRemap::PortType VisualShaderNodeRemap::get_output_port_type(int in_port_arg) const {
	// The parts of an expanded output report the vector type too.
	return remap_value_type(op_type);
}

String VisualShaderNodeRemap::get_output_port_name(int in_port_arg) const {
	return "value";
}

void VisualShaderNodeRemap::set_op_type(OpType in_op_type) {
	RETURN_IF_BAD_INDEX(int(in_op_type), int(OP_TYPE_MAX));
	if (op_type == in_op_type) {
		return;
	}
	for (int i = 0; i < 5; i++) {
		const PortType type = remap_input_type(in_op_type, i);
		// The upper end of each range starts at one.
		retype_input(*this, i, i == 2 || i == 4 ? one_of(type) : zero_of(type));
	}
	op_type = in_op_type;
	emit_changed();
}

VisualShaderNodeRemap::OpType VisualShaderNodeRemap::get_op_type() const {
	return op_type;
}

String VisualShaderNodeRemap::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	{\n";
	switch (op_type) {
		case OP_TYPE_SCALAR: {
			code += vformat("		float __input_range = %s - %s;\n", in_input_vars[2], in_input_vars[1]);
			code += vformat("		float __output_range = %s - %s;\n", in_input_vars[4], in_input_vars[3]);
			code += vformat("		%s = %s + __output_range * ((%s - %s) / __input_range);\n", in_output_vars[0], in_input_vars[3], in_input_vars[0], in_input_vars[1]);
		} break;
		case OP_TYPE_VECTOR_2D: {
			code += vformat("		vec2 __input_range = %s - %s;\n", in_input_vars[2], in_input_vars[1]);
			code += vformat("		vec2 __output_range = %s - %s;\n", in_input_vars[4], in_input_vars[3]);
			code += vformat("		%s = %s + __output_range * ((%s - %s) / __input_range);\n", in_output_vars[0], in_input_vars[3], in_input_vars[0], in_input_vars[1]);
		} break;
		case OP_TYPE_VECTOR_2D_SCALAR: {
			code += vformat("		vec2 __input_range = vec2(%s - %s);\n", in_input_vars[2], in_input_vars[1]);
			code += vformat("		vec2 __output_range = vec2(%s - %s);\n", in_input_vars[4], in_input_vars[3]);
			code += vformat("		%s = vec2(%s) + __output_range * ((%s - vec2(%s)) / __input_range);\n", in_output_vars[0], in_input_vars[3], in_input_vars[0], in_input_vars[1]);
		} break;
		case OP_TYPE_VECTOR_3D: {
			code += vformat("		vec3 __input_range = %s - %s;\n", in_input_vars[2], in_input_vars[1]);
			code += vformat("		vec3 __output_range = %s - %s;\n", in_input_vars[4], in_input_vars[3]);
			code += vformat("		%s = %s + __output_range * ((%s - %s) / __input_range);\n", in_output_vars[0], in_input_vars[3], in_input_vars[0], in_input_vars[1]);
		} break;
		case OP_TYPE_VECTOR_3D_SCALAR: {
			code += vformat("		vec3 __input_range = vec3(%s - %s);\n", in_input_vars[2], in_input_vars[1]);
			code += vformat("		vec3 __output_range = vec3(%s - %s);\n", in_input_vars[4], in_input_vars[3]);
			code += vformat("		%s = vec3(%s) + __output_range * ((%s - vec3(%s)) / __input_range);\n", in_output_vars[0], in_input_vars[3], in_input_vars[0], in_input_vars[1]);
		} break;
		case OP_TYPE_VECTOR_4D: {
			code += vformat("		vec4 __input_range = %s - %s;\n", in_input_vars[2], in_input_vars[1]);
			code += vformat("		vec4 __output_range = %s - %s;\n", in_input_vars[4], in_input_vars[3]);
			code += vformat("		%s = %s + __output_range * ((%s - %s) / __input_range);\n", in_output_vars[0], in_input_vars[3], in_input_vars[0], in_input_vars[1]);
		} break;
		case OP_TYPE_VECTOR_4D_SCALAR: {
			code += vformat("		vec4 __input_range = vec4(%s - %s);\n", in_input_vars[2], in_input_vars[1]);
			code += vformat("		vec4 __output_range = vec4(%s - %s);\n", in_input_vars[4], in_input_vars[3]);
			code += vformat("		%s = vec4(%s) + __output_range * ((%s - vec4(%s)) / __input_range);\n", in_output_vars[0], in_input_vars[3], in_input_vars[0], in_input_vars[1]);
		} break;
		default:
			break;
	}
	code += "	}\n";
	return code;
}

Vector<StringName> VisualShaderNodeRemap::get_editable_properties() const {
	return { "op_type" };
}

void VisualShaderNodeRemap::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_op_type", "op_type"), &VisualShaderNodeRemap::set_op_type);
	ClassRegistry::bind_method(D_METHOD("get_op_type"), &VisualShaderNodeRemap::get_op_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "op_type", PROPERTY_HINT_ENUM, "Scalar,Vector2,Vector2Scalar,Vector3,Vector3Scalar,Vector4,Vector4Scalar"), "set_op_type", "get_op_type");

	BIND_ENUM_VALUE(OP_TYPE_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_2D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_3D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(OP_TYPE_VECTOR_4D_SCALAR);
	BIND_ENUM_VALUE(OP_TYPE_MAX);
}

VisualShaderNodeRemap::VisualShaderNodeRemap() {
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, 1.0);
	set_input_port_default_value(3, 0.0);
	set_input_port_default_value(4, 1.0);

	simple_decl = false;
}

VisualShaderNode::Shape VisualShaderNodeRotationByAxis::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_3D, "input" }, { PORT_TYPE_SCALAR, "angle" }, { PORT_TYPE_VECTOR_3D, "axis" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_3D, "output" }, { PORT_TYPE_TRANSFORM, "rotationMat" } };
	return { "RotationByAxis", INPUTS, OUTPUTS };
}

bool VisualShaderNodeRotationByAxis::has_output_port_preview(int in_port_arg) const {
	if (in_port_arg == 0) {
		return true;
	}
	return false;
}

String VisualShaderNodeRotationByAxis::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	code += "	{\n";
	code += vformat("		float __angle = %s;\n", in_input_vars[1]);
	code += vformat("		vec3 __axis = normalize(%s);\n", in_input_vars[2]);
	code += vformat("		mat3 __rot_matrix = mat3(\n");
	code += vformat("			vec3( cos(__angle)+__axis.x*__axis.x*(1.0 - cos(__angle)), __axis.x*__axis.y*(1.0-cos(__angle))-__axis.z*sin(__angle), __axis.x*__axis.z*(1.0-cos(__angle))+__axis.y*sin(__angle) ),\n");
	code += vformat("			vec3( __axis.y*__axis.x*(1.0-cos(__angle))+__axis.z*sin(__angle), cos(__angle)+__axis.y*__axis.y*(1.0-cos(__angle)), __axis.y*__axis.z*(1.0-cos(__angle))-__axis.x*sin(__angle) ),\n");
	code += vformat("			vec3( __axis.z*__axis.x*(1.0-cos(__angle))-__axis.y*sin(__angle), __axis.z*__axis.y*(1.0-cos(__angle))+__axis.x*sin(__angle), cos(__angle)+__axis.z*__axis.z*(1.0-cos(__angle)) )\n");
	code += vformat("		);\n");
	if (is_output_port_connected(0)) {
		code += vformat("		%s = %s * __rot_matrix;\n", in_output_vars[0], in_input_vars[0]);
	}
	if (is_output_port_connected(1)) {
		code += vformat("		%s = mat4(__rot_matrix);\n", in_output_vars[1]);
	}
	code += "	}\n";
	return code;
}

VisualShaderNodeRotationByAxis::VisualShaderNodeRotationByAxis() {
	set_input_port_default_value(0, Vector3());
	set_input_port_default_value(1, 0.0);
	set_input_port_default_value(2, Vector3());

	simple_decl = false;
}

String VisualShaderNodeReroute::get_caption() const {
	return "Reroute";
}

int VisualShaderNodeReroute::get_input_port_count() const {
	return 1;
}

VisualShaderNodeReroute::PortType VisualShaderNodeReroute::get_input_port_type(int in_port_arg) const {
	return input_port_type;
}

String VisualShaderNodeReroute::get_input_port_name(int in_port_arg) const {
	return String();
}

int VisualShaderNodeReroute::get_output_port_count() const {
	return 1;
}

VisualShaderNodeReroute::PortType VisualShaderNodeReroute::get_output_port_type(int in_port_arg) const {
	return input_port_type;
}

String VisualShaderNodeReroute::get_output_port_name(int in_port_arg) const {
	return String();
}

String VisualShaderNodeReroute::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	for (int i = 0; i < get_output_port_count(); i++) {
		if (input_port_type == PORT_TYPE_SAMPLER) {
			continue;
		}

		String input = in_input_vars[0];
		if (input.is_empty()) {
			code += vformat("	%s;\n", in_output_vars[i]);
			continue;
		}
		code += vformat("	%s = %s;\n", in_output_vars[i], input);
	}
	return code;
}

void VisualShaderNodeReroute::_set_port_type(PortType in_type_arg) {
	input_port_type = in_type_arg;
	switch (in_type_arg) {
		case PORT_TYPE_SCALAR:
			set_input_port_default_value(0, 0.0);
			break;
		case PORT_TYPE_VECTOR_2D:
			set_input_port_default_value(0, Vector2());
			break;
		case PORT_TYPE_VECTOR_3D:
			set_input_port_default_value(0, Vector3());
			break;
		case PORT_TYPE_VECTOR_4D:
			set_input_port_default_value(0, Vector4());
			break;
		case PORT_TYPE_TRANSFORM:
			set_input_port_default_value(0, Transform3D());
			break;
		default:
			break;
	}
}

void VisualShaderNodeReroute::register_members() {
	ClassRegistry::bind_method(D_METHOD("_set_port_type", "port_type"), &VisualShaderNodeReroute::_set_port_type);
	ClassRegistry::bind_method(D_METHOD("get_port_type"), &VisualShaderNodeReroute::get_port_type);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "port_type", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_port_type", "get_port_type");
}

VisualShaderNodeReroute::VisualShaderNodeReroute() {
	set_input_port_default_value(0, 0.0);
}
