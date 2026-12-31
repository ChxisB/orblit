/* clang-format off */
#[vertex]

#version 450

#VERSION_DEFINES

/* clang-format on */

void main() {
	vec2 base_arr[3] = vec2[](vec2(-1.0, -1.0), vec2(-1.0, 3.0), vec2(3.0, -1.0));
	gl_Position = vec4(base_arr[gl_VertexIndex], 0.0, 1.0);
}

/* clang-format off */
#[fragment]

#version 450

#VERSION_DEFINES

#ifdef MULTISAMPLED
layout(set = 0, binding = 0) uniform sampler2DMS scene_depth;
#else
layout(set = 0, binding = 0) uniform sampler2D scene_depth;
#endif

// Never written. The framebuffer's color is the sky's, and a shader must name it.
layout(location = 0) out vec4 unused_color;

layout(push_constant, std430) uniform Params {
	// Scene pixels to a half size pixel, on each axis.
	vec2 scale;
	ivec2 size;
}
params;
/* clang-format on */

// The farthest depth in a scene pixel. Depth runs from 1 up close to 0 at the sky.
float pixel_depth(ivec2 pos) {
#ifdef MULTISAMPLED
	float farthest = 1.0;
	for (int i = 0; i < textureSamples(scene_depth) && farthest > 0.0; i++) {
		farthest = min(farthest, texelFetch(scene_depth, pos, i).r);
	}
	return farthest;
#else
	return texelFetch(scene_depth, pos, 0).r;
#endif
}

// A half size pixel is open when any scene pixel whose bilinear read takes it
// sees the sky. Those reach one scene pixel past the four it covers.
void main() {
	vec2 texel = floor(gl_FragCoord.xy);
	ivec2 first = max(ivec2(floor((texel - 0.5) * params.scale - 0.5)) + 1, ivec2(0));
	ivec2 last = min(ivec2(ceil((texel + 1.5) * params.scale - 0.5)) - 1, params.size - 1);
	float farthest = 1.0;
	for (int y = first.y; y <= last.y && farthest > 0.0; y++) {
		for (int x = first.x; x <= last.x && farthest > 0.0; x++) {
			farthest = min(farthest, pixel_depth(ivec2(x, y)));
		}
	}
	gl_FragDepth = farthest;
	unused_color = vec4(0.0);
}
