/**************************************************************************/
/*  gltf_spec_gloss_convert.cpp                                           */

#include "gltf_spec_gloss_convert.h"

#include "gltf_document.h"

#include "scene/resources/image_texture.h"

namespace gltf_spec_gloss {

// How much specular light a non-metal reflects.
static const float DIELECTRIC = 0.04f;

// Perceived brightness, with the BT.601 weights.
static float brightness(const Color &in_color) {
	const Color weights(GLTFDocument::R_BRIGHTNESS_COEFF, GLTFDocument::G_BRIGHTNESS_COEFF, GLTFDocument::B_BRIGHTNESS_COEFF);
	const Color weighted = weights * (in_color * in_color);
	return Math::sqrt(weighted.r + weighted.g + weighted.b);
}

// The metallic value that reproduces the given diffuse and specular brightness.
static float metallic_from(float in_diffuse, float in_specular, float in_specular_left) {
	if (in_specular <= DIELECTRIC) {
		return 0.0f;
	}
	const float a = DIELECTRIC;
	const float b = in_diffuse * in_specular_left / (1.0f - DIELECTRIC) + in_specular - 2.0f * DIELECTRIC;
	const float c = DIELECTRIC - in_specular;
	const float discriminant = b * b - 4.0f * a * c;
	return CLAMP((-b + Math::sqrt(discriminant)) / (2.0f * a), 0.0f, 1.0f);
}

// One pixel of the metallic workflow, both colors in linear space.
static void to_base_color(const Color &in_specular, const Color &in_diffuse, Color &out_base_color, float &out_metallic) {
	const float specular_left = 1.0f - MAX(MAX(in_specular.r, in_specular.g), in_specular.b);
	out_metallic = metallic_from(brightness(in_diffuse), brightness(in_specular), specular_left);
	const float dielectric_left = 1.0f - out_metallic;
	const Color from_diffuse = in_diffuse * (specular_left / (1.0f - DIELECTRIC) / MAX(dielectric_left, CMP_EPSILON));
	const Color from_specular = (in_specular - (Color(DIELECTRIC, DIELECTRIC, DIELECTRIC) * dielectric_left)) * (1.0f / MAX(out_metallic, CMP_EPSILON));
	const float blend = out_metallic * out_metallic;
	out_base_color.r = Math::lerp(from_diffuse.r, from_specular.r, blend);
	out_base_color.g = Math::lerp(from_diffuse.g, from_specular.g, blend);
	out_base_color.b = Math::lerp(from_diffuse.b, from_specular.b, blend);
	out_base_color.a = in_diffuse.a;
	out_base_color = out_base_color.clamp();
}

// Which of the two converted maps hold anything other than the default.
struct UsedMaps {
	bool roughness = false;
	bool metallic = false;
};

// Writes base colors over the diffuse image, and roughness in green and metallic
// in blue of out_rough_metal.
static UsedMaps convert_pixels(GLTFSpecGloss &in_factors, Image &io_diffuse, const Image &in_spec_gloss, Image &out_rough_metal) {
	const Color specular_factor = in_factors.get_specular_factor();
	const float gloss_factor = in_factors.get_gloss_factor();
	UsedMaps used;
	for (int y = 0; y < in_spec_gloss.get_height(); y++) {
		for (int x = 0; x < in_spec_gloss.get_width(); x++) {
			const Color pixel = in_spec_gloss.get_pixel(x, y).srgb_to_linear();
			Color specular(pixel.r, pixel.g, pixel.b);
			specular *= specular_factor;
			const Color diffuse = io_diffuse.get_pixel(x, y).srgb_to_linear();
			Color base_color;
			float metallic = 0.0f;
			to_base_color(specular, diffuse, base_color, metallic);
			used.roughness = used.roughness || !Math::is_equal_approx(pixel.a, 1.0f);
			used.metallic = used.metallic || !Math::is_zero_approx(metallic);
			const float gloss = pixel.a * gloss_factor;
			out_rough_metal.set_pixel(x, y, Color(1.0f, 1.0f - gloss, metallic));
			io_diffuse.set_pixel(x, y, base_color.linear_to_srgb());
		}
	}
	return used;
}

} // namespace gltf_spec_gloss

void gltf_spec_gloss_to_rough_metal(const Ref<GLTFSpecGloss> &in_spec_gloss, const Ref<BaseMaterial3D> &in_material) {
	if (in_spec_gloss.is_null() || in_material.is_null()) {
		return;
	}
	const Ref<Image> spec_gloss = in_spec_gloss->get_spec_gloss_img();
	const Ref<Image> diffuse = in_spec_gloss->get_diffuse_img();
	if (spec_gloss.is_null() || diffuse.is_null()) {
		return;
	}
	in_material->set_roughness(1.0f);
	in_material->set_metallic(1.0f);
	const Ref<Image> rough_metal = Image::create_empty(spec_gloss->get_width(), spec_gloss->get_height(), false, Image::FORMAT_RGBA8);
	spec_gloss->decompress();
	diffuse->decompress();
	diffuse->resize(spec_gloss->get_width(), spec_gloss->get_height(), Image::INTERPOLATE_LANCZOS);
	spec_gloss->resize(diffuse->get_width(), diffuse->get_height(), Image::INTERPOLATE_LANCZOS);
	const gltf_spec_gloss::UsedMaps used = gltf_spec_gloss::convert_pixels(**in_spec_gloss, **diffuse, **spec_gloss, **rough_metal);

	rough_metal->generate_mipmaps();
	diffuse->generate_mipmaps();
	in_material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, ImageTexture::create_from_image(diffuse));
	const Ref<ImageTexture> rough_metal_texture = ImageTexture::create_from_image(rough_metal);
	if (used.roughness) {
		in_material->set_texture(BaseMaterial3D::TEXTURE_ROUGHNESS, rough_metal_texture);
		in_material->set_roughness_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_GREEN);
	}
	if (used.metallic) {
		in_material->set_texture(BaseMaterial3D::TEXTURE_METALLIC, rough_metal_texture);
		in_material->set_metallic_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_BLUE);
	}
}
