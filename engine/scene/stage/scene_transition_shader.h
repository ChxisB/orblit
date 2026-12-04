/**************************************************************************/
/*  scene_transition_shader.h                                             */

#pragma once

namespace SceneTransitionShader {

// Shows the cover where the pattern is dark first. The edge is soft by `smoothness`.
// `cover` runs from 0 to 1. The edge is scaled by one smoothness so that 0 shows nothing and 1 hides the whole screen.
constexpr const char *PATTERN = R"(
shader_type canvas_item;

uniform sampler2D pattern : filter_linear, repeat_disable;
uniform vec4 color : source_color = vec4(0.0, 0.0, 0.0, 1.0);
uniform float cover : hint_range(0.0, 1.0) = 0.0;
uniform float smoothness : hint_range(0.0, 1.0) = 0.1;
uniform bool inverted = false;

void fragment() {
	float level = texture(pattern, UV).r;
	if (inverted) {
		level = 1.0 - level;
	}
	float soft = max(smoothness, 0.001);
	float shown = smoothstep(level, level + soft, cover * (1.0 + soft));
	COLOR = vec4(color.rgb, color.a * shown);
}
)";

} // namespace SceneTransitionShader
