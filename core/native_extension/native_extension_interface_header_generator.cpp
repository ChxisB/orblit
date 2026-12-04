/**************************************************************************/
/*  native_extension_interface_header_generator.cpp                       */

#ifdef TOOLS_ENABLED

#include "native_extension_interface_header_generator.h"

#include "core/io/json.h"
#include "core/native_extension/native_extension_interface_dump.gen.h"

static const char *FILE_HEADER =
		"/**************************************************************************/\n"
		"/*  native_extension_interface.h                                               */\n";

static const char *INTRO =
		"\n"
		"#pragma once\n"
		"\n"
		"/* This is a C class header, you can copy it and use it directly in your own binders.\n"
		" * Together with the `extension_api.json` file, you should be able to generate any binder.\n"
		" */\n"
		"\n"
		"#ifndef __cplusplus\n"
		"#include <stddef.h>\n"
		"#include <stdint.h>\n"
		"\n"
		"typedef uint32_t char32_t;\n"
		"typedef uint16_t char16_t;\n"
		"#else\n"
		"#include <cstddef>\n"
		"#include <cstdint>\n"
		"\n"
		"extern \"C\" {\n"
		"#endif\n"
		"\n";

static const char *OUTRO =
		"#ifdef __cplusplus\n"
		"}\n"
		"#endif\n";

void NativeExtensionInterfaceHeaderGenerator::generate_native_extension_interface_header(const String &in_path) {
	Ref<FileAccess> fa = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_IF_MSG(fa.is_null(), vformat("Cannot open file '%s' for writing.", in_path));

	Vector<uint8_t> bytes = NativeExtensionInterfaceDump::load_native_extension_interface_file();
	String json_string = String::utf8(Span<char>((char *)bytes.ptr(), bytes.size()));

	Ref<JSON> json;
	json.instantiate();
	Error err = json->parse(json_string);
	RETURN_IF(err);

	Dictionary data = json->get_data();
	RETURN_IF(data.is_empty());

	fa->store_string(FILE_HEADER);

	Array copyright = data["_copyright"];
	for (const Variant &line : copyright) {
		fa->store_line(line);
	}

	fa->store_string(INTRO);

	Array types = data["types"];
	for (Dictionary type_dict : types) {
		if (type_dict.has("description")) {
			write_doc(fa, type_dict["description"]);
		}
		String kind = type_dict["kind"];
		if (kind == "handle") {
			type_dict["type"] = type_dict.get("is_const", false) ? "const void*" : "void*";
			write_simple_type(fa, type_dict);
		} else if (kind == "alias") {
			write_simple_type(fa, type_dict);
		} else if (kind == "enum") {
			write_enum_type(fa, type_dict);
		} else if (kind == "function") {
			write_function_type(fa, type_dict);
		} else if (kind == "struct") {
			write_struct_type(fa, type_dict);
		}
	}

	Array interfaces = data["interface"];
	for (const Variant &interface : interfaces) {
		write_interface(fa, interface);
	}

	fa->store_string(OUTRO);
}

void NativeExtensionInterfaceHeaderGenerator::write_doc(const Ref<FileAccess> &in_fa, const Array &in_doc, const String &in_indent_arg) {
	if (in_doc.size() == 1) {
		in_fa->store_string(vformat("%s/* %s */\n", in_indent_arg, in_doc[0]));
		return;
	}

	bool first = true;
	for (const Variant &line : in_doc) {
		if (first) {
			in_fa->store_string(in_indent_arg + "/*");
			first = false;
		} else {
			in_fa->store_string(in_indent_arg + " *");
		}

		if (line == "") {
			in_fa->store_string("\n");
		} else {
			in_fa->store_line(String(" ") + (String)line);
		}
	}

	in_fa->store_string(in_indent_arg + " */\n");
}

void NativeExtensionInterfaceHeaderGenerator::write_simple_type(const Ref<FileAccess> &in_fa, const Dictionary &in_type_arg) {
	String type_and_name = format_type_and_name(in_type_arg["type"], in_type_arg["name"]);
	in_fa->store_string(vformat("typedef %s;\n", type_and_name));
}

void NativeExtensionInterfaceHeaderGenerator::write_enum_type(const Ref<FileAccess> &in_fa, const Dictionary &in_enum) {
	in_fa->store_string("typedef enum {\n");
	Array values = in_enum["values"];
	for (Dictionary value_dict : values) {
		if (value_dict.has("description")) {
			write_doc(in_fa, value_dict["description"], "\t");
		}
		in_fa->store_string(vformat("\t%s = %s,\n", value_dict["name"], (int)value_dict["value"]));
	}
	in_fa->store_string(vformat("} %s;\n\n", in_enum["name"]));
}

