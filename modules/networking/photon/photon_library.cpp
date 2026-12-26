/**************************************************************************/
/*  photon_library.cpp                                                    */

#include "photon_library.h"

#include "core/config/project_settings.h"
#include "core/os/os.h"

namespace {
class LibrarySymbols final : public PhotonSymbolSource {
	void *library = nullptr;

public:
	explicit LibrarySymbols(void *in_library) :
			library(in_library) {}

	void *find(const char *in_name_arg) const override {
		void *symbol = nullptr;
		return OS::get_singleton()->get_dynamic_library_symbol_handle(library, in_name_arg, symbol, true) == OK ? symbol : nullptr;
	}
};
} // namespace

PhotonCalls PhotonLibrary::calls;

Error PhotonLibrary::load() {
	if (calls.is_complete()) {
		return OK;
	}
	const String path = GET_PROJECT_SETTING("network/photon/library");
	RETURN_VALUE_IF_MSG(path.is_empty(), ERR_UNCONFIGURED, "Photon needs its library. Download the Photon Realtime Core SDK, put the library with the C API in the project, and set \"network/photon/library\" to it in the Project Settings.");
	void *library = nullptr;
	const Error error = OS::get_singleton()->open_dynamic_library(ProjectSettings::get_singleton()->globalize_path(path), library);
	RETURN_VALUE_IF_MSG(error != OK, error, vformat("Could not load the Photon library \"%s\". Check \"network/photon/library\" in the Project Settings.", path));
	calls = PhotonCalls::resolve(LibrarySymbols(library));
	if (!calls.is_complete()) {
		OS::get_singleton()->close_dynamic_library(library);
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_DATA, vformat("\"%s\" is not a Photon Realtime Core library with the C API. Check \"network/photon/library\" in the Project Settings.", path));
	}
	return OK;
}
