/**************************************************************************/
/*  movie_writer.cpp                                                      */

#include "movie_writer.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/rb_set.h"
#include "core/io/dir_access.h"
#include "core/object/class_registry.h"
#include "core/os/time.h"
#include "scene/stage/window.h"
#include "systems/audio/audio_driver_dummy.h"
#include "systems/display/display_system_enums.h"
#include "systems/rendering/rendering_system.h"

MovieWriter *MovieWriter::writers[MovieWriter::MAX_WRITERS];
uint32_t MovieWriter::writer_count = 0;

void MovieWriter::add_writer(MovieWriter *in_writer) {
	RETURN_IF(writer_count == MAX_WRITERS);
	writers[writer_count++] = in_writer;
}

MovieWriter *MovieWriter::find_writer_for_file(const String &in_file) {
	for (int32_t i = writer_count - 1; i >= 0; i--) { // More recent last, to have override ability.
		if (writers[i]->handles_file(in_file)) {
			return writers[i];
		}
	}
	return nullptr;
}

uint32_t MovieWriter::get_audio_mix_rate() const {
	uint32_t ret = 48000;
	ORBLIT_VIRTUAL_CALL(_get_audio_mix_rate, ret);
	return ret;
}

AuSE::SpeakerMode MovieWriter::get_audio_speaker_mode() const {
	AuSE::SpeakerMode ret = AuSE::SPEAKER_MODE_STEREO;
	ORBLIT_VIRTUAL_CALL(_get_audio_speaker_mode, ret);
	return ret;
}

Error MovieWriter::write_begin(const Size2i &in_movie_size, uint32_t in_fps, const String &in_base_path) {
	Error ret = ERR_UNCONFIGURED;
	ORBLIT_VIRTUAL_CALL(_write_begin, in_movie_size, in_fps, in_base_path, ret);
	return ret;
}

Error MovieWriter::write_frame(const Ref<Image> &in_image_arg, const int32_t *in_audio_data) {
	Error ret = ERR_UNCONFIGURED;
	ORBLIT_VIRTUAL_CALL(_write_frame, in_image_arg, in_audio_data, ret);
	return ret;
}

void MovieWriter::write_end() {
	ORBLIT_VIRTUAL_CALL(_write_end);
}

bool MovieWriter::handles_file(const String &in_path) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_handles_file, in_path, ret);
	return ret;
}

void MovieWriter::get_supported_extensions(List<String> *out_extensions) const {
	Vector<String> exts;
	ORBLIT_VIRTUAL_CALL(_get_supported_extensions, exts);
	for (int i = 0; i < exts.size(); i++) {
		out_extensions->push_back(exts[i]);
	}
}

void MovieWriter::begin(const Size2i &in_movie_size, uint32_t in_fps, const String &in_base_path) {
	project_name = GET_PROJECT_SETTING("application/config/name");
	movie_size = in_movie_size;

	print_line(vformat(U"Movie Maker mode enabled, recording movie in %s×%s @ %d FPS...", movie_size.width, movie_size.height, in_fps));

	// Check for available disk space and warn the user if needed.
	String path = in_base_path.get_base_dir();
	if (path.is_relative_path()) {
		path = "res://" + path;
	}
	Ref<DirAccess> dir = DirAccess::open(path);
	// An unreachable output folder, such as a missing drive, gives no handle to read the space from.
	if (dir.is_null()) {
		PRINT_WARNING(vformat("Cannot open the movie folder '%s'. Recording will fail when the first frame is written.", path));
	} else if (dir->get_space_left() < 10 * Math::pow(1024.0, 3.0)) {
		// Less than 10 GiB available.
		PRINT_WARNING(vformat("Current available space on disk is low (%s). MovieWriter will fail during movie recording if the disk runs out of available space.", String::humanize_size(dir->get_space_left())));
	}

	cpu_time = 0.0f;
	gpu_time = 0.0f;
	encoding_time_usec = 0;

	mix_rate = get_audio_mix_rate();
	AudioDriverDummy::get_dummy_singleton()->set_mix_rate(mix_rate);
	AudioDriverDummy::get_dummy_singleton()->set_speaker_mode(AudioDriver::SpeakerMode(get_audio_speaker_mode()));
	fps = in_fps;
	if ((mix_rate % fps) != 0) {
		PRINT_WARNING("MovieWriter's audio mix rate (" + itos(mix_rate) + ") can not be divided by the recording FPS (" + itos(fps) + "). Audio may go out of sync over time.");
	}

	audio_channels = AudioDriverDummy::get_dummy_singleton()->get_channels();
	audio_mix_buffer.resize(mix_rate * audio_channels / fps);

	write_begin(movie_size, in_fps, in_base_path);
}

