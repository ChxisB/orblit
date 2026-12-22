/**************************************************************************/
/*  macos_arch.cpp                                                        */

#include "macos_arch.h"

#include "editor/export/macho.h"

bool macos_cputype_fits(uint32_t in_cputype, const String &in_architecture) {
	if (in_architecture == "arm64") {
		return in_cputype == (MachO::CPU_TYPE_64BIT | MachO::CPU_TYPE_ARM);
	}
	if (in_architecture == "x86_64") {
		return in_cputype == (MachO::CPU_TYPE_64BIT | MachO::CPU_TYPE_X86);
	}
	return true;
}

int macos_find_arch_slice(const LipO &in_lipo, const String &in_architecture) {
	if (in_architecture != "arm64" && in_architecture != "x86_64") {
		return -1;
	}
	for (int i = 0; i < in_lipo.get_arch_count(); i++) {
		if (macos_cputype_fits(in_lipo.get_arch_cputype(i), in_architecture)) {
			return i;
		}
	}
	return -1;
}

String macos_template_binary_name(bool in_debug, const String &in_architecture) {
	return "orblit_macos_" + String(in_debug ? "debug" : "release") + "." + in_architecture;
}

bool macos_is_wanted_template_binary(const String &in_file, bool in_debug, const String &in_architecture) {
	const String folder = "Contents/MacOS/";
	if (in_architecture == "universal") {
		return in_file.begins_with(folder + macos_template_binary_name(in_debug, ""));
	}
	return in_file == folder + macos_template_binary_name(in_debug, in_architecture) || in_file == folder + macos_template_binary_name(in_debug, "universal");
}

bool macos_is_signable_extension(const String &in_extension) {
	return in_extension == "dylib" || in_extension == "framework" || in_extension.is_empty();
}
