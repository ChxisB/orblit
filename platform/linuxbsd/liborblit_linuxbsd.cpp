/**************************************************************************/
/*  liborblit_linuxbsd.cpp                                                */

#include "os_linuxbsd.h"

#include "core/native_extension/instance.h"
#include "core/native_extension/liborblit.h"
#include "startup/main.h"

static OS_LinuxBSD *os = nullptr;

static OrblitInstance *instance = nullptr;

NativeExtensionObjectPtr liborblit_create_instance(int in_argc, char *in_argv[], NativeExtensionInitializationFunction in_init_func) {
	RETURN_VALUE_IF_MSG(instance != nullptr, nullptr, "Only one Orblit Instance may be created.");

	os = new OS_LinuxBSD();

	Error err = Main::setup(in_argv[0], in_argc - 1, &in_argv[1], false);
	if (err != OK) {
		return nullptr;
	}

	instance = heap_new(OrblitInstance);
	if (!instance->initialize(in_init_func)) {
		heap_delete(instance);
		// Note: When Orblit Engine supports reinitialization, clear the instance pointer here.
		//instance = nullptr;
		return nullptr;
	}

	return (NativeExtensionObjectPtr)instance;
}

void liborblit_destroy_instance(NativeExtensionObjectPtr in_instance) {
	OrblitInstance *orblit_instance = (OrblitInstance *)in_instance;
	if (instance == orblit_instance) {
		orblit_instance->stop();
		heap_delete(orblit_instance);
		instance = nullptr;
		Main::cleanup();
	}
}
