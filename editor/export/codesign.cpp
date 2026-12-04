/**************************************************************************/
/*  codesign.cpp                                                          */

#include "codesign.h"

#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/plist.h"
#include "editor/export/codesign_binaries.h"
#include "editor/export/codesign_blobs.h"
#include "editor/export/codesign_layout.h"
#include "editor/export/codesign_resources.h"
#include "editor/export/lipo.h"
#include "editor/export/macho.h"

// What to sign. A single executable has neither an Info.plist nor resources to seal.
struct SigningJob {
	String info_plist;
	String executable; // The folder that holds it, when the Info.plist names it.
	String resource_root;
	String entitlements_path;
	bool is_flat = false;
	bool is_forced = false;
};

// What every architecture of the executable shares.
struct SignedParts {
	CharString identifier;
	PackedByteArray info_sha1;
	PackedByteArray info_sha256;
	PackedByteArray resources_sha1;
	PackedByteArray resources_sha256;
	CodeSignBlob requirements;
	CodeSignBlob entitlements; // Both entitlement blobs are empty without an entitlements file.
	CodeSignBlob der_entitlements;
};

// The message for the export dialog, and the one for the log.
static Error _fail(String &r_error, const String &in_shown, const String &in_logged) {
	r_error = in_shown;
	RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "CodeSign: " + in_logged);
}

// Reads the bundle identifier and the executable's name.
static Error _read_info(SigningJob &r_job, SignedParts &r_parts, String &r_identifier, String &r_error) {
	print_verbose("CodeSign: Reading bundle info...");
	PList plist;
	if (!plist.load_file(r_job.info_plist)) {
		return _fail(r_error, TTR("Invalid Info.plist, can't load."), "Invalid Info.plist, can't load.");
	}
	r_parts.info_sha1 = codesign_hash_file(r_job.info_plist, CodeSignHash::SHA1);
	r_parts.info_sha256 = codesign_hash_file(r_job.info_plist, CodeSignHash::SHA256);
	if (r_parts.info_sha1.is_empty() || r_parts.info_sha256.is_empty()) {
		return _fail(r_error, TTR("Failed to get Info.plist hash."), "Failed to get Info.plist hash.");
	}

	const Ref<PListNode> top = plist.get_root();
	const bool is_dict = top->data_type == PList::PLNodeType::PL_NODE_TYPE_DICT;
	if (!is_dict || !top->data_dict.has("CFBundleExecutable")) {
		return _fail(r_error, TTR("Invalid Info.plist, no exe name."), "Invalid Info.plist, no exe name.");
	}
	r_job.executable = r_job.executable.path_join(String::utf8(top->data_dict["CFBundleExecutable"]->data_string.get_data()));
	if (!top->data_dict.has("CFBundleIdentifier")) {
		return _fail(r_error, TTR("Invalid Info.plist, no bundle id."), "Invalid Info.plist, no bundle id.");
	}
	r_identifier = top->data_dict["CFBundleIdentifier"]->data_string.get_data();
	return OK;
}

static Error _split_executable(CodeSignBinaries &r_binaries, const String &in_executable, String &r_error) {
	const CodeSignBinaries::Kind kind = r_binaries.open(in_executable, "_exe_");
	switch (kind) {
		case CodeSignBinaries::Kind::THIN: {
			print_verbose("CodeSign: Executable is thin...");
		} break;
		case CodeSignBinaries::Kind::UNIVERSAL: {
			print_verbose("CodeSign: Executable is fat, extracting...");
		} break;
		case CodeSignBinaries::Kind::NOT_MACH_O: {
			return _fail(r_error, TTR("Invalid binary format."), "Invalid binary format.");
		}
		case CodeSignBinaries::Kind::NO_TEMP_DIR: {
			const String temp = CodeSignBinaries::get_temp_dir();
			return _fail(r_error, vformat(TTR("Failed to create \"%s\" subfolder."), temp), vformat("Failed to create \"%s\" subfolder.", temp));
		}
		case CodeSignBinaries::Kind::EXTRACT_FAILED: {
			return _fail(r_error, TTR("Failed to extract thin binary."), "Failed to extract thin binary.");
		}
	}
	return OK;
}

static bool _is_any_signed(const Vector<String> &in_paths) {
	for (const String &path : in_paths) {
		MachO macho;
		macho.open_file(path);
		if (macho.is_signed()) {
			return true;
		}
	}
	return false;
}

