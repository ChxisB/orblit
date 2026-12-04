/**************************************************************************/
/*  resource_importer_mp3.cpp                                             */

#include "resource_importer_mp3.h"

#include "audio_stream_mp3.h"

#include "core/io/resource_saver.h"

#ifdef TOOLS_ENABLED
#include "editor/import/audio_stream_import_settings.h"
#endif

String ResourceImporterMP3::get_importer_name() const {
	return "mp3";
}

String ResourceImporterMP3::get_visible_name() const {
	return "MP3";
}

void ResourceImporterMP3::get_recognized_extensions(List<String> *in_extensions) const {
#ifndef DR_MP3_ONLY_MP3
	in_extensions->push_back("mp1");
	in_extensions->push_back("mp2");
#endif
	in_extensions->push_back("mp3");
}

String ResourceImporterMP3::get_save_extension() const {
	return "mp3str";
}

String ResourceImporterMP3::get_resource_type() const {
	return "AudioStreamMP3";
}

bool ResourceImporterMP3::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	return true;
}

int ResourceImporterMP3::get_preset_count() const {
	return 0;
}

String ResourceImporterMP3::get_preset_name(int in_idx_arg) const {
	return String();
}

void ResourceImporterMP3::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "loop"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "loop_offset"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "bpm", PROPERTY_HINT_RANGE, "0,400,0.01,or_greater"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "beat_count", PROPERTY_HINT_RANGE, "0,512,or_greater"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "bar_beats", PROPERTY_HINT_RANGE, "2,32,or_greater"), 4));
}

#ifdef TOOLS_ENABLED
bool ResourceImporterMP3::has_advanced_options() const {
	return true;
}

void ResourceImporterMP3::show_advanced_options(const String &in_path) {
	Ref<AudioStreamMP3> mp3_stream = AudioStreamMP3::load_from_file(in_path);
	if (mp3_stream.is_valid()) {
		AudioStreamImportSettingsDialog::get_singleton()->edit(in_path, "mp3", mp3_stream);
	}
}
#endif

Error ResourceImporterMP3::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	bool loop = in_options["loop"];
	float loop_offset = in_options["loop_offset"];
	double bpm = in_options["bpm"];
	float beat_count = in_options["beat_count"];
	float bar_beats = in_options["bar_beats"];

	Ref<AudioStreamMP3> mp3_stream = AudioStreamMP3::load_from_file(in_source_file);
	if (mp3_stream.is_null()) {
		return ERR_CANT_OPEN;
	}

	mp3_stream->set_loop(loop);
	mp3_stream->set_loop_offset(loop_offset);
	mp3_stream->set_bpm(bpm);
	mp3_stream->set_beat_count(beat_count);
	mp3_stream->set_bar_beats(bar_beats);

	return ResourceSaver::save(mp3_stream, in_save_path + ".mp3str");
}

ResourceImporterMP3::ResourceImporterMP3() {
}
