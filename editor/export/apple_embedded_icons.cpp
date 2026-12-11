/**************************************************************************/
/*  apple_embedded_icons.cpp                                              */

#include "core/io/file_access.h"
#include "editor/export/apple_embedded_template.h"
#include "editor/export/editor_export_platform_apple_embedded.h"

// The app icon set of the asset catalog: one image per slot and look, listed in
// Contents.json.

// Composites in_src over the middle of in_dst, turned a quarter turn if in_rot.
void EditorExportPlatformAppleEmbedded::_blend_and_rotate(Ref<Image> &in_dst, Ref<Image> &in_src, bool in_rot) {
	RETURN_IF(in_dst.is_null());
	RETURN_IF(in_src.is_null());

	const Size2i canvas = in_dst->get_size();
	const Size2i drawn = in_rot ? Size2i(in_src->get_height(), in_src->get_width()) : in_src->get_size();
	const Point2i origin = (canvas - drawn) / 2;

	// A source larger than the canvas is cropped on every side.
	const Point2i first(MAX(0, -origin.x), MAX(0, -origin.y));
	const Point2i end(MIN(drawn.x, canvas.x - origin.x), MIN(drawn.y, canvas.y - origin.y));
	for (int y = first.y; y < end.y; y++) {
		for (int x = first.x; x < end.x; x++) {
			const Color top = in_rot ? in_src->get_pixel(in_src->get_width() - y - 1, x) : in_src->get_pixel(x, y);
			const Point2i at = origin + Point2i(x, y);
			Color under = in_dst->get_pixelv(at);
			const double uncovered = 1.0 - top.a;
			under.r = top.a * top.r + under.a * uncovered * under.r;
			under.g = top.a * top.g + under.a * uncovered * under.g;
			under.b = top.a * top.b + under.a * uncovered * under.b;
			under.a = top.a + under.a * uncovered;
			in_dst->set_pixelv(at, under);
		}
	}
}

Error EditorExportPlatformAppleEmbedded::_write_icon(const Ref<EditorExportPreset> &in_preset, const AppleIcon &in_icon, const AppleIconSource &in_source, const String &in_target) {
	Error err = OK;
	Ref<Image> image = _load_icon_or_splash_image(in_source.path, &err);
	if (err != OK || image.is_null() || image->is_empty()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat("Invalid icon (%s): '%s'.", in_icon.preset_key, in_source.path));
		return ERR_UNCONFIGURED;
	}

	const int side = String(in_icon.actual_size_side).to_int();
	const Vector2i size(side, side);
	const Image::Interpolation filter = Image::Interpolation(in_preset->get("application/icon_interpolation").operator int());

	if (in_icon.force_opaque && image->detect_alpha() != Image::ALPHA_NONE) {
		if (in_source.is_slot_icon) {
			add_message(EXPORT_MESSAGE_WARNING, TTR("Export Icons"), vformat("Icon (%s) must be opaque.", in_icon.preset_key));
		}
		image->resize(side, side, filter);
		Ref<Image> flat = Image::create_empty(side, side, false, Image::FORMAT_RGBA8);
		flat->fill(get_project_setting(in_preset, "application/boot_splash/bg_color"));
		_blend_and_rotate(flat, image, false);
		err = flat->save_png(in_target);
	} else if (in_source.is_project_icon) {
		image->resize(side, side, filter);
		err = image->save_png(in_target);
	} else if (image->get_size() != size) {
		if (in_source.is_slot_icon) {
			add_message(EXPORT_MESSAGE_WARNING, TTR("Export Icons"), vformat("Icon (%s): '%s' has incorrect size %s and was automatically resized to %s.", in_icon.preset_key, in_source.path, image->get_size(), size));
		}
		image->resize(side, side, filter);
		err = image->save_png(in_target);
	} else if (!in_source.path.ends_with(".png")) {
		err = image->save_png(in_target);
	} else {
		err = DirAccess::open(in_target.get_base_dir())->copy(in_source.path, in_target);
	}

	if (err) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat("Failed to export icon (%s): '%s'.", in_icon.preset_key, in_source.path));
	}
	return err;
}

Error EditorExportPlatformAppleEmbedded::_export_icons(const Ref<EditorExportPreset> &in_preset, const String &in_iconset_dir) {
	if (DirAccess::open(in_iconset_dir).is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat(TTR("Could not open a directory at path \"%s\"."), in_iconset_dir));
		return ERR_CANT_OPEN;
	}

	Vector<String> entries;
	String sizes;
	for (const AppleIcon &icon : get_icon_infos()) {
		for (const AppleIconLook &look : APPLE_ICON_LOOKS) {
			// The slot's own option, else the shared 1024 pixel one, else the
			// project's icon. Only the normal look falls back that far.
			AppleIconSource source = { in_preset->get(String(icon.preset_key) + look.suffix), false, true };
			if (source.path.is_empty()) {
				source = { in_preset->get(String("icons/icon_1024x1024") + look.suffix), false, false };
			}
			if (source.path.is_empty()) {
				if (look.appearance) {
					continue;
				}
				source = { get_project_setting(in_preset, "application/config/icon"), true, false };
			}

			const String file_name = String(icon.export_name) + look.suffix + ".png";
			const Error err = _write_icon(in_preset, icon, source, in_iconset_dir + file_name);
			if (err != OK) {
				return err;
			}
			sizes += String(icon.actual_size_side) + "\n";
			entries.push_back(apple_icon_catalog_entry(icon, look.appearance, get_platform_name(), file_name));
		}
	}

	const String catalog = "{\"images\":[" + String(",").join(entries) + "],\"info\":{\"author\":\"xcode\",\"version\":1}}";
	const String outputs[][2] = { { "Contents.json", catalog }, { "sizes", sizes } };
	for (const String(&output)[2] : outputs) {
		const String path = in_iconset_dir + output[0];
		const Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
		if (file.is_null()) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat(TTR("Could not write to a file at path \"%s\"."), path));
			return ERR_CANT_CREATE;
		}
		file->store_string(output[1]);
	}
	return OK;
}
