/**************************************************************************/
/*  android_permissions.h                                                 */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The permissions that the export preset offers as check boxes, in the order the dialog lists them.
// Each name is the part after "android.permission.".
[[nodiscard]] const Vector<String> &android_known_permissions();
