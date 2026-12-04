/**************************************************************************/
/*  native_extension_function_loader.cpp                                  */

#include "native_extension_function_loader.h"

#include "core/native_extension/native_extension.h"

Error NativeExtensionFunctionLoader::open_library(const String &in_path) {
	RETURN_VALUE_IF_MSG(!in_path.begins_with("liborblit://"), ERR_FILE_NOT_FOUND, "Function based NativeExtensions should have a path starting with liborblit://");
	RETURN_VALUE_IF_MSG(!initialization_function, ERR_DOES_NOT_EXIST, "Initialization function is required for function based NativeExtensions.");

	library_path = in_path;

	return OK;
}

Error NativeExtensionFunctionLoader::initialize(NativeExtensionInterfaceGetProcAddress in_get_proc_address, const Ref<NativeExtension> &in_extension, NativeExtensionInitialization *out_initialization) {
	RETURN_VALUE_IF_MSG(!initialization_function, ERR_DOES_NOT_EXIST, "Initialization function is required for function based NativeExtensions.");
	NativeExtensionBool ret = initialization_function(in_get_proc_address, in_extension.ptr(), out_initialization);

	if (ret) {
		return OK;
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "NativeExtension initialization function for '" + library_path + "' returned an error.");
	}
}

void NativeExtensionFunctionLoader::close_library() {
	initialization_function = nullptr;
	library_path.clear();
}

bool NativeExtensionFunctionLoader::is_library_open() const {
	return !library_path.is_empty();
}

bool NativeExtensionFunctionLoader::has_library_changed() const {
	return false;
}

bool NativeExtensionFunctionLoader::library_exists() const {
	return true;
}

void NativeExtensionFunctionLoader::set_initialization_function(NativeExtensionInitializationFunction in_initialization_function) {
	initialization_function = in_initialization_function;
}
