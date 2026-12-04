/**************************************************************************/
/*  apple_embedded_spm.h                                                  */

#pragma once

#include "editor/export/apple_embedded_types.h"
#include "editor/export/plugin_config_apple_embedded.h"

// Swift packages that the exported project has to fetch, keyed by URL.
using AppleSwiftPackages = HashMap<String, PluginConfigAppleEmbedded::SPMPackage>;

// Records one plugin's wish for a package. The first version seen for a URL
// wins, and later wishes only add products.
void apple_want_swift_package(AppleSwiftPackages &r_packages, const String &in_url, const String &in_version, const Vector<String> &in_products);

// Writes the project.pbxproj fragments for the packages. They are sorted by URL
// so that the same preset always gives the same ids.
void apple_write_swift_packages(const AppleSwiftPackages &in_packages, AppleProjectConfig &r_config);
