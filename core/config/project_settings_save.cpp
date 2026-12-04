/**************************************************************************/
/*  project_settings_save.cpp                                             */

#include "core/config/project_settings.h"
#include "core/containers/rb_set.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/variant/variant_parser.h"
#include "core/version.h"

Error ProjectSettings::save() {
	const String path = get_resource_path().path_join("project.orblit");
	const Error err = save_custom(path);
	if (err == OK) {
		last_save_time = FileAccess::get_modified_time(path);
	}
	return err;
}

Error ProjectSettings::_save_custom_bnd(const String &in_file) {
	return save_custom(in_file);
}

#ifdef TOOLS_ENABLED
// What a project made by this build lists, and so must find in a build that opens it.
const PackedStringArray ProjectSettings::get_required_features() {
	PackedStringArray features;
	features.append(ORBLIT_VERSION_BRANCH);
#ifdef REAL_T_IS_DOUBLE
	features.append("Double Precision");
#endif
	return features;
}

// Everything this build can honor, required features included.
const PackedStringArray ProjectSettings::_get_supported_features() {
	PackedStringArray features = get_required_features();

#ifdef LIBORBLIT_ENABLED
	features.append("LibOrblit");
#endif

	// A project can be pinned to one patch or build by adding these by hand.
	features.append(ORBLIT_VERSION_BRANCH "." _MKSTR(ORBLIT_VERSION_PATCH));
	features.append(ORBLIT_VERSION_FULL_CONFIG);
	features.append(ORBLIT_VERSION_FULL_BUILD);

#ifdef RD_ENABLED
#ifdef FORWARD_RD_ENABLED
	features.append("Forward Plus");
#endif // FORWARD_RD_ENABLED
#ifdef MOBILE_RD_ENABLED
	features.append("Mobile");
#endif // MOBILE_RD_ENABLED
#endif

#ifdef GLES3_ENABLED
	features.append("GL Compatibility");
#endif
	return features;
}

const PackedStringArray ProjectSettings::get_unsupported_features(const PackedStringArray &in_project_features) {
	const PackedStringArray supported = _get_supported_features();
	PackedStringArray unsupported;
	for (const String &feature : in_project_features) {
		if (!supported.has(feature)) {
			unsupported.append(feature);
		}
	}
	unsupported.sort();
	return unsupported;
}

const PackedStringArray ProjectSettings::_trim_to_supported_features(const PackedStringArray &in_project_features) {
	const PackedStringArray supported = _get_supported_features();
	PackedStringArray features;
	for (const String &feature : in_project_features) {
		if (supported.has(feature)) {
			features.append(feature);
		}
	}
	for (const String &feature : get_required_features()) {
		if (!features.has(feature)) {
			features.append(feature);
		}
	}
	features.sort();
	return features;
}

// The project records the features it was saved with, its renderer among them.
void ProjectSettings::_update_feature_list() {
	PackedStringArray features = get_setting("application/config/features");
	if (features.is_empty()) {
		features = get_required_features();
	}
	const String renderer = has_setting("rendering/renderer/rendering_method") ? (String)get_setting("rendering/renderer/rendering_method") : String();
	if (!renderer.is_empty() && !features.has(renderer)) {
		features.append(renderer);
	}
	set_setting("application/config/features", _trim_to_supported_features(features));
}
#endif // TOOLS_ENABLED

// The form custom features take in a project file.
static String _join_features(const Vector<String> &in_features) {
	Vector<String> cleaned;
	for (const String &feature : in_features) {
		cleaned.push_back(feature.strip_edges().remove_char('\"'));
	}
	return String(",").join(cleaned);
}

Error ProjectSettings::save_custom(const String &in_path, const CustomMap &in_custom, const Vector<String> &in_custom_features, bool in_merge_with_current) {
	RETURN_VALUE_IF_MSG(in_path.is_empty(), ERR_INVALID_PARAMETER, "Project settings save path cannot be empty.");

#ifdef TOOLS_ENABLED
	_update_feature_list();
#endif // TOOLS_ENABLED

	const RBMap<String, List<String>> sections = _collect_saved(in_custom, in_merge_with_current);
	const String features = _join_features(in_custom_features);

	if (in_path.ends_with(".orblit") || in_path.ends_with("override.cfg")) {
		return _save_settings_text(in_path, sections, in_custom, features);
	}
	if (in_path.ends_with(".binary")) {
		return _save_settings_binary(in_path, sections, in_custom, features);
	}
	RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_UNRECOGNIZED, vformat("Unknown config file format: '%s'.", in_path));
}

