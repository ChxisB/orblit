/**************************************************************************/
/*  apple_embedded_privacy.cpp                                            */

#include "apple_embedded_privacy.h"

namespace {

// Apple prefixes every name in the manifest. The tables hold only what differs.
constexpr const char *APPLE_API_PREFIX = "NSPrivacyAccessedAPICategory";
constexpr const char *APPLE_DATA_PREFIX = "NSPrivacyCollectedDataType";
constexpr const char *APPLE_PURPOSE_PREFIX = "NSPrivacyCollectedDataTypePurpose";

struct AppleReason {
	const char *code;
	const char *label;
};

struct AppleAPICategory {
	const char *option;
	const char *name;
	int default_reasons;
	AppleReason reasons[4];
};

constexpr AppleAPICategory APPLE_API_CATEGORIES[] = {
	{ "file_timestamp", "FileTimestamp", 3, { { "DDA9.1", "Display to user on-device:" }, { "C617.1", "Inside app or group container" }, { "3B52.1", "Files provided to app by user" } } },
	{ "system_boot_time", "SystemBootTime", 1, { { "35F9.1", "Measure time on-device" }, { "8FFB.1", "Calculate absolute event timestamps" }, { "3D61.1", "User-initiated bug report" } } },
	{ "disk_space", "DiskSpace", 3, { { "E174.1", "Write or delete file on-device" }, { "85F4.1", "Display to user on-device" }, { "7D9E.1", "User-initiated bug report" }, { "B728.1", "Health research app" } } },
	{ "active_keyboard", "ActiveKeyboards", 0, { { "3EC4.1", "Custom keyboard app on-device" }, { "54BD.1", "Customize UI on-device:2" } } },
	{ "user_defaults", "UserDefaults", 0, { { "1C8F.1", "Access info from same App Group" }, { "AC6B.1", "Access managed app configuration" }, { "CA92.1", "Access info from same app" } } },
};

struct AppleDataName {
	const char *option;
	const char *name;
};

constexpr AppleDataName APPLE_DATA_TYPES[] = {
	{ "name", "Name" },
	{ "email_address", "EmailAddress" },
	{ "phone_number", "PhoneNumber" },
	{ "physical_address", "PhysicalAddress" },
	{ "other_contact_info", "OtherUserContactInfo" },
	{ "health", "Health" },
	{ "fitness", "Fitness" },
	{ "payment_info", "PaymentInfo" },
	{ "credit_info", "CreditInfo" },
	{ "other_financial_info", "OtherFinancialInfo" },
	{ "precise_location", "PreciseLocation" },
	{ "coarse_location", "CoarseLocation" },
	{ "sensitive_info", "SensitiveInfo" },
	{ "contacts", "Contacts" },
	{ "emails_or_text_messages", "EmailsOrTextMessages" },
	{ "photos_or_videos", "PhotosorVideos" },
	{ "audio_data", "AudioData" },
	{ "gameplay_content", "GameplayContent" },
	{ "customer_support", "CustomerSupport" },
	{ "other_user_content", "OtherUserContent" },
	{ "browsing_history", "BrowsingHistory" },
	{ "search_history", "SearchHistory" },
	{ "user_id", "UserID" },
	{ "device_id", "DeviceID" },
	{ "purchase_history", "PurchaseHistory" },
	{ "product_interaction", "ProductInteraction" },
	{ "advertising_data", "AdvertisingData" },
	{ "other_usage_data", "OtherUsageData" },
	{ "crash_data", "CrashData" },
	{ "performance_data", "PerformanceData" },
	{ "other_diagnostic_data", "OtherDiagnosticData" },
	{ "environment_scanning", "EnvironmentScanning" },
	{ "hands", "Hands" },
	{ "head", "Head" },
	{ "other_data_types", "OtherDataTypes" },
};

// The option column is the label shown in the export dialog.
constexpr AppleDataName APPLE_PURPOSES[] = {
	{ "Analytics", "Analytics" },
	{ "App Functionality", "AppFunctionality" },
	{ "Developer Advertising", "DeveloperAdvertising" },
	{ "Third-party Advertising", "ThirdPartyAdvertising" },
	{ "Product Personalization", "ProductPersonalization" },
	{ "Other", "Other" },
};

String apple_reasons_option(const AppleAPICategory &in_category) {
	return vformat("privacy/%s_access_reasons", in_category.option);
}

String apple_data_option(const AppleDataName &in_type, const char *in_field) {
	return vformat("privacy/collected_data/%s/%s", in_type.option, in_field);
}

String apple_bool_xml(bool in_value) {
	return in_value ? "<true/>" : "<false/>";
}

String apple_purposes_xml(int in_purposes) {
	String xml = "\t\t\t\t<key>NSPrivacyCollectedDataTypePurposes</key>\n\t\t\t\t<array>\n";
	int bit = 1;
	for (const AppleDataName &purpose : APPLE_PURPOSES) {
		if (in_purposes & bit) {
			xml += "\t\t\t\t\t<string>" + String(APPLE_PURPOSE_PREFIX) + purpose.name + "</string>\n";
		}
		bit <<= 1;
	}
	return xml + "\t\t\t\t</array>\n";
}

void apple_add_reason_options(List<EditorExportPlatform::ExportOption> *out_options) {
	for (const AppleAPICategory &category : APPLE_API_CATEGORIES) {
		Vector<String> flags;
		for (int i = 0; i < 4 && category.reasons[i].code; i++) {
			flags.push_back(vformat("%s - %s:%d", category.reasons[i].code, category.reasons[i].label, 1 << i));
		}
		const PropertyInfo info(Variant::INT, apple_reasons_option(category), PROPERTY_HINT_FLAGS, String(",").join(flags));
		out_options->push_back(EditorExportPlatform::ExportOption(info, category.default_reasons));
	}
}

void apple_add_data_type_options(List<EditorExportPlatform::ExportOption> *out_options) {
	Vector<String> flags;
	for (const AppleDataName &purpose : APPLE_PURPOSES) {
		flags.push_back(vformat("%s:%d", purpose.option, 1 << flags.size()));
	}
	const String purpose_hint = String(",").join(flags);

	for (const AppleDataName &type : APPLE_DATA_TYPES) {
		for (const char *field : { "collected", "linked_to_user", "used_for_tracking" }) {
			out_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, apple_data_option(type, field)), false));
		}
		const PropertyInfo purposes(Variant::INT, apple_data_option(type, "collection_purposes"), PROPERTY_HINT_FLAGS, purpose_hint);
		out_options->push_back(EditorExportPlatform::ExportOption(purposes, 0));
	}
}

} // namespace

