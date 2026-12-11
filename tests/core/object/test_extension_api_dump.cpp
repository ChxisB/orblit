/**************************************************************************/
/*  test_extension_api_dump.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_extension_api_dump)

// The dump is an editor feature.
#ifdef TOOLS_ENABLED

#include "core/native_extension/extension_api_dump.h"

namespace TestExtensionAPIDump {

static Dictionary first_entry(const Dictionary &in_api, const String &in_array, const String &in_name_arg) {
	const Array entries = in_api[in_array];
	for (int i = 0; i < entries.size(); i++) {
		const Dictionary entry = entries[i];
		if (entry["name"] == in_name_arg) {
			return entry;
		}
	}
	return Dictionary();
}

static void check_keys(const Dictionary &in_entry, const Vector<String> &in_keys) {
	for (const String &key : in_keys) {
		CHECK_MESSAGE(in_entry.has(key), "Missing key: ", key);
	}
}

TEST_CASE("[ExtensionAPIDump] The keys a binding generator reads") {
	const Dictionary api = NativeExtensionAPIDump::generate_extension_api();

	check_keys(api, { "header", "builtin_class_sizes", "builtin_class_member_offsets", "global_constants", "global_enums", "utility_functions", "builtin_classes", "classes", "singletons", "native_structures" });
	check_keys(api["header"], { "version_major", "version_minor", "version_patch", "precision" });

	const Dictionary vector2 = first_entry(api, "builtin_classes", "Vector2");
	check_keys(vector2, { "name", "is_keyed", "constructors", "operators", "methods", "constants" });

	const Dictionary object = first_entry(api, "classes", "Object");
	check_keys(object, { "name", "is_refcounted", "is_instantiable", "api_type", "methods", "signals", "enums", "constants" });
	const Array methods = object["methods"];
	REQUIRE(methods.size() > 0);
	check_keys(methods[0], { "name", "is_const", "is_vararg", "is_static", "is_virtual", "hash" });

	const Array enums = api["global_enums"];
	REQUIRE(enums.size() > 0);
	check_keys(enums[0], { "name", "is_bitfield", "values" });

	const Dictionary lerp = first_entry(api, "utility_functions", "lerp");
	check_keys(lerp, { "name", "category", "is_vararg", "hash", "arguments", "return_type" });
}

} // namespace TestExtensionAPIDump

#endif // TOOLS_ENABLED
