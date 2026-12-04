/**************************************************************************/
/*  shader_language.h                                                     */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/list.h"
#include "core/containers/rb_map.h"
#include "core/containers/safe_refcount.h"
#include "core/object/property_info.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"
#include "core/typedefs.h"
#include "core/variant/variant.h"

#ifdef TOOLS_ENABLED
#include "core/object/editor_language.h"
#endif

#ifdef DEBUG_ENABLED
#include "systems/rendering/shader_warnings.h"
#endif // DEBUG_ENABLED

class ShaderLanguage {
public:
	struct TkPos {
		int char_idx;
		int tk_line;
	};

	enum TokenType {
		TK_EMPTY,
		TK_IDENTIFIER,
		TK_TRUE,
		TK_FALSE,
		TK_FLOAT_CONSTANT,
		TK_INT_CONSTANT,
		TK_UINT_CONSTANT,
		TK_STRING_CONSTANT,
		TK_TYPE_VOID,
		TK_TYPE_BOOL,
		TK_TYPE_BVEC2,
		TK_TYPE_BVEC3,
		TK_TYPE_BVEC4,
		TK_TYPE_INT,
		TK_TYPE_IVEC2,
		TK_TYPE_IVEC3,
		TK_TYPE_IVEC4,
		TK_TYPE_UINT,
		TK_TYPE_UVEC2,
		TK_TYPE_UVEC3,
		TK_TYPE_UVEC4,
		TK_TYPE_FLOAT,
		TK_TYPE_VEC2,
		TK_TYPE_VEC3,
		TK_TYPE_VEC4,
		TK_TYPE_MAT2,
		TK_TYPE_MAT3,
		TK_TYPE_MAT4,
		TK_TYPE_SAMPLER2D,
		TK_TYPE_ISAMPLER2D,
		TK_TYPE_USAMPLER2D,
		TK_TYPE_SAMPLER2DARRAY,
		TK_TYPE_ISAMPLER2DARRAY,
		TK_TYPE_USAMPLER2DARRAY,
		TK_TYPE_SAMPLER3D,
		TK_TYPE_ISAMPLER3D,
		TK_TYPE_USAMPLER3D,
		TK_TYPE_SAMPLERCUBE,
		TK_TYPE_SAMPLERCUBEARRAY,
		TK_TYPE_SAMPLEREXT,
		TK_INTERPOLATION_FLAT,
		TK_INTERPOLATION_SMOOTH,
		TK_CONST,
		TK_STRUCT,
		TK_PRECISION_LOW,
		TK_PRECISION_MID,
		TK_PRECISION_HIGH,
		TK_OP_EQUAL,
		TK_OP_NOT_EQUAL,
		TK_OP_LESS,
		TK_OP_LESS_EQUAL,
		TK_OP_GREATER,
		TK_OP_GREATER_EQUAL,
		TK_OP_AND,
		TK_OP_OR,
		TK_OP_NOT,
		TK_OP_ADD,
		TK_OP_SUB,
		TK_OP_MUL,
		TK_OP_DIV,
		TK_OP_MOD,
		TK_OP_SHIFT_LEFT,
		TK_OP_SHIFT_RIGHT,
		TK_OP_ASSIGN,
		TK_OP_ASSIGN_ADD,
		TK_OP_ASSIGN_SUB,
		TK_OP_ASSIGN_MUL,
		TK_OP_ASSIGN_DIV,
		TK_OP_ASSIGN_MOD,
		TK_OP_ASSIGN_SHIFT_LEFT,
		TK_OP_ASSIGN_SHIFT_RIGHT,
		TK_OP_ASSIGN_BIT_AND,
		TK_OP_ASSIGN_BIT_OR,
		TK_OP_ASSIGN_BIT_XOR,
		TK_OP_BIT_AND,
		TK_OP_BIT_OR,
		TK_OP_BIT_XOR,
		TK_OP_BIT_INVERT,
		TK_OP_INCREMENT,
		TK_OP_DECREMENT,
		TK_CF_IF,
		TK_CF_ELSE,
		TK_CF_FOR,
		TK_CF_WHILE,
		TK_CF_DO,
		TK_CF_SWITCH,
		TK_CF_CASE,
		TK_CF_DEFAULT,
		TK_CF_BREAK,
		TK_CF_CONTINUE,
		TK_CF_RETURN,
		TK_CF_DISCARD,
		TK_BRACKET_OPEN,
		TK_BRACKET_CLOSE,
		TK_CURLY_BRACKET_OPEN,
		TK_CURLY_BRACKET_CLOSE,
		TK_PARENTHESIS_OPEN,
		TK_PARENTHESIS_CLOSE,
		TK_QUESTION,
		TK_COMMA,
		TK_COLON,
		TK_SEMICOLON,
		TK_PERIOD,
		TK_UNIFORM,
		TK_UNIFORM_GROUP,
		TK_INSTANCE,
		TK_GLOBAL,
		TK_VARYING,
		TK_ARG_IN,
		TK_ARG_OUT,
		TK_ARG_INOUT,
		TK_RENDER_MODE,
		TK_STENCIL_MODE,
		TK_HINT_DEFAULT_WHITE_TEXTURE,
		TK_HINT_DEFAULT_BLACK_TEXTURE,
		TK_HINT_DEFAULT_TRANSPARENT_TEXTURE,
		TK_HINT_NORMAL_TEXTURE,
		TK_HINT_ROUGHNESS_NORMAL_TEXTURE,
		TK_HINT_ROUGHNESS_R,
		TK_HINT_ROUGHNESS_G,
		TK_HINT_ROUGHNESS_B,
		TK_HINT_ROUGHNESS_A,
		TK_HINT_ROUGHNESS_GRAY,
		TK_HINT_ANISOTROPY_TEXTURE,
		TK_HINT_SOURCE_COLOR,
		TK_HINT_COLOR_CONVERSION_DISABLED,
		TK_HINT_RANGE,
		TK_HINT_ENUM,
		TK_HINT_INSTANCE_INDEX,
		TK_HINT_SCREEN_TEXTURE,
		TK_HINT_NORMAL_ROUGHNESS_TEXTURE,
		TK_HINT_DEPTH_TEXTURE,
		TK_HINT_BLIT_SOURCE0,
		TK_HINT_BLIT_SOURCE1,
		TK_HINT_BLIT_SOURCE2,
		TK_HINT_BLIT_SOURCE3,
		TK_FILTER_NEAREST,
		TK_FILTER_LINEAR,
		TK_FILTER_NEAREST_MIPMAP,
		TK_FILTER_LINEAR_MIPMAP,
		TK_FILTER_NEAREST_MIPMAP_ANISOTROPIC,
		TK_FILTER_LINEAR_MIPMAP_ANISOTROPIC,
		TK_REPEAT_ENABLE,
		TK_REPEAT_DISABLE,
		TK_HINT_NO_STORAGE,
		TK_HINT_NO_EDITOR,
		TK_SHADER_TYPE,
		TK_CURSOR,
		TK_ERROR,
		TK_EOF,
		TK_MAX
	};

/* COMPILER */

// lame work around to Apple defining this as a macro in 10.12 SDK
#ifdef TYPE_BOOL
#undef TYPE_BOOL
#endif

	enum DataType {
		TYPE_VOID,
		TYPE_BOOL,
		TYPE_BVEC2,
		TYPE_BVEC3,
		TYPE_BVEC4,
		TYPE_INT,
		TYPE_IVEC2,
		TYPE_IVEC3,
		TYPE_IVEC4,
		TYPE_UINT,
		TYPE_UVEC2,
		TYPE_UVEC3,
		TYPE_UVEC4,
		TYPE_FLOAT,
		TYPE_VEC2,
		TYPE_VEC3,
		TYPE_VEC4,
		TYPE_MAT2,
		TYPE_MAT3,
		TYPE_MAT4,
		TYPE_SAMPLER2D,
		TYPE_ISAMPLER2D,
		TYPE_USAMPLER2D,
		TYPE_SAMPLER2DARRAY,
		TYPE_ISAMPLER2DARRAY,
		TYPE_USAMPLER2DARRAY,
		TYPE_SAMPLER3D,
		TYPE_ISAMPLER3D,
		TYPE_USAMPLER3D,
		TYPE_SAMPLERCUBE,
		TYPE_SAMPLERCUBEARRAY,
		TYPE_SAMPLEREXT,
		TYPE_STRUCT,
		TYPE_MAX
	};

	enum DataPrecision {
		PRECISION_LOWP,
		PRECISION_MEDIUMP,
		PRECISION_HIGHP,
		PRECISION_DEFAULT,
	};

	enum DataInterpolation {
		INTERPOLATION_FLAT,
		INTERPOLATION_SMOOTH,
		INTERPOLATION_DEFAULT,
	};

	enum Operator {
		OP_EQUAL,
		OP_NOT_EQUAL,
		OP_LESS,
		OP_LESS_EQUAL,
		OP_GREATER,
		OP_GREATER_EQUAL,
		OP_AND,
		OP_OR,
		OP_NOT,
		OP_NEGATE,
		OP_ADD,
		OP_SUB,
		OP_MUL,
		OP_DIV,
		OP_MOD,
		OP_SHIFT_LEFT,
		OP_SHIFT_RIGHT,
		OP_ASSIGN,
		OP_ASSIGN_ADD,
		OP_ASSIGN_SUB,
		OP_ASSIGN_MUL,
		OP_ASSIGN_DIV,
		OP_ASSIGN_MOD,
		OP_ASSIGN_SHIFT_LEFT,
		OP_ASSIGN_SHIFT_RIGHT,
		OP_ASSIGN_BIT_AND,
		OP_ASSIGN_BIT_OR,
		OP_ASSIGN_BIT_XOR,
		OP_BIT_AND,
		OP_BIT_OR,
		OP_BIT_XOR,
		OP_BIT_INVERT,
		OP_INCREMENT,
		OP_DECREMENT,
		OP_SELECT_IF,
		OP_SELECT_ELSE, //used only internally, then only IF appears with 3 arguments
		OP_POST_INCREMENT,
		OP_POST_DECREMENT,
		OP_CALL,
		OP_CONSTRUCT,
		OP_STRUCT,
		OP_INDEX,
		OP_EMPTY,
		OP_MAX
	};

