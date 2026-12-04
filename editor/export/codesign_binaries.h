/**************************************************************************/
/*  codesign_binaries.h                                                   */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The executables to work on for one Mach-O path. A universal binary is split into thin
// copies in the temporary folder, and they are removed with this object.
class CodeSignBinaries {
	Vector<String> paths;
	bool has_copies = false; // A thin executable is the file itself, which stays.

public:
	enum class Kind {
		THIN,
		UNIVERSAL,
		NOT_MACH_O,
		NO_TEMP_DIR,
		EXTRACT_FAILED,
	};

	CodeSignBinaries() = default;
	CodeSignBinaries(const CodeSignBinaries &) = delete;
	CodeSignBinaries &operator=(const CodeSignBinaries &) = delete;
	~CodeSignBinaries();

	// The thin copies are named in_prefix plus their index.
	[[nodiscard]] Kind open(const String &in_executable, const String &in_prefix);

	[[nodiscard]] const Vector<String> &get_paths() const { return paths; }
	[[nodiscard]] static String get_temp_dir();
};
