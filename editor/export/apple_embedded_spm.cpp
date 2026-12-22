/**************************************************************************/
/*  apple_embedded_spm.cpp                                                */

#include "apple_embedded_spm.h"

#include "editor/export/apple_embedded_pbx.h"

namespace {

void apple_write_swift_product(const String &in_product, const String &in_package_id, const String &in_package_name, ApplePbxId &r_last_id, AppleProjectConfig &r_config) {
	const String product_id = (++r_last_id).str();
	const String build_file_id = (++r_last_id).str();

	r_config.spm_package_products += vformat("\t\t%s /* %s */ = {\n"
											 "\t\t\tisa = XCSwiftPackageProductDependency;\n"
											 "\t\t\tpackage = %s /* %s */;\n"
											 "\t\t\tproductName = \"%s\";\n"
											 "\t\t};\n",
			product_id, in_product, in_package_id, in_package_name, in_product);
	r_config.modules_buildfile += vformat("\t\t%s /* %s in Frameworks */ = {isa = PBXBuildFile; productRef = %s /* %s */; };\n", build_file_id, in_product, product_id, in_product);
	r_config.modules_buildphase += vformat("\t\t\t\t%s /* %s in Frameworks */,\n", build_file_id, in_product);
}

void apple_write_swift_package(const PluginConfigAppleEmbedded::SPMPackage &in_package, ApplePbxId &r_last_id, AppleProjectConfig &r_config) {
	const String package_id = (++r_last_id).str();
	const String name = in_package.url.get_file().get_basename();

	r_config.spm_packages += vformat("\t\t\t\t%s /* %s */,\n", package_id, name);
	r_config.spm_package_refs += vformat("\t\t%s /* %s */ = {\n"
										 "\t\t\tisa = XCRemoteSwiftPackageReference;\n"
										 "\t\t\trepositoryURL = \"%s\";\n"
										 "\t\t\trequirement = {\n"
										 "\t\t\t\tkind = exactVersion;\n"
										 "\t\t\t\tversion = %s;\n"
										 "\t\t\t};\n"
										 "\t\t};\n",
			package_id, name, in_package.url, in_package.version);

	for (const String &product : in_package.products) {
		apple_write_swift_product(product, package_id, name, r_last_id, r_config);
	}
}

} // namespace

void apple_want_swift_package(AppleSwiftPackages &r_packages, const String &in_url, const String &in_version, const Vector<String> &in_products) {
	if (!r_packages.has(in_url)) {
		r_packages[in_url] = { in_url, in_version, in_products };
		return;
	}
	Vector<String> &products = r_packages[in_url].products;
	for (const String &product : in_products) {
		if (!products.has(product)) {
			products.push_back(product);
		}
	}
}

void apple_write_swift_packages(const AppleSwiftPackages &in_packages, AppleProjectConfig &r_config) {
	Vector<String> urls;
	for (const KeyValue<String, PluginConfigAppleEmbedded::SPMPackage> &wanted : in_packages) {
		urls.push_back(wanted.key);
	}
	urls.sort();

	ApplePbxId last_id = { 0xDEB00000, 0, 0 };
	for (const String &url : urls) {
		apple_write_swift_package(in_packages[url], last_id, r_config);
	}
}