	/* How many operands an operator takes when a run of operators is reduced. */
	enum OperatorArity {
		ARITY_BINARY,
		ARITY_UNARY,
		ARITY_TERNARY,
	};

	enum FlowOperation {
		FLOW_OP_IF,
		FLOW_OP_RETURN,
		FLOW_OP_FOR,
		FLOW_OP_WHILE,
		FLOW_OP_DO,
		FLOW_OP_BREAK,
		FLOW_OP_SWITCH,
		FLOW_OP_CASE,
		FLOW_OP_DEFAULT,
		FLOW_OP_CONTINUE,
		FLOW_OP_DISCARD
	};

	enum ArgumentQualifier {
		ARGUMENT_QUALIFIER_IN,
		ARGUMENT_QUALIFIER_OUT,
		ARGUMENT_QUALIFIER_INOUT,
	};

	enum SubClassTag {
		TAG_GLOBAL,
		TAG_ARRAY,
	};

	enum TextureFilter {
		FILTER_NEAREST,
		FILTER_LINEAR,
		FILTER_NEAREST_MIPMAP,
		FILTER_LINEAR_MIPMAP,
		FILTER_NEAREST_MIPMAP_ANISOTROPIC,
		FILTER_LINEAR_MIPMAP_ANISOTROPIC,
		FILTER_DEFAULT,
	};

	enum TextureRepeat {
		REPEAT_DISABLE,
		REPEAT_ENABLE,
		REPEAT_DEFAULT,
	};

	enum {
		MAX_INSTANCE_UNIFORM_INDICES = 16
	};

	struct VaryingFunctionNames {
		StringName fragment;
		StringName vertex;
		StringName light;
		VaryingFunctionNames() {
			fragment = "fragment";
			vertex = "vertex";
			light = "light";
		}
	};

	union Scalar {
		bool boolean = false;
		float real;
		int32_t sint;
		uint32_t uint;
	};

	struct Node {
		Node *next = nullptr;

		enum Type {
			NODE_TYPE_SHADER,
			NODE_TYPE_FUNCTION,
			NODE_TYPE_BLOCK,
			NODE_TYPE_VARIABLE,
			NODE_TYPE_VARIABLE_DECLARATION,
			NODE_TYPE_CONSTANT,
			NODE_TYPE_OPERATOR,
			NODE_TYPE_CONTROL_FLOW,
			NODE_TYPE_MEMBER,
			NODE_TYPE_ARRAY,
			NODE_TYPE_ARRAY_CONSTRUCT,
			NODE_TYPE_STRUCT,
		};

		Type type;

		virtual DataType get_datatype() const { return TYPE_VOID; }
		virtual String get_datatype_name() const { return ""; }
		virtual int get_array_size() const { return 0; }
		virtual bool is_indexed() const { return false; }
		virtual Vector<Scalar> get_values() const { return Vector<Scalar>(); }

		Node(Type t) :
				type(t) {}
		virtual ~Node() {}
	};

	template <typename T>
	T *alloc_node() {
		T *node = heap_new(T);
		node->next = nodes;
		nodes = node;
		return node;
	}

	Node *nodes = nullptr;

	struct OperatorNode : public Node {
		DataType return_cache = TYPE_VOID;
		DataPrecision return_precision_cache = PRECISION_DEFAULT;
		int return_array_size = 0;
		Operator op = OP_EQUAL;
		StringName struct_name;
		Vector<Node *> arguments;
		Vector<Scalar> values;

		virtual DataType get_datatype() const override { return return_cache; }
		virtual String get_datatype_name() const override { return String(struct_name); }
		virtual int get_array_size() const override { return return_array_size; }
		virtual bool is_indexed() const override { return op == OP_INDEX; }
		virtual Vector<Scalar> get_values() const override { return values; }

		OperatorNode() :
				Node(NODE_TYPE_OPERATOR) {}
	};

	struct VariableNode : public Node {
		DataType datatype_cache = TYPE_VOID;
		StringName name;
		StringName rname;
		StringName struct_name;
		bool is_const = false;
		bool is_local = false;

		virtual DataType get_datatype() const override { return datatype_cache; }
		virtual String get_datatype_name() const override { return String(struct_name); }

		VariableNode() :
				Node(NODE_TYPE_VARIABLE) {}
	};

	struct VariableDeclarationNode : public Node {
		DataPrecision precision = PRECISION_DEFAULT;
		DataType datatype = TYPE_VOID;
		String struct_name;
		bool is_const = false;

		struct Declaration {
			StringName name;
			uint32_t size = 0U;
			Node *size_expression = nullptr;
			Vector<Node *> initializer;
			bool single_expression = false;
		};
		Vector<Declaration> declarations;

		virtual DataType get_datatype() const override { return datatype; }

		VariableDeclarationNode() :
				Node(NODE_TYPE_VARIABLE_DECLARATION) {}
	};

	struct ArrayNode : public Node {
		DataType datatype_cache = TYPE_VOID;
		StringName struct_name;
		StringName name;
		Node *index_expression = nullptr;
		Node *call_expression = nullptr;
		Node *assign_expression = nullptr;
		bool is_const = false;
		int array_size = 0;
		bool is_local = false;

		virtual DataType get_datatype() const override { return call_expression ? call_expression->get_datatype() : datatype_cache; }
		virtual String get_datatype_name() const override { return call_expression ? call_expression->get_datatype_name() : String(struct_name); }
		virtual int get_array_size() const override { return (index_expression || call_expression) ? 0 : array_size; }
		virtual bool is_indexed() const override { return index_expression != nullptr; }

		ArrayNode() :
				Node(NODE_TYPE_ARRAY) {}
	};

	struct ArrayConstructNode : public Node {
		DataType datatype = TYPE_VOID;
		String struct_name;
		Vector<Node *> initializer;

		virtual DataType get_datatype() const override { return datatype; }
		virtual String get_datatype_name() const override { return struct_name; }
		virtual int get_array_size() const override { return initializer.size(); }

		ArrayConstructNode() :
				Node(NODE_TYPE_ARRAY_CONSTRUCT) {}
	};

	struct ConstantNode : public Node {
		DataType datatype = TYPE_VOID;
		String struct_name = "";
		int array_size = 0;

		Vector<Scalar> values;
		Vector<VariableDeclarationNode::Declaration> array_declarations;

		virtual DataType get_datatype() const override { return datatype; }
		virtual String get_datatype_name() const override { return struct_name; }
		virtual int get_array_size() const override { return array_size; }
		virtual Vector<Scalar> get_values() const override {
			return values;
		}

		ConstantNode() :
				Node(NODE_TYPE_CONSTANT) {}
	};

	struct FunctionNode;

	struct BlockNode : public Node {
		FunctionNode *parent_function = nullptr;
		BlockNode *parent_block = nullptr;

		enum BlockType {
			BLOCK_TYPE_STANDARD,
			BLOCK_TYPE_FOR_INIT,
			BLOCK_TYPE_FOR_CONDITION,
			BLOCK_TYPE_FOR_EXPRESSION,
			BLOCK_TYPE_SWITCH,
			BLOCK_TYPE_CASE,
			BLOCK_TYPE_DEFAULT,
		};

		int block_type = BLOCK_TYPE_STANDARD;
		SubClassTag block_tag = SubClassTag::TAG_GLOBAL;

		struct Variable {
			DataType type;
			StringName struct_name;
			DataPrecision precision;
			int line; //for completion
			int array_size;
			bool is_const;
			Vector<Scalar> values;
		};

		HashMap<StringName, Variable> variables;
		List<Node *> statements;
		bool single_statement = false;
		bool use_comma_between_statements = false;
		bool use_op_eval = true;

		DataType expected_type = TYPE_VOID;
		HashSet<int> constants;

		BlockNode() :
				Node(NODE_TYPE_BLOCK) {}
	};

	struct ControlFlowNode : public Node {
		FlowOperation flow_op = FLOW_OP_IF;
		Vector<Node *> expressions;
		Vector<BlockNode *> blocks;

		ControlFlowNode() :
				Node(NODE_TYPE_CONTROL_FLOW) {}
	};

	struct MemberNode : public Node {
		DataType basetype = TYPE_VOID;
		bool basetype_const = false;
		StringName base_struct_name;
		DataPrecision precision = PRECISION_DEFAULT;
		DataType datatype = TYPE_VOID;
		int array_size = 0;
		StringName struct_name;
		StringName name;
		Node *owner = nullptr;
		Node *index_expression = nullptr;
		Node *assign_expression = nullptr;
		Node *call_expression = nullptr;
		bool has_swizzling_duplicates = false;

		virtual DataType get_datatype() const override { return call_expression ? call_expression->get_datatype() : datatype; }
		virtual String get_datatype_name() const override { return call_expression ? call_expression->get_datatype_name() : String(struct_name); }
		virtual int get_array_size() const override { return (index_expression || call_expression) ? 0 : array_size; }
		virtual bool is_indexed() const override { return index_expression != nullptr || call_expression != nullptr; }

