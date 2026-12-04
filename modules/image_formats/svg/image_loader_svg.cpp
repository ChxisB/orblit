/**************************************************************************/
/*  image_loader_svg.cpp                                                  */

#include "image_loader_svg.h"

#include "core/variant/variant.h"

#include <thorvg.h>

#include <memory>

HashMap<Color, Color> ImageLoaderSVG::forced_color_map = HashMap<Color, Color>();

void ImageLoaderSVG::set_forced_color_map(const HashMap<Color, Color> &in_color_map) {
	forced_color_map = in_color_map;
}

void ImageLoaderSVG::_replace_color_property(const HashMap<Color, Color> &in_color_map, const String &in_prefix, String &out_string) {
	// Replace colors in the SVG based on what is passed in `in_color_map`.
	// Used to change the colors of editor icons based on the used theme.
	// The strings being replaced are typically of the form:
	//   fill="#5abbef"
	// But can also be 3-letter codes, include alpha, be "none" or a named color
	// string ("blue"). So we convert to Orblit Color to compare with `in_color_map`.

	const int prefix_len = in_prefix.length();
	int pos = out_string.find(in_prefix);
	while (pos != -1) {
		pos += prefix_len; // Skip prefix.
		int end_pos = out_string.find_char('"', pos);
		RETURN_IF_MSG(end_pos == -1, vformat("Malformed SVG string after property \"%s\".", in_prefix));
		const String color_code = out_string.substr(pos, end_pos - pos);
		if (color_code != "none" && !color_code.begins_with("url(")) {
			const Color color = Color(color_code); // Handles both HTML codes and named colors.
			if (in_color_map.has(color)) {
				out_string = out_string.left(pos) + "#" + in_color_map[color].to_html(false) + out_string.substr(end_pos);
			}
		}
		// Search for other occurrences.
		pos = out_string.find(in_prefix, pos);
	}
}

Ref<Image> ImageLoaderSVG::load_mem_svg(const uint8_t *in_svg, int in_size_arg, float in_scale) {
	Ref<Image> img;
	img.instantiate();

	Error err = create_image_from_utf8_buffer(img, in_svg, in_size_arg, in_scale, false);
	RETURN_VALUE_IF_MSG(err != OK, Ref<Image>(), vformat("ImageLoaderSVG: Failed to create SVG from buffer, error code %d.", err));

	return img;
}

Error ImageLoaderSVG::create_image_from_utf8_buffer(Ref<Image> in_image_arg, const uint8_t *in_buffer_arg, int in_buffer_size, float in_scale, bool in_upsample) {
	RETURN_VALUE_IF_MSG(Math::is_zero_approx(in_scale), ERR_INVALID_PARAMETER, "ImageLoaderSVG: Can't load SVG with a scale of 0.");

	tvg::Picture *picture = tvg::Picture::gen();

	tvg::Result result = picture->load((const char *)in_buffer_arg, in_buffer_size, "svg", nullptr, true);
	if (result != tvg::Result::Success) {
		tvg::Paint::rel(picture);
		return ERR_INVALID_DATA;
	}
	float fw, fh;
	picture->size(&fw, &fh);

	uint32_t width = MAX(1, std::round(fw * in_scale));
	uint32_t height = MAX(1, std::round(fh * in_scale));

	const uint32_t max_dimension = 16384;
	if (width > max_dimension || height > max_dimension) {
		PRINT_WARNING(vformat(
				String::utf8("ImageLoaderSVG: Target canvas dimensions %d×%d (with scale %.2f) exceed the max supported dimensions %d×%d. The target canvas will be scaled down."),
				width, height, in_scale, max_dimension, max_dimension));
		width = MIN(width, max_dimension);
		height = MIN(height, max_dimension);
	}

	picture->size(width, height);

	std::unique_ptr<tvg::SwCanvas> sw_canvas(tvg::SwCanvas::gen());
	Vector<uint8_t> buffer;
	buffer.resize(sizeof(uint32_t) * width * height);

	tvg::Result res = sw_canvas->target((uint32_t *)buffer.ptrw(), width, width, height, tvg::ColorSpace::ABGR8888S);
	if (res != tvg::Result::Success) {
		tvg::Paint::rel(picture);
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("ImageLoaderSVG: Couldn't set target on ThorVG canvas, error code %d.", res));
	}

	res = sw_canvas->add(picture);
	if (res != tvg::Result::Success) {
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("ImageLoaderSVG: Couldn't insert ThorVG picture on canvas, error code %d.", res));
	}

	res = sw_canvas->draw(true);
	if (res != tvg::Result::Success) {
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("ImageLoaderSVG: Couldn't draw ThorVG pictures on canvas, error code %d.", res));
	}

	res = sw_canvas->sync();
	if (res != tvg::Result::Success) {
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("ImageLoaderSVG: Couldn't sync ThorVG canvas, error code %d.", res));
	}

	in_image_arg->set_data(width, height, false, Image::FORMAT_RGBA8, buffer);

	return OK;
}

Error ImageLoaderSVG::create_image_from_utf8_buffer(Ref<Image> in_image_arg, const PackedByteArray &in_buffer_arg, float in_scale, bool in_upsample) {
	return create_image_from_utf8_buffer(in_image_arg, in_buffer_arg.ptr(), in_buffer_arg.size(), in_scale, in_upsample);
}

Error ImageLoaderSVG::create_image_from_string(Ref<Image> in_image_arg, String in_string_arg, float in_scale, bool in_upsample, const HashMap<Color, Color> &in_color_map) {
	if (in_color_map.size()) {
		_replace_color_property(in_color_map, "stop-color=\"", in_string_arg);
		_replace_color_property(in_color_map, "fill=\"", in_string_arg);
		_replace_color_property(in_color_map, "stroke=\"", in_string_arg);
	}

	PackedByteArray bytes = in_string_arg.to_utf8_buffer();

	return create_image_from_utf8_buffer(in_image_arg, bytes, in_scale, in_upsample);
}

void ImageLoaderSVG::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("svg");
}

Error ImageLoaderSVG::load_image(Ref<Image> in_image_arg, Ref<FileAccess> in_fileaccess, BitField<ImageFormatLoader::LoaderFlags> in_flags_arg, float in_scale) {
	const uint64_t len = in_fileaccess->get_length() - in_fileaccess->get_position();
	Vector<uint8_t> buffer;
	buffer.resize(len);
	in_fileaccess->get_buffer(buffer.ptrw(), buffer.size());

	String svg;
	RETURN_IF_ERROR(svg.append_utf8((const char *)buffer.ptr(), buffer.size()));

	if (in_flags_arg & FLAG_CONVERT_COLORS) {
		RETURN_IF_ERROR(create_image_from_string(in_image_arg, svg, in_scale, false, forced_color_map));
	} else {
		RETURN_IF_ERROR(create_image_from_string(in_image_arg, svg, in_scale, false, HashMap<Color, Color>()));
	}

	if (in_image_arg->is_empty()) {
		return ERR_INVALID_DATA;
	}

	if (in_flags_arg & FLAG_FORCE_LINEAR) {
		in_image_arg->srgb_to_linear();
	}
	return OK;
}

ImageLoaderSVG::ImageLoaderSVG() {
	Image::_svg_scalable_mem_loader_func = load_mem_svg;
}
