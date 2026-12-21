/**************************************************************************/
/*  windows_codesign.cpp                                                  */

#include "windows_codesign.h"

namespace {

// The words of the two tools for the same things.
struct ToolWords {
	const char *pkcs12_file;
	const char *certificate_hash;
	const char *password;
	const char *timestamp_url;
	const char *timestamp_digest;
	const char *digest;
	const char *description;
};

constexpr ToolWords SIGNTOOL_WORDS = { "/f", "/sha1", "/p", "/tr", "/td", "/fd", "/d" };
constexpr ToolWords OSSLSIGNCODE_WORDS = { "-pkcs12", nullptr, "-pass", "-ts", nullptr, "-h", "-n" };

const char *digest_name(int in_algorithm) {
	return in_algorithm == 0 ? "sha1" : "sha256";
}

WindowsSignProblem add_identity(const WindowsSignOptions &in_options, const ToolWords &in_words, List<String> &io_arguments) {
	if (!in_options.signtool_syntax) {
		// osslsigncode only knows PKCS12 files.
		if (in_options.identity.is_empty()) {
			return WindowsSignProblem::NO_IDENTITY;
		}
		io_arguments.push_back(in_words.pkcs12_file);
		io_arguments.push_back(in_options.identity);
		return WindowsSignProblem::NONE;
	}

	if (in_options.identity_type == 0) {
		io_arguments.push_back("/a");
		return WindowsSignProblem::NONE;
	}
	if (in_options.identity_type != 1 && in_options.identity_type != 2) {
		return WindowsSignProblem::INVALID_IDENTITY_TYPE;
	}
	if (in_options.identity.is_empty()) {
		return WindowsSignProblem::NO_IDENTITY;
	}
	io_arguments.push_back(in_options.identity_type == 1 ? in_words.pkcs12_file : in_words.certificate_hash);
	io_arguments.push_back(in_options.identity);
	return WindowsSignProblem::NONE;
}

void add_timestamp(const WindowsSignOptions &in_options, const ToolWords &in_words, List<String> &io_arguments) {
	io_arguments.push_back(in_words.timestamp_url);
	io_arguments.push_back(in_options.timestamp_url);
	if (in_options.signtool_syntax) {
		io_arguments.push_back(in_words.timestamp_digest);
		io_arguments.push_back(digest_name(in_options.digest_algorithm));
	}
}

void add_user_options(const WindowsSignOptions &in_options, List<String> &io_arguments) {
	for (const String &option : in_options.custom_options) {
		const String trimmed = option.strip_edges();
		if (!trimmed.is_empty()) {
			io_arguments.push_back(trimmed);
		}
	}
}

} // namespace

WindowsSignArguments windows_sign_arguments(const WindowsSignOptions &in_options) {
	const ToolWords &words = in_options.signtool_syntax ? SIGNTOOL_WORDS : OSSLSIGNCODE_WORDS;
	WindowsSignArguments result;
	result.arguments.push_back("sign");

	result.problem = add_identity(in_options, words, result.arguments);
	if (result.problem != WindowsSignProblem::NONE) {
		return result;
	}

	// Only a PKCS12 file has a password. The other tool always takes one.
	const bool pkcs12 = !in_options.signtool_syntax || in_options.identity_type == 1;
	if (pkcs12 && !in_options.password.is_empty()) {
		result.arguments.push_back(words.password);
		result.arguments.push_back(in_options.password);
	}
	if (in_options.timestamp) {
		add_timestamp(in_options, words, result.arguments);
	}

	result.arguments.push_back(words.digest);
	result.arguments.push_back(digest_name(in_options.digest_algorithm));
	if (!in_options.description.is_empty()) {
		result.arguments.push_back(words.description);
		result.arguments.push_back(in_options.description);
	}
	add_user_options(in_options, result.arguments);

	if (!in_options.signtool_syntax) {
		result.arguments.push_back("-in");
	}
	result.arguments.push_back(in_options.path);
	if (!in_options.signtool_syntax) {
		result.arguments.push_back("-out");
		result.arguments.push_back(windows_signed_copy_path(in_options.path));
	}
	return result;
}

String windows_signed_copy_path(const String &in_path) {
	return in_path + "_signed";
}
