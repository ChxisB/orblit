/**************************************************************************/
/*  webgpu_formats.h                                                      */
/**************************************************************************/

#pragma once

#include "engine/backends/webgpu/webgpu_binding.h"
#include "engine/backends/webgpu/webgpu_render_state.h"
#include "engine/systems/rendering/rendering_device_commons.h"

namespace WebGPU {

// False for a data format WebGPU has no texture format for, such as the three channel ones.
[[nodiscard]] bool texture_format_from_data(RenderingDeviceCommons::DataFormat p_format, Format &r_format);
// False for a data format WebGPU cannot read as a vertex attribute.
[[nodiscard]] bool vertex_format_from_data(RenderingDeviceCommons::DataFormat p_format, VertexFormat &r_format);

// The device feature a format needs, or nullptr when every device has it.
[[nodiscard]] const char *format_feature(Format p_format);
[[nodiscard]] bool format_has_depth(Format p_format);
[[nodiscard]] bool format_has_stencil(Format p_format);
// A shader samples one aspect of a texture, so the view of a depth and stencil format reads the depth. A
// render pass needs a view of both aspects, which is why the driver makes its attachment views apart.
[[nodiscard]] ViewAspect sampled_aspect(Format p_format);
// Color formats a render pass can draw into on a device with no extra features.
[[nodiscard]] bool format_is_renderable(Format p_format);
// False for integer and depth formats, and for 32 bit float ones on a device without float32-filterable.
[[nodiscard]] bool format_is_filterable(Format p_format);
// Color formats a shader can write as a storage texture on a device with no extra features.
[[nodiscard]] bool format_is_storage(Format p_format);

} //namespace WebGPU
