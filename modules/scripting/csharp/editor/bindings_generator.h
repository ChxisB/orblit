/**************************************************************************/
/*  bindings_generator.h                                                  */

#pragma once

#ifdef DEBUG_ENABLED

#include "core/doc_data.h"
#include "core/object/class_registry.h"
#include "core/string/string_builder.h"
#include "core/string/ustring.h"
#include "core/typedefs.h"
#include "editor/doc/doc_tools.h"
#include "editor/doc/editor_help.h"

class BindingsGenerator {
	struct ConstantInterface {
		String name;
		String proxy_name;
		int64_t value = 0;
		const DocData::ConstantDoc *const_doc = nullptr;

		ConstantInterface() {}

		ConstantInterface(const String &in_name_arg, const String &in_proxy_name, int64_t in_value) {
			name = in_name_arg;
			proxy_name = in_proxy_name;
			value = in_value;
		}
	};

	struct EnumInterface {
		StringName cname;
		String proxy_name;
		List<ConstantInterface> constants;
		bool is_flags = false;

		_FORCE_INLINE_ bool operator==(const EnumInterface &in_ienum) const {
			return in_ienum.cname == cname;
		}

		EnumInterface() {}

		EnumInterface(const StringName &in_cname, const String &in_proxy_name, bool in_is_flags) {
			cname = in_cname;
			proxy_name = in_proxy_name;
			is_flags = in_is_flags;
		}
	};

	struct PropertyInterface {
		StringName cname;
		String proxy_name;
		int index = 0;

		StringName setter;
		StringName getter;

		/**
		 * Determines if the property will be hidden with the [EditorBrowsable(EditorBrowsableState.Never)]
		 * attribute.
		 * We do this for propertyies that have the PROPERTY_USAGE_INTERNAL flag, because they are not meant
		 * to be exposed to scripting but we can't remove them to prevent breaking compatibility.
		 */
		bool is_hidden = false;

		const DocData::PropertyDoc *prop_doc;
	};

	struct TypeReference {
		StringName cname;
		bool is_enum = false;

		List<TypeReference> generic_type_parameters;

		TypeReference() {}

		TypeReference(const StringName &in_cname) :
				cname(in_cname) {}
	};

	struct ArgumentInterface {
		enum DefaultParamMode {
			CONSTANT,
			NULLABLE_VAL,
			NULLABLE_REF
		};

		TypeReference type;

		String name;

		Variant def_param_value;
		DefaultParamMode def_param_mode = CONSTANT;

		/**
		 * Determines the expression for the parameter default value.
		 * Formatting elements:
		 * %0 or %s: [cs_type] of the argument type
		 */
		String default_argument;

		ArgumentInterface() {}
	};

	struct MethodInterface {
		String name;
		StringName cname;

		/**
		 * Name of the C# method
		 */
		String proxy_name;

		/**
		 * Hash of the ClassRegistry method
		 */
		uint64_t hash = 0;

		/**
		 * [TypeInterface::name] of the return type
		 */
		TypeReference return_type;

		/**
		 * Determines if the method has a variable number of arguments (VarArg)
		 */
		bool is_vararg = false;

		/**
		 * Determines if the method is static.
		 */
		bool is_static = false;

		/**
		 * Virtual methods ("virtual" as defined by the Orblit API) are methods that by default do nothing,
		 * but can be overridden by the user to add custom functionality.
		 * e.g.: _start, _frame, etc.
		 */
		bool is_virtual = false;

		/**
		 * Determines if the call should fallback to Orblit's object.Call(string, params) in C#.
		 */
		bool requires_object_call = false;

		/**
		 * Determines if the method visibility is 'internal' (visible only to files in the same assembly).
		 * Currently, we only use this for methods that are not meant to be exposed,
		 * but are required by properties as getters or setters.
		 * Methods that are not meant to be exposed are those that begin with underscore and are not virtual.
		 */
		bool is_internal = false;

		/**
		 * Determines if the method will be hidden with the [EditorBrowsable(EditorBrowsableState.Never)]
		 * attribute.
		 * We do this for methods that we don't want to expose but need to be public.
		 */
		bool is_hidden = false;

		List<ArgumentInterface> arguments;

		const DocData::MethodDoc *method_doc = nullptr;

		void add_argument(const ArgumentInterface &argument) {
			arguments.push_back(argument);
		}

		MethodInterface() {}
	};

	struct SignalInterface {
		String name;
		StringName cname;