		MemberNode() :
				Node(NODE_TYPE_MEMBER) {}
	};

	struct StructNode : public Node {
		List<MemberNode *> members;
		StructNode() :
				Node(NODE_TYPE_STRUCT) {}
	};

	struct ShaderNode : public Node {
		struct Constant {
			StringName name;
			DataType type;
			StringName struct_name;
			DataPrecision precision;
			Node *initializer = nullptr;
			int array_size;
		};

		struct Function {
			StringName name;
			StringName rname;
			FunctionNode *function = nullptr;
			HashSet<StringName> uses_function;
			bool callable;
		};

		struct Struct {
			StringName name;
			StructNode *shader_struct = nullptr;
		};

		struct Varying {
			enum Stage {
				STAGE_UNKNOWN,
				STAGE_VERTEX,
				STAGE_FRAGMENT,
			};

			Stage stage = STAGE_UNKNOWN;
			DataType type = TYPE_VOID;
			DataInterpolation interpolation = INTERPOLATION_FLAT;
			DataPrecision precision = PRECISION_DEFAULT;
			int array_size = 0;
			TkPos tkpos;

			uint32_t get_size() const {
				uint32_t size = 1;
				if (array_size > 0) {
					size = (uint32_t)array_size;
				}

				switch (type) {
					case TYPE_MAT2:
						size *= 2;
						break;
					case TYPE_MAT3:
						size *= 3;
						break;
					case TYPE_MAT4:
						size *= 4;
						break;
					default:
						break;
				}
				return size;
			}

			Varying() {}
		};

		struct Uniform {
			enum Hint {
				HINT_NONE,
				HINT_RANGE,
				HINT_ENUM,
				HINT_SOURCE_COLOR,
				HINT_COLOR_CONVERSION_DISABLED,
				HINT_NORMAL,
				HINT_ROUGHNESS_NORMAL,
				HINT_ROUGHNESS_R,
				HINT_ROUGHNESS_G,
				HINT_ROUGHNESS_B,
				HINT_ROUGHNESS_A,
				HINT_ROUGHNESS_GRAY,
				HINT_DEFAULT_BLACK,
				HINT_DEFAULT_WHITE,
				HINT_DEFAULT_TRANSPARENT,
				HINT_ANISOTROPY,
				HINT_SCREEN_TEXTURE,
				HINT_BLIT_SOURCE0,
				HINT_BLIT_SOURCE1,
				HINT_BLIT_SOURCE2,
				HINT_BLIT_SOURCE3,
				HINT_NORMAL_ROUGHNESS_TEXTURE,
				HINT_DEPTH_TEXTURE,
				HINT_MAX
			};

			enum Scope {
				SCOPE_LOCAL,
				SCOPE_INSTANCE,
				SCOPE_GLOBAL,
			};

			int order = 0;
			int prop_order = 0;
			int texture_order = 0;
			int texture_binding = 0;
			DataType type = TYPE_VOID;
			DataPrecision precision = PRECISION_DEFAULT;
			int array_size = 0;
			Vector<Scalar> default_value;
			Scope scope = SCOPE_LOCAL;
			Hint hint = HINT_NONE;
			bool use_color = false;
			TextureFilter filter = FILTER_DEFAULT;
			TextureRepeat repeat = REPEAT_DEFAULT;
			float hint_range[3];
			PackedStringArray hint_enum_names;
			uint32_t property_usage = PROPERTY_USAGE_DEFAULT;
			int instance_index = 0;
			String group;

			_FORCE_INLINE_ bool is_texture() const {
				// Order is assigned to -1 for texture uniforms.
				return order < 0;
			}

			Uniform() {
				hint_range[0] = 0.0f;
				hint_range[1] = 1.0f;
				hint_range[2] = 0.001f;
			}
		};

		HashMap<StringName, Constant> constants;
		HashMap<StringName, Varying> varyings;
		HashMap<StringName, Uniform> uniforms;
		HashMap<StringName, Struct> structs;
		HashMap<StringName, Function> functions;
		Vector<StringName> render_modes;
		Vector<StringName> stencil_modes;
		int stencil_reference = -1;

		Vector<Function> vfunctions;
		Vector<Constant> vconstants;
		Vector<Struct> vstructs;

		ShaderNode() :
				Node(NODE_TYPE_SHADER) {}
	};

	struct FunctionNode : public Node {
		struct Argument {
			ArgumentQualifier qualifier;
			StringName name;
			DataType type;
			StringName struct_name;
			DataPrecision precision;
			//for passing textures as arguments
			bool tex_argument_check = false;
			TextureFilter tex_argument_filter;
			TextureRepeat tex_argument_repeat;
			bool tex_builtin_check = false;
			StringName tex_builtin;
			ShaderNode::Uniform::Hint tex_hint = ShaderNode::Uniform::HINT_NONE;
			bool is_const = false;
			int array_size = 0;

			HashMap<StringName, HashSet<int>> tex_argument_connect;
		};

		StringName name;
		StringName rname;
		DataType return_type = TYPE_VOID;
		StringName return_struct_name;
		DataPrecision return_precision = PRECISION_DEFAULT;
		int return_array_size = 0;
		Vector<Argument> arguments;
		BlockNode *body = nullptr;
		bool can_discard = false;

		virtual DataType get_datatype() const override { return return_type; }
		virtual String get_datatype_name() const override { return String(return_struct_name); }
		virtual int get_array_size() const override { return return_array_size; }

		FunctionNode() :
				Node(NODE_TYPE_FUNCTION) {}
	};

	struct UniformOrderComparator {
		_FORCE_INLINE_ bool operator()(const Pair<StringName, int> &A, const Pair<StringName, int> &B) const {
			return A.second < B.second;
		}
	};

	struct Expression {
		bool is_op;
		union {
			Operator op;
			Node *node = nullptr;
		};
	};

	struct ExpressionInfo {
		Vector<Expression> *expression = nullptr;
		TokenType tt_break = TK_EMPTY;
		bool is_last_expr = false;
	};

	struct VarInfo {
		StringName name;
		DataType type;
	};

	enum CompletionType {
		COMPLETION_NONE,
		COMPLETION_SHADER_TYPE,
		COMPLETION_RENDER_MODE,
		COMPLETION_STENCIL_MODE,
		COMPLETION_MAIN_FUNCTION,
		COMPLETION_IDENTIFIER,
		COMPLETION_FUNCTION_CALL,
		COMPLETION_CALL_ARGUMENTS,
		COMPLETION_INDEX,
		COMPLETION_STRUCT,
		COMPLETION_HINT,
	};

	struct Token {
		TokenType type;
		StringName text;
		double constant;
		uint16_t line;
		bool is_integer_constant() const {
			return type == TK_INT_CONSTANT || type == TK_UINT_CONSTANT;
		}
	};

	static String get_operator_text(Operator in_op);
	static String get_token_text(Token in_token);

	static bool is_token_datatype(TokenType in_type_arg);
	static bool is_token_variable_datatype(TokenType in_type_arg);
	static DataType get_token_datatype(TokenType in_type_arg);
	static bool is_token_interpolation(TokenType in_type_arg);
	static DataInterpolation get_token_interpolation(TokenType in_type_arg);
	static bool is_token_precision(TokenType in_type_arg);
	static bool is_token_arg_qual(TokenType in_type_arg);
	static DataPrecision get_token_precision(TokenType in_type_arg);
	static String get_precision_name(DataPrecision in_type_arg);
	static String get_interpolation_name(DataInterpolation in_interpolation);
	static String get_datatype_name(DataType in_type_arg);
	static String get_uniform_hint_name(ShaderNode::Uniform::Hint in_hint);
	static String get_texture_filter_name(TextureFilter in_filter);
	static String get_texture_repeat_name(TextureRepeat in_repeat);
	static String get_unset_property_usage_name(PropertyUsageFlags in_usage);
	static bool is_token_nonvoid_datatype(TokenType in_type_arg);
	static bool is_token_operator(TokenType in_type_arg);
	static bool is_token_operator_assign(TokenType in_type_arg);
	static bool is_token_hint(TokenType in_type_arg);

	static bool convert_operator(const OperatorNode *in_operator, DataType in_to_type, Scalar *in_value = nullptr, bool in_in_constructor = false);
	static bool convert_constant(const ConstantNode *in_constant, DataType in_to_type, Scalar *in_value = nullptr, bool in_in_constructor = false);
	static bool convert_scalar(DataType in_from_type, DataType in_to_type, const Scalar *in_scalar = nullptr, Scalar *in_value = nullptr);
	static bool convert_boolean_scalar(DataType in_from_type, DataType in_to_type, const Scalar *in_scalar = nullptr, Scalar *in_value = nullptr);

	static DataType get_scalar_type(DataType in_type_arg);
	static int get_cardinality(DataType in_type_arg);
	static bool is_scalar_type(DataType in_type_arg);
	static bool is_float_type(DataType in_type_arg);
	static bool is_sampler_type(DataType in_type_arg);
	static bool is_hint_color(ShaderNode::Uniform::Hint in_hint);
	static Variant constant_value_to_variant(const Vector<Scalar> &in_value, DataType in_type_arg, int in_array_size, ShaderLanguage::ShaderNode::Uniform::Hint in_hint = ShaderLanguage::ShaderNode::Uniform::HINT_NONE);
	static Variant get_default_datatype_value(DataType in_type_arg, int in_array_size, ShaderLanguage::ShaderNode::Uniform::Hint in_hint);
	static PropertyInfo uniform_to_property_info(const ShaderNode::Uniform &in_uniform);
	static uint32_t get_datatype_size(DataType in_type_arg);
	static uint32_t get_datatype_component_count(DataType in_type_arg);

