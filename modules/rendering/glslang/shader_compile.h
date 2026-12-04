/**************************************************************************/
/*  shader_compile.h                                                      */

#pragma once

#include "systems/rendering/rendering_device_commons.h"

Vector<uint8_t> compile_glslang_shader(RenderingDeviceCommons::ShaderStage in_stage, const String &in_source_code, RenderingDeviceCommons::ShaderLanguageVersion in_language_version, RenderingDeviceCommons::ShaderSpirvVersion in_spirv_version, String *out_error_arg);
