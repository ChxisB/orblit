/**************************************************************************/
/*  doc_data.h                                                            */

#pragma once

#include "core/variant/variant.h"

class DocData {
public:
	struct ArgumentDoc {
		String name;
		String type;
		String enumeration;
		bool is_bitfield = false;
		String default_value;
		bool operator<(const ArgumentDoc &in_arg) const {
			if (name == in_arg.name) {
				return type < in_arg.type;
			}
			return name < in_arg.name;
		}
		static ArgumentDoc from_dict(const Dictionary &in_dict_arg) {
			ArgumentDoc doc;

			if (in_dict_arg.has("name")) {
				doc.name = in_dict_arg["name"];
			}

			if (in_dict_arg.has("type")) {
				doc.type = in_dict_arg["type"];
			}

			if (in_dict_arg.has("enumeration")) {
				doc.enumeration = in_dict_arg["enumeration"];
				if (in_dict_arg.has("is_bitfield")) {
					doc.is_bitfield = in_dict_arg["is_bitfield"];
				}
			}

			if (in_dict_arg.has("default_value")) {
				doc.default_value = in_dict_arg["default_value"];
			}

			return doc;
		}
		static Dictionary to_dict(const ArgumentDoc &in_doc) {
			Dictionary dict;

			if (!in_doc.name.is_empty()) {
				dict["name"] = in_doc.name;
			}

			if (!in_doc.type.is_empty()) {
				dict["type"] = in_doc.type;
			}

			if (!in_doc.enumeration.is_empty()) {
				dict["enumeration"] = in_doc.enumeration;
				dict["is_bitfield"] = in_doc.is_bitfield;
			}

			if (!in_doc.default_value.is_empty()) {
				dict["default_value"] = in_doc.default_value;
			}

			return dict;
		}
	};