	static void get_keyword_list(List<String> *out_keywords);
	static bool is_control_flow_keyword(String in_keyword_arg);
	static void get_builtin_funcs(List<String> *out_keywords);

	static SafeNumeric<int> instance_counter;

	struct BuiltInInfo {
		DataType type = TYPE_VOID;
		bool constant = false;
		Vector<Scalar> values;

		BuiltInInfo() {}

		BuiltInInfo(DataType in_type_arg, bool in_constant = false, const Vector<Scalar> &in_values_arg = {}) :
				type(in_type_arg),
				constant(in_constant),
				values(in_values_arg) {}
	};

	struct StageFunctionInfo {
		struct Argument {
			StringName name;
			DataType type;

			Argument(const StringName &in_name_arg = StringName(), DataType in_type_arg = TYPE_VOID) {
				name = in_name_arg;
				type = in_type_arg;
			}
		};

		Vector<Argument> arguments;
		DataType return_type = TYPE_VOID;
		String skip_function;
	};

	struct ModeInfo {
		StringName name;
		Vector<StringName> options;

		ModeInfo() {}

		ModeInfo(const StringName &in_name_arg) :
				name(in_name_arg) {
		}

		ModeInfo(const StringName &in_name_arg, const StringName &in_arg1, const StringName &in_arg2) :
				name(in_name_arg) {
			options.push_back(in_arg1);
			options.push_back(in_arg2);
		}

		ModeInfo(const StringName &in_name_arg, const StringName &in_arg1, const StringName &in_arg2, const StringName &in_arg3) :
				name(in_name_arg) {
			options.push_back(in_arg1);
			options.push_back(in_arg2);
			options.push_back(in_arg3);
		}

		ModeInfo(const StringName &in_name_arg, const StringName &in_arg1, const StringName &in_arg2, const StringName &in_arg3, const StringName &in_arg4) :
				name(in_name_arg) {
			options.push_back(in_arg1);
			options.push_back(in_arg2);
			options.push_back(in_arg3);
			options.push_back(in_arg4);
		}

		ModeInfo(const StringName &in_name_arg, const StringName &in_arg1, const StringName &in_arg2, const StringName &in_arg3, const StringName &in_arg4, const StringName &in_arg5) :
				name(in_name_arg) {
			options.push_back(in_arg1);
			options.push_back(in_arg2);
			options.push_back(in_arg3);
			options.push_back(in_arg4);
			options.push_back(in_arg5);
		}

		ModeInfo(const StringName &in_name_arg, const StringName &in_arg1, const StringName &in_arg2, const StringName &in_arg3, const StringName &in_arg4, const StringName &in_arg5, const StringName &in_arg6) :
				name(in_name_arg) {
			options.push_back(in_arg1);
			options.push_back(in_arg2);
			options.push_back(in_arg3);
			options.push_back(in_arg4);
			options.push_back(in_arg5);
			options.push_back(in_arg6);
		}

		ModeInfo(const StringName &in_name_arg, std::initializer_list<StringName> in_args) :
				name(in_name_arg) {
			for (const StringName &arg : in_args) {
				options.push_back(arg);
			}
		}
	};

	struct FunctionInfo {
		HashMap<StringName, BuiltInInfo> built_ins;
		HashMap<StringName, StageFunctionInfo> stage_functions;

		bool can_discard = false;
		bool main_function = false;
	};
	static bool has_builtin(const HashMap<StringName, ShaderLanguage::FunctionInfo> &in_functions, const StringName &in_name_arg, bool in_check_global_funcs = false);

	typedef DataType (*GlobalShaderUniformGetTypeFunc)(const StringName &in_name_arg);

	struct FilePosition {
		String file;
		int line = 0;
	};

private:
	struct KeyWord {
		TokenType token;
		const char *text;
		uint32_t flags;
		const Vector<String> excluded_shader_types;
		const Vector<String> excluded_functions;
	};

	static const KeyWord keyword_list[];

	GlobalShaderUniformGetTypeFunc global_shader_uniform_get_type_func = nullptr;

	bool error_set = false;
	String error_str;
	int error_line = 0;

	Vector<FilePosition> include_positions;
	HashSet<String> include_markers_handled;
	HashMap<StringName, int> function_overload_count;

	// Additional function information (eg. call hierarchy). No need to expose it to compiler.
	struct CallInfo {
		struct Item {
			enum ItemType {
				ITEM_TYPE_BUILTIN,
				ITEM_TYPE_VARYING,
			} type;

			TkPos pos;

			Item() {}
			Item(ItemType in_type_arg, TkPos in_pos_arg) :
					type(in_type_arg), pos(in_pos_arg) {}
		};

		StringName name;
		List<Pair<StringName, Item>> uses_restricted_items;
		List<CallInfo *> calls;
	};

	RBMap<StringName, CallInfo> calls_info;

#ifdef DEBUG_ENABLED
	struct Usage {
		int decl_line;
		bool used = false;
		Usage(int in_decl_line = -1) {
			decl_line = in_decl_line;
		}
	};

	HashMap<StringName, Usage> used_constants;
	HashMap<StringName, Usage> used_varyings;
	HashMap<StringName, Usage> used_uniforms;
	HashMap<StringName, Usage> used_functions;
	HashMap<StringName, Usage> used_structs;
	HashMap<ShaderWarning::Code, HashMap<StringName, Usage> *> warnings_check_map;

	HashMap<StringName, HashMap<StringName, Usage>> used_local_vars;
	HashMap<ShaderWarning::Code, HashMap<StringName, HashMap<StringName, Usage>> *> warnings_check_map2;

	List<ShaderWarning> warnings;

	bool check_warnings = false;
	uint32_t warning_flags = 0;

	void _add_line_warning(ShaderWarning::Code in_code_arg, const StringName &in_subject = "", const Vector<Variant> &in_extra_args = Vector<Variant>()) {
		warnings.push_back(ShaderWarning(in_code_arg, tk_line, in_subject, in_extra_args));
	}
	void _add_global_warning(ShaderWarning::Code in_code_arg, const StringName &in_subject = "", const Vector<Variant> &in_extra_args = Vector<Variant>()) {
		warnings.push_back(ShaderWarning(in_code_arg, -1, in_subject, in_extra_args));
	}
	void _add_warning(ShaderWarning::Code in_code_arg, int in_line, const StringName &in_subject = "", const Vector<Variant> &in_extra_args = Vector<Variant>()) {
		warnings.push_back(ShaderWarning(in_code_arg, in_line, in_subject, in_extra_args));
	}
	void _check_warning_accums();
#endif // DEBUG_ENABLED

	String code;
	int char_idx = 0;
	int tk_line = 0;

	StringName shader_type_identifier;
	StringName current_function;
	bool is_const_decl = false;
	StringName last_name;
	bool is_shader_inc = false;

	String current_uniform_group_name;

	VaryingFunctionNames varying_function_names;
	uint32_t base_varying_index = 0;

	TkPos _get_tkpos() {
		TkPos tkp;
		tkp.char_idx = char_idx;
		tkp.tk_line = tk_line;
		return tkp;
	}

	void _set_tkpos(TkPos in_pos_arg) {
		char_idx = in_pos_arg.char_idx;
		tk_line = in_pos_arg.tk_line;
	}

	void _set_error(const String &in_str) {
		if (error_set) {
			return;
		}

		error_line = tk_line;
		error_set = true;
		error_str = in_str;
		include_positions.write[include_positions.size() - 1].line = tk_line;
	}

	void _set_expected_error(const String &in_what) {
		_set_error(vformat(RTR("Expected a '%s'."), in_what));
	}

	void _set_expected_error(const String &in_first, const String in_second) {
		_set_error(vformat(RTR("Expected a '%s' or '%s'."), in_first, in_second));
	}

	void _set_expected_after_error(const String &in_what, const String &in_after) {
		_set_error(vformat(RTR("Expected a '%s' after '%s'."), in_what, in_after));
	}

	void _set_redefinition_error(const String &in_what) {
		_set_error(vformat(RTR("Redefinition of '%s'."), in_what));
	}

	void _set_parsing_error() {
		_set_error("Parser bug.");
	}

	static const char *token_names[TK_MAX];

	Token _make_token(TokenType in_type_arg, const StringName &in_text = StringName());
	Token _get_token();
	char32_t _char_at(int in_offset) const;
	bool _scan_step(Token &out_token);
	bool _skip_comment(bool &out_reached_end);
	bool _scan_operator(Token &out_token);
	Token _scan_string_constant();
	bool _scan_include_hint(Token &out_token);
	String _read_include_path();
	void _enter_include(const String &in_path);
	String _exit_include(const String &in_path);
	Token _scan_word_or_number();
	Token _scan_number();
	Token _scan_identifier();
	bool _lookup_next(Token &out_tk);
	Token _peek();

	ShaderNode *shader = nullptr;

	enum IdentifierType {
		IDENTIFIER_FUNCTION,
		IDENTIFIER_UNIFORM,
		IDENTIFIER_VARYING,
		IDENTIFIER_FUNCTION_ARGUMENT,
		IDENTIFIER_LOCAL_VAR,
		IDENTIFIER_BUILTIN_VAR,
		IDENTIFIER_CONSTANT,
		IDENTIFIER_MAX,
	};

	IdentifierType last_type = IDENTIFIER_MAX;

