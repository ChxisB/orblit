/**************************************************************************/
/*  export_plugin_options.cpp                                             */

#include "export_plugin.h"
#include "windows_version_text.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/export/editor_export_preset.h"

namespace {

using Option = EditorExportPlatform::ExportOption;

constexpr const char *IMAGE_FILES = "*.ico,*.png,*.webp,*.svg";
constexpr const char *CODE_TEXT = "monospace,no_wrap";
constexpr uint32_t SECRET_USAGE = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_SECRET;

// The default scripts that run the exported project on a remote Windows system over ssh.
constexpr const char *REMOTE_RUN_SCRIPT =
		"Expand-Archive -LiteralPath '{temp_dir}\\{archive_name}' -DestinationPath '{temp_dir}'\n"
		"$action = New-ScheduledTaskAction -Execute '{temp_dir}\\{exe_name}' -Argument '{cmd_args}'\n"
		"$trigger = New-ScheduledTaskTrigger -Once -At 00:00\n"
		"$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries\n"
		"$task = New-ScheduledTask -Action $action -Trigger $trigger -Settings $settings\n"
		"Register-ScheduledTask orblit_remote_debug -InputObject $task -Force:$true\n"
		"Start-ScheduledTask -TaskName orblit_remote_debug\n"
		"while (Get-ScheduledTask -TaskName orblit_remote_debug | ? State -eq running) { Start-Sleep -Milliseconds 100 }\n"
		"Unregister-ScheduledTask -TaskName orblit_remote_debug -Confirm:$false -ErrorAction:SilentlyContinue";

constexpr const char *REMOTE_CLEANUP_SCRIPT =
		"Stop-ScheduledTask -TaskName orblit_remote_debug -ErrorAction:SilentlyContinue\n"
		"Unregister-ScheduledTask -TaskName orblit_remote_debug -Confirm:$false -ErrorAction:SilentlyContinue\n"
		"Remove-Item -Recurse -Force '{temp_dir}'";

struct OptionHint {
	PropertyHint hint = PROPERTY_HINT_NONE;
	const char *text = "";
	uint32_t usage = PROPERTY_USAGE_DEFAULT;
};

Option option(Variant::Type in_type, const char *in_name, const Variant &in_default, const OptionHint &in_hint = OptionHint()) {
	return Option(PropertyInfo(in_type, in_name, in_hint.hint, in_hint.text, in_hint.usage), in_default);
}

// A switch that shows or hides the options of its group.
Option group_switch(const char *in_name, bool in_default) {
	Option row = option(Variant::BOOL, in_name, in_default);
	row.update_visibility = true;
	return row;
}

Option choice(const char *in_name, int in_default, const char *in_labels) {
	return option(Variant::INT, in_name, in_default, { PROPERTY_HINT_ENUM, in_labels });
}

Option placeholder(const char *in_name, const char *in_hint) {
	return option(Variant::STRING, in_name, "", { PROPERTY_HINT_PLACEHOLDER_TEXT, in_hint });
}

Option script(const char *in_name, const char *in_default) {
	return option(Variant::STRING, in_name, in_default, { PROPERTY_HINT_MULTILINE_TEXT, CODE_TEXT });
}

void add_codesign_options(List<Option> *out_options) {
	out_options->push_back(group_switch("codesign/enable", false));
	out_options->push_back(option(Variant::INT, "codesign/identity_type", 0, { PROPERTY_HINT_ENUM, "Select automatically,Use PKCS12 file (specify *.PFX/*.P12 file),Use certificate store (specify SHA-1 hash)", SECRET_USAGE }));
	out_options->push_back(option(Variant::STRING, "codesign/identity", "", { PROPERTY_HINT_GLOBAL_FILE, "*.pfx,*.p12", SECRET_USAGE }));
	out_options->push_back(option(Variant::STRING, "codesign/password", "", { PROPERTY_HINT_PASSWORD, "", SECRET_USAGE }));
	out_options->push_back(option(Variant::BOOL, "codesign/timestamp", true));
	out_options->push_back(option(Variant::STRING, "codesign/timestamp_server_url", ""));
	out_options->push_back(choice("codesign/digest_algorithm", 1, "SHA1,SHA256"));
	out_options->push_back(option(Variant::STRING, "codesign/description", ""));
	out_options->push_back(option(Variant::PACKED_STRING_ARRAY, "codesign/custom_options", PackedStringArray()));
}

void add_resource_options(List<Option> *out_options) {
	out_options->push_back(group_switch("application/modify_resources", true));

	Option icon = option(Variant::STRING, "application/icon", "", { PROPERTY_HINT_FILE, IMAGE_FILES });
	icon.required = true;
	out_options->push_back(icon);
	out_options->push_back(option(Variant::STRING, "application/console_wrapper_icon", "", { PROPERTY_HINT_FILE, IMAGE_FILES }));
	out_options->push_back(choice("application/icon_interpolation", 4, "Nearest neighbor,Bilinear,Cubic,Trilinear,Lanczos"));

	out_options->push_back(placeholder("application/file_version", "Leave empty to use project version"));
	out_options->push_back(placeholder("application/product_version", "Leave empty to use project version"));
	out_options->push_back(placeholder("application/company_name", "Company Name"));
	out_options->push_back(placeholder("application/product_name", "Game Name"));
	out_options->push_back(option(Variant::STRING, "application/file_description", ""));
	out_options->push_back(option(Variant::STRING, "application/copyright", ""));
	out_options->push_back(option(Variant::STRING, "application/trademarks", ""));

	for (const char *name : { "application/export_angle", "application/export_d3d12" }) {
		Option library_choice = choice(name, 0, "Auto,Yes,No");
		library_choice.update_visibility = true;
		out_options->push_back(library_choice);
	}
	Option multiarch = option(Variant::BOOL, "application/d3d12_agility_sdk_multiarch", true);
	multiarch.update_visibility = true;
	out_options->push_back(multiarch);
}

void add_remote_options(List<Option> *out_options) {
	out_options->push_back(group_switch("ssh_remote_deploy/enabled", false));
	out_options->push_back(option(Variant::STRING, "ssh_remote_deploy/host", "user@host_ip"));
	out_options->push_back(option(Variant::STRING, "ssh_remote_deploy/port", "22"));
	out_options->push_back(script("ssh_remote_deploy/extra_args_ssh", ""));
	out_options->push_back(script("ssh_remote_deploy/extra_args_scp", ""));
	out_options->push_back(script("ssh_remote_deploy/run_script", REMOTE_RUN_SCRIPT));
	out_options->push_back(script("ssh_remote_deploy/cleanup_script", REMOTE_CLEANUP_SCRIPT));
}

// An option group is hidden while its switch is off. Its switch and the listed options stay visible.
struct OptionGroup {
	const char *prefix;
	const char *switch_name;
	Vector<String> always_visible;
};

bool is_hidden_by_group(const EditorExportPreset *in_preset, const String &in_option) {
	static const OptionGroup groups[] = {
		{ "codesign/", "codesign/enable", {} },
		{ "application/", "application/modify_resources", { "application/export_angle", "application/export_d3d12", "application/d3d12_agility_sdk_multiarch" } },
		{ "ssh_remote_deploy/", "ssh_remote_deploy/enabled", {} },
	};
	for (const OptionGroup &group : groups) {
		const bool in_group = in_option.begins_with(group.prefix) && in_option != group.switch_name;
		if (in_group && !in_preset->get(group.switch_name) && !group.always_visible.has(in_option)) {
			return true;
		}
	}
	return false;
}

bool is_advanced_option(const String &in_option) {
	static const char *const advanced[] = {
		"custom_template/debug",
		"custom_template/release",
		"application/d3d12_agility_sdk_multiarch",
		"application/export_angle",
		"application/export_d3d12",
		"application/icon_interpolation",
	};
	for (const char *name : advanced) {
		if (in_option == name) {
			return true;
		}
	}
	return false;
}

} // namespace

