/**************************************************************************/
/*  native_extension_interface_header_generator.h                         */

#pragma once

#ifdef TOOLS_ENABLED

#include "core/io/file_access.h"

class NativeExtensionInterfaceHeaderGenerator {
public:
	static void generate_native_extension_interface_header(const String &in_path);

private:
	static void write_doc(const Ref<FileAccess> &in_fa, const Array &in_doc, const String &in_indent_arg = "");
	static void write_simple_type(const Ref<FileAccess> &in_fa, const Dictionary &in_type_arg);
	static void write_enum_type(const Ref<FileAccess> &in_fa, const Dictionary &in_enum);
	static void write_function_type(const Ref<FileAccess> &in_fa, const Dictionary &in_func_arg);
	static void write_struct_type(const Ref<FileAccess> &in_fa, const Dictionary &in_struct);

	static String format_type_and_name(const String &in_type_arg, const String &in_name_arg);
	static String make_args_text(const Array &in_args);

	static void write_interface(const Ref<FileAccess> &in_fa, const Dictionary &in_interface);
};

#endif // TOOLS_ENABLED