	bool _find_identifier(const BlockNode *in_block_arg, bool in_allow_reassign, const FunctionInfo &in_function_info, const StringName &in_identifier, DataType *out_data_type = nullptr, IdentifierType *out_type_arg = nullptr, bool *out_is_const = nullptr, int *out_array_size = nullptr, StringName *out_struct_name = nullptr, Vector<Scalar> *out_constant_values = nullptr);
#ifdef DEBUG_ENABLED
	void _parse_used_identifier(const StringName &in_identifier, IdentifierType in_type_arg, const StringName &in_function);
#endif // DEBUG_ENABLED
	bool _is_operator_assign(Operator in_op) const;
	bool _validate_assign(Node *in_node_arg, const FunctionInfo &in_function_info, String *out_message = nullptr);
	bool _validate_operator(const BlockNode *in_block_arg, const FunctionInfo &in_function_info, OperatorNode *in_op, DataType *out_ret_type = nullptr, int *out_ret_size = nullptr, StringName *out_ret_struct_name = nullptr);

	Vector<Scalar> _get_node_values(const BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_node_arg);
	bool _eval_operator(const BlockNode *in_block_arg, const FunctionInfo &in_function_info, OperatorNode *in_op);
	Scalar _eval_unary_scalar(const Scalar &in_a_arg, Operator in_op, DataType in_ret_type);
	Scalar _eval_scalar(const Scalar &in_a_arg, const Scalar &in_b_arg, Operator in_op, DataType in_ret_type, bool &out_is_valid);
	Vector<Scalar> _eval_unary_vector(const Vector<Scalar> &in_va, DataType in_ret_type, Operator in_op);
	Vector<Scalar> _eval_vector(const Vector<Scalar> &in_va, const Vector<Scalar> &in_vb, DataType in_left_type, DataType in_right_type, DataType in_ret_type, Operator in_op, bool &out_is_valid);
	Vector<Scalar> _eval_vector_transform(const Vector<Scalar> &in_va, const Vector<Scalar> &in_vb, DataType in_left_type, DataType in_right_type, DataType in_ret_type);

	struct BuiltinEntry {
		const char *name;
	};

	struct BuiltinFuncDef {
		enum { MAX_ARGS = 5 };
		const char *name;
		DataType rettype;
		const DataType args[MAX_ARGS];
		const char *args_names[MAX_ARGS];
		SubClassTag tag;
		bool high_end;
	};

	struct BuiltinFuncOutArgs { //arguments used as out in built in functions
		enum { MAX_ARGS = 2 };
		const char *name;
		const int arguments[MAX_ARGS];
	};

	struct BuiltinFuncConstArgs {
		const char *name;
		int arg;
		int min;
		int max;
	};

	CompletionType completion_type;
	ShaderNode::Uniform::Hint current_uniform_hint = ShaderNode::Uniform::HINT_NONE;
	TextureFilter current_uniform_filter = FILTER_DEFAULT;
	TextureRepeat current_uniform_repeat = REPEAT_DEFAULT;
	bool current_uniform_instance_index_defined = false;
	uint32_t current_property_usage = PROPERTY_USAGE_DEFAULT;
	int completion_line = 0;
	BlockNode *completion_block = nullptr;
	DataType completion_base;
	bool completion_base_array = false;
	SubClassTag completion_class;
	StringName completion_function;
	StringName completion_struct;
	int completion_argument = 0;

#ifdef DEBUG_ENABLED
	uint32_t keyword_completion_context;
#endif // DEBUG_ENABLED

	const HashMap<StringName, FunctionInfo> *stages = nullptr;
	bool is_supported_frag_only_funcs = false;
	bool is_discard_supported = false;

	bool _get_completable_identifier(BlockNode *in_block_arg, CompletionType in_type_arg, StringName &identifier);
	static const BuiltinFuncDef builtin_func_defs[];
	static const BuiltinFuncOutArgs builtin_func_out_args[];
	static const BuiltinFuncConstArgs builtin_func_const_args[];
	static const BuiltinEntry builtin_vectorized_constructors[];
	static const BuiltinEntry frag_only_func_defs[];

	Error _validate_precision(DataType in_type_arg, DataPrecision in_precision);
	bool _compare_datatypes(DataType in_datatype_a, String in_datatype_name_a, int in_array_size_a, DataType in_datatype_b, String in_datatype_name_b, int in_array_size_b);
	bool _compare_datatypes_in_nodes(Node *a, Node *b);

	bool _validate_function_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info, OperatorNode *in_func_arg, DataType *out_ret_type, StringName *out_ret_type_str, bool *out_is_custom_function = nullptr);

	/* A function call being checked, together with where its result type goes. */
	struct CallSite {
		OperatorNode *call = nullptr;
		StringName name;
		StringName rname;
		Vector<DataType> types;
		Vector<StringName> struct_names;
		Vector<int> array_sizes;
		DataType *ret_type = nullptr;
		StringName *ret_type_str = nullptr;
		bool *is_custom_function = nullptr;
	};

	enum CallCheck {
		CALL_NO_MATCH,
		CALL_VALID,
		CALL_INVALID,
	};

	/* What the search through the built-in table saw, for the error message. */
	struct BuiltinSearch {
		bool failed = false;
		bool unsupported = false;
		int unsupported_index = 0;
	};

	enum OutTarget {
		OUT_TARGET_WRITABLE,
		OUT_TARGET_CONSTANT,
		OUT_TARGET_VARYING,
	};

	struct OverloadMismatch;
	struct OverloadScan;

	CallSite _make_call_site(OperatorNode *in_call) const;
	const StageFunctionInfo *_find_stage_function(const StringName &in_name_arg) const;
	bool _validate_stage_function_call(const StageFunctionInfo &in_stage_function, const CallSite &in_site);
	int _find_exact_builtin(const CallSite &in_site) const;
	bool _builtin_takes_arguments(const BuiltinFuncDef &in_def, const CallSite &in_site) const;
	bool _check_constant_arguments(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const CallSite &in_site);
	OutTarget _classify_out_target(const Node *in_argument, const FunctionInfo &in_function_info) const;
	bool _find_out_variable_name(const Node *in_argument, StringName &out_name) const;
	bool _is_local_or_built_in(const BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_name_arg) const;
	bool _check_out_argument(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const CallSite &in_site, int in_index);
	bool _check_out_arguments(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const CallSite &in_site);
	void _convert_argument_constant(OperatorNode *io_call, int in_index, DataType in_target_type);
	CallCheck _check_builtin_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const CallSite &in_site, BuiltinSearch &io_search);
	bool _report_builtin_failure(const CallSite &in_site, const BuiltinSearch &in_search);
	StringName _get_outermost_function_name(const BlockNode *in_block_arg) const;
	bool _overload_accepts_call(const FunctionNode *in_function, const CallSite &in_site, OverloadScan &io_scan);
	void _report_overload_failure(const CallSite &in_site, const OverloadScan &in_scan);
	bool _validate_custom_function_call(BlockNode *in_block_arg, const CallSite &in_site);
	bool _parse_function_arguments(BlockNode *in_block_arg, const FunctionInfo &in_function_info, OperatorNode *in_func_arg, int *out_complete_arg = nullptr);
	ShaderNode::Uniform::Hint _sanitize_hint(ShaderNode::Uniform::Hint in_hint);
	bool _propagate_function_call_sampler_uniform_settings(const StringName &in_name_arg, int in_argument, TextureFilter in_filter, TextureRepeat in_repeat, ShaderNode::Uniform::Hint in_hint);
	bool _propagate_function_call_sampler_builtin_reference(const StringName &in_name_arg, int in_argument, const StringName &in_builtin);
	bool _validate_varying_assign(ShaderNode::Varying &in_varying, String *out_message);
	bool _check_node_constness(const Node *in_node_arg) const;

	bool _check_restricted_func(const StringName &in_name_arg, const StringName &in_current_function) const;
	bool _validate_restricted_func(const StringName &in_call_name, const CallInfo *in_func_info, bool in_is_builtin_hint = false);

	Node *_parse_expression(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ExpressionInfo *in_previous_expression_info = nullptr);

	/* Where an operand starts: its first token and the positions before and after it. */
	struct OperandStart {
		Token token;
		TkPos before;
		TkPos after;
	};

	/* What a name stands for: its type, what kind of thing it is and whether it is constant. */
	struct NamedValue {
		DataType type = TYPE_MAX;
		IdentifierType kind = IDENTIFIER_MAX;
		StringName struct_name;
		int array_size = 0;
		bool is_const = false;
		bool is_local = false;
	};

	/* The array that an access refers to. */
	struct ArrayTarget {
		DataType type;
		StringName struct_name;
		int size;
		bool is_const;
	};

	/* What follows an array name: at most one of an index, a method call and an assignment. */
	struct ArrayAccess {
		Node *index = nullptr;
		Node *call = nullptr;
		Node *assign = nullptr;
	};

	/* The function a call resolved to and the function that holds the call. */
	struct CallTarget {
		OperatorNode *call = nullptr;
		FunctionNode *function = nullptr;
		FunctionNode *base_function = nullptr;
		StringName name;
		bool is_custom = false;
	};

	/* The member that a dot expression names. A swizzle is valid when its letters come from one set. */
	struct MemberLookup {
		bool valid = true;
		bool repeated = false;
		bool mixed_sets = false;
		DataType type = TYPE_VOID;
		StringName struct_name;
		int array_size = 0;
	};

	struct NextOperator {
		int index = -1;
		OperatorArity arity = ARITY_BINARY;
	};

	/* What follows an operand: another operand after an operator, the end of the run or an error. */
	enum InfixResult {
		INFIX_FOLLOWS,
		INFIX_NONE,
		INFIX_FAILED,
	};

	OperandStart _read_operand_start();
	Node *_parse_operand_expression(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const OperandStart &in_start);
	InfixResult _parse_infix(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ExpressionInfo *in_previous_expression_info, Vector<Expression> &io_expression);
	bool _parse_select_branches(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ExpressionInfo *in_previous_expression_info, Vector<Expression> &io_expression);
	Node *_reduce_operator_sequence(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression);
	bool _find_next_operator(const Vector<Expression> &in_expression, NextOperator &out_next) const;
	Error _reduce_unary_run(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression, int in_first);
	Error _reduce_unary_operator(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression, int in_index);
	Error _reduce_ternary_operator(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression, int in_index);
	Error _reduce_binary_operator(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression, int in_index);
	Error _check_assignment_target(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_target);