	struct MethodDoc {
		String name;
		String return_type;
		String return_enum;
		bool return_is_bitfield = false;
		String qualifiers;
		String description;
		bool is_experimental = false;
		String experimental_message;
		Vector<ArgumentDoc> arguments;
		// NOTE: Only for script languages for now. The rest argument is not saved to the XML file.
		ArgumentDoc rest_argument;
		Vector<int> errors_returned;
		String keywords;
		bool operator<(const MethodDoc &in_method) const {
			if (name == in_method.name) {
				// Must be an operator or a constructor since there is no other overloading
				if (name.left(8) == "operator") {
					if (arguments.size() == in_method.arguments.size()) {
						if (arguments.is_empty()) {
							return false;
						}
						return arguments[0].type < in_method.arguments[0].type;
					}
					return arguments.size() < in_method.arguments.size();
				} else {
					// Must be a constructor
					// We want this arbitrary order for a class "Foo":
					// - 1. Default constructor: Foo()
					// - 2. Copy constructor: Foo(Foo)
					// - 3+. Other constructors Foo(Bar, ...) based on first argument's name
					if (arguments.is_empty() || in_method.arguments.is_empty()) { // 1.
						return arguments.size() < in_method.arguments.size();
					}
					if (arguments[0].type == return_type || in_method.arguments[0].type == in_method.return_type) { // 2.
						return (arguments[0].type == return_type) || (in_method.arguments[0].type != in_method.return_type);
					}
					return arguments[0] < in_method.arguments[0];
				}
			}
			return name.naturalcasecmp_to(in_method.name) < 0;
		}
		static MethodDoc from_dict(const Dictionary &in_dict_arg) {
			MethodDoc doc;

			if (in_dict_arg.has("name")) {
				doc.name = in_dict_arg["name"];
			}

			if (in_dict_arg.has("return_type")) {
				doc.return_type = in_dict_arg["return_type"];
			}

			if (in_dict_arg.has("return_enum")) {
				doc.return_enum = in_dict_arg["return_enum"];
				if (in_dict_arg.has("return_is_bitfield")) {
					doc.return_is_bitfield = in_dict_arg["return_is_bitfield"];
				}
			}

			if (in_dict_arg.has("qualifiers")) {
				doc.qualifiers = in_dict_arg["qualifiers"];
			}

			if (in_dict_arg.has("description")) {
				doc.description = in_dict_arg["description"];
			}

			if (in_dict_arg.has("experimental")) {
				doc.is_experimental = true;
				doc.experimental_message = in_dict_arg["experimental"];
			}

			Array arguments;
			if (in_dict_arg.has("arguments")) {
				arguments = in_dict_arg["arguments"];
			}
			for (int i = 0; i < arguments.size(); i++) {
				doc.arguments.push_back(ArgumentDoc::from_dict(arguments[i]));
			}

			Array errors_returned;
			if (in_dict_arg.has("errors_returned")) {
				errors_returned = in_dict_arg["errors_returned"];
			}
			for (int i = 0; i < errors_returned.size(); i++) {
				doc.errors_returned.push_back(errors_returned[i]);
			}

			if (in_dict_arg.has("keywords")) {
				doc.keywords = in_dict_arg["keywords"];
			}

			return doc;
		}
		static Dictionary to_dict(const MethodDoc &in_doc) {
			Dictionary dict;

			if (!in_doc.name.is_empty()) {
				dict["name"] = in_doc.name;
			}

			if (!in_doc.return_type.is_empty()) {
				dict["return_type"] = in_doc.return_type;
			}

			if (!in_doc.return_enum.is_empty()) {
				dict["return_enum"] = in_doc.return_enum;
				dict["return_is_bitfield"] = in_doc.return_is_bitfield;
			}

			if (!in_doc.qualifiers.is_empty()) {
				dict["qualifiers"] = in_doc.qualifiers;
			}

			if (!in_doc.description.is_empty()) {
				dict["description"] = in_doc.description;
			}

			if (in_doc.is_experimental) {
				dict["experimental"] = in_doc.experimental_message;
			}

			if (!in_doc.keywords.is_empty()) {
				dict["keywords"] = in_doc.keywords;
			}

			if (!in_doc.arguments.is_empty()) {
				Array arguments;
				for (int i = 0; i < in_doc.arguments.size(); i++) {
					arguments.push_back(ArgumentDoc::to_dict(in_doc.arguments[i]));
				}
				dict["arguments"] = arguments;
			}

			if (!in_doc.errors_returned.is_empty()) {
				Array errors_returned;
				for (int i = 0; i < in_doc.errors_returned.size(); i++) {
					errors_returned.push_back(in_doc.errors_returned[i]);
				}
				dict["errors_returned"] = errors_returned;
			}

			return dict;
		}
	};

	struct ConstantDoc {
		String name;
		String value;
		bool is_value_valid = false;
		String type;
		String enumeration;
		bool is_bitfield = false;
		String description;
		bool is_experimental = false;
		String experimental_message;
		String keywords;
		bool operator<(const ConstantDoc &in_const) const {
			return name < in_const.name;
		}
		static ConstantDoc from_dict(const Dictionary &in_dict_arg) {
			ConstantDoc doc;

			if (in_dict_arg.has("name")) {
				doc.name = in_dict_arg["name"];
			}

			if (in_dict_arg.has("value")) {
				doc.value = in_dict_arg["value"];
			}

			if (in_dict_arg.has("is_value_valid")) {
				doc.is_value_valid = in_dict_arg["is_value_valid"];
			}

			if (in_dict_arg.has("type")) {
				doc.type = in_dict_arg["type"];
			}

			if (in_dict_arg.has("enumeration")) {
				doc.enumeration = in_dict_arg["enumeration"];
				if (in_dict_arg.has("is_bitfield")) {
					doc.is_bitfield = in_dict_arg["is_bitfield"];
				}
			}

			if (in_dict_arg.has("description")) {
				doc.description = in_dict_arg["description"];
			}

			if (in_dict_arg.has("experimental")) {
				doc.is_experimental = true;
				doc.experimental_message = in_dict_arg["experimental"];
			}

			if (in_dict_arg.has("keywords")) {
				doc.keywords = in_dict_arg["keywords"];
			}

			return doc;
		}
		static Dictionary to_dict(const ConstantDoc &in_doc) {
			Dictionary dict;

			if (!in_doc.name.is_empty()) {
				dict["name"] = in_doc.name;
			}

			if (!in_doc.value.is_empty()) {
				dict["value"] = in_doc.value;
			}

			dict["is_value_valid"] = in_doc.is_value_valid;

			dict["type"] = in_doc.type;

			if (!in_doc.enumeration.is_empty()) {
				dict["enumeration"] = in_doc.enumeration;
				dict["is_bitfield"] = in_doc.is_bitfield;
			}

			if (!in_doc.description.is_empty()) {
				dict["description"] = in_doc.description;
			}

			if (in_doc.is_experimental) {
				dict["experimental"] = in_doc.experimental_message;
			}

			if (!in_doc.keywords.is_empty()) {
				dict["keywords"] = in_doc.keywords;
			}

			return dict;
		}
	};

