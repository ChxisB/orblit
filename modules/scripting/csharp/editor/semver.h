/**************************************************************************/
/*  semver.h                                                              */

#pragma once

#include "core/string/regex.h"
#include "core/string/ustring.h"

// <sys/sysmacros.h> is included somewhere, which defines major(dev) to gnu_dev_major(dev)
#if defined(major)
#undef major
#endif
#if defined(minor)
#undef minor
#endif

namespace orblitsharp {

struct SemVer {
private:
	static bool parse_digit_only_field(const String &in_field, uint64_t &out_result);

	static int cmp(const SemVer &in_a_arg, const SemVer &in_b_arg);

public:
	int major = 0;
	int minor = 0;
	int patch = 0;
	String prerelease;
	String build_metadata;

	bool operator==(const SemVer &b) const {
		return cmp(*this, b) == 0;
	}

	bool operator!=(const SemVer &b) const {
		return !operator==(b);
	}

	bool operator<(const SemVer &b) const {
		return cmp(*this, b) < 0;
	}

	bool operator>(const SemVer &b) const {
		return cmp(*this, b) > 0;
	}

	bool operator<=(const SemVer &b) const {
		return cmp(*this, b) <= 0;
	}

	bool operator>=(const SemVer &b) const {
		return cmp(*this, b) >= 0;
	}

	SemVer() {}

	SemVer(int in_major, int in_minor, int in_patch_arg,
			const String &in_prerelease, const String &in_build_metadata) :
			major(in_major),
			minor(in_minor),
			patch(in_patch_arg),
			prerelease(in_prerelease),
			build_metadata(in_build_metadata) {
	}
};

struct SemVerParser {
private:
	RegEx regex;

public:
	bool parse(const String &in_ver_text, SemVer &out_semver);
};

} //namespace orblitsharp
