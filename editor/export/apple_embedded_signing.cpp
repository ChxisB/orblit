/**************************************************************************/
/*  apple_embedded_signing.cpp                                            */

#include "apple_embedded_signing.h"

#include "core/os/os.h"

namespace {

constexpr const char *APPLE_GENERIC_DEBUG_IDENTITY = "Apple Development";
constexpr const char *APPLE_GENERIC_RELEASE_IDENTITY = "Apple Distribution";

// Environment variables keep provisioning details out of the committed preset.
AppleSigningSetup apple_signing_setup(const Ref<EditorExportPreset> &in_preset, bool in_debug) {
	const String suffix = in_debug ? "_debug" : "_release";
	const String specifier_env = in_debug ? "ORBLIT_APPLE_PLATFORM_PROFILE_SPECIFIER_DEBUG" : "ORBLIT_APPLE_PLATFORM_PROFILE_SPECIFIER_RELEASE";
	// Release reads the debug UUID variable. Presets in use depend on it.
	const String uuid_env = "ORBLIT_APPLE_PLATFORM_PROVISIONING_PROFILE_UUID_DEBUG";

	AppleSigningSetup setup;
	setup.identity = apple_signing_identity(in_preset, in_debug);
	setup.profile_uuid = in_preset->get_or_env("application/provisioning_profile_uuid" + suffix, uuid_env).operator String();
	setup.profile_specifier = in_preset->get_or_env("application/provisioning_profile_specifier" + suffix, specifier_env).operator String();
	return setup;
}

Error apple_codesign_file(const String &in_file, const String &in_identity) {
	print_line(String("Signing ") + in_file);

	const List<String> args = { "-f", "-s", in_identity, in_file };

	String output;
	const Error err = OS::get_singleton()->execute("codesign", args, &output, nullptr, true);
	print_verbose("codesign (" + in_file + "):\n" + output);
	return err;
}

// Splits the current directory into its .dylib files, which are signed on the
// spot, and the subdirectories still to visit.
Error apple_codesign_here(Ref<DirAccess> &in_dir, const String &in_identity, Vector<String> &out_subdirs) {
	const String base = in_dir->get_current_dir();
	Error err = OK;

	in_dir->list_dir_begin();
	for (String entry = in_dir->get_next(); !entry.is_empty() && err == OK; entry = in_dir->get_next()) {
		if (!in_dir->current_is_dir()) {
			if (entry.ends_with(".dylib")) {
				err = apple_codesign_file(base.path_join(entry), in_identity);
			}
		} else if (entry != "." && entry != "..") {
			out_subdirs.push_back(entry);
		}
	}
	in_dir->list_dir_end();
	return err;
}

Error apple_codesign_tree(Ref<DirAccess> &in_dir, const String &in_identity) {
	Vector<String> subdirs;
	Error err = apple_codesign_here(in_dir, in_identity, subdirs);

	for (int i = 0; i < subdirs.size() && err == OK; i++) {
		in_dir->change_dir(subdirs[i]);
		err = apple_codesign_tree(in_dir, in_identity);
		in_dir->change_dir("..");
	}
	return err;
}

} // namespace

bool AppleSigningSetup::is_manual() const {
	if (!profile_uuid.is_empty() || !profile_specifier.is_empty()) {
		return true;
	}
	return identity != APPLE_GENERIC_DEBUG_IDENTITY && identity != APPLE_GENERIC_RELEASE_IDENTITY;
}

AppleCodeSigning::AppleCodeSigning(const Ref<EditorExportPreset> &in_preset) :
		debug(apple_signing_setup(in_preset, true)),
		release(apple_signing_setup(in_preset, false)) {
}

String apple_signing_identity(const Ref<EditorExportPreset> &in_preset, bool in_debug) {
	const String chosen = in_preset->get(in_debug ? "application/code_sign_identity_debug" : "application/code_sign_identity_release");
	if (!chosen.is_empty()) {
		return chosen;
	}
	return in_debug ? APPLE_GENERIC_DEBUG_IDENTITY : APPLE_GENERIC_RELEASE_IDENTITY;
}

Error apple_codesign_dylibs(Ref<DirAccess> &in_dir, const Ref<EditorExportPreset> &in_preset, bool in_debug) {
	return apple_codesign_tree(in_dir, apple_signing_identity(in_preset, in_debug));
}
