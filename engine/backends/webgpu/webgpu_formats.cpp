/**************************************************************************/
/*  webgpu_formats.cpp                                                    */
/**************************************************************************/

#include "engine/backends/webgpu/webgpu_formats.h"

using RDC = RenderingDeviceCommons;

namespace WebGPU {

bool texture_format_from_data(RDC::DataFormat p_format, Format &r_format) {
	switch (p_format) {
		case RDC::DATA_FORMAT_R8_UNORM:
			r_format = Format::R8_UNORM;
			return true;
		case RDC::DATA_FORMAT_R8_SNORM:
			r_format = Format::R8_SNORM;
			return true;
		case RDC::DATA_FORMAT_R8_UINT:
			r_format = Format::R8_UINT;
			return true;
		case RDC::DATA_FORMAT_R8_SINT:
			r_format = Format::R8_SINT;
			return true;
		case RDC::DATA_FORMAT_R8G8_UNORM:
			r_format = Format::RG8_UNORM;
			return true;
		case RDC::DATA_FORMAT_R8G8_SNORM:
			r_format = Format::RG8_SNORM;
			return true;
		case RDC::DATA_FORMAT_R8G8_UINT:
			r_format = Format::RG8_UINT;
			return true;
		case RDC::DATA_FORMAT_R8G8_SINT:
			r_format = Format::RG8_SINT;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_UNORM:
			r_format = Format::RGBA8_UNORM;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_SRGB:
			r_format = Format::RGBA8_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_SNORM:
			r_format = Format::RGBA8_SNORM;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_UINT:
			r_format = Format::RGBA8_UINT;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_SINT:
			r_format = Format::RGBA8_SINT;
			return true;
		case RDC::DATA_FORMAT_B8G8R8A8_UNORM:
			r_format = Format::BGRA8_UNORM;
			return true;
		case RDC::DATA_FORMAT_B8G8R8A8_SRGB:
			r_format = Format::BGRA8_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_A8B8G8R8_UNORM_PACK32:
			r_format = Format::RGBA8_UNORM;
			return true;
		case RDC::DATA_FORMAT_A8B8G8R8_SRGB_PACK32:
			r_format = Format::RGBA8_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_A8B8G8R8_SNORM_PACK32:
			r_format = Format::RGBA8_SNORM;
			return true;
		case RDC::DATA_FORMAT_A8B8G8R8_UINT_PACK32:
			r_format = Format::RGBA8_UINT;
			return true;
		case RDC::DATA_FORMAT_A8B8G8R8_SINT_PACK32:
			r_format = Format::RGBA8_SINT;
			return true;
		case RDC::DATA_FORMAT_A2B10G10R10_UNORM_PACK32:
			r_format = Format::RGB10A2_UNORM;
			return true;
		case RDC::DATA_FORMAT_A2B10G10R10_UINT_PACK32:
			r_format = Format::RGB10A2_UINT;
			return true;
		case RDC::DATA_FORMAT_R16_UNORM:
			r_format = Format::R16_UNORM;
			return true;
		case RDC::DATA_FORMAT_R16_SNORM:
			r_format = Format::R16_SNORM;
			return true;
		case RDC::DATA_FORMAT_R16_UINT:
			r_format = Format::R16_UINT;
			return true;
		case RDC::DATA_FORMAT_R16_SINT:
			r_format = Format::R16_SINT;
			return true;
		case RDC::DATA_FORMAT_R16_SFLOAT:
			r_format = Format::R16_FLOAT;
			return true;
		case RDC::DATA_FORMAT_R16G16_UNORM:
			r_format = Format::RG16_UNORM;
			return true;
		case RDC::DATA_FORMAT_R16G16_SNORM:
			r_format = Format::RG16_SNORM;
			return true;
		case RDC::DATA_FORMAT_R16G16_UINT:
			r_format = Format::RG16_UINT;
			return true;
		case RDC::DATA_FORMAT_R16G16_SINT:
			r_format = Format::RG16_SINT;
			return true;
		case RDC::DATA_FORMAT_R16G16_SFLOAT:
			r_format = Format::RG16_FLOAT;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_UNORM:
			r_format = Format::RGBA16_UNORM;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_SNORM:
			r_format = Format::RGBA16_SNORM;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_UINT:
			r_format = Format::RGBA16_UINT;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_SINT:
			r_format = Format::RGBA16_SINT;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_SFLOAT:
			r_format = Format::RGBA16_FLOAT;
			return true;
		case RDC::DATA_FORMAT_R32_UINT:
			r_format = Format::R32_UINT;
			return true;
		case RDC::DATA_FORMAT_R32_SINT:
			r_format = Format::R32_SINT;
			return true;
		case RDC::DATA_FORMAT_R32_SFLOAT:
			r_format = Format::R32_FLOAT;
			return true;
		case RDC::DATA_FORMAT_R32G32_UINT:
			r_format = Format::RG32_UINT;
			return true;
		case RDC::DATA_FORMAT_R32G32_SINT:
			r_format = Format::RG32_SINT;
			return true;
		case RDC::DATA_FORMAT_R32G32_SFLOAT:
			r_format = Format::RG32_FLOAT;
			return true;
		case RDC::DATA_FORMAT_R32G32B32A32_UINT:
			r_format = Format::RGBA32_UINT;
			return true;
		case RDC::DATA_FORMAT_R32G32B32A32_SINT:
			r_format = Format::RGBA32_SINT;
			return true;
		case RDC::DATA_FORMAT_R32G32B32A32_SFLOAT:
			r_format = Format::RGBA32_FLOAT;
			return true;
		case RDC::DATA_FORMAT_B10G11R11_UFLOAT_PACK32:
			r_format = Format::RG11B10_UFLOAT;
			return true;
		case RDC::DATA_FORMAT_E5B9G9R9_UFLOAT_PACK32:
			r_format = Format::RGB9E5_UFLOAT;
			return true;
		case RDC::DATA_FORMAT_D16_UNORM:
			r_format = Format::DEPTH16_UNORM;
			return true;
		case RDC::DATA_FORMAT_X8_D24_UNORM_PACK32:
			r_format = Format::DEPTH24_PLUS;
			return true;
		case RDC::DATA_FORMAT_D32_SFLOAT:
			r_format = Format::DEPTH32_FLOAT;
			return true;
		case RDC::DATA_FORMAT_S8_UINT:
			r_format = Format::STENCIL8;
			return true;
		case RDC::DATA_FORMAT_D24_UNORM_S8_UINT:
			r_format = Format::DEPTH24_PLUS_STENCIL8;
			return true;
		case RDC::DATA_FORMAT_D32_SFLOAT_S8_UINT:
			r_format = Format::DEPTH32_FLOAT_STENCIL8;
			return true;
		case RDC::DATA_FORMAT_BC1_RGB_UNORM_BLOCK:
			r_format = Format::BC1_RGBA_UNORM;
			return true;
		case RDC::DATA_FORMAT_BC1_RGB_SRGB_BLOCK:
			r_format = Format::BC1_RGBA_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_BC1_RGBA_UNORM_BLOCK:
			r_format = Format::BC1_RGBA_UNORM;
			return true;
		case RDC::DATA_FORMAT_BC1_RGBA_SRGB_BLOCK:
			r_format = Format::BC1_RGBA_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_BC2_UNORM_BLOCK:
			r_format = Format::BC2_RGBA_UNORM;
			return true;
		case RDC::DATA_FORMAT_BC2_SRGB_BLOCK:
			r_format = Format::BC2_RGBA_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_BC3_UNORM_BLOCK:
			r_format = Format::BC3_RGBA_UNORM;
			return true;
		case RDC::DATA_FORMAT_BC3_SRGB_BLOCK:
			r_format = Format::BC3_RGBA_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_BC4_UNORM_BLOCK:
			r_format = Format::BC4_R_UNORM;
			return true;
		case RDC::DATA_FORMAT_BC4_SNORM_BLOCK:
			r_format = Format::BC4_R_SNORM;
			return true;
		case RDC::DATA_FORMAT_BC5_UNORM_BLOCK:
			r_format = Format::BC5_RG_UNORM;
			return true;
		case RDC::DATA_FORMAT_BC5_SNORM_BLOCK:
			r_format = Format::BC5_RG_SNORM;
			return true;
		case RDC::DATA_FORMAT_BC6H_UFLOAT_BLOCK:
			r_format = Format::BC6H_RGB_UFLOAT;
			return true;
		case RDC::DATA_FORMAT_BC6H_SFLOAT_BLOCK:
			r_format = Format::BC6H_RGB_FLOAT;
			return true;
		case RDC::DATA_FORMAT_BC7_UNORM_BLOCK:
			r_format = Format::BC7_RGBA_UNORM;
			return true;
		case RDC::DATA_FORMAT_BC7_SRGB_BLOCK:
			r_format = Format::BC7_RGBA_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK:
			r_format = Format::ETC2_RGB8_UNORM;
			return true;
		case RDC::DATA_FORMAT_ETC2_R8G8B8_SRGB_BLOCK:
			r_format = Format::ETC2_RGB8_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK:
			r_format = Format::ETC2_RGB8A1_UNORM;
			return true;
		case RDC::DATA_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK:
			r_format = Format::ETC2_RGB8A1_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK:
			r_format = Format::ETC2_RGBA8_UNORM;
			return true;
		case RDC::DATA_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK:
			r_format = Format::ETC2_RGBA8_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_EAC_R11_UNORM_BLOCK:
			r_format = Format::EAC_R11_UNORM;
			return true;
		case RDC::DATA_FORMAT_EAC_R11_SNORM_BLOCK:
			r_format = Format::EAC_R11_SNORM;
			return true;
		case RDC::DATA_FORMAT_EAC_R11G11_UNORM_BLOCK:
			r_format = Format::EAC_RG11_UNORM;
			return true;
		case RDC::DATA_FORMAT_EAC_R11G11_SNORM_BLOCK:
			r_format = Format::EAC_RG11_SNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_4x4_UNORM_BLOCK:
			r_format = Format::ASTC_4X4_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_4x4_SRGB_BLOCK:
			r_format = Format::ASTC_4X4_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_5x4_UNORM_BLOCK:
			r_format = Format::ASTC_5X4_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_5x4_SRGB_BLOCK:
			r_format = Format::ASTC_5X4_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_5x5_UNORM_BLOCK:
			r_format = Format::ASTC_5X5_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_5x5_SRGB_BLOCK:
			r_format = Format::ASTC_5X5_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_6x5_UNORM_BLOCK:
			r_format = Format::ASTC_6X5_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_6x5_SRGB_BLOCK:
			r_format = Format::ASTC_6X5_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_6x6_UNORM_BLOCK:
			r_format = Format::ASTC_6X6_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_6x6_SRGB_BLOCK:
			r_format = Format::ASTC_6X6_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_8x5_UNORM_BLOCK:
			r_format = Format::ASTC_8X5_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_8x5_SRGB_BLOCK:
			r_format = Format::ASTC_8X5_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_8x6_UNORM_BLOCK:
			r_format = Format::ASTC_8X6_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_8x6_SRGB_BLOCK:
			r_format = Format::ASTC_8X6_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_8x8_UNORM_BLOCK:
			r_format = Format::ASTC_8X8_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_8x8_SRGB_BLOCK:
			r_format = Format::ASTC_8X8_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_10x5_UNORM_BLOCK:
			r_format = Format::ASTC_10X5_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_10x5_SRGB_BLOCK:
			r_format = Format::ASTC_10X5_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_10x6_UNORM_BLOCK:
			r_format = Format::ASTC_10X6_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_10x6_SRGB_BLOCK:
			r_format = Format::ASTC_10X6_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_10x8_UNORM_BLOCK:
			r_format = Format::ASTC_10X8_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_10x8_SRGB_BLOCK:
			r_format = Format::ASTC_10X8_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_10x10_UNORM_BLOCK:
			r_format = Format::ASTC_10X10_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_10x10_SRGB_BLOCK:
			r_format = Format::ASTC_10X10_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_12x10_UNORM_BLOCK:
			r_format = Format::ASTC_12X10_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_12x10_SRGB_BLOCK:
			r_format = Format::ASTC_12X10_UNORM_SRGB;
			return true;
		case RDC::DATA_FORMAT_ASTC_12x12_UNORM_BLOCK:
			r_format = Format::ASTC_12X12_UNORM;
			return true;
		case RDC::DATA_FORMAT_ASTC_12x12_SRGB_BLOCK:
			r_format = Format::ASTC_12X12_UNORM_SRGB;
			return true;
		default:
			return false;
	}
}

bool vertex_format_from_data(RDC::DataFormat p_format, VertexFormat &r_format) {
	switch (p_format) {
		case RDC::DATA_FORMAT_R8G8_UINT:
			r_format = VertexFormat::UINT8X2;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_UINT:
			r_format = VertexFormat::UINT8X4;
			return true;
		case RDC::DATA_FORMAT_R8G8_SINT:
			r_format = VertexFormat::SINT8X2;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_SINT:
			r_format = VertexFormat::SINT8X4;
			return true;
		case RDC::DATA_FORMAT_R8G8_UNORM:
			r_format = VertexFormat::UNORM8X2;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_UNORM:
			r_format = VertexFormat::UNORM8X4;
			return true;
		case RDC::DATA_FORMAT_R8G8_SNORM:
			r_format = VertexFormat::SNORM8X2;
			return true;
		case RDC::DATA_FORMAT_R8G8B8A8_SNORM:
			r_format = VertexFormat::SNORM8X4;
			return true;
		case RDC::DATA_FORMAT_R16G16_UINT:
			r_format = VertexFormat::UINT16X2;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_UINT:
			r_format = VertexFormat::UINT16X4;
			return true;
		case RDC::DATA_FORMAT_R16G16_SINT:
			r_format = VertexFormat::SINT16X2;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_SINT:
			r_format = VertexFormat::SINT16X4;
			return true;
		case RDC::DATA_FORMAT_R16G16_UNORM:
			r_format = VertexFormat::UNORM16X2;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_UNORM:
			r_format = VertexFormat::UNORM16X4;
			return true;
		case RDC::DATA_FORMAT_R16G16_SNORM:
			r_format = VertexFormat::SNORM16X2;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_SNORM:
			r_format = VertexFormat::SNORM16X4;
			return true;
		case RDC::DATA_FORMAT_R16G16_SFLOAT:
			r_format = VertexFormat::FLOAT16X2;
			return true;
		case RDC::DATA_FORMAT_R16G16B16A16_SFLOAT:
			r_format = VertexFormat::FLOAT16X4;
			return true;
		case RDC::DATA_FORMAT_R32_SFLOAT:
			r_format = VertexFormat::FLOAT32;
			return true;
		case RDC::DATA_FORMAT_R32G32_SFLOAT:
			r_format = VertexFormat::FLOAT32X2;
			return true;
		case RDC::DATA_FORMAT_R32G32B32_SFLOAT:
			r_format = VertexFormat::FLOAT32X3;
			return true;
		case RDC::DATA_FORMAT_R32G32B32A32_SFLOAT:
			r_format = VertexFormat::FLOAT32X4;
			return true;
		case RDC::DATA_FORMAT_R32_UINT:
			r_format = VertexFormat::UINT32;
			return true;
		case RDC::DATA_FORMAT_R32G32_UINT:
			r_format = VertexFormat::UINT32X2;
			return true;
		case RDC::DATA_FORMAT_R32G32B32_UINT:
			r_format = VertexFormat::UINT32X3;
			return true;
		case RDC::DATA_FORMAT_R32G32B32A32_UINT:
			r_format = VertexFormat::UINT32X4;
			return true;
		case RDC::DATA_FORMAT_R32_SINT:
			r_format = VertexFormat::SINT32;
			return true;
		case RDC::DATA_FORMAT_R32G32_SINT:
			r_format = VertexFormat::SINT32X2;
			return true;
		case RDC::DATA_FORMAT_R32G32B32_SINT:
			r_format = VertexFormat::SINT32X3;
			return true;
		case RDC::DATA_FORMAT_R32G32B32A32_SINT:
			r_format = VertexFormat::SINT32X4;
			return true;
		case RDC::DATA_FORMAT_A2B10G10R10_UNORM_PACK32:
			r_format = VertexFormat::UNORM10_10_10_2;
			return true;
		default:
			return false;
	}
}

const char *format_feature(Format p_format) {
	switch (p_format) {
		case Format::DEPTH32_FLOAT_STENCIL8:
			return "depth32float-stencil8";
		case Format::R16_UNORM:
		case Format::R16_SNORM:
		case Format::RG16_UNORM:
		case Format::RG16_SNORM:
		case Format::RGBA16_UNORM:
		case Format::RGBA16_SNORM:
			return "texture-formats-tier1";
		default:
			break;
	}
	const uint32_t index = static_cast<uint32_t>(p_format);
	if (index >= static_cast<uint32_t>(Format::BC1_RGBA_UNORM) && index < static_cast<uint32_t>(Format::ETC2_RGB8_UNORM)) {
		return "texture-compression-bc";
	}
	if (index >= static_cast<uint32_t>(Format::ETC2_RGB8_UNORM) && index < static_cast<uint32_t>(Format::ASTC_4X4_UNORM)) {
		return "texture-compression-etc2";
	}
	if (index >= static_cast<uint32_t>(Format::ASTC_4X4_UNORM)) {
		return "texture-compression-astc";
	}
	return nullptr;
}

bool format_has_depth(Format p_format) {
	return p_format == Format::DEPTH16_UNORM || p_format == Format::DEPTH24_PLUS || p_format == Format::DEPTH24_PLUS_STENCIL8 || p_format == Format::DEPTH32_FLOAT || p_format == Format::DEPTH32_FLOAT_STENCIL8;
}

bool format_has_stencil(Format p_format) {
	return p_format == Format::DEPTH24_PLUS_STENCIL8 || p_format == Format::DEPTH32_FLOAT_STENCIL8 || p_format == Format::STENCIL8;
}

ViewAspect sampled_aspect(Format p_format) {
	return format_has_depth(p_format) && format_has_stencil(p_format) ? ViewAspect::DEPTH_ONLY : ViewAspect::ALL;
}

bool format_is_renderable(Format p_format) {
	switch (p_format) {
		case Format::RGBA8_UNORM:
		case Format::RGBA8_UNORM_SRGB:
		case Format::BGRA8_UNORM:
		case Format::BGRA8_UNORM_SRGB:
		case Format::R8_UNORM:
		case Format::R8_UINT:
		case Format::R8_SINT:
		case Format::RG8_UNORM:
		case Format::RG8_UINT:
		case Format::RG8_SINT:
		case Format::RGBA8_UINT:
		case Format::RGBA8_SINT:
		case Format::R16_UINT:
		case Format::R16_SINT:
		case Format::R16_FLOAT:
		case Format::RG16_UINT:
		case Format::RG16_SINT:
		case Format::RG16_FLOAT:
		case Format::RGBA16_UINT:
		case Format::RGBA16_SINT:
		case Format::RGBA16_FLOAT:
		case Format::R32_UINT:
		case Format::R32_SINT:
		case Format::R32_FLOAT:
		case Format::RG32_UINT:
		case Format::RG32_SINT:
		case Format::RG32_FLOAT:
		case Format::RGBA32_UINT:
		case Format::RGBA32_SINT:
		case Format::RGBA32_FLOAT:
		case Format::RGB10A2_UNORM:
		case Format::RGB10A2_UINT:
			return true;
		default:
			return false;
	}
}

namespace {

bool format_is_integer(Format p_format) {
	switch (p_format) {
		case Format::R32_UINT:
		case Format::RGBA32_UINT:
		case Format::R8_UINT:
		case Format::R8_SINT:
		case Format::RG8_UINT:
		case Format::RG8_SINT:
		case Format::RGBA8_UINT:
		case Format::RGBA8_SINT:
		case Format::R16_UINT:
		case Format::R16_SINT:
		case Format::RG16_UINT:
		case Format::RG16_SINT:
		case Format::RGBA16_UINT:
		case Format::RGBA16_SINT:
		case Format::R32_SINT:
		case Format::RG32_UINT:
		case Format::RG32_SINT:
		case Format::RGBA32_SINT:
		case Format::RGB10A2_UINT:
			return true;
		default:
			return false;
	}
}

} //namespace

bool format_is_filterable(Format p_format) {
	switch (p_format) {
		case Format::R32_FLOAT:
		case Format::RG32_FLOAT:
		case Format::RGBA32_FLOAT:
			return device_has_feature("float32-filterable");
		default:
			break;
	}
	return !format_has_depth(p_format) && !format_has_stencil(p_format) && !format_is_integer(p_format);
}

bool format_is_storage(Format p_format) {
	switch (p_format) {
		case Format::RGBA8_UNORM:
		case Format::RGBA8_SNORM:
		case Format::RGBA8_UINT:
		case Format::RGBA8_SINT:
		case Format::RGBA16_UINT:
		case Format::RGBA16_SINT:
		case Format::RGBA16_FLOAT:
		case Format::R32_UINT:
		case Format::R32_SINT:
		case Format::R32_FLOAT:
		case Format::RG32_UINT:
		case Format::RG32_SINT:
		case Format::RG32_FLOAT:
		case Format::RGBA32_UINT:
		case Format::RGBA32_SINT:
		case Format::RGBA32_FLOAT:
			return true;
		default:
			return false;
	}
}

} //namespace WebGPU