// Writes _CodeSignature/CodeResources and keeps its hashes.
static Error _seal_resources(const SigningJob &in_job, SignedParts &r_parts, String &r_error) {
	print_verbose("CodeSign: Generating bundle CodeResources...");
	CodeSignResources resources(in_job.resource_root, in_job.is_flat);
	if (!resources.seal(in_job.executable)) {
		return _fail(r_error, TTR("Failed to process nested resources."), "Failed to process nested resources.");
	}
	const String folder = in_job.resource_root.path_join("_CodeSignature");
	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (dir->make_dir_recursive(folder) != OK) {
		return _fail(r_error, TTR("Failed to create _CodeSignature subfolder."), "Failed to create _CodeSignature subfolder.");
	}
	const String file = folder.path_join("CodeResources");
	// A failed save shows up as a missing hash.
	(void)resources.save_to_file(file);
	r_parts.resources_sha1 = codesign_hash_file(file, CodeSignHash::SHA1);
	r_parts.resources_sha256 = codesign_hash_file(file, CodeSignHash::SHA256);
	if (r_parts.resources_sha1.is_empty() || r_parts.resources_sha256.is_empty()) {
		return _fail(r_error, TTR("Failed to get CodeResources hash."), "Failed to get CodeResources hash.");
	}
	return OK;
}

// A file signed without a bundle gets a made up identifier.
static Error _set_identifier(SignedParts &r_parts, String in_identifier) {
	if (in_identifier.is_empty()) {
		uint8_t uuid[16];
		const Error err = CryptoCore::generate_random(uuid, 16);
		RETURN_VALUE_IF_MSG(err != OK, err, "Failed to generate UUID.");
		in_identifier = "a-55554944" + String::hex_encode_buffer(uuid, 16); // "UUID" in hex.
	}
	r_parts.identifier = in_identifier.utf8();
	print_verbose(vformat("CodeSign: Used bundle ID: %s", in_identifier));
	return OK;
}

static Error _read_entitlements(SignedParts &r_parts, const String &in_path, String &r_error) {
	print_verbose("CodeSign: Processing entitlements...");
	if (in_path.is_empty()) {
		return OK;
	}
	const String text = FileAccess::get_file_as_string(in_path);
	if (text.is_empty()) {
		return _fail(r_error, TTR("Invalid entitlements file."), "Invalid entitlements file.");
	}
	r_parts.entitlements = codesign_text_entitlements(text);
	r_parts.der_entitlements = codesign_der_entitlements(text);
	return OK;
}

static CodeSignDirectory _make_directory(CodeSignHash in_kind, const SignedParts &in_parts, MachO &in_macho) {
	CodeSignDirectory directory(in_kind, in_parts.identifier, in_macho.get_exe_limit(), in_macho.get_code_limit());
	const bool is_sha1 = in_kind == CodeSignHash::SHA1;
	directory.set_special(CodeSignSpecialSlot::INFO_PLIST, is_sha1 ? in_parts.info_sha1 : in_parts.info_sha256);
	directory.set_special(CodeSignSpecialSlot::REQUIREMENTS, codesign_hash(in_parts.requirements.bytes, in_kind));
	directory.set_special(CodeSignSpecialSlot::RESOURCES, is_sha1 ? in_parts.resources_sha1 : in_parts.resources_sha256);
	if (!in_parts.entitlements.bytes.is_empty()) {
		directory.set_special(CodeSignSpecialSlot::ENTITLEMENTS, codesign_hash(in_parts.entitlements.bytes, in_kind));
		directory.set_special(CodeSignSpecialSlot::DER_ENTITLEMENTS, codesign_hash(in_parts.der_entitlements.bytes, in_kind));
	}
	return directory;
}

// The SHA-256 directory is first. Newer systems pick it over the SHA-1 one.
static PackedByteArray _signature(const SignedParts &in_parts, const CodeSignDirectory &in_sha256, const CodeSignDirectory &in_sha1) {
	Vector<CodeSignBlob> blobs = { in_sha256.get_blob(), in_sha1.get_blob(), in_parts.requirements };
	if (!in_parts.entitlements.bytes.is_empty()) {
		blobs.push_back(in_parts.entitlements);
		blobs.push_back(in_parts.der_entitlements);
	}
	blobs.push_back(codesign_empty_signature());
	return codesign_super_blob(blobs);
}

// Both directories hash the same pages, so the file is read once.
static void _hash_pages(const Ref<FileAccess> &in_file, uint64_t in_code_limit, CodeSignDirectory &r_sha256, CodeSignDirectory &r_sha1) {
	PackedByteArray page;
	page.resize(4096);
	in_file->seek(0);
	int index = 0;
	for (uint64_t at = 0; at < in_code_limit; at += page.size(), index++) {
		const uint64_t length = MIN(uint64_t(page.size()), in_code_limit - at);
		in_file->get_buffer(page.ptrw(), length);
		r_sha256.set_page(index, page.ptr(), length);
		r_sha1.set_page(index, page.ptr(), length);
	}
}