void EditorExportPlatformWindows::get_export_options(List<ExportOption> *out_options) const {
	EditorExportPlatformPC::get_export_options(out_options);

	out_options->push_back(option(Variant::STRING, "binary_format/architecture", "x86_64", { PROPERTY_HINT_ENUM, "x86_64,x86_32,arm64" }));
	add_codesign_options(out_options);
	add_resource_options(out_options);
	add_remote_options(out_options);
}

bool EditorExportPlatformWindows::get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const {
	if (in_preset == nullptr) {
		return true;
	}

	// This option is not supported by "osslsigncode", used on non-Windows host.
	if (!OS::get_singleton()->has_feature("windows") && in_option == "codesign/identity_type") {
		return false;
	}
	if (is_hidden_by_group(in_preset, in_option)) {
		return false;
	}
	return !is_advanced_option(in_option) || in_preset->are_advanced_options_enabled();
}

String EditorExportPlatformWindows::get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const {
	if (in_preset) {
		if (in_name_arg == "application/icon") {
			const String icon_path = ProjectSettings::get_singleton()->globalize_path(in_preset->get("application/icon"));
			if (!icon_path.is_empty() && !FileAccess::exists(icon_path)) {
				return TTR("Invalid icon path.");
			}
		} else if (in_name_arg == "application/file_version") {
			const String file_version = in_preset->get("application/file_version");
			if (!file_version.is_empty() && !windows_is_four_part_version(file_version)) {
				return TTR("Invalid file version.");
			}
		} else if (in_name_arg == "application/product_version") {
			const String product_version = in_preset->get("application/product_version");
			if (!product_version.is_empty() && !windows_is_four_part_version(product_version)) {
				return TTR("Invalid product version.");
			}
		}
	}
	return EditorExportPlatformPC::get_export_option_warning(in_preset, in_name_arg);
}

bool EditorExportPlatformWindows::has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const {
	String err;
	bool valid = true;

	List<ExportOption> options;
	get_export_options(&options);
	for (const EditorExportPlatform::ExportOption &E : options) {
		if (!get_export_option_visibility(in_preset.ptr(), E.option.name)) {
			continue;
		}
		const String warning = get_export_option_warning(in_preset.ptr(), E.option.name);
		if (!warning.is_empty()) {
			err += warning + "\n";
			valid = valid && !E.required;
		}
	}

	if (!err.is_empty()) {
		out_error_arg = err;
	}
	return valid;
}
