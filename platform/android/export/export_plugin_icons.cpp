/**************************************************************************/
/*  export_plugin_icons.cpp                                               */

#include "android_launcher_icons.h"
#include "export_plugin.h"

#include "core/io/image.h"

#include <functional>
#include <iterator>

namespace {

struct IconLayer {
	AndroidIconKind kind;
	const Ref<Image> &image;
	const char *label;
};

void store_webp(const String &in_path, const Ref<Image> &in_image) {
	store_file_at_path(in_path, in_image->save_webp_to_buffer());
}

// Loads the images of one export. A failed load stays in the error code, so later images fall back as well.
class IconLoader {
	using LoadFunction = std::function<Ref<Image>(const String &, Error *)>;

	Ref<EditorExportPreset> preset;
	LoadFunction load_function;
	Error err = OK;

	[[nodiscard]] String path_of(const char *in_option) const { return String(preset->get(in_option)).strip_edges(); }
	[[nodiscard]] bool needs_fallback(const String &in_path, const Ref<Image> &in_image) const {
		return in_path.is_empty() || err != OK || !android_image_usable(in_image);
	}

	Ref<Image> load(const String &in_path) { return load_function(in_path, &err); }

public:
	IconLoader(const Ref<EditorExportPreset> &in_preset, LoadFunction in_load) :
			preset(in_preset), load_function(std::move(in_load)) {}

	// The regular icon comes from the user, then from the project.
	Ref<Image> main_icon() {
		const String path = path_of(ANDROID_OPTION_LAUNCHER_ICON);
		print_verbose("Loading regular icon from " + path);
		Ref<Image> icon;
		if (!path.is_empty()) {
			icon = load(path);
		}
		if (!needs_fallback(path, icon)) {
			return icon;
		}
		const String project_icon = EditorExportPlatform::get_project_setting(preset, "application/config/icon");
		print_verbose("- falling back to project icon: " + project_icon);
		if (project_icon.is_empty()) {
			PRINT_ERROR("No project icon specified. Please specify one in the Project Settings under Application -> Config -> Icon");
			return icon;
		}
		return load(project_icon);
	}

	// The adaptive foreground comes from the user, then from the regular icon.
	Ref<Image> foreground(const Ref<Image> &in_main) {
		const String path = path_of(ANDROID_OPTION_ICON_FOREGROUND);
		print_verbose("Loading adaptive foreground icon from " + path);
		Ref<Image> icon;
		if (!path.is_empty()) {
			icon = load(path);
		}
		if (needs_fallback(path, icon)) {
			print_verbose("- falling back to using the regular icon");
			return in_main;
		}
		return icon;
	}

	// An image without a default. It stays empty when the option is empty.
	Ref<Image> optional(const char *in_option, const char *in_what) {
		const String path = path_of(in_option);
		Ref<Image> image;
		if (!path.is_empty()) {
			print_verbose(String("Loading ") + in_what + " from " + path);
			image = load(path);
		}
		return image;
	}

	// An XML splash icon is copied by _fix_themes_xml. Other formats fall back to the foreground.
	Ref<Image> splash_icon(const Ref<Image> &in_foreground) {
		const String path = path_of(ANDROID_OPTION_SPLASH_ICON);
		Ref<Image> icon;
		if (path.get_extension() == "xml") {
			return icon;
		}
		print_verbose("Loading splash screen icon from " + path);
		if (!path.is_empty()) {
			icon = load(path);
		}
		if (needs_fallback(path, icon)) {
			print_verbose("- falling back to using the adaptive foreground icon");
			return in_foreground;
		}
		return icon;
	}
};

} // namespace

AndroidLauncherImages EditorExportPlatformAndroid::load_icon_refs(const Ref<EditorExportPreset> &in_preset) {
	IconLoader loader(in_preset, [this](const String &in_path, Error *out_error) { return _load_icon_or_splash_image(in_path, out_error); });
	AndroidLauncherImages images;
	images.main = loader.main_icon();
	images.foreground = loader.foreground(images.main);
	images.background = loader.optional(ANDROID_OPTION_ICON_BACKGROUND, "adaptive background icon");
	images.monochrome = loader.optional(ANDROID_OPTION_ICON_MONOCHROME, "adaptive monochrome icon");
	images.splash_icon = loader.splash_icon(images.foreground);
	// Without a branding image, the Gradle build leaves its theme attribute out and the legacy build uses a transparent image.
	images.splash_branding = loader.optional(ANDROID_OPTION_SPLASH_BRANDING, "splash screen branding image");
	return images;
}

void EditorExportPlatformAndroid::_copy_icons_to_gradle_project(const String &in_export_src_dir, const AndroidLauncherImages &in_images) {
	// An XML splash icon is copied by _fix_themes_xml, so only raster images are written here.
	if (android_image_usable(in_images.splash_icon)) {
		print_verbose("Copying splash screen icon into " + String(ANDROID_SPLASH_ICON_PATH));
		store_webp(in_export_src_dir.path_join(ANDROID_SPLASH_ICON_PATH), in_images.splash_icon);
	}
	if (android_image_usable(in_images.splash_branding)) {
		print_verbose("Copying splash screen branding image into " + String(ANDROID_SPLASH_BRANDING_PATH));
		store_webp(in_export_src_dir.path_join(ANDROID_SPLASH_BRANDING_PATH), in_images.splash_branding);
	}

	// A layer without an image keeps the file of the export template.
	const IconLayer layers[] = {
		{ AndroidIconKind::MAIN, in_images.main, "launcher icon" },
		{ AndroidIconKind::FOREGROUND, in_images.foreground, "launcher adaptive icon p_foreground" },
		{ AndroidIconKind::BACKGROUND, in_images.background, "launcher adaptive icon p_background" },
		{ AndroidIconKind::MONOCHROME, in_images.monochrome, "launcher adaptive icon p_monochrome" },
	};
	Vector<AndroidIconSlot> slots[std::size(layers)];
	for (size_t i = 0; i < std::size(layers); i++) {
		slots[i] = android_icon_slots(layers[i].kind);
	}
	for (int density = 0; density < slots[0].size(); density++) {
		for (size_t i = 0; i < std::size(layers); i++) {
			const AndroidIconSlot &slot = slots[i][density];
			if (!android_image_usable(layers[i].image)) {
				continue;
			}
			print_verbose(vformat("Processing %s for dimension %d into %s", layers[i].label, slot.dimensions, slot.path));
			store_file_at_path(in_export_src_dir.path_join(slot.path), android_render_icon(layers[i].image, slot.dimensions));
		}
	}

	store_string_at_path(in_export_src_dir.path_join(ANDROID_ICON_XML_PATH), android_icon_xml(android_image_usable(in_images.monochrome)));
}
