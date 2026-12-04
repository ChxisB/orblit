/**************************************************************************/
/*  codesign_resources.h                                                  */

#pragma once

#include "core/containers/vector.h"
#include "core/io/plist.h"
#include "core/string/regex.h"
#include "core/string/ustring.h"

// The CodeResources file of a bundle: a hash for every file the signature seals, and the
// rules that chose them. Version 1 and version 2 of the lists are both written.
class CodeSignResources {
	enum class Match {
		NONE,
		PLAIN,
		OPTIONAL,
		NESTED, // Code with its own signature, sealed by its code directory hash.
	};

	struct Rule {
		String pattern;
		Ref<RegEx> regex;
		String option; // "omit", "optional", "nested" or empty.
		int weight = 0;
		bool is_written = true;
	};

	struct Entry {
		String name;
		String hash; // SHA-1, or the code directory hash of nested code.
		String hash2; // SHA-256.
		String requirement; // Nested code only.
		bool is_optional = false;
		bool is_nested = false;
	};

	Vector<Rule> rules1;
	Vector<Rule> rules2;
	Vector<Entry> files1;
	Vector<Entry> files2;
	String root;

	[[nodiscard]] static Match _match(const Vector<Rule> &in_rules, const String &in_path);
	void _write_files(const Ref<PListNode> &in_dict) const;
	void _write_files2(const Ref<PListNode> &in_dict) const;
	static void _write_rules(const Ref<PListNode> &in_dict, const Vector<Rule> &in_rules);
	[[nodiscard]] bool _add_file(const String &in_path);
	[[nodiscard]] bool _add_nested(const String &in_path, const String &in_executable);
	[[nodiscard]] bool _add_folder(const String &in_path, const String &in_main_executable);
	[[nodiscard]] bool _add_bundle_or_folder(const String &in_path, const String &in_main_executable);

public:
	// A flat bundle, as iOS has it, is sealed by different rules from a macOS one.
	CodeSignResources(const String &in_root, bool in_is_flat);

	// Hashes every file under the root except the main executable.
	[[nodiscard]] bool seal(const String &in_main_executable) { return _add_folder(String(), in_main_executable); }
	[[nodiscard]] bool save_to_file(const String &in_path) const;
};
