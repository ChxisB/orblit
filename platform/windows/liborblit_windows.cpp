/**************************************************************************/
/*  liborblit_windows.cpp                                                 */

#include "os_windows.h"

#include "core/native_extension/instance.h"
#include "core/native_extension/liborblit.h"
#include "startup/main.h"

static OS_Windows *os = nullptr;

static OrblitInstance *instance = nullptr;

NativeExtensionObjectPtr liborblit_create_instance(int in_argc, char *in_argv[], NativeExtensionInitializationFunction in_init_func) {
	RETURN_VALUE_IF_MSG(instance != nullptr, nullptr, "Only one Orblit Instance may be created at a time.");

	os = new OS_Windows(GetModuleHandle(nullptr));

	Error err = Main::setup(in_argv[0], in_argc - 1, &in_argv[1], false);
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
