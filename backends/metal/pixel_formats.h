/**************************************************************************/
/*  pixel_formats.h                                                       */

#pragma once

/**************************************************************************/
/*                                                                        */
/* Portions of this code were derived from MoltenVK.                      */
/*                                                                        */
/* Copyright (c) 2015-2023 The Brenwill Workshop Ltd.                     */
/* (http://www.brenwill.com)                                              */
/*                                                                        */
/* Licensed under the Apache License, Version 2.0 (the "License");        */
/* you may not use this file except in compliance with the License.       */
/* You may obtain a copy of the License at                                */
/*                                                                        */
/*     http://www.apache.org/licenses/LICENSE-2.0                         */
/*                                                                        */
/* Unless required by applicable law or agreed to in writing, software    */
/* distributed under the License is distributed on an "AS IS" BASIS,      */
/* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or        */
/* implied. See the License for the specific language governing           */
/* permissions and limitations under the License.                         */
/**************************************************************************/

#include "core/typedefs.h"

ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wdeprecated-declarations")

#include "backends/metal/inflection_map.h"
#include "backends/metal/metal_device_properties.h"
#include "systems/rendering/rendering_device_commons.h"

#ifdef __OBJC__
#include <Metal/Metal.h>
#endif
#include <Metal/Metal.hpp>

#include <iterator>

#pragma mark -
#pragma mark Metal format capabilities

typedef enum : uint16_t {

	kMTLFmtCapsNone = 0,
	/*! The format can be used in a shader read operation. */
	kMTLFmtCapsRead = (1 << 0),
	/*! The format can be used in a shader filter operation during sampling. */
	kMTLFmtCapsFilter = (1 << 1),
	/*! The format can be used in a shader write operation. */
	kMTLFmtCapsWrite = (1 << 2),
	/*! The format can be used with atomic operations. */
	kMTLFmtCapsAtomic = (1 << 3),
	/*! The format can be used as a color attachment. */
	kMTLFmtCapsColorAtt = (1 << 4),
	/*! The format can be used as a depth-stencil attachment. */
	kMTLFmtCapsDSAtt = (1 << 5),
	/*! The format can be used with blend operations. */
	kMTLFmtCapsBlend = (1 << 6),
	/*! The format can be used as a destination for multisample antialias (MSAA) data. */
	kMTLFmtCapsMSAA = (1 << 7),
	/*! The format can be used as a resolve attachment. */
	kMTLFmtCapsResolve = (1 << 8),
	kMTLFmtCapsVertex = (1 << 9),

	kMTLFmtCapsRF = (kMTLFmtCapsRead | kMTLFmtCapsFilter),
	kMTLFmtCapsRC = (kMTLFmtCapsRead | kMTLFmtCapsColorAtt),
	kMTLFmtCapsRCB = (kMTLFmtCapsRC | kMTLFmtCapsBlend),
	kMTLFmtCapsRCM = (kMTLFmtCapsRC | kMTLFmtCapsMSAA),
	kMTLFmtCapsRCMB = (kMTLFmtCapsRCM | kMTLFmtCapsBlend),
	kMTLFmtCapsRWC = (kMTLFmtCapsRC | kMTLFmtCapsWrite),
	kMTLFmtCapsRWCB = (kMTLFmtCapsRWC | kMTLFmtCapsBlend),
	kMTLFmtCapsRWCM = (kMTLFmtCapsRWC | kMTLFmtCapsMSAA),
	kMTLFmtCapsRWCMB = (kMTLFmtCapsRWCM | kMTLFmtCapsBlend),
	kMTLFmtCapsRFCMRB = (kMTLFmtCapsRCMB | kMTLFmtCapsFilter | kMTLFmtCapsResolve),
	kMTLFmtCapsRFWCMB = (kMTLFmtCapsRWCMB | kMTLFmtCapsFilter),
	kMTLFmtCapsAll = (kMTLFmtCapsRFWCMB | kMTLFmtCapsResolve),

	kMTLFmtCapsDRM = (kMTLFmtCapsDSAtt | kMTLFmtCapsRead | kMTLFmtCapsMSAA),
	kMTLFmtCapsDRFM = (kMTLFmtCapsDRM | kMTLFmtCapsFilter),
	kMTLFmtCapsDRMR = (kMTLFmtCapsDRM | kMTLFmtCapsResolve),
	kMTLFmtCapsDRFMR = (kMTLFmtCapsDRFM | kMTLFmtCapsResolve),

	kMTLFmtCapsChromaSubsampling = kMTLFmtCapsRF,
	kMTLFmtCapsMultiPlanar = kMTLFmtCapsChromaSubsampling,
} MTLFmtCaps;