#ifdef DEBUG_ENABLED
	void _warn_float_comparisons(const Vector<Expression> &in_expression);
#endif // DEBUG_ENABLED

	Node *_parse_operand(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const OperandStart &in_start, bool &out_is_const);
	Node *_parse_parenthesized_expression(BlockNode *in_block_arg, const FunctionInfo &in_function_info);
	Node *_new_literal(const Token &in_token);
	Node *_parse_empty_operand(const BlockNode *in_block_arg, const OperandStart &in_start);
#ifdef DEBUG_ENABLED
	void _warn_empty_statement(const BlockNode *in_block_arg);
#endif // DEBUG_ENABLED
	Node *_parse_typed_operand(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const OperandStart &in_start);
	Node *_parse_type_constructor(BlockNode *in_block_arg, const FunctionInfo &in_function_info, DataType in_type, DataPrecision in_precision);
	void _mark_call_completion(BlockNode *in_block_arg, const StringName &in_function, int in_argument);
	Node *_parse_identifier_operand(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const OperandStart &in_start, bool &out_is_const);
	Node *_parse_struct_constructor(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_name, const StructNode *in_struct);
	Node *_parse_struct_constructor_argument(BlockNode *in_block_arg, const FunctionInfo &in_function_info, MemberNode *in_member);
	Node *_parse_name_reference(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_identifier, const TkPos &in_after, bool &out_is_const);
	bool _is_array_method(SubClassTag in_tag, const StringName &in_name) const;
	bool _resolve_named_value(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_identifier, NamedValue &out_value);
	void _set_unknown_identifier_error(const StringName &in_identifier);
	Error _check_varying_use(const StringName &in_identifier);
#ifdef DEBUG_ENABLED
	void _warn_magic_position_write();
#endif // DEBUG_ENABLED
	Node *_parse_array_reference(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_identifier, const NamedValue &in_value);
	Error _parse_array_access(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ArrayTarget &in_target, ArrayAccess &out_access);
	Node *_parse_array_method_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info);

	static FunctionNode *_get_enclosing_function(const BlockNode *in_block);
	Node *_parse_function_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_name);
	bool _is_variable_in_scope(const BlockNode *in_block, const StringName &in_name) const;
	void _resolve_called_function(OperatorNode *in_call, VariableNode *io_name, int &out_index);
	bool _try_match_call_arguments(const FunctionNode *in_function, OperatorNode *in_call, const StringName &in_name, int &out_matched);
	bool _can_convert_constant_argument(const FunctionNode::Argument &in_parameter, Node *io_argument, const StringName &in_name);
	void _record_function_use(const StringName &in_called);
	Error _register_call(const StringName &in_name);
	Error _note_restricted_builtin_call(const StringName &in_name, bool &out_is_builtin);
	void _record_restricted_item(const StringName &in_function, const StringName &in_item, CallInfo::Item::ItemType in_type, const TkPos &in_pos);
	Error _connect_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info, CallTarget &io_target);
	Error _check_call_argument(const FunctionInfo &in_function_info, const CallTarget &in_target, int in_index);
	Error _check_varying_argument(const Node *in_argument, ArgumentQualifier in_qualifier);
	bool _is_varying_argument_misplaced(const ShaderNode::Varying &in_varying, bool in_is_written) const;
	Error _check_constant_argument(const Node *in_argument, const FunctionNode::Argument &in_parameter, const FunctionInfo &in_function_info);
	bool _is_constant_argument(const Node *in_argument, bool in_parameter_is_const, bool in_is_written, const FunctionInfo &in_function_info) const;
	Error _connect_sampler_argument(const FunctionInfo &in_function_info, const CallTarget &in_target, int in_index);
	Error _connect_uniform_sampler(const CallTarget &in_target, int in_index, const ShaderNode::Uniform &in_uniform);
	Error _connect_builtin_sampler(const CallTarget &in_target, int in_index, const StringName &in_builtin);
	bool _try_connect_texture_argument(FunctionNode *io_base, const StringName &in_variable, const StringName &in_callee, int in_parameter);

	Node *_parse_postfix_chain(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_operand, bool in_is_const);
	Node *_parse_member_access(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_base, bool in_base_is_const);
	void _lookup_struct_member(const String &in_struct, const String &in_member, MemberLookup &out_member);
	static void _lookup_swizzle(DataType in_type, const String &in_name, MemberLookup &out_member);
	Node *_parse_array_subscript(BlockNode *in_block_arg, const FunctionInfo &in_function_info, int in_array_size);
	Node *_parse_index_operator(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_base);
	Error _check_integer_index(const Node *in_index);
	Error _check_constant_array_index(const Node *in_index, int in_array_size);
	Error _check_constant_index_below(const Node *in_index, int in_count);
	void _set_index_range_error(int64_t in_value, int in_count);
	Node *_parse_post_increment(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_operand, TokenType in_token);

	/* Swizzle letters come in three sets that name the same components: color, position and texture. */
	static const int swizzle_set_count = 3;
	static const char *const swizzle_sets[swizzle_set_count];
	static int _get_vector_size(DataType in_type);
	static bool _find_swizzle_letter(char32_t in_letter, int in_components, int &out_set, int &out_component);

	Error _parse_array_size(BlockNode *in_block_arg, const FunctionInfo &in_function_info, bool in_forbid_unknown_size, Node **out_size_expression, int *out_array_size, bool *out_unknown_size);
	Node *_parse_array_constructor(BlockNode *in_block_arg, const FunctionInfo &in_function_info);
	Node *_parse_array_constructor(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ArrayTarget &in_target);

	/* The head of an array constructor: an opening brace, or a type and a size in brackets. */
	struct ArrayHeader {
		DataType type = TYPE_VOID;
		String struct_name;
		int size = 0;
		bool braced = false;
		bool size_unknown = false;
		Token next;

		bool has_initializer() const { return braced || next.type == TK_PARENTHESIS_OPEN; }
		bool has_known_length() const { return !braced && !size_unknown; }
	};

	/* Where an array constructor is parsed, and what its head said. */
	struct ArrayParse {
		BlockNode *block;
		const FunctionInfo &function_info;
		ArrayHeader header;
	};

	enum ArrayHeaderResult {
		ARRAY_HEADER_READ,
		ARRAY_HEADER_NOT_A_TYPE,
		ARRAY_HEADER_FAILED,
	};

	enum ListStep {
		LIST_STEP_MORE,
		LIST_STEP_END,
		LIST_STEP_FAILED,
	};

	int _evaluate_array_size(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_expression);
	Error _read_array_length(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node **out_size_expression, int &out_size);
	ArrayHeaderResult _read_array_header(ArrayParse &io_parse);
	ListStep _read_list_step(bool in_braced);
	template <typename ElementCheck>
	bool _parse_array_elements(const ArrayParse &in_parse, ArrayConstructNode &io_array, ElementCheck in_check);
	static String _get_array_type_text(DataType in_type, const String &in_struct_name, bool in_named_by_struct, int in_size);
	bool _check_array_conversion(const ArrayHeader &in_header, const ArrayTarget &in_target);
	Node *_parse_array_value(const ArrayParse &in_parse, const TkPos &in_start, const ArrayTarget &in_target);
	Node *_reduce_expression(BlockNode *in_block_arg, Node *in_node_arg);
	Node *_reduce_constructor(BlockNode *in_block_arg, OperatorNode *io_constructor);
	Node *_reduce_negation(BlockNode *in_block_arg, OperatorNode *io_negation);
	bool _collect_constructor_values(BlockNode *in_block_arg, OperatorNode *io_constructor, Vector<Scalar> &out_values);

	Node *_parse_and_reduce_expression(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ExpressionInfo *in_previous_expression_info = nullptr);
	Error _parse_block(BlockNode *in_block_arg, const FunctionInfo &in_function_info, bool in_just_one = false, bool in_can_break = false, bool in_can_continue = false);

	/* Where a statement is parsed: the block that receives it and what may appear inside. */
	struct BlockScope {
		BlockNode *block;
		const FunctionInfo &function_info;
		bool can_break;
		bool can_continue;
	};

	/* What one statement tells _parse_block about how to carry on. */
	struct StatementState {
		bool is_var_init = false; // The statement declared variables.
		bool is_condition = false; // The statement is a boolean expression.
		bool block_done = false; // The statement ends the enclosing case or default block.
		bool same_clause = false; // A comma continues the clause of a for loop.
	};

	/* The type written before the names of a local declaration. */
	struct DeclarationType {
		DataType type = TYPE_VOID;
		DataPrecision precision = PRECISION_DEFAULT;
		String struct_name;
		bool is_const = false;
		bool is_struct = false;
	};

	/* State shared by every name of one declaration, such as `float a = 1.0, b[2];`. */
	struct DeclarationRun {
		DeclarationType type;
		VariableDeclarationNode *node = nullptr;
		int array_size = 0; // From an array written after the type, as in `float[2] a, b;`.
		bool fixed_array_size = false;
		bool first_name = true;
	};

	/* One name being declared, and the token that follows what has been read. */
	struct Declarator {
		VariableDeclarationNode::Declaration decl;
		BlockNode::Variable var;
		bool unknown_size = false;
		Token tk;
	};

	/* The `type[size]` written before the elements of an array initializer. */
	struct ArrayTypeSpec {
		DataPrecision precision = PRECISION_DEFAULT;
		DataType type = TYPE_VOID;
		StringName struct_name;
		int array_size = 0;
	};

	Error _expect_token(TokenType in_type, const String &in_what);
	Error _expect_token_after(TokenType in_type, const String &in_what, const String &in_after);
	Error _require_expression_after_comma(TokenType in_closing_type);

	Error _parse_statement(const BlockScope &in_scope, const TkPos &in_pos, const Token &in_token, StatementState &io_state);
	Error _check_for_clause(const BlockNode *in_block, const StatementState &in_state);
	Error _parse_nested_block(const BlockScope &in_scope);
	Error _parse_expression_statement(const BlockScope &in_scope, const TkPos &in_pos, StatementState &io_state);
	Error _end_for_condition_clause(const Token &in_token, StatementState &io_state);
	Error _end_for_expression_clause(const Token &in_token, StatementState &io_state);

	Error _parse_if(const BlockScope &in_scope);
	Error _parse_while(const BlockScope &in_scope, bool in_is_do);
	Error _parse_for(const BlockScope &in_scope);
	BlockNode *_new_for_clause(int in_block_type, BlockNode *in_parent);
	Error _parse_return(const BlockScope &in_scope);
	Error _parse_return_value(const BlockScope &in_scope, const FunctionNode &in_function, ControlFlowNode *in_flow);
	Error _parse_discard(const BlockScope &in_scope);
	Error _parse_break(const BlockScope &in_scope);
	Error _parse_continue(const BlockScope &in_scope);

	Error _parse_switch(const BlockScope &in_scope);
	Error _parse_switch_cases(const BlockScope &in_scope, BlockNode *in_switch_block);
	Error _begin_switch_label(const BlockScope &in_scope, const TkPos &in_pos, const char *in_keyword, StatementState &io_state);
	Error _parse_case(const BlockScope &in_scope, const TkPos &in_pos, StatementState &io_state);
	Error _parse_default(const BlockScope &in_scope, const TkPos &in_pos, StatementState &io_state);
	Error _parse_case_label(const BlockScope &in_scope, Node *&out_label);
	Error _parse_case_label_literal(const BlockScope &in_scope, const Token &in_token, int in_sign, Node *&out_label);
	Error _parse_case_label_constant_name(const BlockScope &in_scope, const Token &in_token, Node *&out_label);
	Error _claim_case_label(BlockNode *in_switch_block, DataType in_type, Scalar in_value);

	Error _parse_declaration(const BlockScope &in_scope, const Token &in_token, bool in_is_struct);
	Error _parse_declaration_type(const Token &in_token, bool in_is_struct, DeclarationType &out_type);
	void _read_declaration_qualifiers(Token &io_token, DeclarationType &io_type);
	Error _resolve_declaration_type(const Token &in_token, DeclarationType &io_type);
	Error _parse_declarator(const BlockScope &in_scope, DeclarationRun &io_run, bool &out_more_names);
	Error _parse_declarator_name(const BlockScope &in_scope, DeclarationRun &io_run, Declarator &io_declarator);
	void _begin_local_variable(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator);
	Error _parse_declarator_array_size(const BlockScope &in_scope, DeclarationRun &io_run, Declarator &io_declarator);
	Error _parse_declarator_initializer(const BlockScope &in_scope, DeclarationRun &io_run, Declarator &io_declarator);
	Error _parse_scalar_initializer(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator);
	Error _require_constant_call_arguments(const OperatorNode *in_call);
	Error _parse_array_initializer(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator);
	Error _parse_array_from_expression(const BlockScope &in_scope, Declarator &io_declarator);
	Error _parse_array_from_elements(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator);
	Error _parse_array_type_prefix(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator);
	Error _check_array_type_agrees(const ArrayTypeSpec &in_declared, const ArrayTypeSpec &in_written);
	Error _parse_array_elements(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator, bool in_is_curly);
	static String _array_type_text(const ArrayTypeSpec &in_spec);

