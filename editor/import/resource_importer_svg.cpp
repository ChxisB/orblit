/**************************************************************************/
/*  resource_importer_svg.cpp                                             */

#include "resource_importer_svg.h"

#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "scene/resources/dpi_texture.h"

String ResourceImporterSVG::get_importer_name() const {
	return "svg";
}

String ResourceImporterSVG::get_visible_name() const {
	return "DPITexture";
}

void ResourceImporterSVG::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("svg");
}

String ResourceImporterSVG::get_save_extension() const {
	return "dpitex";
}

String ResourceImporterSVG::get_resource_type() const {
	return "DPITexture";
}

bool ResourceImporterSVG::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	return true;
}

int ResourceImporterSVG::get_preset_count() const {
	return 0;
}

String ResourceImporterSVG::get_preset_name(int in_idx_arg) const {
	return String();
}

void ResourceImporterSVG::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "base_scale", PROPERTY_HINT_RANGE, "0.001,100,0.001"), 1.0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "saturation", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), 1.0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::DICTIONARY, "color_map", PROPERTY_HINT_DICTIONARY_TYPE, "Color;Color"), Dictionary()));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "fix_alpha_border"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "premult_alpha"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "compress"), true));
}

Error ResourceImporterSVG::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	Ref<DPITexture> dpi_tex;
	dpi_tex.instantiate();

	String source = FileAccess::get_file_as_string(in_source_file);
	RETURN_VALUE_IF_MSG(source.is_empty(), ERR_CANT_OPEN, vformat("Cannot open file from path \"%s\".", in_source_file));

	double base_scale = in_options["base_scale"];
	double saturation = in_options["saturation"];
	bool fix_alpha_border = in_options["fix_alpha_border"];
	bool premult_alpha = in_options["premult_alpha"];
	Dictionary color_map = in_options["color_map"];

	dpi_tex->set_base_scale(base_scale);
	dpi_tex->set_saturation(saturation);
	dpi_tex->set_color_map(color_map);
	dpi_tex->set_source(source);
	dpi_tex->set_fix_alpha_border(fix_alpha_border);
	dpi_tex->set_premult_alpha(premult_alpha);

	RETURN_VALUE_IF_MSG(dpi_tex->get_rid().is_null(), ERR_CANT_OPEN, vformat("Failed loading SVG, unsupported or invalid SVG data in \"%s\".", in_source_file));

	int flg = 0;
	if ((bool)in_options["compress"]) {
		flg |= ResourceSaver::SaverFlags::FLAG_COMPRESS;
	}

	print_verbose("Saving to: " + in_save_path + ".dpitex");
	Error err = ResourceSaver::save(dpi_tex, in_save_path + ".dpitex", flg);
	RETURN_VALUE_IF_MSG(err != OK, err, vformat("Cannot save DPI texture to file \"%s.dpitex\".", in_save_path));
	print_verbose("Done saving to: " + in_save_path + ".dpitex");

	return OK;
}
