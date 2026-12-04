/**************************************************************************/
/*  codesign_requirements.h                                               */

#pragma once

#include "core/containers/vector.h"
#include "core/variant/variant.h"

// Writes a signature's requirement set as text, one line per requirement, such as
// "designated => (anchor apple or identifier \"a\")". A malformed set prints why and
// returns the requirements read so far.
[[nodiscard]] Vector<String> codesign_parse_requirements(const PackedByteArray &in_blob);
