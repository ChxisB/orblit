/**************************************************************************/
/*  android_gradle_args.cpp                                               */

#include "android_gradle_args.h"

namespace {

const char *build_task_prefix(int in_export_format) {
	switch (in_export_format) {
		case EXPORT_FORMAT_AAB:
			return "bundle";
		case EXPORT_FORMAT_APK:
			return "assemble";
		default:
			return nullptr;
	}
}

String build_task(int in_export_format, bool in_debug) {
	if (in_export_format == EXPORT_FORMAT_AAR) {
		return ":fusedDepsLib:assemble";
	}
	const char *prefix = build_task_prefix(in_export_format);
	return prefix ? String(prefix) + "Standard" + (in_debug ? "Debug" : "Release") : String();
}

void add_property(List<String> &io_args, const char *in_name, const String &in_value) {
	io_args.push_back(String("-P") + in_name + "=" + in_value);
}

void add_project_dir(List<String> &io_args, const String &in_project_dir) {
	if (!in_project_dir.is_empty()) {
		io_args.push_back("-p");
		io_args.push_back(in_project_dir);
	}
}

} // namespace

List<String> android_gradle_build_args(const AndroidGradleBuild &in_build) {
	List<String> args;
	args.push_back("validateJavaVersion");
	if (in_build.clean) {
		args.push_back("clean");
	}
	const String task = build_task(in_build.export_format, in_build.debug);
	if (!task.is_empty()) {
		args.push_back(task);
	}
	add_project_dir(args, in_build.project_dir);
	add_property(args, "addons_directory", in_build.addons_directory);
	add_property(args, "export_package_name", in_build.package_name);
	add_property(args, "export_version_code", in_build.version_code);
	add_property(args, "export_version_name", in_build.version_name);
	add_property(args, "export_version_min_sdk", in_build.min_sdk);
	add_property(args, "export_version_target_sdk", in_build.target_sdk);
	add_property(args, "export_enabled_abis", in_build.enabled_abis);
	add_property(args, "plugins_local_binaries", in_build.local_libraries);
	add_property(args, "plugins_remote_binaries", in_build.remote_dependencies);
	add_property(args, "plugins_maven_repos", in_build.maven_repositories);
	add_property(args, "perform_zipalign", "true");
	add_property(args, "perform_signing", bool_to_string(in_build.sign));
	add_property(args, "compress_native_libraries", bool_to_string(in_build.compress_native_libraries));
	add_property(args, "enable_minification", bool_to_string(in_build.minify));
	return args;
}

List<String> android_gradle_copy_args(const AndroidGradleCopy &in_copy) {
	List<String> args;
	args.push_back("copyAndRenameBinary");
	add_project_dir(args, in_copy.project_dir);
	add_property(args, "export_edition", "standard");
	add_property(args, "export_build_type", in_copy.debug ? "debug" : "release");
	add_property(args, "export_format", android_export_extension(in_copy.export_format));
	add_property(args, "export_path", "file:" + in_copy.export_directory);
	add_property(args, "export_filename", in_copy.export_filename);
	return args;
}

List<String> android_gradle_keystore_args(bool in_debug, const String &in_file, const String &in_alias, const String &in_password) {
	const String kind = in_debug ? "debug" : "release";
	List<String> args;
	args.push_back("-P" + kind + "_keystore_file=" + in_file);
	args.push_back("-P" + kind + "_keystore_alias=" + in_alias);
	args.push_back("-P" + kind + "_keystore_password=" + in_password);
	return args;
}

String android_export_extension(int in_export_format) {
	switch (in_export_format) {
		case EXPORT_FORMAT_AAR:
			return "aar";
		case EXPORT_FORMAT_AAB:
			return "aab";
		default:
			return "apk";
	}
}
