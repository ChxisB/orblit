/**************************************************************************/
/*  macos_tool_args.cpp                                                   */

#include "macos_tool_args.h"

namespace {

void macos_add_pair(List<String> &r_args, const String &in_flag, const String &in_value) {
	r_args.push_back(in_flag);
	r_args.push_back(in_value);
}

// An Apple ID and an app password.
String macos_add_apple_id(const MacOSNotaryCredentials &in_credentials, List<String> &r_args) {
	if (in_credentials.apple_password.is_empty()) {
		return TTR("Apple ID password not specified.");
	}
	macos_add_pair(r_args, "--apple-id", in_credentials.apple_id);
	macos_add_pair(r_args, "--password", in_credentials.apple_password);
	return String();
}

// An App Store Connect API key.
String macos_add_api_key(const MacOSNotaryCredentials &in_credentials, List<String> &r_args) {
	if (in_credentials.key_id.is_empty()) {
		return TTR("App Store Connect API key ID not specified.");
	}
	macos_add_pair(r_args, "--issuer", in_credentials.issuer_uuid);
	if (!in_credentials.key_file.is_empty()) {
		macos_add_pair(r_args, "--key", in_credentials.key_file);
	}
	macos_add_pair(r_args, "--key-id", in_credentials.key_id);
	return String();
}

} // namespace

List<String> macos_rcodesign_sign_args(const MacOSSignRequest &in_request, const String &in_certificate_file, const String &in_certificate_password) {
	List<String> args;
	args.push_back("sign");
	if (!in_request.entitlements_path.is_empty()) {
		macos_add_pair(args, "--entitlements-xml-path", in_request.entitlements_path);
	}
	if (!in_certificate_file.is_empty() && !in_certificate_password.is_empty()) {
		macos_add_pair(args, "--p12-file", in_certificate_file);
		macos_add_pair(args, "--p12-password", in_certificate_password);
	}
	macos_add_pair(args, "--code-signature-flags", "runtime");
	if (in_request.override_identifier) {
		macos_add_pair(args, "--binary-identifier", in_request.bundle_identifier);
	}
	args.push_back("-v");
	args.push_back(in_request.path);
	return args;
}

bool macos_is_ad_hoc_identity(const String &in_identity) {
	return in_identity.is_empty() || in_identity == "-";
}

List<String> macos_codesign_args(const MacOSSignRequest &in_request, const String &in_identity, const Vector<String> &in_custom_options) {
	const bool ad_hoc = macos_is_ad_hoc_identity(in_identity);
	List<String> args;
	if (!ad_hoc) {
		args.push_back("--timestamp");
		macos_add_pair(args, "--options", "runtime");
	}
	if (!in_request.entitlements_path.is_empty()) {
		macos_add_pair(args, "--entitlements", in_request.entitlements_path);
	}
	for (const String &option : in_custom_options) {
		const String trimmed = option.strip_edges();
		if (!trimmed.is_empty()) {
			args.push_back(trimmed);
		}
	}
	macos_add_pair(args, "-s", ad_hoc ? String("-") : in_identity);
	if (in_request.override_identifier) {
		macos_add_pair(args, "-i", in_request.bundle_identifier);
	}
	args.push_back("-v");
	args.push_back("-f");
	args.push_back(in_request.path);
	return args;
}

MacOSNotaryCommand macos_rcodesign_notary_command(const MacOSNotaryCredentials &in_credentials, const String &in_path) {
	MacOSNotaryCommand command;
	if (in_credentials.issuer_uuid.is_empty()) {
		command.error = TTR("App Store Connect issuer ID name not specified.");
		return command;
	}
	// The key file is what is checked here, though the message names the ID.
	if (in_credentials.key_file.is_empty()) {
		command.error = TTR("App Store Connect API key ID not specified.");
		return command;
	}
	command.args.push_back("notary-submit");
	macos_add_pair(command.args, "--api-issuer", in_credentials.issuer_uuid);
	macos_add_pair(command.args, "--api-key", in_credentials.key_id);
	macos_add_pair(command.args, "--api-key-path", in_credentials.key_file);
	command.args.push_back(in_path);
	return command;
}

MacOSNotaryCommand macos_notarytool_command(const MacOSNotaryCredentials &in_credentials, const String &in_path) {
	MacOSNotaryCommand command;
	const bool has_apple_id = !in_credentials.apple_id.is_empty();
	const bool has_issuer = !in_credentials.issuer_uuid.is_empty();
	if (!has_apple_id && !has_issuer) {
		command.error = TTR("Neither Apple ID name nor App Store Connect issuer ID name not specified.");
		return command;
	}
	if (has_apple_id && has_issuer) {
		command.error = TTR("Both Apple ID name and App Store Connect issuer ID name are specified, only one should be set at the same time.");
		return command;
	}
	command.args.push_back("notarytool");
	command.args.push_back("submit");
	command.args.push_back(in_path);
	command.error = has_apple_id ? macos_add_apple_id(in_credentials, command.args) : macos_add_api_key(in_credentials, command.args);
	command.args.push_back("--no-progress");
	if (!in_credentials.team_id.is_empty()) {
		macos_add_pair(command.args, "--team-id", in_credentials.team_id);
	}
	return command;
}

bool macos_find_notary_request_id(const String &in_output, const String &in_marker, String *r_id) {
	const int offset = in_output.find(in_marker);
	if (offset == -1) {
		return false;
	}
	const int start = offset + in_marker.length() + 1;
	const int end = in_output.find_char('\n', offset);
	*r_id = end == -1 ? in_output.substr(start) : in_output.substr(start, end - start);
	return true;
}
