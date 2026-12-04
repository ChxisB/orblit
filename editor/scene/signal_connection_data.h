/**************************************************************************/
/*  signal_connection_data.h                                              */

#pragma once

#include "core/object/object.h"

// One signal connection taken apart into the values the editor shows and edits.
struct SignalConnectionData {
	Object *source = nullptr;
	Object *target = nullptr;
	StringName signal;
	StringName method;
	uint32_t flags = 0;
	int unbinds = 0;
	Vector<Variant> binds;

	SignalConnectionData() = default;
	SignalConnectionData(const Object::Connection &in_connection);

	// Puts the bound and dropped arguments back around the target method.
	[[nodiscard]] Callable get_callable() const;

private:
	// Returns the plain callable inside a bind or unbind wrapper.
	Callable _unwrap(CallableCustom *in_wrapper);
};