void NativeExtensionInterfaceHeaderGenerator::write_function_type(const Ref<FileAccess> &in_fa, const Dictionary &in_func_arg) {
	String args_text = in_func_arg.has("arguments") ? make_args_text(in_func_arg["arguments"]) : "";
	String name_and_args = vformat("(*%s)(%s)", in_func_arg["name"], args_text);
	String return_type;
	if (in_func_arg.has("return_value")) {
		Dictionary ret = in_func_arg["return_value"];
		return_type = ret["type"];
	} else {
		return_type = "void";
	}
	in_fa->store_string(vformat("typedef %s;\n", format_type_and_name(return_type, name_and_args)));
}

void NativeExtensionInterfaceHeaderGenerator::write_struct_type(const Ref<FileAccess> &in_fa, const Dictionary &in_struct) {
	in_fa->store_string("typedef struct {\n");
	Array members = in_struct["members"];
	for (Dictionary member_dict : members) {
		if (member_dict.has("description")) {
			write_doc(in_fa, member_dict["description"], "\t");
		}
		in_fa->store_string(vformat("\t%s;\n", format_type_and_name(member_dict["type"], member_dict["name"])));
	}
	in_fa->store_string(vformat("} %s;\n\n", in_struct["name"]));
}

String NativeExtensionInterfaceHeaderGenerator::format_type_and_name(const String &in_type_arg, const String &in_name_arg) {
	String ret = in_type_arg;
	bool is_pointer = false;
	if (ret.ends_with("*")) {
		ret = ret.substr(0, ret.size() - 2) + " *";
		is_pointer = true;
	}
	if (!in_name_arg.is_empty()) {
		if (is_pointer) {
			ret = ret + in_name_arg;
		} else {
			ret = ret + " " + in_name_arg;
		}
	}
	return ret;
}

String NativeExtensionInterfaceHeaderGenerator::make_args_text(const Array &in_args) {
	Vector<String> combined;
	for (Dictionary arg_dict : in_args) {
		combined.push_back(format_type_and_name(arg_dict["type"], arg_dict.get("name", String())));
	}
	return String(", ").join(combined);
}

void NativeExtensionInterfaceHeaderGenerator::write_interface(const Ref<FileAccess> &in_fa, const Dictionary &in_interface) {
	Vector<String> doc;

	doc.push_back(String("@name ") + (String)in_interface["name"]);
	doc.push_back(String("@since ") + (String)in_interface["since"]);

	Array orig_doc = in_interface["description"];
	for (int i = 0; i < orig_doc.size(); i++) {
		// Put an empty line before the 1st and 2nd lines.
		if (i <= 1) {
			doc.push_back("");
		}
		doc.push_back(orig_doc[i]);
	}

	if (in_interface.has("arguments")) {
		Array args = in_interface["arguments"];
		if (args.size() > 0) {
			doc.push_back("");
			for (Dictionary arg_dict : args) {
				String arg_string = String("@param ") + (String)arg_dict["name"];
				if (arg_dict.has("description")) {
					Array arg_doc = arg_dict["description"];
					for (const Variant &d : arg_doc) {
						arg_string += String(" ") + (String)d;
					}
				}
				doc.push_back(arg_string);
			}
		}
	}

	if (in_interface.has("return_value")) {
		Dictionary ret = in_interface["return_value"];
		String ret_string = String("@return");
		if (ret.has("description")) {
			Array arg_doc = ret["description"];
			for (const Variant &d : arg_doc) {
				ret_string += String(" ") + (String)d;
			}
		}
		doc.push_back("");
		doc.push_back(ret_string);
	}

	if (in_interface.has("see")) {
		Array see_array = in_interface["see"];
		if (see_array.size() > 0) {
			doc.push_back("");
			for (const Variant &see : see_array) {
				doc.push_back(String("@see ") + (String)see);
			}
		}
	}

	in_fa->store_string("/**\n");
	for (const String &d : doc) {
		if (d == "") {
			in_fa->store_string(" *\n");
		} else {
			in_fa->store_string(vformat(" * %s\n", d));
		}
	}
	in_fa->store_string(" */\n");

	Dictionary func = in_interface.duplicate();
	if (in_interface.has("legacy_type_name")) {
		// @todo When we can break compat, remove this! This maintains legacy type-o's in some type names.
		func["name"] = in_interface["legacy_type_name"];
	} else {
		// Cannot use `to_pascal_case()` because it'll capitalize after numbers.
		Vector<String> words = ((String)in_interface["name"]).split("_");
		for (String &word : words) {
			// Cannot use `capitalize()` on the whole string, because it'll separate numbers with a space.
			word[0] = String::char_uppercase(word[0]);
		}
		func["name"] = String("NativeExtensionInterface") + String().join(words);
	}
	write_function_type(in_fa, func);

	in_fa->store_string("\n");
}

#endif // TOOLS_ENABLED
