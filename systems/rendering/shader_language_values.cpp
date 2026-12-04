/**************************************************************************/
/*  shader_language_values.cpp                                            */

#include "core/object/object.h"
#include "systems/rendering/shader_language.h"

/* Conversions between shader constants and engine values. A uniform default is a list of scalars in the shader. The editor shows it as a Variant of the matching engine type. A property description tells the inspector which control to use. */

namespace shader_values {

using SL = ShaderLanguage;

/* The union member that holds each component of a constant. */
enum class Source {
	BOOLEAN,
	SIGNED,
	UNSIGNED,
	REAL,
};

struct Layout {
	SL::DataType type;
	Source source;
};

/* The shader types that carry a constant. The component count comes from get_datatype_component_count. */
constexpr Layout layouts[] = {
	{ SL::TYPE_BOOL, Source::BOOLEAN },
	{ SL::TYPE_BVEC2, Source::BOOLEAN },
	{ SL::TYPE_BVEC3, Source::BOOLEAN },
	{ SL::TYPE_BVEC4, Source::BOOLEAN },
	{ SL::TYPE_INT, Source::SIGNED },
	{ SL::TYPE_IVEC2, Source::SIGNED },
	{ SL::TYPE_IVEC3, Source::SIGNED },
	{ SL::TYPE_IVEC4, Source::SIGNED },
	{ SL::TYPE_UINT, Source::UNSIGNED },
	{ SL::TYPE_UVEC2, Source::UNSIGNED },
	{ SL::TYPE_UVEC3, Source::UNSIGNED },
	{ SL::TYPE_UVEC4, Source::UNSIGNED },
	{ SL::TYPE_FLOAT, Source::REAL },
	{ SL::TYPE_VEC2, Source::REAL },
	{ SL::TYPE_VEC3, Source::REAL },
	{ SL::TYPE_VEC4, Source::REAL },
	{ SL::TYPE_MAT2, Source::REAL },
	{ SL::TYPE_MAT3, Source::REAL },
	{ SL::TYPE_MAT4, Source::REAL },
};

const Layout *find_layout(SL::DataType in_type) {
	for (const Layout &layout : layouts) {
		if (layout.type == in_type) {
			return &layout;
		}
	}
	return nullptr;
}

int32_t read_integer(const SL::Scalar &in_scalar, Source in_source) {
	switch (in_source) {
		case Source::BOOLEAN:
			return in_scalar.boolean;
		case Source::SIGNED:
			return in_scalar.sint;
		default:
			return int32_t(in_scalar.uint);
	}
}

/* Reads a vector whose components start at in_first. The width picks the engine type. */
template <typename Element, int Width>
Element read_vector(const Vector<SL::Scalar> &in_value, int in_first) {
	if constexpr (Width == 2) {
		return Element(in_value[in_first].real, in_value[in_first + 1].real);
	} else if constexpr (Width == 3) {
		return Element(in_value[in_first].real, in_value[in_first + 1].real, in_value[in_first + 2].real);
	} else {
		return Element(in_value[in_first].real, in_value[in_first + 1].real, in_value[in_first + 2].real, in_value[in_first + 3].real);
	}
}

template <typename Packed, typename Element, int Width>
Packed pack_vectors(const Vector<SL::Scalar> &in_value, int in_count) {
	Packed packed;
	packed.resize(in_count);
	Element *out = packed.ptrw();
	for (int i = 0; i < in_count; i++) {
		out[i] = read_vector<Element, Width>(in_value, i * Width);
	}
	return packed;
}

PackedInt32Array pack_integers(const Vector<SL::Scalar> &in_value, Source in_source, int in_count) {
	PackedInt32Array packed;
	packed.resize(in_count);
	int32_t *out = packed.ptrw();
	for (int i = 0; i < in_count; i++) {
		out[i] = read_integer(in_value[i], in_source);
	}
	return packed;
}

PackedFloat32Array pack_reals(const Vector<SL::Scalar> &in_value, int in_count) {
	PackedFloat32Array packed;
	packed.resize(in_count);
	float *out = packed.ptrw();
	for (int i = 0; i < in_count; i++) {
		out[i] = in_value[i].real;
	}
	return packed;
}

/* An array of constants. Integers, floats and matrices are stored flat. Vectors of reals are stored as engine vectors, or as colors when the uniform is a color. */
Variant read_array(const Vector<SL::Scalar> &in_value, SL::DataType in_type, Source in_source, int in_array_size, bool in_as_color) {
	switch (in_type) {
		case SL::TYPE_VEC2:
			return Variant(pack_vectors<PackedVector2Array, Vector2, 2>(in_value, in_array_size));
		case SL::TYPE_VEC3:
			return in_as_color ? Variant(pack_vectors<PackedColorArray, Color, 3>(in_value, in_array_size)) : Variant(pack_vectors<PackedVector3Array, Vector3, 3>(in_value, in_array_size));
		case SL::TYPE_VEC4:
			return in_as_color ? Variant(pack_vectors<PackedColorArray, Color, 4>(in_value, in_array_size)) : Variant(pack_vectors<PackedVector4Array, Vector4, 4>(in_value, in_array_size));
		default:
			break;
	}
	const int count = in_array_size * int(SL::get_datatype_component_count(in_type));
	if (in_source == Source::REAL) {
		return Variant(pack_reals(in_value, count));
	}
	return Variant(pack_integers(in_value, in_source, count));
}

/* A boolean vector is stored as one integer with a bit for each component. */
Variant read_flags(const Vector<SL::Scalar> &in_value, int in_width) {
	int32_t bits = 0;
	for (int i = 0; i < in_width; i++) {
		bits |= in_value[i].sint << i;
	}
	return Variant(bits);
}

Variant read_integer_vector(const Vector<SL::Scalar> &in_value, Source in_source, int in_width) {
	const int32_t x = read_integer(in_value[0], in_source);
	const int32_t y = read_integer(in_value[1], in_source);
	if (in_width == 2) {
		return Variant(Vector2i(x, y));
	}
	const int32_t z = read_integer(in_value[2], in_source);
	if (in_width == 3) {
		return Variant(Vector3i(x, y, z));
	}
	return Variant(Vector4i(x, y, z, read_integer(in_value[3], in_source)));
}

/* Matrices are written row by row in the shader. The engine's 2D transform takes its columns first. */
Variant read_matrix(const Vector<SL::Scalar> &in_value, SL::DataType in_type) {
	switch (in_type) {
		case SL::TYPE_MAT2:
			return Variant(Transform2D(in_value[0].real, in_value[2].real, in_value[1].real, in_value[3].real, 0.0, 0.0));
		case SL::TYPE_MAT3:
			return Variant(Basis(in_value[0].real, in_value[1].real, in_value[2].real, in_value[3].real, in_value[4].real, in_value[5].real, in_value[6].real, in_value[7].real, in_value[8].real));
		default:
			return Variant(Projection(read_vector<Vector4, 4>(in_value, 0), read_vector<Vector4, 4>(in_value, 4), read_vector<Vector4, 4>(in_value, 8), read_vector<Vector4, 4>(in_value, 12)));
	}
}

Variant read_real_vector(const Vector<SL::Scalar> &in_value, int in_width, bool in_as_color) {
	switch (in_width) {
		case 2:
			return Variant(read_vector<Vector2, 2>(in_value, 0));
		case 3:
			return in_as_color ? Variant(read_vector<Color, 3>(in_value, 0)) : Variant(read_vector<Vector3, 3>(in_value, 0));
		default:
			return in_as_color ? Variant(read_vector<Color, 4>(in_value, 0)) : Variant(read_vector<Vector4, 4>(in_value, 0));
	}
}

/* One constant, which is a scalar, a vector or a matrix. */
Variant read_single(const Vector<SL::Scalar> &in_value, SL::DataType in_type, Source in_source, bool in_as_color) {
	const int width = int(SL::get_datatype_component_count(in_type));
	switch (in_type) {
		case SL::TYPE_MAT2:
		case SL::TYPE_MAT3:
		case SL::TYPE_MAT4:
			return read_matrix(in_value, in_type);
		case SL::TYPE_FLOAT:
			return Variant(in_value[0].real);
		case SL::TYPE_UINT:
			return Variant(in_value[0].uint);
		default:
			break;
	}
	switch (in_source) {
		case Source::BOOLEAN:
			return width == 1 ? Variant(in_value[0].boolean) : read_flags(in_value, width);
		case Source::REAL:
			return read_real_vector(in_value, width, in_as_color);
		default:
			return width == 1 ? Variant(in_value[0].sint) : read_integer_vector(in_value, in_source, width);
	}
}

template <typename Packed, typename Element>
Packed filled(int in_count, Element in_value) {
	Packed packed;
	packed.resize(in_count);
	packed.fill(in_value);
	return packed;
}

/* The zero value of an array. A color vector keeps the alpha of its own constructor. */
Variant make_zero_array(SL::DataType in_type, Source in_source, int in_array_size, bool in_as_color) {
	switch (in_type) {
		case SL::TYPE_VEC2:
			return Variant(filled<PackedVector2Array>(in_array_size, Vector2()));
		case SL::TYPE_VEC3:
			return in_as_color ? Variant(filled<PackedColorArray>(in_array_size, Color(0.0f, 0.0f, 0.0f))) : Variant(filled<PackedVector3Array>(in_array_size, Vector3()));
		case SL::TYPE_VEC4:
			return in_as_color ? Variant(filled<PackedColorArray>(in_array_size, Color(0.0f, 0.0f, 0.0f, 0.0f))) : Variant(filled<PackedVector4Array>(in_array_size, Vector4()));
		default:
			break;
	}
	const int count = in_array_size * int(SL::get_datatype_component_count(in_type));
	if (in_source == Source::REAL) {
		return Variant(filled<PackedFloat32Array>(count, 0.0f));
	}
	return Variant(filled<PackedInt32Array>(count, 0));
}

Variant make_zero_single(SL::DataType in_type, bool in_as_color) {
	switch (in_type) {
		case SL::TYPE_BOOL:
			return Variant(false);
		case SL::TYPE_FLOAT:
			return Variant(0.0);
		case SL::TYPE_IVEC2:
		case SL::TYPE_UVEC2:
			return Variant(Vector2i());
		case SL::TYPE_IVEC3:
		case SL::TYPE_UVEC3:
			return Variant(Vector3i());
		case SL::TYPE_IVEC4:
		case SL::TYPE_UVEC4:
			return Variant(Vector4i());
		case SL::TYPE_VEC2:
			return Variant(Vector2());
		case SL::TYPE_VEC3:
			return in_as_color ? Variant(Color()) : Variant(Vector3());
		case SL::TYPE_VEC4:
			return in_as_color ? Variant(Color()) : Variant(Vector4());
		case SL::TYPE_MAT2:
			return Variant(Transform2D());
		case SL::TYPE_MAT3:
			return Variant(Basis());
		case SL::TYPE_MAT4:
			return Variant(Projection());
		default:
			// Boolean vectors, integers and unsigned integers are all stored as one 64-bit integer.
			return Variant(int64_t(0));
	}
}

/* The editor property for a uniform whose engine type depends only on the shader type. */
struct PlainProperty {
	SL::DataType type;
	Variant::Type single;
	Variant::Type packed;
};

constexpr PlainProperty plain_properties[] = {
	{ SL::TYPE_IVEC2, Variant::VECTOR2I, Variant::PACKED_INT32_ARRAY },
	{ SL::TYPE_UVEC2, Variant::VECTOR2I, Variant::PACKED_INT32_ARRAY },
	{ SL::TYPE_IVEC3, Variant::VECTOR3I, Variant::PACKED_INT32_ARRAY },
	{ SL::TYPE_UVEC3, Variant::VECTOR3I, Variant::PACKED_INT32_ARRAY },
	{ SL::TYPE_IVEC4, Variant::VECTOR4I, Variant::PACKED_INT32_ARRAY },
	{ SL::TYPE_UVEC4, Variant::VECTOR4I, Variant::PACKED_INT32_ARRAY },
	{ SL::TYPE_VEC2, Variant::VECTOR2, Variant::PACKED_VECTOR2_ARRAY },
	{ SL::TYPE_MAT2, Variant::TRANSFORM2D, Variant::PACKED_FLOAT32_ARRAY },
	{ SL::TYPE_MAT3, Variant::BASIS, Variant::PACKED_FLOAT32_ARRAY },
	{ SL::TYPE_MAT4, Variant::PROJECTION, Variant::PACKED_FLOAT32_ARRAY },
};

/* The resource class that a sampler type accepts. */
struct TextureClass {
	SL::DataType type;
	const char *resource_class;
};

constexpr TextureClass texture_classes[] = {
	{ SL::TYPE_SAMPLER2D, "Texture2D" },
	{ SL::TYPE_ISAMPLER2D, "Texture2D" },
	{ SL::TYPE_USAMPLER2D, "Texture2D" },
	{ SL::TYPE_SAMPLER2DARRAY, "TextureLayered" },
	{ SL::TYPE_ISAMPLER2DARRAY, "TextureLayered" },
	{ SL::TYPE_USAMPLER2DARRAY, "TextureLayered" },
	{ SL::TYPE_SAMPLERCUBE, "TextureLayered" },
	{ SL::TYPE_SAMPLERCUBEARRAY, "TextureLayered" },
	{ SL::TYPE_SAMPLER3D, "Texture3D" },
	{ SL::TYPE_ISAMPLER3D, "Texture3D" },
	{ SL::TYPE_USAMPLER3D, "Texture3D" },
	{ SL::TYPE_SAMPLEREXT, "ExternalTexture" },
};

String range_text(const SL::ShaderNode::Uniform &in_uniform) {
	return rtos(in_uniform.hint_range[0]) + "," + rtos(in_uniform.hint_range[1]) + "," + rtos(in_uniform.hint_range[2]);
}

String flag_names(SL::DataType in_type) {
	switch (in_type) {
		case SL::TYPE_BVEC2:
			return "x,y";
		case SL::TYPE_BVEC3:
			return "x,y,z";
		case SL::TYPE_BVEC4:
			return "x,y,z,w";
		default:
			return RTR("On");
	}
}

/* Booleans and boolean vectors are edited as a set of flags. */
void describe_flags(const SL::ShaderNode::Uniform &in_uniform, PropertyInfo &out_info) {
	if (in_uniform.array_size > 0) {
		out_info.type = Variant::PACKED_INT32_ARRAY;
		out_info.hint = PROPERTY_HINT_TYPE_STRING;
		out_info.hint_string = itos(Variant::INT) + "/" + itos(PROPERTY_HINT_FLAGS) + ":" + flag_names(in_uniform.type);
	} else if (in_uniform.type == SL::TYPE_BOOL) {
		out_info.type = Variant::BOOL;
	} else {
		out_info.type = Variant::INT;
		out_info.hint = PROPERTY_HINT_FLAGS;
		out_info.hint_string = flag_names(in_uniform.type);
	}
}

/* Signed and unsigned integers share one editor type. An array of integers gets no range and no encoding hint, unsigned or not. */
void describe_integer(const SL::ShaderNode::Uniform &in_uniform, PropertyInfo &out_info) {
	if (in_uniform.array_size > 0) {
		out_info.type = Variant::PACKED_INT32_ARRAY;
		return;
	}
	out_info.type = Variant::INT;
	if (in_uniform.hint == SL::ShaderNode::Uniform::HINT_ENUM) {
		out_info.hint = PROPERTY_HINT_ENUM;
		out_info.hint_string = String(",").join(in_uniform.hint_enum_names);
		return;
	}
	out_info.hint = PROPERTY_HINT_RANGE;
	if (in_uniform.hint == SL::ShaderNode::Uniform::HINT_RANGE) {
		out_info.hint_string = range_text(in_uniform);
	} else if (in_uniform.type == SL::TYPE_UINT) {
		out_info.hint_string = "0," + itos(UINT32_MAX);
	} else {
		out_info.hint_string = itos(INT32_MIN) + "," + itos(INT32_MAX);
	}
}

void describe_float(const SL::ShaderNode::Uniform &in_uniform, PropertyInfo &out_info) {
	if (in_uniform.array_size > 0) {
		out_info.type = Variant::PACKED_FLOAT32_ARRAY;
		return;
	}
	out_info.type = Variant::FLOAT;
	if (in_uniform.hint == SL::ShaderNode::Uniform::HINT_RANGE) {
		out_info.hint = PROPERTY_HINT_RANGE;
		out_info.hint_string = range_text(in_uniform);
	}
}

/* A vec3 or vec4 is a color when its hint says so. Only a vec3 color hides the alpha channel. */
void describe_real_vector(const SL::ShaderNode::Uniform &in_uniform, PropertyInfo &out_info) {
	const bool is_array = in_uniform.array_size > 0;
	const bool is_vec3 = in_uniform.type == SL::TYPE_VEC3;
	if (SL::is_hint_color(in_uniform.hint)) {
		out_info.type = is_array ? Variant::PACKED_COLOR_ARRAY : Variant::COLOR;
		if (is_vec3) {
			out_info.hint = PROPERTY_HINT_COLOR_NO_ALPHA;
		}
	} else if (is_vec3) {
		out_info.type = is_array ? Variant::PACKED_VECTOR3_ARRAY : Variant::VECTOR3;
	} else {
		out_info.type = is_array ? Variant::PACKED_VECTOR4_ARRAY : Variant::VECTOR4;
	}
}

void describe_texture(const SL::ShaderNode::Uniform &in_uniform, const char *in_resource_class, PropertyInfo &out_info) {
	if (in_uniform.array_size > 0) {
		out_info.type = Variant::ARRAY;
		out_info.hint = PROPERTY_HINT_ARRAY_TYPE;
		out_info.hint_string = MAKE_RESOURCE_TYPE_HINT(in_resource_class);
	} else {
		out_info.type = Variant::OBJECT;
		out_info.hint = PROPERTY_HINT_RESOURCE_TYPE;
		out_info.hint_string = in_resource_class;
	}
}

/* Describes the types that need no hint logic of their own. */
void describe_by_table(const SL::ShaderNode::Uniform &in_uniform, PropertyInfo &out_info) {
	for (const PlainProperty &plain : plain_properties) {
		if (plain.type == in_uniform.type) {
			out_info.type = in_uniform.array_size > 0 ? plain.packed : plain.single;
			return;
		}
	}
	for (const TextureClass &texture : texture_classes) {
		if (texture.type == in_uniform.type) {
			describe_texture(in_uniform, texture.resource_class, out_info);
			return;
		}
	}
}

} // namespace shader_values

