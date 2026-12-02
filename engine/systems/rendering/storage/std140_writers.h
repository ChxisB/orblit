/**************************************************************************/
/*  std140_writers.h                                                      */

#pragma once

#include "core/containers/vector.h"
#include "core/variant/variant.h"
#include "systems/rendering/shader_language.h"

// Both renderers lay out material uniforms in std140. These writers hold the
// byte layout of every shader type, so the layout lives in one place. They
// call no graphics API. A bool in p_linear_color turns sRGB colours linear
// for the RenderingDevice backend. The OpenGL backend passes false.

// Writes one value that arrived as a Variant. A p_array_size above zero reads
// the Variant as an array.
// Five parameters on purpose: the colour flag cannot join the type or the array size, and the switch over the shader type stays whole.
void fill_std140_variant_ubo_value(ShaderLanguage::DataType type, int p_array_size, const Variant &value, uint8_t *data, bool p_linear_color);

// Writes a default value parsed from the shader source.
void fill_std140_ubo_value(ShaderLanguage::DataType type, const Vector<ShaderLanguage::Scalar> &value, uint8_t *data, bool p_linear_color);

// Zeroes the bytes of a value, or of p_array_size values when it is above zero.
void fill_std140_ubo_empty(ShaderLanguage::DataType type, int p_array_size, uint8_t *data);