// The settings to write, by section. Within a section they keep their listing order.
RBMap<String, List<String>> ProjectSettings::_collect_saved(const CustomMap &in_custom, bool in_merge_with_current) const {
	RBSet<Pair<int, String>> ordered;
	if (in_merge_with_current) {
		// Only what differs from the default is worth keeping in the file.
		for (const KeyValue<StringName, VariantContainer> &E : props) {
			if (!in_custom.has(E.key) && E.value.variant != E.value.initial) {
				ordered.insert(Pair<int, String>(E.value.order, E.key));
			}
		}
	}
	for (const KeyValue<String, Variant> &E : in_custom) {
		// A known setting keeps its place, and an unknown one goes last.
		const RBMap<StringName, VariantContainer>::Element *known = props.find(E.key);
		ordered.insert(Pair<int, String>(known ? known->value().order : 0xFFFFFFF, E.key));
	}

	RBMap<String, List<String>> sections;
	for (const Pair<int, String> &entry : ordered) {
		const int slash = entry.second.find_char('/');
		if (slash < 0) {
			sections[String()].push_back(entry.second);
		} else {
			sections[entry.second.substr(0, slash)].push_back(entry.second.substr(slash + 1));
		}
	}
	return sections;
}

// The caller's value wins over the current one.
Variant ProjectSettings::_saved_value(const String &in_name, const CustomMap &in_custom) const {
	const Variant *custom = in_custom.getptr(in_name);
	return custom ? *custom : get(in_name);
}

// Writes a value as its encoded length and then its bytes.
static Error _store_variant(const Ref<FileAccess> &in_file, const Variant &in_value, bool in_full_objects) {
	int length = 0;
	Error err = encode_variant(in_value, nullptr, length, in_full_objects);
	if (err != OK) {
		return err;
	}
	Vector<uint8_t> encoded;
	encoded.resize(length);
	err = encode_variant(in_value, encoded.ptrw(), length, in_full_objects);
	if (err != OK) {
		return err;
	}
	in_file->store_32(uint32_t(length));
	in_file->store_buffer(encoded.ptr(), encoded.size());
	return OK;
}

Error ProjectSettings::_save_settings_binary(const String &in_file, const RBMap<String, List<String>> &in_props, const CustomMap &in_custom, const String &in_custom_features) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE, &err);
	RETURN_VALUE_IF_MSG(err != OK, err, vformat("Couldn't save project.binary at '%s'.", in_file));

	const uint8_t magic[4] = { 'E', 'C', 'F', 'G' };
	file->store_buffer(magic, 4);

	// The count covers the custom features, which are written first.
	int count = in_custom_features.is_empty() ? 0 : 1;
	for (const KeyValue<String, List<String>> &section : in_props) {
		count += section.value.size();
	}
	file->store_32(uint32_t(count));

	if (!in_custom_features.is_empty()) {
		file->store_pascal_string(String(CoreStringName(_custom_features)));
		err = _store_variant(file, in_custom_features, false);
		RETURN_VALUE_IF(err != OK, err);
	}

	for (const KeyValue<String, List<String>> &section : in_props) {
		for (const String &leaf : section.value) {
			const String name = section.key.is_empty() ? leaf : section.key + "/" + leaf;
			const Variant value = _saved_value(name, in_custom);
			file->store_pascal_string(name);
			err = _store_variant(file, value, true);
			RETURN_VALUE_IF_MSG(err != OK, ERR_INVALID_DATA, "Error when trying to encode Variant.");
		}
	}
	return OK;
}

Error ProjectSettings::_save_settings_text(const String &in_file, const RBMap<String, List<String>> &in_props, const CustomMap &in_custom, const String &in_custom_features) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE, &err);
	RETURN_VALUE_IF_MSG(err != OK, err, vformat("Couldn't save project.orblit - %s.", in_file));

	file->store_string("; Engine configuration file.\n"
					   "; It's best edited using the editor UI and not directly,\n"
					   "; since the parameters that go here are not all obvious.\n"
					   ";\n"
					   "; Format:\n"
					   ";   [section] ; section goes between []\n"
					   ";   param=value ; assign values to parameters\n"
					   "\n");

	String preface = "config_version=" + itos(CONFIG_VERSION) + "\n";
	if (!in_custom_features.is_empty()) {
		preface += "custom_features=\"" + in_custom_features + "\"\n";
	}
	file->store_string(preface + "\n");

	// A blank line goes between sections, not before the first.
	const char *separator = "";
	for (const KeyValue<String, List<String>> &section : in_props) {
		file->store_string(separator);
		separator = "\n";
		if (!section.key.is_empty()) {
			file->store_string("[" + section.key + "]\n\n");
		}
		for (const String &leaf : section.value) {
			const String name = section.key.is_empty() ? leaf : section.key + "/" + leaf;
			String text;
			VariantWriter::write_to_string(_saved_value(name, in_custom), text, true);
			file->store_string(leaf.property_name_encode() + "=" + text + "\n");
		}
	}
	return OK;
}