		/**
		 * Name of the C# method
		 */
		String proxy_name;

		List<ArgumentInterface> arguments;

		const DocData::MethodDoc *method_doc = nullptr;

		void add_argument(const ArgumentInterface &argument) {
			arguments.push_back(argument);
		}

		SignalInterface() {}
	};

	struct TypeInterface {
		/**
		 * Identifier name for this type.
		 * Also used to format [c_out].
		 */
		String name;
		StringName cname;

		int type_parameter_count = 0;

		/**
		 * Identifier name of the base class.
		 */
		StringName base_name;

		/**
		 * Name of the C# class
		 */
		String proxy_name;

		ClassRegistry::APIType api_type = ClassRegistry::API_NONE;

		bool is_enum = false;
		bool is_object_type = false;
		bool is_singleton = false;
		bool is_singleton_instance = false;
		bool is_ref_counted = false;
		bool is_span_compatible = false;

		/**
		 * Class is a singleton, but can't be declared as a static class as that would
		 * break backwards compatibility. As such, instead of going with a static class,
		 * we use the actual singleton pattern (private constructor with instance property),
		 * which doesn't break compatibility.
		 */
		bool is_compat_singleton = false;

		/**
		 * Determines whether the native return value of this type must be disposed
		 * by the generated internal call (think of `orblit_string`, whose destructor
		 * must be called). Some structs that are disposable may still disable this
		 * flag if the ownership is transferred.
		 */
		bool c_type_is_disposable_struct = false;

		/**
		 * Determines whether the native return value of this type must be zero initialized
		 * before its address is passed to ptrcall. This is required for types whose destructor
		 * is called before being assigned the return value by `PtrToArg::encode`, e.g.:
		 * Array, Dictionary, String, StringName, Variant.
		 * It's not necessary to set this to `true` if [c_type_is_disposable_struct] is already `true`.
		 */
		bool c_ret_needs_default_initialization = false;

		/**
		 * Used only by Object-derived types.
		 * Determines if this type is not abstract (incomplete).
		 * e.g.: CanvasItem cannot be instantiated.
		 */
		bool is_instantiable = false;

		/**
		 * Used only by Object-derived types.
		 * Determines if the C# class owns the native handle and must free it somehow when disposed.
		 * e.g.: RefCounted types must notify when the C# instance is disposed, for proper refcounting.
		 */
		bool memory_own = false;

		// !! The comments of the following fields make reference to other fields via square brackets, e.g.: [field_name]
		// !! When renaming those fields, make sure to rename their references in the comments

		// --- C INTERFACE ---

		/**
		 * One or more statements that transform the parameter before being passed as argument of a ptrcall.
		 * If the statement adds a local that must be passed as the argument instead of the parameter,
		 * the expression with the name of that local must be specified with [c_arg_in].
		 * Formatting elements:
		 * %0: [c_type] of the parameter
		 * %1: name of the parameter
		 * %2-4: reserved
		 * %5: indentation text
		 */
		String c_in;

		/**
		 * One or more statements that transform the parameter before being passed as argument of a vararg call.
		 * If the statement adds a local that must be passed as the argument instead of the parameter,
		 * the name of that local must be specified with [c_arg_in].
		 * Formatting elements:
		 * %0: [c_type] of the parameter
		 * %1: name of the parameter
		 * %2-4: reserved
		 * %5: indentation text
		 */
		String c_in_vararg;

		/**
		 * Determines the expression that will be passed as argument to ptrcall.
		 * By default the value equals the name of the parameter,
		 * this varies for types that require special manipulation via [c_in].
		 * Formatting elements:
		 * %0 or %s: name of the parameter
		 */
		String c_arg_in = "%s";

		/**
		 * One or more statements that determine how a variable of this type is returned from a function.
		 * It must contain the return statement(s).
		 * Formatting elements:
		 * %0: [c_type_out] of the return type
		 * %1: name of the variable to be returned
		 * %2: [name] of the return type
		 * ---------------------------------------
		 * If [ret_as_byref_arg] is true, the format is different. Instead of using a return statement,
		 * the value must be assigned to a parameter. This type of this parameter is a pointer to [c_type_out].
		 * Formatting elements:
		 * %0: [c_type_out] of the return type
		 * %1: name of the variable to be returned
		 * %2: [name] of the return type
		 * %3: reserved
		 * %4: parameter declaration (e.g.: "Type ret =") or return statement (e.g.: "return")
		 * %5: indentation text
		 */
		String c_out;

