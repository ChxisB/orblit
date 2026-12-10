/**************************************************************************/
/*  webgpu_formats.h                                                      */
/**************************************************************************/

#pragma once

#include "backends/webgpu/webgpu_binding.h"
#include "backends/webgpu/webgpu_render_state.h"
#include "systems/rendering/rendering_device_commons.h"

namespace WebGPU {

// False for a data format WebGPU has no texture format for, such as the three channel ones.
[[nodiscard]] bool texture_format_from_data(RenderingDeviceCommons::DataFormat in_format_arg, Format &out_format);
// False for a data format WebGPU cannot read as a vertex attribute.
[[nodiscard]] bool vertex_format_from_data(RenderingDeviceCommons::DataFormat in_format_arg, VertexFormat &out_format);

// The device feature a format needs, or nullptr when every device has it.
[[nodiscard]] const char *format_feature(Format in_format_arg);
[[nodiscard]] bool format_has_depth(Format in_format_arg);
[[nodiscard]] bool format_has_stencil(Format in_format_arg);
// A shader samples one aspect of a texture, so the view of a depth and stencil format reads the depth. A
// render pass needs a view of both aspects, which is why the driver makes its attachment views apart.
[[nodiscard]] ViewAspect sampled_aspect(Format in_format_arg);
// Color formats a render pass can draw into on a device with no extra features.
[[nodiscard]] bool format_is_renderable(Format in_format_arg);
// False for integer and depth formats, and for 32 bit float ones on a device without float32-filterable.
[[nodiscard]] bool format_is_filterable(Format in_format_arg);
// Color formats a shader can write as a storage texture on a device with no extra features.
[[nodiscard]] bool format_is_storage(Format in_format_arg);

} //namespace WebGPU
