/**************************************************************************/
/*  nav_rid_spatial.h                                                          */

#pragma once

#include "core/containers/rid.h"

class NavRid3D {
	RID self;

public:
	_FORCE_INLINE_ void set_self(const RID &in_self) { self = in_self; }
	_FORCE_INLINE_ RID get_self() const { return self; }
};