inline MTLFmtCaps operator|(MTLFmtCaps in_left_arg, MTLFmtCaps in_right_arg) {
	return static_cast<MTLFmtCaps>(static_cast<uint32_t>(in_left_arg) | in_right_arg);
}

inline MTLFmtCaps &operator|=(MTLFmtCaps &in_left_arg, MTLFmtCaps in_right_arg) {
	return (in_left_arg = in_left_arg | in_right_arg);
}

#pragma mark -
#pragma mark Metal view classes

enum class MTLViewClass : uint8_t {
	None,
	Color8,
	Color16,
	Color32,
	Color64,
	Color128,
	PVRTC_RGB_2BPP,
	PVRTC_RGB_4BPP,
	PVRTC_RGBA_2BPP,
	PVRTC_RGBA_4BPP,
	EAC_R11,
	EAC_RG11,
	EAC_RGBA8,
	ETC2_RGB8,
	ETC2_RGB8A1,
	ASTC_4x4,
	ASTC_5x4,
	ASTC_5x5,
	ASTC_6x5,
	ASTC_6x6,
	ASTC_8x5,
	ASTC_8x6,
	ASTC_8x8,
	ASTC_10x5,
	ASTC_10x6,
	ASTC_10x8,
	ASTC_10x10,
	ASTC_12x10,
	ASTC_12x12,
	BC1_RGBA,
	BC2_RGBA,
	BC3_RGBA,
	BC4_R,
	BC5_RG,
	BC6H_RGB,
	BC7_RGBA,
	Depth24_Stencil8,
	Depth32_Stencil8,
	BGRA10_XR,
	BGR10_XR
};

#pragma mark -
#pragma mark Format descriptors

/** Enumerates the data type of a format. */
enum class MTLFormatType {
	None, /**< Format type is unknown. */
	ColorHalf, /**< A 16-bit floating point color. */
	ColorFloat, /**< A 32-bit floating point color. */
	ColorInt8, /**< A signed 8-bit integer color. */
	ColorUInt8, /**< An unsigned 8-bit integer color. */
	ColorInt16, /**< A signed 16-bit integer color. */
	ColorUInt16, /**< An unsigned 16-bit integer color. */
	ColorInt32, /**< A signed 32-bit integer color. */
	ColorUInt32, /**< An unsigned 32-bit integer color. */
	DepthStencil, /**< A depth and stencil value. */
	Compressed, /**< A block-compressed color. */
};

struct Extent2D {
	uint32_t width;
	uint32_t height;
};

struct ComponentMapping {
	RenderingDeviceCommons::TextureSwizzle r = RenderingDeviceCommons::TEXTURE_SWIZZLE_IDENTITY;
	RenderingDeviceCommons::TextureSwizzle g = RenderingDeviceCommons::TEXTURE_SWIZZLE_IDENTITY;
	RenderingDeviceCommons::TextureSwizzle b = RenderingDeviceCommons::TEXTURE_SWIZZLE_IDENTITY;
	RenderingDeviceCommons::TextureSwizzle a = RenderingDeviceCommons::TEXTURE_SWIZZLE_IDENTITY;
};

/** Describes the properties of a DataFormat, including the corresponding Metal pixel and vertex format. */
struct DataFormatDesc {
	RenderingDeviceCommons::DataFormat dataFormat;
	MTL::PixelFormat mtlPixelFormat;
	MTL::PixelFormat mtlPixelFormatSubstitute;
	MTL::VertexFormat mtlVertexFormat;
	MTL::VertexFormat mtlVertexFormatSubstitute;
	uint8_t chromaSubsamplingPlaneCount;
	uint8_t chromaSubsamplingComponentBits;
	Extent2D blockTexelSize;
	uint32_t bytesPerBlock;
	MTLFormatType formatType;
	ComponentMapping componentMapping;
	const char *name;
	bool hasReportedSubstitution;

	inline double bytesPerTexel() const { return (double)bytesPerBlock / (double)(blockTexelSize.width * blockTexelSize.height); }

	inline bool isSupported() const { return (mtlPixelFormat != MTL::PixelFormatInvalid || chromaSubsamplingPlaneCount > 1); }
	inline bool isSupportedOrSubstitutable() const { return isSupported() || (mtlPixelFormatSubstitute != MTL::PixelFormatInvalid); }

	inline bool vertexIsSupported() const { return (mtlVertexFormat != MTL::VertexFormatInvalid); }
	inline bool vertexIsSupportedOrSubstitutable() const { return vertexIsSupported() || (mtlVertexFormatSubstitute != MTL::VertexFormatInvalid); }