void MovieWriter::register_members() {
	ClassRegistry::bind_static_method("MovieWriter", D_METHOD("add_writer", "writer"), &MovieWriter::add_writer);

	ORBLIT_VIRTUAL_BIND(_get_audio_mix_rate)
	ORBLIT_VIRTUAL_BIND(_get_audio_speaker_mode)

	ORBLIT_VIRTUAL_BIND(_handles_file, "path")
	ORBLIT_VIRTUAL_BIND(_get_supported_extensions)

	ORBLIT_VIRTUAL_BIND(_write_begin, "movie_size", "fps", "base_path")
	ORBLIT_VIRTUAL_BIND(_write_frame, "frame_image", "audio_frame_block")
	ORBLIT_VIRTUAL_BIND(_write_end)

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "editor/movie_writer/mix_rate", PROPERTY_HINT_RANGE, "8000,192000,1,suffix:Hz"), 48000);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "editor/movie_writer/speaker_mode", PROPERTY_HINT_ENUM, "Stereo,3.1,5.1,7.1"), 0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "editor/movie_writer/video_quality", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), 0.75);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "editor/movie_writer/audio_bit_depth", PROPERTY_HINT_ENUM, "16:16,32:32"), 16);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "editor/movie_writer/ogv/audio_quality", PROPERTY_HINT_RANGE, "-0.1,1.0,0.01"), 0.5);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "editor/movie_writer/ogv/encoding_speed", PROPERTY_HINT_ENUM, "Fastest (Lowest Efficiency):4,Fast (Low Efficiency):3,Slow (High Efficiency):2,Slowest (Highest Efficiency):1"), 4);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "editor/movie_writer/ogv/keyframe_interval", PROPERTY_HINT_RANGE, "1,1024,1"), 64);

	// Used by the editor.
	DEFINE_PROJECT_SETTING_BASIC("editor/movie_writer/movie_file", "");
	DEFINE_PROJECT_SETTING_BASIC("editor/movie_writer/disable_vsync", false);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "editor/movie_writer/fps", PROPERTY_HINT_RANGE, "1,300,1,suffix:FPS"), 60);
}

void MovieWriter::set_extensions_hint() {
	RBSet<String> found;
	for (uint32_t i = 0; i < writer_count; i++) {
		List<String> extensions;
		writers[i]->get_supported_extensions(&extensions);
		for (const String &ext : extensions) {
			found.insert(ext);
		}
	}

	String ext_hint;

	for (const String &S : found) {
		if (ext_hint != "") {
			ext_hint += ",";
		}
		ext_hint += "*." + S;
	}
	ProjectSettings::get_singleton()->set_custom_property_info(PropertyInfo(Variant::STRING, "editor/movie_writer/movie_file", PROPERTY_HINT_GLOBAL_SAVE_FILE, ext_hint));
}

