/**************************************************************************/
/*  android_gradle_args.h                                                 */

#pragma once

#include "gradle_export_util.h"

#include "core/containers/list.h"
#include "core/string/ustring.h"

struct AndroidGradleBuild {
	int export_format = EXPORT_FORMAT_APK;
	bool debug = false;
	bool clean = false;
	bool sign = false;
	bool compress_native_libraries = false;
	bool minify = false;
	// Set when Gradle has to be told where the project is. An editor that runs on the
	// device starts Gradle inside the project already.
	String project_dir;
	String addons_directory;
	String package_name;
	String version_code;
	String version_name;
	String min_sdk;
	String target_sdk;
	String enabled_abis;
	String local_libraries;
	String remote_dependencies;
	String maven_repositories;
};

struct AndroidGradleCopy {
	int export_format = EXPORT_FORMAT_APK;
	bool debug = false;
	String project_dir;
	String export_directory;
	String export_filename;
};

// Arguments of the build task. The keystore properties are left out so that the
// list can be logged.
List<String> android_gradle_build_args(const AndroidGradleBuild &in_build);

// Arguments of the task that copies the finished binary to its destination.
List<String> android_gradle_copy_args(const AndroidGradleCopy &in_copy);

// The three signing properties of the debug or the release keystore.
List<String> android_gradle_keystore_args(bool in_debug, const String &in_file, const String &in_alias, const String &in_password);

// The file extension of the binary for an export format.
String android_export_extension(int in_export_format);
