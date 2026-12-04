/**************************************************************************/
/*  script_iterator.h                                                     */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

#include <hb-icu.h>
#include <hb.h>
#include <unicode/uchar.h>
#include <unicode/uloc.h>
#include <unicode/uscript.h>
#include <unicode/ustring.h>
#include <unicode/utypes.h>

class ScriptIterator {
	static const int PAREN_STACK_DEPTH = 128;
	static const int EMOJI_STACK_DEPTH = 32;

public:
	struct ScriptRange {
		int start = 0;
		int end = 0;
		hb_script_t script = HB_SCRIPT_COMMON;
	};
	Vector<ScriptRange> script_ranges;

private:
	inline static bool same_script(int32_t in_script_one, int32_t in_script_two);
	inline static bool is_emoji(UChar32 in_c, UChar32 in_next);

public:
	ScriptIterator(const String &in_string_arg, int in_start, int in_length_arg);
};
