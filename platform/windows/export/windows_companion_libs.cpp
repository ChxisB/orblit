/**************************************************************************/
/*  windows_companion_libs.cpp                                            */

#include "windows_companion_libs.h"

namespace {

// Template files are named "<name>.<arch>.dll", and are copied without the architecture.
WindowsLibraryCopy library(const String &in_name, const String &in_arch, const String &in_target_folder = String()) {
	WindowsLibraryCopy copy;
	copy.source = in_name + "." + in_arch + ".dll";
	copy.target = in_target_folder.is_empty() ? in_name + ".dll" : in_target_folder.path_join(in_name + ".dll");
	return copy;
}

} // namespace

bool windows_choice_includes(int in_choice, bool in_auto_result) {
	if (in_choice == 0) {
		return in_auto_result;
	}
	return in_choice == 1;
}

Vector<WindowsLibraryCopy> windows_companion_libraries(const String &in_arch, const WindowsLibrarySelection &in_selection) {
	Vector<WindowsLibraryCopy> copies;
	if (in_selection.angle) {
		copies.push_back(library("libEGL", in_arch));
		copies.push_back(library("libGLESv2", in_arch));
	}

	// The screen reader library keeps its architecture in the name.
	WindowsLibraryCopy accesskit;
	accesskit.source = "accesskit." + in_arch + ".dll";
	accesskit.target = accesskit.source;
	copies.push_back(accesskit);

	if (in_selection.d3d12) {
		const String folder = in_selection.d3d12_in_architecture_folder ? in_arch : String();
		copies.push_back(library("D3D12Core", in_arch, folder));
		copies.push_back(library("d3d12SDKLayers", in_arch, folder));
		copies.push_back(library("WinPixEventRuntime", in_arch));
	}
	return copies;
}