	struct PropertyDoc {
		String name;
		String type;
		String enumeration;
		bool is_bitfield = false;
		String description;
		String setter, getter;
		String default_value;
		bool overridden = false;
		String overrides;
		bool is_experimental = false;
		String experimental_message;
		String keywords;
		bool operator<(const PropertyDoc &in_prop) const {
			return name.naturalcasecmp_to(in_prop.name) < 0;
		}
		static PropertyDoc from_dict(const Dictionary &in_dict_arg) {
			PropertyDoc doc;

			if (in_dict_arg.has("name")) {
				doc.name = in_dict_arg["name"];
			}

			if (in_dict_arg.has("type")) {
				doc.type = in_dict_arg["type"];
			}

			if (in_dict_arg.has("enumeration")) {
				doc.enumeration = in_dict_arg["enumeration"];
				if (in_dict_arg.has("is_bitfield")) {
					doc.is_bitfield = in_dict_arg["is_bitfield"];
				}
			}

			if (in_dict_arg.has("description")) {
				doc.description = in_dict_arg["description"];
			}

			if (in_dict_arg.has("setter")) {
				doc.setter = in_dict_arg["setter"];
			}

			if (in_dict_arg.has("getter")) {
				doc.getter = in_dict_arg["getter"];
			}

			if (in_dict_arg.has("default_value")) {
				doc.default_value = in_dict_arg["default_value"];
			}

			if (in_dict_arg.has("overridden")) {
				doc.overridden = in_dict_arg["overridden"];
			}

			if (in_dict_arg.has("overrides")) {
				doc.overrides = in_dict_arg["overrides"];
			}

			if (in_dict_arg.has("experimental")) {
				doc.is_experimental = true;
				doc.experimental_message = in_dict_arg["experimental"];
			}

			if (in_dict_arg.has("keywords")) {
				doc.keywords = in_dict_arg["keywords"];
			}

			return doc;
		}
		static Dictionary to_dict(const PropertyDoc &in_doc) {
			Dictionary dict;

			if (!in_doc.name.is_empty()) {
				dict["name"] = in_doc.name;
			}

			if (!in_doc.type.is_empty()) {
				dict["type"] = in_doc.type;
			}

			if (!in_doc.enumeration.is_empty()) {
				dict["enumeration"] = in_doc.enumeration;
				dict["is_bitfield"] = in_doc.is_bitfield;
			}

			if (!in_doc.description.is_empty()) {
				dict["description"] = in_doc.description;
			}

			if (!in_doc.setter.is_empty()) {
				dict["setter"] = in_doc.setter;
			}

			if (!in_doc.getter.is_empty()) {
				dict["getter"] = in_doc.getter;
			}

			if (!in_doc.default_value.is_empty()) {
				dict["default_value"] = in_doc.default_value;
			}

			dict["overridden"] = in_doc.overridden;

			if (!in_doc.overrides.is_empty()) {
				dict["overrides"] = in_doc.overrides;
			}

			if (in_doc.is_experimental) {
				dict["experimental"] = in_doc.experimental_message;
			}

			if (!in_doc.keywords.is_empty()) {
				dict["keywords"] = in_doc.keywords;
			}

			return dict;
		}
	};