#ifdef DEBUG_ENABLED
	void _mark_struct_used(const StringName &in_name);
	void _track_local_variable(BlockNode *in_block, const StringName &in_name);
	void _begin_declaration_completion(const Token &in_token, bool in_is_struct);
	void _narrow_declaration_completion();
#endif // DEBUG_ENABLED
	String _get_shader_type_list(const HashSet<String> &in_shader_types) const;
	String _get_qualifier_str(ArgumentQualifier in_qualifier) const;

	bool _parse_numeric_constant_expression(const FunctionInfo &in_function_info, float &out_constant);
	Error _parse_shader(const HashMap<StringName, FunctionInfo> &in_functions, const Vector<ModeInfo> &in_render_modes, const Vector<ModeInfo> &in_stencil_modes, const HashSet<String> &in_shader_types);

	/* What the top level of a shader remembers while it reads one declaration after another. */
	struct GlobalScope {
		const HashMap<StringName, FunctionInfo> &functions;
		const Vector<ModeInfo> &render_modes;
		const Vector<ModeInfo> &stencil_modes;
		FunctionInfo constants;
		HashMap<String, String> defined_render_modes{};
		HashMap<String, String> defined_stencil_modes{};
		ShaderNode::Uniform::Scope uniform_scope = ShaderNode::Uniform::SCOPE_LOCAL;
		int texture_uniforms = 0;
		int texture_binding = 0;
		int uniforms = 0;
		int instance_index = 0;
		int prop_index = 0;
#ifdef DEBUG_ENABLED
		uint64_t uniform_buffer_size = 0;
		uint64_t max_uniform_buffer_size = 65536;
		int uniform_buffer_exceeded_line = -1;
		bool check_device_limit_warnings = false;
#endif // DEBUG_ENABLED
	};

	/* What a uniform or varying declares before its value: qualifiers, type and name. */
	struct GlobalVariableHead {
		DataPrecision precision = PRECISION_DEFAULT;
		DataInterpolation interpolation = INTERPOLATION_DEFAULT;
		DataType type = TYPE_VOID;
		StringName name;
		int array_size = 0;
		TkPos after_name = { 0, 0 };
		bool is_uniform = false;
	};

	/* What a constant or function declares before its value or parameters. */
	struct GlobalDeclarationHead {
		bool is_constant = false;
		bool is_struct = false;
		StringName struct_name;
		DataPrecision precision = PRECISION_DEFAULT;
		DataType type = TYPE_VOID;
		StringName name;
		int array_size = 0;
		bool unknown_size = false;
		bool fixed_array_size = false;
	};

	/* The type shared by the members of one line in a struct. */
	struct StructMemberType {
		DataPrecision precision = PRECISION_DEFAULT;
		DataType type = TYPE_VOID;
		StringName struct_name;
	};

	/* What one uniform hint asks for, before it is checked against the hints given so far. */
	struct HintChange {
		ShaderNode::Uniform::Hint hint = ShaderNode::Uniform::HINT_NONE;
		TextureFilter filter = FILTER_DEFAULT;
		TextureRepeat repeat = REPEAT_DEFAULT;
		PropertyUsageFlags unset_usage = PROPERTY_USAGE_NONE;
	};

	/* A uniform whose hints are being read. */
	struct HintTarget {
		GlobalScope &scope;
		ShaderNode::Uniform &uniform;
		int custom_instance_index = -1; // Set by `instance_index(n)`.
	};

	Error _parse_shader_type(const HashSet<String> &in_shader_types);
	Error _parse_global_declaration(GlobalScope &io_scope, const Token &in_token);
	Error _read_mode_list_separator(bool &out_finished);
	Error _parse_render_mode_list(GlobalScope &io_scope);
	Error _parse_stencil_mode_list(GlobalScope &io_scope);
	Error _set_stencil_reference(int in_value);
	Error _parse_struct(GlobalScope &io_scope);
	Error _parse_struct_head(ShaderNode::Struct &out_struct);
	Error _parse_struct_members(const GlobalScope &in_scope, StructNode *io_struct);
	Error _parse_struct_member_group(const GlobalScope &in_scope, const Token &in_token, StructNode *io_struct, HashSet<String> &io_names);
	Error _parse_struct_member_names(const GlobalScope &in_scope, const StructMemberType &in_type, StructNode *io_struct, HashSet<String> &io_names);
	Error _parse_uniform_group();
	Error _close_uniform_group(const Token &in_token);
	Error _check_varyings();

	Error _read_variable_prefix(GlobalScope &io_scope, Token &io_token);
	bool _supports_shader_type(std::initializer_list<const char *> in_types) const;
	Error _parse_uniform_or_varying(GlobalScope &io_scope, const Token &in_token);
	Error _parse_global_variable_head(const GlobalScope &in_scope, GlobalVariableHead &io_head);
	Error _read_variable_qualifiers(Token &io_token, GlobalVariableHead &io_head);
	Error _read_variable_type(const Token &in_token, GlobalVariableHead &io_head);
	Error _read_variable_name(const GlobalScope &in_scope, GlobalVariableHead &io_head);
	Error _parse_varying(GlobalScope &io_scope, const GlobalVariableHead &in_head);
	Error _parse_uniform(GlobalScope &io_scope, const GlobalVariableHead &in_head);
	void _reset_uniform_completion();
	Error _check_global_uniform_type(const GlobalScope &in_scope, const GlobalVariableHead &in_head);
	Error _assign_uniform_slot(GlobalScope &io_scope, ShaderNode::Uniform &io_uniform);
	Error _check_uniform_array_scope(const GlobalScope &in_scope, const ShaderNode::Uniform &in_uniform);
	Error _assign_instance_index(GlobalScope &io_scope, ShaderNode::Uniform &io_uniform, int in_custom_index);
	Error _parse_uniform_default(const GlobalScope &in_scope, ShaderNode::Uniform &io_uniform);
	Error _parse_uniform_hints(HintTarget &io_target, Token &io_token);
	Error _read_uniform_hint(HintTarget &io_target, TokenType in_hint_token, HintChange &out_change);
	Error _read_source_color_hint(ShaderNode::Uniform &io_uniform, HintChange &out_change);
	Error _read_color_conversion_hint(ShaderNode::Uniform &io_uniform, HintChange &out_change);
	Error _read_range_hint(const FunctionInfo &in_constants, ShaderNode::Uniform &io_uniform, HintChange &out_change);
	Error _read_enum_hint(ShaderNode::Uniform &io_uniform, HintChange &out_change);
	Error _read_instance_index_hint(HintTarget &io_target);
	Error _check_supplied_texture_hint(TokenType in_hint_token);
	Error _apply_hint_change(ShaderNode::Uniform &io_uniform, const HintChange &in_change);
	Error _apply_hint(ShaderNode::Uniform &io_uniform, ShaderNode::Uniform::Hint in_hint);
	Error _apply_unset_usage(ShaderNode::Uniform &io_uniform, PropertyUsageFlags in_usage);
	Error _apply_filter(ShaderNode::Uniform &io_uniform, TextureFilter in_filter);
	Error _apply_repeat(ShaderNode::Uniform &io_uniform, TextureRepeat in_repeat);

	Error _parse_constant_or_function(GlobalScope &io_scope, const Token &in_token);
	Error _read_global_declaration_head(const GlobalScope &in_scope, const Token &in_token, GlobalDeclarationHead &out_head);
	Error _read_global_type(const Token &in_token, GlobalDeclarationHead &io_head);
	Error _parse_global_constants(GlobalScope &io_scope, GlobalDeclarationHead &io_head, Token in_token);
	Error _read_next_constant_name(const GlobalScope &in_scope, GlobalDeclarationHead &io_head, Token &io_token);
	Error _parse_global_constant_value(const GlobalScope &in_scope, GlobalDeclarationHead &io_head, ShaderNode::Constant &io_constant, Token &io_token);
	Error _parse_global_scalar_value(const GlobalScope &in_scope, const GlobalDeclarationHead &in_head, ShaderNode::Constant &io_constant);
	Error _parse_global_array_value(const GlobalScope &in_scope, GlobalDeclarationHead &io_head, ShaderNode::Constant &io_constant);
	Error _parse_global_array_type_prefix(const GlobalScope &in_scope, const ShaderNode::Constant &in_constant, Token &io_token);
	Error _parse_global_array_elements(const GlobalScope &in_scope, const ShaderNode::Constant &in_constant, VariableDeclarationNode::Declaration &io_declaration, bool in_is_curly);
	Error _parse_function(GlobalScope &io_scope, const GlobalDeclarationHead &in_head);
	FunctionInfo _function_builtins(const GlobalScope &in_scope, const StringName &in_name) const;
	Error _parse_function_parameters(const GlobalScope &in_scope, const FunctionInfo &in_builtins, FunctionNode *io_function);
	Error _parse_function_parameter(const GlobalScope &in_scope, const FunctionInfo &in_builtins, FunctionNode *io_function, Token &io_token);
	Error _read_parameter_qualifiers(Token &io_token, FunctionNode::Argument &io_argument);
	Error _read_parameter_type(Token &io_token, FunctionNode::Argument &io_argument);
	Error _read_parameter_name(const GlobalScope &in_scope, Token &io_token, FunctionNode::Argument &io_argument);
	Error _check_parameter_name(const GlobalScope &in_scope, const FunctionInfo &in_builtins, FunctionNode *io_function, const StringName &in_name);
	Error _register_function(const GlobalScope &in_scope, ShaderNode::Function &io_function, FunctionNode *io_node);
	Error _find_overload_index(const StringName &in_name, const FunctionNode *in_node, int &out_index);
	bool _has_same_parameter_types(const Vector<FunctionNode::Argument> &in_first, const Vector<FunctionNode::Argument> &in_second) const;
	Error _check_stage_function_form(const StringName &in_name, const FunctionNode *in_node);
	Error _parse_function_body(const FunctionInfo &in_builtins, FunctionNode *io_node);

