/**************************************************************************/
/*  dotnet_gc_handle.h                                                    */

#pragma once

#include "core/typedefs.h"

#ifdef DEBUG_ENABLED
#include "core/error/error_macros.h"
#endif

namespace dotnet_host {

enum class GCHandleType : char {
	NIL,
	STRONG_HANDLE,
	WEAK_HANDLE
};
}

extern "C" {
struct GCHandleIntPtr {
	void *value;

	_FORCE_INLINE_ bool operator==(const GCHandleIntPtr &in_other) { return value == in_other.value; }
	_FORCE_INLINE_ bool operator!=(const GCHandleIntPtr &in_other) { return value != in_other.value; }

	GCHandleIntPtr() = delete;
};
}

static_assert(sizeof(GCHandleIntPtr) == sizeof(void *));

// Manual release of the GC handle must be done when using this struct
struct DotNetGCHandleData {
	GCHandleIntPtr handle = { nullptr };
	dotnet_host::GCHandleType type = dotnet_host::GCHandleType::NIL;

	_FORCE_INLINE_ bool is_released() const { return !handle.value; }
	_FORCE_INLINE_ bool is_weak() const { return type == dotnet_host::GCHandleType::WEAK_HANDLE; }
	_FORCE_INLINE_ GCHandleIntPtr get_intptr() const { return handle; }

	void release();

	static void free_gchandle(GCHandleIntPtr in_gchandle);

	void operator=(const DotNetGCHandleData &in_other) {
#ifdef DEBUG_ENABLED
		CRASH_IF(!is_released());
#endif
		handle = in_other.handle;
		type = in_other.type;
	}

	DotNetGCHandleData(const DotNetGCHandleData &) = default;

	DotNetGCHandleData() {}

	DotNetGCHandleData(GCHandleIntPtr in_handle_arg, dotnet_host::GCHandleType in_type_arg) :
			handle(in_handle_arg),
			type(in_type_arg) {
	}
};