	bool needsSwizzle() const {
		return (componentMapping.r != RenderingDeviceCommons::TEXTURE_SWIZZLE_IDENTITY ||
				componentMapping.g != RenderingDeviceCommons::TEXTURE_SWIZZLE_IDENTITY ||
				componentMapping.b != RenderingDeviceCommons::TEXTURE_SWIZZLE_IDENTITY ||
				componentMapping.a != RenderingDeviceCommons::TEXTURE_SWIZZLE_IDENTITY);
	}
};

/** Describes the properties of a MTL::PixelFormat or MTL::VertexFormat. */
struct MTLFormatDesc {
	union {
		MTL::PixelFormat mtlPixelFormat;
		MTL::VertexFormat mtlVertexFormat;
	};
	RenderingDeviceCommons::DataFormat dataFormat = RenderingDeviceCommons::DATA_FORMAT_MAX;
	MTLFmtCaps mtlFmtCaps;
	MTLViewClass mtlViewClass;
	MTL::PixelFormat mtlPixelFormatLinear;
	const char *name = nullptr;

	inline bool isSupported() const { return (mtlPixelFormat != MTL::PixelFormatInvalid) && (mtlFmtCaps != kMTLFmtCapsNone); }
};

class API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) PixelFormats {
	using DataFormat = RenderingDeviceCommons::DataFormat;

public:
	/** Returns whether the DataFormat is supported by the GPU bound to this instance. */
	bool isSupported(DataFormat in_format_arg);

	/** Returns whether the DataFormat is supported by this implementation, or can be substituted by one that is. */
	bool isSupportedOrSubstitutable(DataFormat in_format_arg);

	/** Returns whether the specified Metal MTL::PixelFormat can be used as a depth format. */
	_FORCE_INLINE_ bool isDepthFormat(MTL::PixelFormat in_format_arg) {
		switch (in_format_arg) {
			case MTL::PixelFormatDepth32Float:
			case MTL::PixelFormatDepth16Unorm:
			case MTL::PixelFormatDepth32Float_Stencil8:
#if TARGET_OS_OSX
			case MTL::PixelFormatDepth24Unorm_Stencil8:
#endif
				return true;
			default:
				return false;
		}
	}

	/** Returns whether the specified Metal MTL::PixelFormat can be used as a stencil format. */
	_FORCE_INLINE_ bool isStencilFormat(MTL::PixelFormat in_format_arg) {
		switch (in_format_arg) {
			case MTL::PixelFormatStencil8:
#if TARGET_OS_OSX
			case MTL::PixelFormatDepth24Unorm_Stencil8:
			case MTL::PixelFormatX24_Stencil8:
#endif
			case MTL::PixelFormatDepth32Float_Stencil8:
			case MTL::PixelFormatX32_Stencil8:
				return true;
			default:
				return false;
		}
	}

	/** Returns whether the specified Metal MTL::PixelFormat is a PVRTC format. */
	bool isPVRTCFormat(MTL::PixelFormat in_format_arg);

	/** Returns the format type corresponding to the specified Orblit pixel format, */
	MTLFormatType getFormatType(DataFormat in_format_arg);

	/** Returns the format type corresponding to the specified Metal MTL::PixelFormat, */
	MTLFormatType getFormatType(MTL::PixelFormat in_format_arg);

	/**
	 * Returns the Metal MTL::PixelFormat corresponding to the specified Orblit pixel
	 * or returns MTL::PixelFormatInvalid if no corresponding MTL::PixelFormat exists.
	 */
	MTL::PixelFormat getMTLPixelFormat(DataFormat in_format_arg);

	/**
	 * Returns the DataFormat corresponding to the specified Metal MTL::PixelFormat,
	 * or returns DATA_FORMAT_MAX if no corresponding DataFormat exists.
	 */
	DataFormat getDataFormat(MTL::PixelFormat in_format_arg);

	/**
	 * Returns the size, in bytes, of a texel block of the specified Orblit pixel.
	 * For uncompressed formats, the returned value corresponds to the size in bytes of a single texel.
	 */
	uint32_t getBytesPerBlock(DataFormat in_format_arg);

	/**
	 * Returns the size, in bytes, of a texel block of the specified Metal format.
	 * For uncompressed formats, the returned value corresponds to the size in bytes of a single texel.
	 */
	uint32_t getBytesPerBlock(MTL::PixelFormat in_format_arg);

	/** Returns the number of planes of the specified chroma-subsampling (YCbCr) DataFormat */
	uint8_t getChromaSubsamplingPlaneCount(DataFormat in_format_arg);

	/** Returns the number of bits per channel of the specified chroma-subsampling (YCbCr) DataFormat */
	uint8_t getChromaSubsamplingComponentBits(DataFormat in_format_arg);

	/**
	 * Returns the size, in bytes, of a texel of the specified Orblit format.
	 * The returned value may be fractional for certain compressed formats.
	 */
	float getBytesPerTexel(DataFormat in_format_arg);

