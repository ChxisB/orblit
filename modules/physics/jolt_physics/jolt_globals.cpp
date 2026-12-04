/**************************************************************************/
/*  jolt_globals.cpp                                                      */

#include "jolt_globals.h"

#include "objects/jolt_group_filter.h"
#include "shapes/jolt_custom_instance_overrides_shape.h"
#include "shapes/jolt_custom_ray_shape.h"

#include "core/os/memory.h"

#ifdef JPH_ENABLE_ASSERTS
#include "core/variant/variant.h"
#endif

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/RegisterTypes.h>

#include <cstdarg>

void *jolt_alloc(size_t in_size_arg) {
	return Memory::alloc_static(in_size_arg);
}

void *jolt_realloc(void *in_mem, size_t in_old_size, size_t in_new_size) {
	return Memory::realloc_static(in_mem, in_new_size);
}

void jolt_free(void *in_mem) {
	if (unlikely(in_mem == nullptr)) {
		return;
	}
	Memory::free_static(in_mem);
}

void *jolt_aligned_alloc(size_t in_size_arg, size_t in_alignment) {
	return Memory::alloc_aligned_static(in_size_arg, in_alignment);
}

void jolt_aligned_free(void *in_mem) {
	if (unlikely(in_mem == nullptr)) {
		return;
	}
	Memory::free_aligned_static(in_mem);
}

#ifdef JPH_ENABLE_ASSERTS

void jolt_trace(const char *in_format_arg, ...) {
	va_list args;
	va_start(args, in_format_arg);
	char buffer[1024] = { '\0' };
	vsnprintf(buffer, sizeof(buffer), in_format_arg, args);
	va_end(args);
	print_verbose(buffer);
}

bool jolt_assert(const char *in_expr, const char *in_msg_arg, const char *in_file, uint32_t in_line) {
	PRINT_ERROR(vformat("Jolt Physics assertion '%s' failed with message '%s' at '%s:%d'", in_expr, in_msg_arg != nullptr ? in_msg_arg : "", in_file, in_line));
	return false;
}

#endif

void jolt_initialize() {
	JPH::Allocate = &jolt_alloc;
	JPH::Reallocate = &jolt_realloc;
	JPH::Free = &jolt_free;
	JPH::AlignedAllocate = &jolt_aligned_alloc;
	JPH::AlignedFree = &jolt_aligned_free;

#ifdef JPH_ENABLE_ASSERTS
	JPH::Trace = &jolt_trace;
	JPH::AssertFailed = &jolt_assert;
#endif

	JPH::Factory::sInstance = new JPH::Factory();

	JPH::RegisterTypes();

	JoltCustomRayShape::register_type();
	JoltCustomInstanceOverridesShape::register_type();

	JoltGroupFilter::instance = new JoltGroupFilter();
	JoltGroupFilter::instance->SetEmbedded();
}

void jolt_deinitialize() {
	if (JoltGroupFilter::instance != nullptr) {
		delete JoltGroupFilter::instance;
		JoltGroupFilter::instance = nullptr;
	}

	JPH::UnregisterTypes();

	if (JPH::Factory::sInstance != nullptr) {
		delete JPH::Factory::sInstance;
		JPH::Factory::sInstance = nullptr;
	}
}