	struct ThemeItemDoc {
		String name;
		String type;
		String data_type;
		String description;
		bool is_experimental = false;
		String experimental_message;
		String default_value;
		String keywords;
		bool operator<(const ThemeItemDoc &in_theme_item) const {
			// First sort by the data type, then by name.
			if (data_type == in_theme_item.data_type) {
				return name.naturalcasecmp_to(in_theme_item.name) < 0;
			}
			return data_type < in_theme_item.data_type;
		}
		static ThemeItemDoc from_dict(const Dictionary &in_dict_arg) {
			ThemeItemDoc doc;

			if (in_dict_arg.has("name")) {
				doc.name = in_dict_arg["name"];
			}

			if (in_dict_arg.has("type")) {
				doc.type = in_dict_arg["type"];
			}

			if (in_dict_arg.has("data_type")) {
				doc.data_type = in_dict_arg["data_type"];
			}

			if (in_dict_arg.has("description")) {
				doc.description = in_dict_arg["description"];
			}

			if (in_dict_arg.has("experimental")) {
				doc.is_experimental = true;
				doc.experimental_message = in_dict_arg["experimental"];
			}

			if (in_dict_arg.has("default_value")) {
				doc.default_value = in_dict_arg["default_value"];
			}

			if (in_dict_arg.has("keywords")) {
				doc.keywords = in_dict_arg["keywords"];
			}

			return doc;
		}
		static Dictionary to_dict(const ThemeItemDoc &in_doc) {
			Dictionary dict;

			if (!in_doc.name.is_empty()) {
				dict["name"] = in_doc.name;
			}

			if (!in_doc.type.is_empty()) {
				dict["type"] = in_doc.type;
			}

			if (!in_doc.data_type.is_empty()) {
				dict["data_type"] = in_doc.data_type;
			}

			if (!in_doc.description.is_empty()) {
				dict["description"] = in_doc.description;
			}

			if (in_doc.is_experimental) {
				dict["experimental"] = in_doc.experimental_message;
			}

			if (!in_doc.default_value.is_empty()) {
				dict["default_value"] = in_doc.default_value;
			}

			if (!in_doc.keywords.is_empty()) {
				dict["keywords"] = in_doc.keywords;
			}

			return dict;
		}
	};

	struct TutorialDoc {
		String link;
		String title;
		static TutorialDoc from_dict(const Dictionary &in_dict_arg) {
			TutorialDoc doc;

			if (in_dict_arg.has("link")) {
				doc.link = in_dict_arg["link"];
			}

			if (in_dict_arg.has("title")) {
				doc.title = in_dict_arg["title"];
			}

			return doc;
		}
		static Dictionary to_dict(const TutorialDoc &in_doc) {
			Dictionary dict;

			if (!in_doc.link.is_empty()) {
				dict["link"] = in_doc.link;
			}

			if (!in_doc.title.is_empty()) {
				dict["title"] = in_doc.title;
			}

			return dict;
		}
	};

	struct EnumDoc {
		String description;
		bool is_experimental = false;
		String experimental_message;
		static EnumDoc from_dict(const Dictionary &in_dict_arg) {
			EnumDoc doc;

			if (in_dict_arg.has("description")) {
				doc.description = in_dict_arg["description"];
			}

			if (in_dict_arg.has("experimental")) {
				doc.is_experimental = true;
				doc.experimental_message = in_dict_arg["experimental"];
			}

			return doc;
		}
		static Dictionary to_dict(const EnumDoc &in_doc) {
			Dictionary dict;

			if (!in_doc.description.is_empty()) {
				dict["description"] = in_doc.description;
			}

			if (in_doc.is_experimental) {
				dict["experimental"] = in_doc.experimental_message;
			}

			return dict;
		}
	};