		/**
		 * The actual expected type, as seen (in most cases) in Variant copy constructors
		 * Used for the type of the return variable and to format [c_in].
		 * The value must be the following depending of the type:
		 * Object-derived types: Object*
		 * Other types: [name]
		 * -- Exceptions --
		 * VarArg (fictitious type to represent variable arguments): Array
		 * float: double (because ptrcall only supports double)
		 * int: int64_t (because ptrcall only supports int64_t and uint64_t)
		 * RefCounted types override this for the type of the return variable: Ref<RefCounted>
		 */
		String c_type;

		/**
		 * Determines the type used for parameters in function signatures.
		 */
		String c_type_in;

		/**
		 * Determines the return type used for function signatures.
		 * Also used to construct a default value to return in case of errors,
		 * and to format [c_out].
		 */
		String c_type_out;

		// --- C# INTERFACE ---

		/**
		 * An expression that overrides the way the parameter is passed to the internal call.
		 * If empty, the parameter is passed as is.
		 * Formatting elements:
		 * %0: name of the parameter
		 * %1: [c_type] of the parameter
		 */
		String cs_in_expr;
		bool cs_in_expr_is_unsafe = false;

		/**
		 * One or more statements that transform the parameter before being passed to the internal call.
		 * If the statement adds a local that must be passed as the argument instead of the parameter,
		 * the expression with the name of that local must be specified with [cs_in_expr].
		 * Formatting elements:
		 * %0: [c_type] of the parameter
		 * %1: name of the parameter
		 * %2-4: reserved
		 * %5: indentation text
		 */
		String cs_in;

		/**
		 * One or more statements that determine how a variable of this type is returned from a method.
		 * It must contain the return statement(s).
		 * Formatting elements:
		 * %0: internal method name
		 * %1: internal method call arguments without surrounding parenthesis
		 * %2: [cs_type] of the return type
		 * %3: [c_type_out] of the return type
		 * %4: parameter declaration (e.g.: "Type ret =") or return statement (e.g.: "return")
		 * %5: indentation text
		 */
		String cs_out;

		/**
		 * Type used for method signatures, both for parameters and the return type.
		 * Same as [proxy_name] except for variable arguments (VarArg) and collections (which include the namespace).
		 */
		String cs_type;

		/**
		 * Formatting elements:
		 * %0: input expression of type `in orblit_variant`
		 * %1: [cs_type] of this type
		 * %2: [name] of this type
		 */
		String cs_variant_to_managed;

		/**
		 * Formatting elements:
		 * %0: input expression
		 * %1: [cs_type] of this type
		 * %2: [name] of this type
		 */
		String cs_managed_to_variant;

		const DocData::ClassDoc *class_doc = nullptr;

		List<ConstantInterface> constants;
		List<EnumInterface> enums;
		List<PropertyInterface> properties;
		List<MethodInterface> methods;
		List<SignalInterface> signals_;
		HashSet<String> ignored_members;

		bool has_virtual_methods = false;

		const MethodInterface *find_method_by_name(const StringName &in_cname) const {
			for (const MethodInterface &E : methods) {
				if (E.cname == in_cname) {
					return &E;
				}
			}

			return nullptr;
		}

		const MethodInterface *find_method_by_proxy_name(const String &in_proxy_name) const {
			for (const MethodInterface &E : methods) {
				if (E.proxy_name == in_proxy_name) {
					return &E;
				}
			}

			return nullptr;
		}

		const PropertyInterface *find_property_by_name(const StringName &in_cname) const {
			for (const PropertyInterface &E : properties) {
				if (E.cname == in_cname) {
					return &E;
				}
			}

			return nullptr;
		}

		const PropertyInterface *find_property_by_proxy_name(const String &in_proxy_name) const {
			for (const PropertyInterface &E : properties) {
				if (E.proxy_name == in_proxy_name) {
					return &E;
				}
			}

			return nullptr;
		}

		const SignalInterface *find_signal_by_name(const StringName &in_cname) const {
			for (const SignalInterface &E : signals_) {
				if (E.cname == in_cname) {
					return &E;
				}
			}

			return nullptr;
		}

		const SignalInterface *find_signal_by_proxy_name(const String &in_proxy_name) const {
			for (const SignalInterface &E : signals_) {
				if (E.proxy_name == in_proxy_name) {
					return &E;
				}
			}

			return nullptr;
		}

		bool is_intentionally_ignored(const String &in_name_arg) const {
			return ignored_members.has(in_name_arg);
		}