static Error _sign_thin(const String &in_path, const SignedParts &in_parts, String &r_error) {
	MachO macho;
	if (!macho.open_file(in_path)) {
		return _fail(r_error, TTR("Invalid executable file."), "Invalid executable file.");
	}
	print_verbose(vformat("CodeSign: Signing executable for cputype: %d ...", macho.get_cputype()));
	CodeSignDirectory sha1 = _make_directory(CodeSignHash::SHA1, in_parts, macho);
	CodeSignDirectory sha256 = _make_directory(CodeSignHash::SHA256, in_parts, macho);

	// The page hashes change no size, so the space is reserved before they are known.
	const int size = _signature(in_parts, sha256, sha1).size();
	print_verbose(vformat("CodeSign: Reallocating space for the signature superblob (%d)...", size));
	if (!macho.set_signature_size(size)) {
		return _fail(r_error, TTR("Can't resize signature load command."), "Can't resize signature load command.");
	}

	print_verbose("CodeSign: Calculating executable code hashes...");
	const Ref<FileAccess> file = macho.get_file();
	_hash_pages(file, macho.get_code_limit(), sha256, sha1);

	print_verbose("CodeSign: Writing signature superblob...");
	const PackedByteArray signature = _signature(in_parts, sha256, sha1);
	file->seek(macho.get_signature_offset());
	file->store_buffer(signature.ptr(), signature.size());
	return OK;
}

// Gathers what the signature covers besides the code itself.
static Error _gather_parts(const SigningJob &in_job, const String &in_identifier, SignedParts &r_parts, String &r_error) {
	if (!in_job.resource_root.is_empty()) {
		const Error err = _seal_resources(in_job, r_parts, r_error);
		if (err != OK) {
			return err;
		}
	}
	const Error err = _set_identifier(r_parts, in_identifier);
	if (err != OK) {
		return err;
	}
	r_parts.requirements = codesign_empty_requirements();
	return _read_entitlements(r_parts, in_job.entitlements_path, r_error);
}

// Signs each thin executable, then puts a universal one back together.
static Error _sign_executables(const Vector<String> &in_paths, const SignedParts &in_parts, const String &in_executable, String &r_error) {
	for (const String &path : in_paths) {
		const Error err = _sign_thin(path, in_parts, r_error);
		if (err != OK) {
			return err;
		}
	}
	// A universal binary is signed as temporary thin copies, even when it holds only one.
	if (in_paths.size() > 1 || (in_paths.size() == 1 && in_paths[0] != in_executable)) {
		print_verbose("CodeSign: Rebuilding fat executable...");
		if (!LipO::create_file(in_executable, in_paths)) {
			return _fail(r_error, TTR("Failed to create fat binary."), "Failed to create fat binary.");
		}
	}
	FileAccess::set_unix_permissions(in_executable, 0755); // Restore unix permissions.
	return OK;
}

static Error _sign(SigningJob in_job, String &r_error) {
	SignedParts parts;
	String identifier;
	if (!in_job.info_plist.is_empty()) {
		const Error err = _read_info(in_job, parts, identifier, r_error);
		if (err != OK) {
			return err;
		}
	}
	print_verbose(vformat("CodeSign: Signing executable: %s, bundle: %s with entitlements %s", in_job.executable, in_job.resource_root, in_job.entitlements_path));

	CodeSignBinaries binaries;
	Error err = _split_executable(binaries, in_job.executable, r_error);
	if (err != OK) {
		return err;
	}
	if (!in_job.is_forced && _is_any_signed(binaries.get_paths())) {
		return _fail(r_error, TTR("Already signed!"), "Already signed!");
	}
	err = _gather_parts(in_job, identifier, parts, r_error);
	if (err != OK) {
		return err;
	}
	return _sign_executables(binaries.get_paths(), parts, in_job.executable, r_error);
}

Error CodeSign::codesign(bool in_use_hardened_runtime, bool in_force, const String &in_path, const String &in_ent_path, String &out_error_msg) {
	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (dir.is_null()) {
		out_error_msg = TTR("Can't get filesystem access.");
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_CANT_CREATE, "CodeSign: Can't get filesystem access.");
	}

	SigningJob job;
	job.entitlements_path = in_ent_path;
	job.is_forced = in_force;
	if (dir->dir_exists(in_path)) {
		const CodeSignBundle bundle = codesign_find_bundle(in_path);
		if (bundle.info_plist.is_empty()) {
			return _fail(out_error_msg, TTR("Unknown bundle type."), "Unknown bundle type.");
		}
		job.info_plist = bundle.info_plist;
		job.executable = bundle.executable_dir;
		job.resource_root = bundle.resource_root;
		job.is_flat = bundle.is_flat;
	} else if (dir->file_exists(in_path)) {
		job.executable = in_path;
	} else {
		return _fail(out_error_msg, TTR("Unknown object type."), "Unknown object type.");
	}
	return _sign(job, out_error_msg);
}