	struct ClassDoc {
		String name;
		String inherits;
		String api_type;
		String brief_description;
		String description;
		String keywords;
		Vector<TutorialDoc> tutorials;
		Vector<MethodDoc> constructors;
		Vector<MethodDoc> methods;
		Vector<MethodDoc> operators;
		Vector<MethodDoc> signals;
		Vector<ConstantDoc> constants;
		HashMap<String, EnumDoc> enums;
		Vector<PropertyDoc> properties;
		Vector<MethodDoc> annotations;
		Vector<ThemeItemDoc> theme_properties;
		bool is_experimental = false;
		String experimental_message;
		bool is_script_doc = false;
		String script_path;
		bool operator<(const ClassDoc &in_class) const {
			return name < in_class.name;
		}
		static ClassDoc from_dict(const Dictionary &in_dict_arg) {
			ClassDoc doc;

			if (in_dict_arg.has("name")) {
				doc.name = in_dict_arg["name"];
			}

			if (in_dict_arg.has("inherits")) {
				doc.inherits = in_dict_arg["inherits"];
			}

			if (in_dict_arg.has("api_type")) {
				doc.api_type = in_dict_arg["api_type"];
			}

			if (in_dict_arg.has("brief_description")) {
				doc.brief_description = in_dict_arg["brief_description"];
			}

			if (in_dict_arg.has("description")) {
				doc.description = in_dict_arg["description"];
			}

			if (in_dict_arg.has("keywords")) {
				doc.keywords = in_dict_arg["keywords"];
			}

			Array tutorials;
			if (in_dict_arg.has("tutorials")) {
				tutorials = in_dict_arg["tutorials"];
			}
			for (int i = 0; i < tutorials.size(); i++) {
				doc.tutorials.push_back(TutorialDoc::from_dict(tutorials[i]));
			}

			Array constructors;
			if (in_dict_arg.has("constructors")) {
				constructors = in_dict_arg["constructors"];
			}
			for (int i = 0; i < constructors.size(); i++) {
				doc.constructors.push_back(MethodDoc::from_dict(constructors[i]));
			}

			Array methods;
			if (in_dict_arg.has("methods")) {
				methods = in_dict_arg["methods"];
			}
			for (int i = 0; i < methods.size(); i++) {
				doc.methods.push_back(MethodDoc::from_dict(methods[i]));
			}

			Array operators;
			if (in_dict_arg.has("operators")) {
				operators = in_dict_arg["operators"];
			}
			for (int i = 0; i < operators.size(); i++) {
				doc.operators.push_back(MethodDoc::from_dict(operators[i]));
			}

			Array signals;
			if (in_dict_arg.has("signals")) {
				signals = in_dict_arg["signals"];
			}
			for (int i = 0; i < signals.size(); i++) {
				doc.signals.push_back(MethodDoc::from_dict(signals[i]));
			}

			Array constants;
			if (in_dict_arg.has("constants")) {
				constants = in_dict_arg["constants"];
			}
			for (int i = 0; i < constants.size(); i++) {
				doc.constants.push_back(ConstantDoc::from_dict(constants[i]));
			}

			Dictionary enums;
			if (in_dict_arg.has("enums")) {
				enums = in_dict_arg["enums"];
			}
			for (const KeyValue<Variant, Variant> &kv : enums) {
				doc.enums[kv.key] = EnumDoc::from_dict(kv.value);
			}

			Array properties;
			if (in_dict_arg.has("properties")) {
				properties = in_dict_arg["properties"];
			}
			for (int i = 0; i < properties.size(); i++) {
				doc.properties.push_back(PropertyDoc::from_dict(properties[i]));
			}

			Array annotations;
			if (in_dict_arg.has("annotations")) {
				annotations = in_dict_arg["annotations"];
			}
			for (int i = 0; i < annotations.size(); i++) {
				doc.annotations.push_back(MethodDoc::from_dict(annotations[i]));
			}

			Array theme_properties;
			if (in_dict_arg.has("theme_properties")) {
				theme_properties = in_dict_arg["theme_properties"];
			}
			for (int i = 0; i < theme_properties.size(); i++) {
				doc.theme_properties.push_back(ThemeItemDoc::from_dict(theme_properties[i]));
			}

			if (in_dict_arg.has("experimental")) {
				doc.is_experimental = true;
				doc.experimental_message = in_dict_arg["experimental"];
			}

			if (in_dict_arg.has("is_script_doc")) {
				doc.is_script_doc = in_dict_arg["is_script_doc"];
			}

			if (in_dict_arg.has("script_path")) {
				doc.script_path = in_dict_arg["script_path"];
			}

			return doc;
		}
		static Dictionary to_dict(const ClassDoc &in_doc) {
			Dictionary dict;

			if (!in_doc.name.is_empty()) {
				dict["name"] = in_doc.name;
			}

			if (!in_doc.inherits.is_empty()) {
				dict["inherits"] = in_doc.inherits;
			}

			if (!in_doc.api_type.is_empty()) {
				dict["api_type"] = in_doc.api_type;
			}

			if (!in_doc.brief_description.is_empty()) {
				dict["brief_description"] = in_doc.brief_description;
			}

			if (!in_doc.description.is_empty()) {
				dict["description"] = in_doc.description;
			}

			if (!in_doc.tutorials.is_empty()) {
				Array tutorials;
				for (int i = 0; i < in_doc.tutorials.size(); i++) {
					tutorials.push_back(TutorialDoc::to_dict(in_doc.tutorials[i]));
				}
				dict["tutorials"] = tutorials;
			}

			if (!in_doc.constructors.is_empty()) {
				Array constructors;
				for (int i = 0; i < in_doc.constructors.size(); i++) {
					constructors.push_back(MethodDoc::to_dict(in_doc.constructors[i]));
				}
				dict["constructors"] = constructors;
			}

			if (!in_doc.methods.is_empty()) {
				Array methods;
				for (int i = 0; i < in_doc.methods.size(); i++) {
					methods.push_back(MethodDoc::to_dict(in_doc.methods[i]));
				}
				dict["methods"] = methods;
			}

			if (!in_doc.operators.is_empty()) {
				Array operators;
				for (int i = 0; i < in_doc.operators.size(); i++) {
					operators.push_back(MethodDoc::to_dict(in_doc.operators[i]));
				}
				dict["operators"] = operators;
			}

			if (!in_doc.signals.is_empty()) {
				Array signals;
				for (int i = 0; i < in_doc.signals.size(); i++) {
					signals.push_back(MethodDoc::to_dict(in_doc.signals[i]));
				}
				dict["signals"] = signals;
			}

			if (!in_doc.constants.is_empty()) {
				Array constants;
				for (int i = 0; i < in_doc.constants.size(); i++) {
					constants.push_back(ConstantDoc::to_dict(in_doc.constants[i]));
				}
				dict["constants"] = constants;
			}

			if (!in_doc.enums.is_empty()) {
				Dictionary enums;
				for (const KeyValue<String, EnumDoc> &E : in_doc.enums) {
					enums[E.key] = EnumDoc::to_dict(E.value);
				}
				dict["enums"] = enums;
			}

			if (!in_doc.properties.is_empty()) {
				Array properties;
				for (int i = 0; i < in_doc.properties.size(); i++) {
					properties.push_back(PropertyDoc::to_dict(in_doc.properties[i]));
				}
				dict["properties"] = properties;
			}

			if (!in_doc.annotations.is_empty()) {
				Array annotations;
				for (int i = 0; i < in_doc.annotations.size(); i++) {
					annotations.push_back(MethodDoc::to_dict(in_doc.annotations[i]));
				}
				dict["annotations"] = annotations;
			}

			if (!in_doc.theme_properties.is_empty()) {
				Array theme_properties;
				for (int i = 0; i < in_doc.theme_properties.size(); i++) {
					theme_properties.push_back(ThemeItemDoc::to_dict(in_doc.theme_properties[i]));
				}
				dict["theme_properties"] = theme_properties;
			}

			if (in_doc.is_experimental) {
				dict["experimental"] = in_doc.experimental_message;
			}

			dict["is_script_doc"] = in_doc.is_script_doc;

			if (!in_doc.script_path.is_empty()) {
				dict["script_path"] = in_doc.script_path;
			}

			if (!in_doc.keywords.is_empty()) {
				dict["keywords"] = in_doc.keywords;
			}

			return dict;
		}
	};

	static String get_default_value_string(const Variant &in_value);

	static void return_doc_from_retinfo(DocData::MethodDoc &in_method, const PropertyInfo &in_retinfo);
	static void argument_doc_from_arginfo(DocData::ArgumentDoc &in_argument, const PropertyInfo &in_arginfo);
	static void method_doc_from_methodinfo(DocData::MethodDoc &in_method, const MethodInfo &in_methodinfo, const String &in_desc_arg);
};