	private:
		static DocData::ClassDoc *_get_type_doc(TypeInterface &itype) {
			String doc_name = itype.name.begins_with("_") ? itype.name.substr(1) : itype.name;
			return &EditorHelp::get_doc_data()->class_list[doc_name];
		}

		static void _init_value_type(TypeInterface &itype) {
			if (itype.proxy_name.is_empty()) {
				itype.proxy_name = itype.name;
			}

			itype.cs_type = itype.proxy_name;
			itype.c_type = itype.cs_type;
			itype.c_type_in = itype.cs_type + "*";
			itype.c_type_out = itype.cs_type;

			itype.class_doc = _get_type_doc(itype);
		}

		static void _init_object_type(TypeInterface &itype, ClassRegistry::APIType in_api_type) {
			if (itype.proxy_name.is_empty()) {
				itype.proxy_name = itype.name;
			}

			if (itype.proxy_name.begins_with("_")) {
				itype.proxy_name = itype.proxy_name.substr(1);
			}

			itype.api_type = in_api_type;
			itype.is_object_type = true;

			itype.class_doc = _get_type_doc(itype);
		}

	public:
		static TypeInterface create_value_type(const String &in_name_arg, const String &in_proxy_name) {
			TypeInterface itype;
			itype.name = in_name_arg;
			itype.cname = in_name_arg;
			itype.proxy_name = in_proxy_name;
			_init_value_type(itype);
			return itype;
		}

		static TypeInterface create_value_type(const StringName &in_cname, const String &in_proxy_name) {
			TypeInterface itype;
			itype.name = in_cname;
			itype.cname = in_cname;
			itype.proxy_name = in_proxy_name;
			_init_value_type(itype);
			return itype;
		}

		static TypeInterface create_value_type(const String &in_name_arg) {
			TypeInterface itype;
			itype.name = in_name_arg;
			itype.cname = in_name_arg;
			_init_value_type(itype);
			return itype;
		}

		static TypeInterface create_value_type(const StringName &in_cname) {
			TypeInterface itype;
			itype.name = in_cname;
			itype.cname = in_cname;
			_init_value_type(itype);
			return itype;
		}

		static TypeInterface create_object_type(const StringName &in_cname, const String &in_proxy_name, ClassRegistry::APIType in_api_type) {
			TypeInterface itype;
			itype.name = in_cname;
			itype.cname = in_cname;
			itype.proxy_name = in_proxy_name;
			_init_object_type(itype, in_api_type);
			return itype;
		}

		static TypeInterface create_object_type(const StringName &in_cname, ClassRegistry::APIType in_api_type) {
			TypeInterface itype;
			itype.name = in_cname;
			itype.cname = in_cname;
			_init_object_type(itype, in_api_type);
			return itype;
		}

		static void postsetup_enum_type(TypeInterface &out_enum_itype);

		TypeInterface() {
			static String default_cs_variant_to_managed = "VariantUtils.ConvertTo<%1>(%0)";
			static String default_cs_managed_to_variant = "VariantUtils.CreateFrom<%1>(%0)";
			cs_variant_to_managed = default_cs_variant_to_managed;
			cs_managed_to_variant = default_cs_managed_to_variant;
		}
	};

	struct InternalCall {
		String name;
		String unique_sig; // Unique signature to avoid duplicates in containers
		bool editor_only = false;

		bool is_vararg = false;
		bool is_static = false;
		TypeReference return_type;
		List<TypeReference> argument_types;

		_FORCE_INLINE_ int get_arguments_count() const { return argument_types.size(); }

		InternalCall() {}

		InternalCall(ClassRegistry::APIType api_type, const String &in_name_arg, const String &in_unique_sig = String()) {
			name = in_name_arg;
			unique_sig = in_unique_sig;
			editor_only = api_type == ClassRegistry::API_EDITOR;
		}

		inline bool operator==(const InternalCall &in_a_arg) const {
			return in_a_arg.unique_sig == unique_sig;
		}
	};

	bool log_print_enabled = true;
	bool initialized = false;

	HashMap<StringName, TypeInterface> obj_types;

	HashMap<StringName, TypeInterface> builtin_types;
	HashMap<StringName, TypeInterface> enum_types;

	List<EnumInterface> global_enums;
	List<ConstantInterface> global_constants;

	List<InternalCall> method_icalls;
	/// Stores the unique internal calls from [method_icalls] that are assigned to each method.
	HashMap<const MethodInterface *, const InternalCall *> method_icalls_map;

