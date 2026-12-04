/**************************************************************************/
/*  liborblit_macos.mm                                                    */

#include "os_macos.h"

#include "core/native_extension/instance.h"
#include "core/native_extension/liborblit.h"
#include "startup/main.h"

static OS_MacOS *os = nullptr;

static OrblitInstance *instance = nullptr;

NativeExtensionObjectPtr liborblit_create_instance(int in_argc, char *in_argv[], NativeExtensionInitializationFunction in_init_func) {
	RETURN_VALUE_IF_MSG(instance != nullptr, nullptr, "Only one Orblit Instance may be created.");

	uint32_t remaining_args = in_argc - 1;
	os = new OS_MacOS_NSApp(in_argv[0], remaining_args, remaining_args > 0 ? &in_argv[1] : nullptr);

	@autoreleasepool {
		Error err = Main::setup(in_argv[0], remaining_args, remaining_args > 0 ? &in_argv[1] : nullptr, false);
		if (err != OK) {
			return nullptr;
		}

		instance = heap_new(OrblitInstance);
		if (!instance->initialize(in_init_func)) {
			heap_delete(instance);
			instance = nullptr;
			return nullptr;
		}

		return (NativeExtensionObjectPtr)instance;
	}
}

void liborblit_destroy_instance(NativeExtensionObjectPtr in_instance) {
	OrblitInstance *orblit_instance = (OrblitInstance *)in_instance;
	if (instance == orblit_instance) {
		orblit_instance->stop();
		heap_delete(orblit_instance);
		// Note: When Orblit Engine supports reinitialization, clear the instance pointer here.
		//instance = nullptr;
		Main::cleanup();
	}
}
