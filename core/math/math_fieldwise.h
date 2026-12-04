/**************************************************************************/
/*  math_fieldwise.h                                                      */

#pragma once

#ifdef DEBUG_ENABLED

#include "core/variant/variant.h"

Variant fieldwise_assign(const Variant &in_target, const Variant &in_source, const String &in_field);

#endif // DEBUG_ENABLED