void MovieWriter::add_frame() {
	const int movie_time_seconds = Engine::get_singleton()->get_frames_drawn() / fps;
	const int frame_remainder = Engine::get_singleton()->get_frames_drawn() % fps;
	const String movie_time = vformat("%s:%s:%s:%s",
			String::num(movie_time_seconds / 3600, 0).pad_zeros(2),
			String::num((movie_time_seconds % 3600) / 60, 0).pad_zeros(2),
			String::num(movie_time_seconds % 60, 0).pad_zeros(2),
			String::num(frame_remainder, 0).pad_zeros(2));

	Window *main_window = Window::get_from_id(DisplaySystemEnums::MAIN_WINDOW_ID);
	if (main_window) {
		main_window->set_title(vformat("MovieWriter: Frame %d (time: %s) - %s", Engine::get_singleton()->get_frames_drawn(), movie_time, project_name));
	}

	RID main_vp_rid = RenderingSystem::get_singleton()->viewport_find_from_screen_attachment(DisplaySystemEnums::MAIN_WINDOW_ID);
	RID main_vp_texture = RenderingSystem::get_singleton()->viewport_get_texture(main_vp_rid);
	Ref<Image> vp_tex = RenderingSystem::get_singleton()->texture_2d_get(main_vp_texture);

	if (vp_tex->get_size() != movie_size) {
		// Resize the texture to the output resolution if it differs from the current viewport size.
		// This ensures all frames have the same resolution, as not all video formats and players
		// support resolution changes during playback.

		const float src_aspect = vp_tex->get_size().aspect();
		const float dst_aspect = movie_size.aspect();

		int crop_width = vp_tex->get_size().width;
		int crop_height = vp_tex->get_size().height;
		int crop_x = 0;
		int crop_y = 0;

		// If the aspect ratio differs, crop the image to cover the base resolution's aspect ratio
		// in a way similar to `TextureRect.STRETCH_KEEP_ASPECT_COVERED`.
		if (src_aspect > dst_aspect) {
			// Source is wider, crop horizontally.
			crop_width = int(vp_tex->get_size().height * dst_aspect);
			crop_x = (vp_tex->get_size().width - crop_width) / 2;
			vp_tex->crop_from_point(crop_x, crop_y, crop_width, crop_height);
		} else if (src_aspect < dst_aspect) {
			// Source is taller, crop vertically.
			crop_height = int(vp_tex->get_size().width / dst_aspect);
			crop_y = (vp_tex->get_size().height - crop_height) / 2;
			vp_tex->crop_from_point(crop_x, crop_y, crop_width, crop_height);
		}

		vp_tex->resize(movie_size.width, movie_size.height, Image::INTERPOLATE_BILINEAR);
	}

	if (RenderingSystem::get_singleton()->viewport_is_using_hdr_2d(main_vp_rid)) {
		vp_tex->linear_to_srgb();
		vp_tex->convert(Image::FORMAT_RGBA8);
	}

	RenderingSystem::get_singleton()->viewport_set_measure_render_time(main_vp_rid, true);
	cpu_time += RenderingSystem::get_singleton()->viewport_get_measured_render_time_cpu(main_vp_rid);
	cpu_time += RenderingSystem::get_singleton()->get_frame_setup_time_cpu();
	gpu_time += RenderingSystem::get_singleton()->viewport_get_measured_render_time_gpu(main_vp_rid);

	AudioDriverDummy::get_dummy_singleton()->mix_audio(mix_rate / fps, audio_mix_buffer.ptr());

	uint64_t encoding_start_usec = Time::get_singleton()->get_ticks_usec();
	write_frame(vp_tex, audio_mix_buffer.ptr());
	uint64_t encoding_end_usec = Time::get_singleton()->get_ticks_usec();
	encoding_time_usec += encoding_end_usec - encoding_start_usec;
}

void MovieWriter::end() {
	uint64_t encoding_start_usec = Time::get_singleton()->get_ticks_usec();
	write_end();
	uint64_t encoding_end_usec = Time::get_singleton()->get_ticks_usec();
	encoding_time_usec += encoding_end_usec - encoding_start_usec;

	// Print a report with various statistics.
	print_line("--------------------------------------------------------------------------------");
	String movie_path = Engine::get_singleton()->get_write_movie_path();
	if (movie_path.is_relative_path()) {
		// Print absolute path to make finding the file easier,
		// and to make it clickable in terminal emulators that support this.
		movie_path = ProjectSettings::get_singleton()->globalize_path("res://").path_join(movie_path);
	}
	print_line(vformat("Done recording movie at path: %s", movie_path));

	const int movie_time_seconds = Engine::get_singleton()->get_frames_drawn() / fps;
	const int frame_remainder = Engine::get_singleton()->get_frames_drawn() % fps;
	const String movie_time = vformat("%s:%s:%s:%s",
			String::num(movie_time_seconds / 3600, 0).pad_zeros(2),
			String::num((movie_time_seconds % 3600) / 60, 0).pad_zeros(2),
			String::num(movie_time_seconds % 60, 0).pad_zeros(2),
			String::num(frame_remainder, 0).pad_zeros(2));

	const int real_time_seconds = Time::get_singleton()->get_ticks_msec() / 1000;
	const String real_time = vformat("%s:%s:%s",
			String::num(real_time_seconds / 3600, 0).pad_zeros(2),
			String::num((real_time_seconds % 3600) / 60, 0).pad_zeros(2),
			String::num(real_time_seconds % 60, 0).pad_zeros(2));

	print_line(vformat("%d frames at %d FPS (movie length: %s), recorded in %s (%d%% of real-time speed).", Engine::get_singleton()->get_frames_drawn(), fps, movie_time, real_time, (float(MAX(1, movie_time_seconds)) / MAX(1, real_time_seconds)) * 100));
	print_line(vformat("CPU render time: %.2f seconds (average: %.2f ms/frame)", cpu_time / 1000, cpu_time / Engine::get_singleton()->get_frames_drawn()));
	print_line(vformat("GPU render time: %.2f seconds (average: %.2f ms/frame)", gpu_time / 1000, gpu_time / Engine::get_singleton()->get_frames_drawn()));
	print_line(vformat("Encoding time: %.2f seconds (average: %.2f ms/frame)", encoding_time_usec / 1000000.f, encoding_time_usec / 1000.f / Engine::get_singleton()->get_frames_drawn()));
	print_line("--------------------------------------------------------------------------------");
}