Variant ShaderLanguage::constant_value_to_variant(const Vector<Scalar> &in_value, DataType in_type_arg, int in_array_size, ShaderNode::Uniform::Hint in_hint) {
	const shader_values::Layout *layout = shader_values::find_layout(in_type_arg);
	if (in_value.is_empty() || layout == nullptr) {
		return Variant();
	}
	const bool as_color = is_hint_color(in_hint);
	if (in_array_size > 0) {
		return shader_values::read_array(in_value, in_type_arg, layout->source, in_array_size, as_color);
	}
	return shader_values::read_single(in_value, in_type_arg, layout->source, as_color);
}

Variant ShaderLanguage::get_default_datatype_value(DataType in_type_arg, int in_array_size, ShaderNode::Uniform::Hint in_hint) {
	const shader_values::Layout *layout = shader_values::find_layout(in_type_arg);
	if (layout == nullptr) {
		return Variant();
	}
	// Unlike a constant, a default is a color only for the plain color hint.
	const bool as_color = in_hint == ShaderNode::Uniform::HINT_SOURCE_COLOR;
	if (in_array_size > 0) {
		return shader_values::make_zero_array(in_type_arg, layout->source, in_array_size, as_color);
	}
	return shader_values::make_zero_single(in_type_arg, as_color);
}

PropertyInfo ShaderLanguage::uniform_to_property_info(const ShaderNode::Uniform &in_uniform) {
	PropertyInfo info;
	switch (in_uniform.type) {
		case TYPE_BOOL:
		case TYPE_BVEC2:
		case TYPE_BVEC3:
		case TYPE_BVEC4:
			shader_values::describe_flags(in_uniform, info);
			break;
		case TYPE_INT:
		case TYPE_UINT:
			shader_values::describe_integer(in_uniform, info);
			break;
		case TYPE_FLOAT:
			shader_values::describe_float(in_uniform, info);
			break;
		case TYPE_VEC3:
		case TYPE_VEC4:
			shader_values::describe_real_vector(in_uniform, info);
			break;
		default:
			shader_values::describe_by_table(in_uniform, info);
			break;
	}
	info.usage = in_uniform.property_usage;
	return info;
}