	HashMap<StringName, List<StringName>> blacklisted_methods;
	HashSet<StringName> compat_singletons;

	void _initialize_blacklisted_methods();
	void _initialize_compat_singletons();

	struct NameCache {
		StringName type_void = "void";
		StringName type_Variant = "Variant";
		StringName type_VarArg = "VarArg";
		StringName type_Object = "Object";
		StringName type_RefCounted = "RefCounted";
		StringName type_RID = "RID";
		StringName type_Callable = "Callable";
		StringName type_Signal = "Signal";
		StringName type_String = "String";
		StringName type_StringName = "StringName";
		StringName type_EntityPath = "EntityPath";
		StringName type_Array_generic = "Array_@generic";
		StringName type_Dictionary_generic = "Dictionary_@generic";
		StringName type_at_GlobalScope = "@GlobalScope";
		StringName enum_Error = "Error";

		StringName type_sbyte = "sbyte";
		StringName type_short = "short";
		StringName type_int = "int";
		StringName type_byte = "byte";
		StringName type_ushort = "ushort";
		StringName type_uint = "uint";
		StringName type_long = "long";
		StringName type_ulong = "ulong";

		StringName type_bool = "bool";
		StringName type_float = "float";
		StringName type_double = "double";

		StringName type_Vector2 = "Vector2";
		StringName type_Rect2 = "Rect2";
		StringName type_Vector3 = "Vector3";
		StringName type_Vector3i = "Vector3i";
		StringName type_Vector4 = "Vector4";
		StringName type_Vector4i = "Vector4i";

		// Object not included as it must be checked for all derived classes
		static constexpr int nullable_types_count = 19;
		StringName nullable_types[nullable_types_count] = {
			type_String,
			type_StringName,
			type_EntityPath,

			type_Array_generic,
			type_Dictionary_generic,
			StringName(_STR(Array)),
			StringName(_STR(Dictionary)),
			StringName(_STR(Callable)),
			StringName(_STR(Signal)),

			StringName(_STR(PackedByteArray)),
			StringName(_STR(PackedInt32Array)),
			StringName(_STR(PackedInt64Array)),
			StringName(_STR(PackedFloat32Array)),
			StringName(_STR(PackedFloat64Array)),
			StringName(_STR(PackedStringArray)),
			StringName(_STR(PackedVector2Array)),
			StringName(_STR(PackedVector3Array)),
			StringName(_STR(PackedColorArray)),
			StringName(_STR(PackedVector4Array)),
		};

		bool is_nullable_type(const StringName &in_type_arg) const {
			for (int i = 0; i < nullable_types_count; i++) {
				if (in_type_arg == nullable_types[i]) {
					return true;
				}
			}

			return false;
		}

		NameCache() {}

	private:
		NameCache(const NameCache &);
		void operator=(const NameCache &);
	};

	NameCache name_cache;

	const ConstantInterface *find_constant_by_name(const String &in_name_arg, const List<ConstantInterface> &in_constants) const {
		for (const ConstantInterface &E : in_constants) {
			if (E.name == in_name_arg) {
				return &E;
			}
		}

		return nullptr;
	}

	inline String get_arg_unique_sig(const TypeInterface &in_type_arg) {
		// For parameters, we treat reference and non-reference derived types the same.
		if (in_type_arg.is_object_type) {
			return "Obj";
		} else if (in_type_arg.is_enum) {
			return "int";
		} else if (in_type_arg.cname == name_cache.type_Array_generic) {
			return "Array";
		} else if (in_type_arg.cname == name_cache.type_Dictionary_generic) {
			return "Dictionary";
		}

		return in_type_arg.name;
	}

	inline String get_ret_unique_sig(const TypeInterface *in_type_arg) {
		// Reference derived return types are treated differently.
		if (in_type_arg->is_ref_counted) {
			return "Ref";
		} else if (in_type_arg->is_object_type) {
			return "Obj";
		} else if (in_type_arg->is_enum) {
			return "int";
		} else if (in_type_arg->cname == name_cache.type_Array_generic) {
			return "Array";
		} else if (in_type_arg->cname == name_cache.type_Dictionary_generic) {
			return "Dictionary";
		}

		return in_type_arg->name;
	}

	String bbcode_to_text(const String &in_bbcode, const TypeInterface *in_itype);
	String bbcode_to_xml(const String &in_bbcode, const TypeInterface *in_itype, bool in_is_signal = false);

