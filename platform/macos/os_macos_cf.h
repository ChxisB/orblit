/**************************************************************************/
/*  os_macos_cf.h                                                         */

#pragma once

#include <CoreFoundation/CoreFoundation.h>

// Releases a Core Foundation object when it goes out of scope.
template <typename Reference>
class CFOwned final {
	Reference reference;

public:
	explicit CFOwned(Reference in_reference = nullptr) :
			reference(in_reference) {}
	CFOwned(const CFOwned &) = delete;
	CFOwned &operator=(const CFOwned &) = delete;

	~CFOwned() {
		if (reference) {
			CFRelease(reference);
		}
	}

	Reference get() const { return reference; }
	explicit operator bool() const { return reference != nullptr; }
};
