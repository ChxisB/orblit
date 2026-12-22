/**************************************************************************/
/*  macos_localized_strings.cpp                                           */

#include "macos_localized_strings.h"

#include "macos_bundle_plist.h"

#include "core/io/file_access.h"
#include "core/string/translation_system.h"
#include "editor/export/editor_export_platform.h"

namespace {

using MacOSStrings = Vector<Pair<String, String>>;

// What the preset and the project translate, keyed by locale.
struct MacOSTranslations {
	String project_name;
	Dictionary app_names;
	Ref<TranslationDomain> domain;
	Vector<Pair<String, Dictionary>> usage; // Plist key and texts.
	Dictionary copyrights;
};

MacOSStrings _macos_english_strings(const Ref<EditorExportPreset> &in_preset, const String &in_project_name) {
	MacOSStrings entries = { Pair<String, String>("CFBundleDisplayName", in_project_name) };
	entries.append_array(macos_usage_descriptions(in_preset));
	entries.push_back(Pair<String, String>("NSHumanReadableCopyright", in_preset->get("application/copyright")));
	return entries;
}

// The project's own names win. Without them its translations are asked.
void _macos_add_display_name(const MacOSTranslations &in_translations, const String &in_locale, MacOSStrings &r_entries) {
	const String key = "CFBundleDisplayName";
	if (in_translations.app_names.is_empty()) {
		in_translations.domain->set_locale_override(in_locale);
		const String name = in_translations.domain->translate(in_translations.project_name, String());
		if (name != in_translations.project_name) {
			r_entries.push_back(Pair<String, String>(key, name));
		}
	} else if (in_translations.app_names.has(in_locale)) {
		r_entries.push_back(Pair<String, String>(key, in_translations.app_names[in_locale]));
	}
}

MacOSStrings _macos_locale_strings(const MacOSTranslations &in_translations, const String &in_locale) {
	MacOSStrings entries;
	_macos_add_display_name(in_translations, in_locale, entries);
	for (const Pair<String, Dictionary> &use : in_translations.usage) {
		if (use.second.has(in_locale)) {
			entries.push_back(Pair<String, String>(use.first, use.second[in_locale]));
		}
	}
	if (in_translations.copyrights.has(in_locale)) {
		entries.push_back(Pair<String, String>("NSHumanReadableCopyright", in_translations.copyrights[in_locale]));
	}
	return entries;
}

void _macos_write_strings_file(const Ref<DirAccess> &in_dir, const String &in_folder, const MacOSStrings &in_entries) {
	in_dir->make_dir_recursive(in_folder);
	const Ref<FileAccess> f = FileAccess::open(in_folder + "/InfoPlist.strings", FileAccess::WRITE);
	if (f.is_null()) {
		print_error("Cannot write InfoPlist.strings in \"" + in_folder + "\".");
		return;
	}
	f->store_string(macos_info_plist_strings(in_entries));
}

MacOSTranslations _macos_read_translations(const Ref<EditorExportPreset> &in_preset, const StringName &in_domain) {
	MacOSTranslations translations;
	translations.project_name = EditorExportPlatform::get_project_setting(in_preset, "application/config/name");
	translations.app_names = EditorExportPlatform::get_project_setting(in_preset, "application/config/name_localized");
	for (const MacOSPrivacyUse &use : MACOS_PRIVACY_USES) {
		const Dictionary texts = in_preset->get(vformat("privacy/%s_usage_description_localized", use.option));
		translations.usage.push_back(Pair<String, Dictionary>(use.plist_key, texts));
	}
	translations.copyrights = in_preset->get("application/copyright_localized");
	translations.domain = TranslationSystem::get_singleton()->get_or_add_domain(in_domain);
	TranslationSystem::get_singleton()->load_project_translations(translations.domain);
	return translations;
}

} // namespace

Vector<Pair<String, String>> macos_usage_descriptions(const Ref<EditorExportPreset> &in_preset) {
	Vector<Pair<String, String>> descriptions;
	for (const MacOSPrivacyUse &use : MACOS_PRIVACY_USES) {
		const String text = in_preset->get(vformat("privacy/%s_usage_description", use.option));
		if (!text.is_empty()) {
			descriptions.push_back(Pair<String, String>(use.plist_key, text));
		}
	}
	return descriptions;
}

void macos_write_localized_strings(const Ref<EditorExportPreset> &in_preset, const Ref<DirAccess> &in_dir, const String &in_app_path) {
	// A domain of its own, so the editor's translations stay as they are.
	const StringName domain_name = "orblit.project_name_localization";
	const MacOSTranslations translations = _macos_read_translations(in_preset, domain_name);
	const Vector<String> locales = translations.domain->get_loaded_locales();

	if (!locales.is_empty()) {
		const String resources = in_app_path + "/Contents/Resources/";
		_macos_write_strings_file(in_dir, resources + "en.lproj", _macos_english_strings(in_preset, translations.project_name));
		for (const String &locale : locales) {
			if (locale != "en") {
				_macos_write_strings_file(in_dir, resources + locale + ".lproj", _macos_locale_strings(translations, locale));
			}
		}
	}

	TranslationSystem::get_singleton()->remove_domain(domain_name);
}
