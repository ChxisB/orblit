/**************************************************************************/
/*  template_modifier.cpp                                                 */

#include "template_modifier.h"

#include "pe_rewriter.h"

#include "editor/export/editor_export_preset.h"

namespace {

struct StringOption {
	const char *option;
	const char *key;
	bool is_version;
};

// The order is the order of the strings in the version resource.
constexpr StringOption STRING_OPTIONS[] = {
	{ "application/file_version", "FileVersion", true },
	{ "application/product_version", "ProductVersion", true },
	{ "application/company_name", "CompanyName", false },
	{ "application/product_name", "ProductName", false },
	{ "application/file_description", "FileDescription", false },
	{ "application/copyright", "LegalCopyright", false },
	{ "application/trademarks", "LegalTrademarks", false },
};

} // namespace

Vector<PeVersionString> TemplateModifier::version_strings(const Ref<EditorExportPreset> &in_preset) {
	Vector<PeVersionString> strings;
	for (const StringOption &entry : STRING_OPTIONS) {
		// Empty versions fall back to the project version, which is why they come from get_version.
		const String value = entry.is_version ? in_preset->get_version(entry.option, true) : String(in_preset->get(entry.option));
		if (!value.is_empty()) {
			strings.push_back({ entry.key, value });
		}
	}
	return strings;
}

PeIconSet TemplateModifier::load_icons(const String &in_icon_path) {
	const Ref<FileAccess> icon_file = FileAccess::open(in_icon_path, FileAccess::READ);
	if (icon_file.is_null()) {
		return pe_fallback_icon_set();
	}
	return pe_read_icon_set(icon_file);
}

Error TemplateModifier::modify(const Ref<EditorExportPreset> &in_preset, const String &in_template_path, const String &in_icon_path) {
	PeResourceRewriter rewriter;
	RETURN_IF_ERROR(rewriter.open(in_template_path));

	PeResourceContent content;
	content.icons = load_icons(in_icon_path);
	content.version_strings = version_strings(in_preset);
	content.manifest = pe_default_manifest();
	return rewriter.replace_resources(content);
}
