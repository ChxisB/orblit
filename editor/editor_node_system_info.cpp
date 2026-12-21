/**************************************************************************/
/*  editor_node_system_info.cpp                                           */

#include "core/os/os.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/editor_system_info.h"
#include "scene/stage/viewport.h"
#include "systems/audio/audio_system.h"
#include "systems/audio/audio_system_enums.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

namespace {
String distribution_name() {
	const String distribution = OS::get_singleton()->get_distribution_name();
	if (!distribution.is_empty()) {
		return distribution;
	}
	const String os_name = OS::get_singleton()->get_name();
	return os_name.is_empty() ? String("Other") : os_name;
}

#ifdef LINUXBSD_ENABLED
// `capitalize` puts a space between "x" and "11", so the spaces are removed again.
String compact_capitalized(const String &in_text) {
	return in_text.capitalize().remove_char(' ');
}
#endif

String session_type_name() {
#ifdef LINUXBSD_ENABLED
	return compact_capitalized(OS::get_singleton()->get_environment("XDG_SESSION_TYPE"));
#else
	return String();
#endif
}

String display_driver_name() {
#ifdef LINUXBSD_ENABLED
	return compact_capitalized(DisplaySystem::get_singleton()->get_name()) + " display driver";
#else
	return String();
#endif
}

String device_type_name() {
#ifdef RD_ENABLED
	switch (RenderingSystem::get_singleton()->get_video_adapter_type()) {
		case RenderingDeviceEnums::DeviceType::DEVICE_TYPE_INTEGRATED_GPU:
			return "integrated";
		case RenderingDeviceEnums::DeviceType::DEVICE_TYPE_DISCRETE_GPU:
			return "dedicated";
		case RenderingDeviceEnums::DeviceType::DEVICE_TYPE_VIRTUAL_GPU:
			return "virtual";
		case RenderingDeviceEnums::DeviceType::DEVICE_TYPE_CPU:
			return "(software emulation on CPU)";
		case RenderingDeviceEnums::DeviceType::DEVICE_TYPE_OTHER:
		case RenderingDeviceEnums::DeviceType::DEVICE_TYPE_MAX:
			break;
	}
#endif
	return String();
}

String speaker_mode_name(AuSE::SpeakerMode in_mode) {
	switch (in_mode) {
		case AuSE::SpeakerMode::SPEAKER_MODE_STEREO:
			return "Stereo/mono";
		case AuSE::SpeakerMode::SPEAKER_SURROUND_31:
			return "Surround 3.1";
		case AuSE::SpeakerMode::SPEAKER_SURROUND_51:
			return "Surround 5.1";
		case AuSE::SpeakerMode::SPEAKER_SURROUND_71:
			return "Surround 7.1";
	}
	return String();
}

Vector<EditorSystemInfo::ScreenFacts> read_screens() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	Vector<EditorSystemInfo::ScreenFacts> screens;
	for (int i = 0; i < display->get_screen_count(); i++) {
		EditorSystemInfo::ScreenFacts facts;
		facts.size = display->screen_get_size(i);
		facts.refresh_rate = display->screen_get_refresh_rate(i);
		screens.push_back(facts);
	}
	return screens;
}
} // namespace

String EditorNode::_get_system_info() const {
	OS *os = OS::get_singleton();
	RenderingSystem *rendering = RenderingSystem::get_singleton();
	AudioSystem *audio = AudioSystem::get_singleton();

	Vector<String> parts;
	parts.push_back(EditorSystemInfo::engine_label(ORBLIT_VERSION_FULL_CONFIG, ORBLIT_VERSION_BUILD, ORBLIT_VERSION_HASH));
	parts.push_back(EditorSystemInfo::platform_label(distribution_name(), os->get_version_alias(), session_type_name()));
	parts.push_back(EditorSystemInfo::display_label(display_driver_name(), get_viewport()->is_embedding_subwindows(), read_screens()));
	parts.push_back(EditorSystemInfo::rendering_label(os->get_current_rendering_driver_name(), os->get_current_rendering_method(), os->get_gles_over_gl()));
	parts.push_back(EditorSystemInfo::graphics_label(device_type_name(), rendering->get_video_adapter_name(), os->get_video_adapter_driver_info()));
	parts.push_back(EditorSystemInfo::processor_label(os->get_processor_name(), os->get_processor_count()));

	const String memory = EditorSystemInfo::memory_label(os->get_memory_info()["physical"]);
	if (!memory.is_empty()) {
		parts.push_back(memory);
	}
	parts.push_back(EditorSystemInfo::audio_label(audio->get_driver_name(), int(audio->get_mix_rate()), speaker_mode_name(audio->get_speaker_mode())));
	return EditorSystemInfo::join_parts(parts);
}