	/**
	 * Returns the size, in bytes, of a texel of the specified Metal format.
	 * The returned value may be fractional for certain compressed formats.
	 */
	float getBytesPerTexel(MTL::PixelFormat in_format_arg);

	/**
	 * Returns the size, in bytes, of a row of texels of the specified Orblit pixel format.
	 *
	 * For compressed formats, this takes into consideration the compression block size,
	 * and in_texels_per_row should specify the width in texels, not blocks. The result is rounded
	 * up if in_texels_per_row is not an integer multiple of the compression block width.
	 */
	size_t getBytesPerRow(DataFormat in_format_arg, uint32_t in_texels_per_row);

	/**
	 * Returns the size, in bytes, of a row of texels of the specified Metal format.
	 *
	 * For compressed formats, this takes into consideration the compression block size,
	 * and texelsPerRow should specify the width in texels, not blocks. The result is rounded
	 * up if texelsPerRow is not an integer multiple of the compression block width.
	 */
	size_t getBytesPerRow(MTL::PixelFormat in_format_arg, uint32_t in_texels_per_row);

	/**
	 * Returns the size, in bytes, of a texture layer of the specified Orblit pixel format.
	 *
	 * For compressed formats, this takes into consideration the compression block size,
	 * and in_texel_rows_per_layer should specify the height in texels, not blocks. The result is
	 * rounded up if in_texel_rows_per_layer is not an integer multiple of the compression block height.
	 */
	size_t getBytesPerLayer(DataFormat in_format_arg, size_t in_bytes_per_row, uint32_t in_texel_rows_per_layer);

	/**
	 * Returns the size, in bytes, of a texture layer of the specified Metal format.
	 * For compressed formats, this takes into consideration the compression block size,
	 * and in_texel_rows_per_layer should specify the height in texels, not blocks. The result is
	 * rounded up if in_texel_rows_per_layer is not an integer multiple of the compression block height.
	 */
	size_t getBytesPerLayer(MTL::PixelFormat in_format_arg, size_t in_bytes_per_row, uint32_t in_texel_rows_per_layer);

	/** Returns whether or not the specified Orblit format requires swizzling to use with Metal. */
	bool needsSwizzle(DataFormat in_format_arg);

	/** Returns the Metal format capabilities supported by the specified Orblit format, without substitution. */
	MTLFmtCaps getCapabilities(DataFormat in_format_arg, bool in_extended = false);

	/** Returns the Metal format capabilities supported by the specified Metal format. */
	MTLFmtCaps getCapabilities(MTL::PixelFormat in_format_arg, bool in_extended = false);

	/**
	 * Returns the Metal MTL::VertexFormat corresponding to the specified
	 * DataFormat as used as a vertex attribute format.
	 */
	MTL::VertexFormat getMTLVertexFormat(DataFormat in_format_arg);

#pragma mark Construction

	explicit PixelFormats(MTL::Device *in_device_arg, const MetalFeatures &in_feat);
	~PixelFormats();

protected:
	DataFormatDesc &getDataFormatDesc(DataFormat in_format_arg);
	DataFormatDesc &getDataFormatDesc(MTL::PixelFormat in_format_arg);
	MTLFormatDesc &getMTLPixelFormatDesc(MTL::PixelFormat in_format_arg);
	MTLFmtCaps &getMTLPixelFormatCapsIf(MTL::PixelFormat mtlPixFmt, bool cond);
	MTLFormatDesc &getMTLVertexFormatDesc(MTL::VertexFormat in_format_arg);

	void initDataFormatCapabilities();
	void initMTLPixelFormatCapabilities();
	void initMTLVertexFormatCapabilities(const MetalFeatures &in_feat);
	void modifyMTLFormatCapabilities(const MetalFeatures &in_feat);
	void buildDFFormatMaps();
	void addMTLPixelFormatDescImpl(MTL::PixelFormat in_pix_fmt, MTL::PixelFormat in_pix_fmt_linear,
			MTLViewClass in_view_class, MTLFmtCaps in_fmt_caps, const char *in_name_arg);
	void addMTLVertexFormatDescImpl(MTL::VertexFormat in_vert_fmt, MTLFmtCaps in_vert_caps, const char *name);

	MTL::Device *device;
	InflectionMap<DataFormat, DataFormatDesc, RenderingDeviceCommons::DATA_FORMAT_MAX> _data_format_descs;
	InflectionMap<uint16_t, MTLFormatDesc, MTL::PixelFormatX32_Stencil8 + 2> _mtl_pixel_format_descs; // The actual last enum value is not available on iOS.
	TightLocalVector<MTLFormatDesc> _mtl_vertex_format_descs;
};

ORBLIT_CLANG_WARNING_POP
