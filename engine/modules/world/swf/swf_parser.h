/**************************************************************************/
/*  swf_parser.h                                                          */

#pragma once

#include "swf_data.h"

class SwfParser {
public:
	// Reads an FWS or CWS file. ZWS files need LZMA, which the engine does not have, so they
	// return ERR_UNAVAILABLE. A file that is not SWF returns ERR_FILE_UNRECOGNIZED and a broken
	// one ERR_FILE_CORRUPT. r_data is only complete when this returns OK.
	[[nodiscard]] static Error parse(const Vector<uint8_t> &p_bytes, SwfData &r_data);
};
