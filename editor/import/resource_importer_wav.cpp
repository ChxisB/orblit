/**************************************************************************/
/*  resource_importer_wav.cpp                                             */

#include "resource_importer_wav.h"

#include "core/io/resource_saver.h"
#include "scene/resources/audio/audio_stream_wav.h"

String ResourceImporterWAV::get_importer_name() const {
	return "wav";
}

String ResourceImporterWAV::get_visible_name() const {
	return "Microsoft WAV";
}

void ResourceImporterWAV::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("wav");
}

String ResourceImporterWAV::get_save_extension() const {
	return "sample";
}

String ResourceImporterWAV::get_resource_type() const {
	return "AudioStreamWAV";
}

bool ResourceImporterWAV::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	if (in_option == "force/max_rate_hz" && !bool(in_options["force/max_rate"])) {
		return false;
	}

	// Don't show begin/end loop points if loop mode is auto-detected or disabled.
	if ((int)in_options["edit/loop_mode"] < 2 && (in_option == "edit/loop_begin" || in_option == "edit/loop_end")) {
		return false;
	}

	return true;
}

int ResourceImporterWAV::get_preset_count() const {
	return 0;
}

String ResourceImporterWAV::get_preset_name(int in_idx_arg) const {
	return String();
}

void ResourceImporterWAV::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "force/8_bit"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "force/mono"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "force/max_rate", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "force/max_rate_hz", PROPERTY_HINT_RANGE, "11025,192000,1,exp"), 44100));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "edit/trim"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "edit/normalize"), false));
	// Keep the `edit/loop_mode` enum in sync with AudioStreamWAV::LoopMode (note: +1 offset due to "Detect From WAV").
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "edit/loop_mode", PROPERTY_HINT_ENUM, "Detect From WAV,Disabled,Forward,Ping-Pong,Backward", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "edit/loop_begin"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "edit/loop_end"), -1));
	// Quite OK Audio is lightweight enough and supports virtually every significant AudioStreamWAV feature.
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/mode", PROPERTY_HINT_ENUM, "PCM (Uncompressed),IMA ADPCM,Quite OK Audio"), 2));
}

Error ResourceImporterWAV::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	Dictionary options;
	for (const KeyValue<StringName, Variant> &pair : in_options) {
		options[pair.key] = pair.value;
	}

	Ref<AudioStreamWAV> sample = AudioStreamWAV::load_from_file(in_source_file, options);
	ResourceSaver::save(sample, in_save_path + ".sample");
	return OK;
}