#ifdef DEBUG_ENABLED
	bool _is_warning_enabled(uint32_t in_flag) const { return check_warnings && (warning_flags & in_flag); }
	void _account_uniform_buffer(GlobalScope &io_scope, const ShaderNode::Uniform &in_uniform);
	void _offer_uniform_keyword();
	void _begin_variable_completion(bool in_is_uniform);
	void _narrow_variable_completion_after_interpolation(bool in_is_uniform);
	void _narrow_variable_completion_after_precision();
	void _begin_parameter_completion();
	void _narrow_parameter_completion_after_const();
	void _narrow_parameter_completion_after_qualifier();
	void _narrow_parameter_completion_after_precision();
#endif // DEBUG_ENABLED

	Error _find_last_flow_op_in_block(BlockNode *in_block_arg, FlowOperation in_op);
	Error _find_last_flow_op_in_op(ControlFlowNode *in_flow, FlowOperation in_op);

	Error _parse_shader_mode(bool in_is_stencil, const Vector<ModeInfo> &in_modes, HashMap<String, String> &out_defined_modes);

public:
#ifdef DEBUG_ENABLED
	List<ShaderWarning>::Element *get_warnings_ptr();

	void enable_warning_checking(bool in_enabled);
	bool is_warning_checking_enabled() const;

	void set_warning_flags(uint32_t in_flags_arg);
	uint32_t get_warning_flags() const;
#endif // DEBUG_ENABLED

	//static void get_keyword_list(ShaderType in_type_arg,List<String> *in_keywords);

	void clear();

	static String get_shader_type(const String &in_code_arg);
	static bool is_builtin_vec_constructor(const String &in_name_arg);
	static bool is_builtin_func_out_parameter(const String &in_name_arg, int in_param);

	struct ShaderCompileInfo {
		HashMap<StringName, FunctionInfo> functions;
		Vector<ModeInfo> render_modes;
		Vector<ModeInfo> stencil_modes;
		VaryingFunctionNames varying_function_names;
		HashSet<String> shader_types;
		GlobalShaderUniformGetTypeFunc global_shader_uniform_type_func = nullptr;
		bool is_include = false;
		uint32_t base_varying_index = 0;
	};

	Error compile(const String &in_code_arg, const ShaderCompileInfo &in_info);
#ifdef TOOLS_ENABLED
	Error complete(const String &in_code_arg, const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options, String &out_call_hint);
#endif

	String get_error_text();
	Vector<FilePosition> get_include_positions();
	CompletionType get_completion_type() const { return completion_type; }
	int get_error_line();

	ShaderNode *get_shader();

	String token_debug(const String &in_code_arg);

	ShaderLanguage();
	~ShaderLanguage();

private:
#ifdef TOOLS_ENABLED
	typedef HashMap<String, EditorLanguage::CompletionKind> CompletionMatches;

	void _complete_context_keywords(List<EditorLanguage::CompletionOption> *out_options) const;
	void _complete_render_modes(const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options);
	void _complete_stencil_modes(const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options);
	void _add_mode_options(const Vector<ModeInfo> &in_modes, const Vector<StringName> &in_defined, List<EditorLanguage::CompletionOption> *out_options);
	void _complete_struct_members(List<EditorLanguage::CompletionOption> *out_options);
	void _complete_main_functions(const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options);
	bool _is_function_defined(const StringName &in_name) const;
	void _complete_names(const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options);
	void _collect_scope_names(bool in_include_values, CompletionMatches &io_matches, StringName &out_function) const;
	void _collect_global_names(const ShaderCompileInfo &in_info, const StringName &in_function, CompletionMatches &io_matches) const;
	void _collect_builtin_names(const HashMap<StringName, FunctionInfo> &in_functions, const StringName &in_function, CompletionMatches &io_matches) const;
	void _collect_function_names(const StringName &in_function, CompletionMatches &io_matches) const;
	void _collect_array_method_names(CompletionMatches &io_matches) const;
	void _complete_call_hint(String &out_call_hint);
	bool _describe_user_function_call(String &io_hint);
	String _describe_function(const ShaderNode::Function &in_function) const;
	bool _describe_stage_function_call(String &io_hint) const;
	void _describe_builtin_function_call(const StringName &in_block_function, String &io_hint) const;
	HashSet<int> _get_out_argument_indices(const char *in_function) const;
	String _format_argument_list(const Vector<String> &in_arguments) const;
	void _complete_swizzle(List<EditorLanguage::CompletionOption> *out_options) const;
	void _complete_uniform_hints(List<EditorLanguage::CompletionOption> *out_options) const;
	void _complete_color_hints(List<EditorLanguage::CompletionOption> *out_options) const;
	void _complete_scalar_hints(List<EditorLanguage::CompletionOption> *out_options) const;
	void _complete_texture_hints(List<EditorLanguage::CompletionOption> *out_options) const;
#endif // TOOLS_ENABLED
};
