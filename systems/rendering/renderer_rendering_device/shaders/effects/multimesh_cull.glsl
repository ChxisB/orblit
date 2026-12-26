#[compute]

#version 450

#VERSION_DEFINES

// Lists the multimesh instances one view can see, in their original order.
// COUNT marks each block of 64 instances, SCAN places each block in the list
// and writes the draw commands, WRITE fills the list.

#define BLOCK_SIZE 64u
#define PASS_COUNT 0u
#define PASS_SCAN 1u
#define PASS_WRITE 2u
#define COMMAND_WORDS 5u

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0, std430) restrict readonly buffer Transforms {
	vec4 data[];
}
transforms;

layout(set = 0, binding = 1, std430) restrict readonly buffer Params {
	vec4 planes[6]; // Outward normal and distance.
	vec4 model[3]; // Rows of the instance transform.
	vec4 sphere; // Mesh center and radius.
	float margin;
	uint plane_count;
	uint instance_count;
	uint stride; // In vec4.
	uint first_instance;
	uint command_count;
	uint pad0;
	uint pad1;
}
params;

// x: visible instances before this block, y and z: its visibility bits.
layout(set = 0, binding = 2, std430) restrict buffer Blocks {
	uvec4 data[];
}
blocks;

layout(set = 0, binding = 3, std430) restrict writeonly buffer Visible {
	uint data[];
}
visible;

layout(set = 0, binding = 4, std430) restrict writeonly buffer Commands {
	uint data[];
}
commands;

layout(push_constant, std430) uniform PushConstant {
	uint pass;
	uint pad0;
	uint pad1;
	uint pad2;
}
push_constant;

vec3 to_model(vec4 rows0, vec4 rows1, vec4 rows2, vec4 point) {
	return vec3(dot(rows0, point), dot(rows1, point), dot(rows2, point));
}

bool is_visible(uint index) {
	uint offset = params.stride * (index + params.first_instance);
	vec4 row0 = transforms.data[offset];
	vec4 row1 = transforms.data[offset + 1u];
	vec4 row2 = transforms.data[offset + 2u];

	vec4 local_center = vec4(to_model(row0, row1, row2, vec4(params.sphere.xyz, 1.0)), 1.0);
	vec3 center = to_model(params.model[0], params.model[1], params.model[2], local_center);

	mat3 model_basis = transpose(mat3(params.model[0].xyz, params.model[1].xyz, params.model[2].xyz));
	mat3 basis = model_basis * transpose(mat3(row0.xyz, row1.xyz, row2.xyz));
	// Upper bound of the largest scale, which also holds for skewed bases.
	float xy = abs(dot(basis[0], basis[1]));
	float xz = abs(dot(basis[0], basis[2]));
	float yz = abs(dot(basis[1], basis[2]));
	float scale_squared = max(dot(basis[0], basis[0]) + xy + xz, max(dot(basis[1], basis[1]) + xy + yz, dot(basis[2], basis[2]) + xz + yz));
	float scale = sqrt(scale_squared);
	// The margin is in mesh units, or in world units for world vertex coords.
	float radius = params.sphere.w * scale + params.margin * max(scale, 1.0);

	for (uint i = 0u; i < params.plane_count; i++) {
		if (dot(params.planes[i].xyz, center) - params.planes[i].w > radius) {
			return false;
		}
	}
	return true;
}

void count_block(uint block) {
	uint first = block * BLOCK_SIZE;
	uint size = min(BLOCK_SIZE, params.instance_count - first);
	uvec2 bits = uvec2(0u);
	for (uint i = 0u; i < size; i++) {
		if (is_visible(first + i)) {
			bits[i >> 5u] |= 1u << (i & 31u);
		}
	}
	ivec2 found = bitCount(bits);
	blocks.data[block] = uvec4(uint(found.x + found.y), bits, 0u);
}

void scan_blocks(uint block_count) {
	uint total = 0u;
	for (uint i = 0u; i < block_count; i++) {
		uint found = blocks.data[i].x;
		blocks.data[i].x = total;
		total += found;
	}
	for (uint i = 0u; i < params.command_count; i++) {
		commands.data[i * COMMAND_WORDS + 1u] = total;
	}
}

void write_block(uint block) {
	uvec4 entry = blocks.data[block];
	uint at = entry.x;
	for (uint half_index = 0u; half_index < 2u; half_index++) {
		uint bits = entry[1u + half_index];
		while (bits != 0u) {
			visible.data[at] = block * BLOCK_SIZE + half_index * 32u + uint(findLSB(bits));
			bits &= bits - 1u;
			at++;
		}
	}
}

void main() {
	uint block_count = (params.instance_count + BLOCK_SIZE - 1u) / BLOCK_SIZE;
	uint block = gl_GlobalInvocationID.x;

	if (push_constant.pass == PASS_SCAN) {
		if (block == 0u) {
			scan_blocks(block_count);
		}
	} else if (block < block_count) {
		if (push_constant.pass == PASS_COUNT) {
			count_block(block);
		} else {
			write_block(block);
		}
	}
}