void apple_privacy_add_options(List<EditorExportPlatform::ExportOption> *out_options) {
	apple_add_reason_options(out_options);
	apple_privacy_add_collection_options(out_options);
}

void apple_privacy_add_collection_options(List<EditorExportPlatform::ExportOption> *out_options) {
	out_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, "privacy/tracking_enabled"), false));
	out_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::PACKED_STRING_ARRAY, "privacy/tracking_domains"), Vector<String>()));

	apple_add_data_type_options(out_options);
}

Vector<AppleAccessedAPI> apple_privacy_accessed_apis(const Ref<EditorExportPreset> &in_preset) {
	Vector<AppleAccessedAPI> apis;
	for (const AppleAPICategory &category : APPLE_API_CATEGORIES) {
		AppleAccessedAPI api;
		api.category = String(APPLE_API_PREFIX) + category.name;
		for (int i = 0; i < 4 && category.reasons[i].code; i++) {
			api.reason_codes.push_back(category.reasons[i].code);
		}
		api.picked = in_preset->get(apple_reasons_option(category));
		apis.push_back(api);
	}
	return apis;
}

Vector<AppleCollectedData> apple_privacy_collected_data(const Ref<EditorExportPreset> &in_preset) {
	Vector<AppleCollectedData> collected;
	for (const AppleDataName &type : APPLE_DATA_TYPES) {
		if (!bool(in_preset->get(apple_data_option(type, "collected")))) {
			continue;
		}
		AppleCollectedData data;
		data.type = String(APPLE_DATA_PREFIX) + type.name;
		data.linked_to_user = in_preset->get(apple_data_option(type, "linked_to_user"));
		data.used_for_tracking = in_preset->get(apple_data_option(type, "used_for_tracking"));
		data.purposes = in_preset->get(apple_data_option(type, "collection_purposes"));
		collected.push_back(data);
	}
	return collected;
}

String apple_privacy_api_xml(const Vector<AppleAccessedAPI> &in_apis) {
	String xml = "\t<array>\n";
	for (const AppleAccessedAPI &api : in_apis) {
		if (api.picked == 0) {
			continue;
		}
		xml += "\t\t<dict>\n\t\t\t<key>NSPrivacyAccessedAPITypeReasons</key>\n\t\t\t<array>\n";
		for (int i = 0; i < api.reason_codes.size(); i++) {
			if (api.picked & (1 << i)) {
				xml += "\t\t\t\t<string>" + api.reason_codes[i] + "</string>\n";
			}
		}
		xml += "\t\t\t</array>\n\t\t\t<key>NSPrivacyAccessedAPIType</key>\n";
		xml += "\t\t\t<string>" + api.category + "</string>\n\t\t</dict>\n";
	}
	return xml + "\t</array>\n";
}

String apple_privacy_collected_xml(const Vector<AppleCollectedData> &in_types) {
	// The key is left out altogether when nothing is collected.
	if (in_types.is_empty()) {
		return String();
	}

	String xml = "\t<key>NSPrivacyCollectedDataTypes</key>\n\t<array>\n";
	for (const AppleCollectedData &data : in_types) {
		xml += "\t\t<dict>\n\t\t\t<key>NSPrivacyCollectedDataType</key>\n";
		xml += "\t\t\t<string>" + data.type + "</string>\n";
		xml += "\t\t\t\t<key>NSPrivacyCollectedDataTypeLinked</key>\n\t\t\t\t" + apple_bool_xml(data.linked_to_user) + "\n";
		xml += "\t\t\t\t<key>NSPrivacyCollectedDataTypeTracking</key>\n\t\t\t\t" + apple_bool_xml(data.used_for_tracking) + "\n";
		if (data.purposes != 0) {
			xml += apple_purposes_xml(data.purposes);
		}
		xml += "\t\t\t</dict>\n";
	}
	return xml + "\t</array>\n";
}

String apple_privacy_tracking_xml(bool in_tracking, const Vector<String> &in_domains) {
	String xml = "\t<key>NSPrivacyTracking</key>\n\t" + apple_bool_xml(in_tracking) + "\n";
	if (in_domains.is_empty()) {
		return xml;
	}

	xml += "\t<key>NSPrivacyTrackingDomains</key>\n\t<array>\n";
	for (const String &domain : in_domains) {
		xml += "\t\t<string>" + domain + "</string>\n";
	}
	return xml + "\t</array>\n";
}
