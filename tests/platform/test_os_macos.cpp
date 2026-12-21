/**************************************************************************/
/*  test_os_macos.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_os_macos)

#ifdef MACOS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"

#include "platform/macos/os_macos_font_traits.h"
#include "platform/macos/os_macos_shell_env.h"
#include "platform/macos/os_macos_version.h"

#include <dlfcn.h>

namespace TestOSMacOS {

TEST_CASE("[OSMacOS] Release names") {
	CHECK(macos_release_name(26, 0) == "Tahoe");
	CHECK(macos_release_name(15, 4) == "Sequoia");
	CHECK(macos_release_name(14, 0) == "Sonoma");
	CHECK(macos_release_name(13, 6) == "Ventura");
	CHECK(macos_release_name(12, 7) == "Monterey");
	CHECK(macos_release_name(11, 0) == "Big Sur");
	CHECK(macos_release_name(11, 6) == "Big Sur");
	// The beta of Big Sur reported 10.16.
	CHECK(macos_release_name(10, 16) == "Big Sur");
	CHECK(macos_release_name(10, 15) == "Catalina");
	CHECK(macos_release_name(10, 14) == "Mojave");
	CHECK(macos_release_name(10, 13) == "High Sierra");

	CHECK(macos_release_name(10, 12) == "Unknown");
	CHECK(macos_release_name(9, 0) == "Unknown");
	CHECK(macos_release_name(99, 0) == "Unknown");
}

TEST_CASE("[OSMacOS] Font weight traits") {
	CHECK(macos_font_weight_trait(100) == doctest::Approx(-0.80));
	CHECK(macos_font_weight_trait(149) == doctest::Approx(-0.80));
	CHECK(macos_font_weight_trait(150) == doctest::Approx(-0.60));
	CHECK(macos_font_weight_trait(300) == doctest::Approx(-0.40));
	CHECK(macos_font_weight_trait(400) == doctest::Approx(0.0));
	CHECK(macos_font_weight_trait(449) == doctest::Approx(0.0));
	CHECK(macos_font_weight_trait(450) == doctest::Approx(0.23));
	CHECK(macos_font_weight_trait(600) == doctest::Approx(0.30));
	CHECK(macos_font_weight_trait(700) == doctest::Approx(0.40));
	CHECK(macos_font_weight_trait(800) == doctest::Approx(0.56));
	CHECK(macos_font_weight_trait(924) == doctest::Approx(0.62));
	CHECK(macos_font_weight_trait(925) == doctest::Approx(1.00));
	CHECK(macos_font_weight_trait(1000) == doctest::Approx(1.00));
}

TEST_CASE("[OSMacOS] Font stretch traits") {
	CHECK(macos_font_stretch_trait(50) == doctest::Approx(-0.5));
	CHECK(macos_font_stretch_trait(55) == doctest::Approx(-0.5));
	CHECK(macos_font_stretch_trait(56) == doctest::Approx(-0.37));
	CHECK(macos_font_stretch_trait(75) == doctest::Approx(-0.25));
	CHECK(macos_font_stretch_trait(92) == doctest::Approx(-0.13));
	CHECK(macos_font_stretch_trait(100) == doctest::Approx(0.0));
	CHECK(macos_font_stretch_trait(105) == doctest::Approx(0.0));
	CHECK(macos_font_stretch_trait(106) == doctest::Approx(0.13));
	CHECK(macos_font_stretch_trait(143) == doctest::Approx(0.25));
	CHECK(macos_font_stretch_trait(161) == doctest::Approx(0.37));
	CHECK(macos_font_stretch_trait(162) == doctest::Approx(0.5));
	CHECK(macos_font_stretch_trait(200) == doctest::Approx(0.5));
}

TEST_CASE("[OSMacOS] Generic font families") {
	CHECK(macos_generic_font_family("sans-serif") == "Helvetica");
	CHECK(macos_generic_font_family("SERIF") == "Times");
	CHECK(macos_generic_font_family("Monospace") == "Courier");
	CHECK(macos_generic_font_family("fantasy") == "Papyrus");
	CHECK(macos_generic_font_family("Cursive") == "Apple Chancery");
	CHECK(macos_generic_font_family("Arial") == "Arial");
	CHECK(macos_generic_font_family("").is_empty());
}

TEST_CASE("[OSMacOS] Shell environment output") {
	const Vector<ShellVariable> variables = macos_parse_shell_environment(
			"EDITOR=vim\n"
			"HOME=/Users/someone\n"
			"PWD=/tmp\n"
			"_=/usr/bin/env\n"
			"XPC_FLAGS=0x0\n"
			"__CF_USER_TEXT_ENCODING=0x1F5:0:0\n"
			"__ORBLIT_SHELL_ENV_SET=1\n"
			"EMPTY=\n"
			"not a variable\n"
			"LANG=en_US.UTF-8\n"
			"\n");
	REQUIRE(variables.size() == 3);
	CHECK(variables[0].name == "EDITOR");
	CHECK(variables[0].value == "vim");
	CHECK(variables[1].name == "EMPTY");
	CHECK(variables[1].value.is_empty());
	CHECK(variables[2].name == "LANG");
	CHECK(variables[2].value == "en_US.UTF-8");

	// A value that holds an equals sign is not taken over.
	CHECK(macos_parse_shell_environment("OPTIONS=a=b\n").is_empty());
	CHECK(macos_parse_shell_environment("").is_empty());
}

TEST_CASE("[OSMacOS] System information") {
	OS *os = OS::get_singleton();
	CHECK(os->get_name() == "macOS");
	CHECK(os->get_distribution_name() == "macOS");

	const String version = os->get_version();
	CHECK(version.split(".").size() == 3);
	CHECK(os->get_version_alias().ends_with(" (" + version + ")"));
	CHECK_FALSE(os->get_model_name().is_empty());
	CHECK_FALSE(os->get_processor_name().is_empty());
	CHECK(os->get_preferred_texture_format() == OS::PREFERRED_TEXTURE_FORMAT_S3TC_BPTC);
	CHECK_FALSE(os->get_unique_id().is_empty());
}

TEST_CASE("[OSMacOS] Paths") {
	OS *os = OS::get_singleton();
	const String home = os->get_environment("HOME");
	REQUIRE_FALSE(home.is_empty());
	CHECK(os->get_config_path() == home.path_join("Library/Application Support"));
	CHECK(os->get_data_path() == os->get_config_path());
	CHECK(os->get_cache_path() == home.path_join("Library/Caches"));

	CHECK(os->get_executable_path().is_absolute_path());
	CHECK(FileAccess::exists(os->get_executable_path()));
	CHECK(DirAccess::dir_exists_absolute(os->get_temp_path()));

	CHECK(os->get_system_dir(OS::SYSTEM_DIR_DOCUMENTS).ends_with("Documents"));
	CHECK(os->get_system_dir(OS::SYSTEM_DIR_DOWNLOADS).ends_with("Downloads"));
	// The camera folder has no counterpart on a Mac.
	CHECK(os->get_system_dir(OS::SYSTEM_DIR_DCIM).is_empty());
}

TEST_CASE("[OSMacOS] Locales") {
	OS *os = OS::get_singleton();
	const String locale = os->get_locale();
	CHECK_FALSE(locale.is_empty());
	CHECK_FALSE(locale.contains_char('-'));

	const Vector<String> locales = os->get_preferred_locales();
	REQUIRE(locales.size() >= 1);
	CHECK(locales[0] == locale);
	for (const String &preferred : locales) {
		CHECK_FALSE(preferred.contains_char('-'));
	}
}

TEST_CASE("[OSMacOS] System fonts") {
	OS *os = OS::get_singleton();
	const Vector<String> fonts = os->get_system_fonts();
	CHECK(fonts.size() > 0);
	for (const String &font : fonts) {
		CHECK_FALSE(font.is_empty());
		CHECK_FALSE(font.begins_with("."));
		CHECK(font != "LastResort");
	}

	const String helvetica = os->get_system_font_path("Helvetica");
	CHECK_FALSE(helvetica.is_empty());
	CHECK(FileAccess::exists(helvetica));
	// A generic family goes to the font that stands for it.
	CHECK(os->get_system_font_path("sans-serif") == helvetica);

	const Vector<String> paths = os->get_system_font_path_for_text("Helvetica", "Hello");
	REQUIRE(paths.size() == 1);
	CHECK(FileAccess::exists(paths[0]));
}

TEST_CASE("[OSMacOS] Certificates and entropy") {
	OS *os = OS::get_singleton();
	const String certificates = os->get_system_ca_certificates();
	CHECK(certificates.begins_with("-----BEGIN CERTIFICATE-----\n"));
	CHECK(certificates.ends_with("-----END CERTIFICATE-----\n"));

	uint8_t bytes[32] = {};
	CHECK(os->get_entropy(bytes, sizeof(bytes)) == OK);
	bool any_set = false;
	for (const uint8_t byte : bytes) {
		any_set = any_set || byte != 0;
	}
	CHECK(any_set);
}

TEST_CASE("[OSMacOS] Dynamic libraries") {
	OS *os = OS::get_singleton();
	void *library = nullptr;
	REQUIRE(os->open_dynamic_library("/usr/lib/libSystem.B.dylib", library) == OK);
	REQUIRE(library != nullptr);

	void *symbol = nullptr;
	CHECK(os->get_dynamic_library_symbol_handle(library, "getpid", symbol) == OK);
	CHECK(symbol == dlsym(library, "getpid"));
	CHECK(os->close_dynamic_library(library) == OK);

	String resolved;
	OS::NativeExtensionData data;
	data.out_resolved_path = &resolved;
	REQUIRE(os->open_dynamic_library("/usr/lib/libSystem.B.dylib", library, &data) == OK);
	CHECK(resolved == "/usr/lib/libSystem.B.dylib");
	os->close_dynamic_library(library);

	MUTE_ERROR_PRINTING
	CHECK(os->open_dynamic_library("/nonexistent/orblit_library.dylib", library) == ERR_CANT_OPEN);
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[OSMacOS] Permissions") {
	OS *os = OS::get_singleton();
	CHECK_FALSE(os->is_sandboxed());
	CHECK_FALSE(os->request_permission("macos.permission.UNKNOWN"));
	// Nothing is stored for an app that is not sandboxed.
	os->revoke_granted_permissions();
}

} // namespace TestOSMacOS

#endif // MACOS_ENABLED