	void _append_text_method(StringBuilder &in_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts);
	void _append_text_member(StringBuilder &in_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts);
	void _append_text_signal(StringBuilder &in_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts);
	void _append_text_enum(StringBuilder &in_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts);
	void _append_text_constant(StringBuilder &in_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts);
	void _append_text_constant_in_global_scope(StringBuilder &in_output, const String &in_target_cname, const String &in_link_target);
	void _append_text_param(StringBuilder &in_output, const String &in_link_target);
	void _append_text_undeclared(StringBuilder &in_output, const String &in_link_target);

	void _append_xml_method(StringBuilder &in_xml_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts, const TypeInterface *in_source_itype);
	void _append_xml_member(StringBuilder &in_xml_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts, const TypeInterface *in_source_itype);
	void _append_xml_signal(StringBuilder &in_xml_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts, const TypeInterface *in_source_itype);
	void _append_xml_enum(StringBuilder &in_xml_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts, const TypeInterface *in_source_itype);
	void _append_xml_constant(StringBuilder &in_xml_output, const TypeInterface *in_target_itype, const StringName &in_target_cname, const String &in_link_target, const Vector<String> &in_link_target_parts);
	void _append_xml_constant_in_global_scope(StringBuilder &in_xml_output, const String &in_target_cname, const String &in_link_target);
	void _append_xml_param(StringBuilder &in_xml_output, const String &in_link_target, bool in_is_signal);
	void _append_xml_undeclared(StringBuilder &in_xml_output, const String &in_link_target);

	bool _validate_api_type(const TypeInterface *in_target_itype, const TypeInterface *in_source_itype);

	int _determine_enum_prefix(const EnumInterface &in_ienum);
	void _apply_prefix_to_enum_constants(EnumInterface &in_ienum, int in_prefix_length);

	Error _populate_method_icalls_table(const TypeInterface &in_itype);

	const TypeInterface *_get_type_or_null(const TypeReference &in_typeref);
	const TypeInterface *_get_type_or_singleton_or_null(const TypeReference &in_typeref);

	const String _get_generic_type_parameters(const TypeInterface &in_itype, const List<TypeReference> &in_generic_type_parameters);

	StringName _get_type_name_from_meta(Variant::Type in_type_arg, OrblitTypeInfo::Metadata in_meta);
	StringName _get_int_type_name_from_meta(OrblitTypeInfo::Metadata in_meta);
	StringName _get_float_type_name_from_meta(OrblitTypeInfo::Metadata in_meta);

	bool _arg_default_value_from_variant(const Variant &in_val, ArgumentInterface &out_iarg);
	bool _arg_default_value_is_assignable_to_type(const Variant &in_val, const TypeInterface &in_arg_type);

	bool _populate_object_type_interfaces();
	void _populate_builtin_type_interfaces();

	void _populate_global_constants();

	Error _generate_cs_type(const TypeInterface &itype, const String &in_output_file);

	Error _generate_cs_property(const TypeInterface &in_itype, const PropertyInterface &in_iprop, StringBuilder &in_output);
	Error _generate_cs_method(const TypeInterface &in_itype, const MethodInterface &in_imethod, int &in_method_bind_count, StringBuilder &in_output, bool in_use_span);
	Error _generate_cs_signal(const BindingsGenerator::TypeInterface &in_itype, const BindingsGenerator::SignalInterface &in_isignal, StringBuilder &in_output);

	Error _generate_cs_native_calls(const InternalCall &in_icall, StringBuilder &out_output);

	void _generate_array_extensions(StringBuilder &in_output);
	void _generate_global_constants(StringBuilder &in_output);

	Error _save_file(const String &in_path, const StringBuilder &in_content_arg);

	void _log(const char *in_format_arg, ...) _PRINTF_FORMAT_ATTRIBUTE_2_3;

	void _initialize();

public:
	Error generate_cs_core_project(const String &in_proj_dir);
	Error generate_cs_editor_project(const String &in_proj_dir);
	Error generate_cs_api(const String &in_output_dir);

	_FORCE_INLINE_ bool is_log_print_enabled() { return log_print_enabled; }
	_FORCE_INLINE_ void set_log_print_enabled(bool in_enabled) { log_print_enabled = in_enabled; }

	_FORCE_INLINE_ bool is_initialized() { return initialized; }

	static void handle_cmdline_args(const List<String> &in_cmdline_args);

	BindingsGenerator() {
		_initialize();
	}
};

#endif // DEBUG_ENABLED
