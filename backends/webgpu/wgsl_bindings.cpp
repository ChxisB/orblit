/**************************************************************************/
/*  wgsl_bindings.cpp                                                     */
/**************************************************************************/

#include "backends/webgpu/wgsl_bindings.h"

namespace WebGPU {

namespace {

using BindingKind = WgslBinding::Kind;

bool consume(std::string_view &out_text, std::string_view in_prefix) {
	if (out_text.substr(0, in_prefix.size()) != in_prefix) {
		return false;
	}
	out_text.remove_prefix(in_prefix.size());
	return true;
}

bool read_number(std::string_view &out_text, uint32_t &out_number) {
	size_t length = 0;
	uint32_t value = 0;
	while (length < out_text.size() && out_text[length] >= '0' && out_text[length] <= '9') {
		value = value * 10 + static_cast<uint32_t>(out_text[length] - '0');
		length++;
	}
	if (length == 0) {
		return false;
	}
	out_number = value;
	out_text.remove_prefix(length);
	return true;
}

// Returns the text before in_stop and leaves the rest after it. The whole text is taken when there is no stop.
std::string_view take_until(std::string_view &out_text, char in_stop) {
	const size_t at = out_text.find(in_stop);
	const std::string_view head = out_text.substr(0, at);
	out_text = at == std::string_view::npos ? std::string_view() : out_text.substr(at + 1);
	return head;
}

struct NamedFormat {
	const char *name;
	Format format;
};

// The formats the translator writes for a storage texture.
constexpr NamedFormat STORAGE_FORMATS[] = {
	{ "r8unorm", Format::R8_UNORM },
	{ "rg8unorm", Format::RG8_UNORM },
	{ "r8uint", Format::R8_UINT },
	{ "rg8uint", Format::RG8_UINT },
	{ "r16uint", Format::R16_UINT },
	{ "rg16sint", Format::RG16_SINT },
	{ "r16snorm", Format::R16_SNORM },
	{ "rgb10a2unorm", Format::RGB10A2_UNORM },
	{ "r16float", Format::R16_FLOAT },
	{ "rg16float", Format::RG16_FLOAT },
	{ "rgba8unorm", Format::RGBA8_UNORM },
	{ "rgba8snorm", Format::RGBA8_SNORM },
	{ "rgba8uint", Format::RGBA8_UINT },
	{ "rgba8sint", Format::RGBA8_SINT },
	{ "rgba16uint", Format::RGBA16_UINT },
	{ "rgba16sint", Format::RGBA16_SINT },
	{ "rgba16float", Format::RGBA16_FLOAT },
	{ "r32uint", Format::R32_UINT },
	{ "r32sint", Format::R32_SINT },
	{ "r32float", Format::R32_FLOAT },
	{ "rg32uint", Format::RG32_UINT },
	{ "rg32sint", Format::RG32_SINT },
	{ "rg32float", Format::RG32_FLOAT },
	{ "rgba32uint", Format::RGBA32_UINT },
	{ "rgba32sint", Format::RGBA32_SINT },
	{ "rgba32float", Format::RGBA32_FLOAT },
};

struct NamedDimension {
	const char *name;
	ViewDimension dimension;
};

// The longer name of a pair goes first, so that "2d_array" is not read as "2d".
constexpr NamedDimension DIMENSIONS[] = {
	{ "1d", ViewDimension::D1 },
	{ "2d_array", ViewDimension::D2_ARRAY },
	{ "2d", ViewDimension::D2 },
	{ "cube_array", ViewDimension::CUBE_ARRAY },
	{ "cube", ViewDimension::CUBE },
	{ "3d", ViewDimension::D3 },
};

bool parse_dimension(std::string_view in_name_arg, WgslBinding &out_binding) {
	for (const NamedDimension &entry : DIMENSIONS) {
		if (in_name_arg == entry.name) {
			out_binding.dimension = entry.dimension;
			return true;
		}
	}
	return false;
}

bool parse_storage_arguments(std::string_view in_arguments, WgslBinding &out_binding) {
	const std::string_view format = take_until(in_arguments, ',');
	bool known = false;
	for (const NamedFormat &entry : STORAGE_FORMATS) {
		if (format == entry.name) {
			out_binding.storage_format = entry.format;
			known = true;
			break;
		}
	}
	if (in_arguments == " write") {
		out_binding.access = WgslBinding::Access::WRITE;
	} else if (in_arguments == " read") {
		out_binding.access = WgslBinding::Access::READ;
	} else {
		known = known && in_arguments == " read_write";
		out_binding.access = WgslBinding::Access::READ_WRITE;
	}
	return known;
}

bool parse_sampled_kind(std::string_view in_scalar, WgslBinding &out_binding) {
	if (in_scalar == "f32") {
		out_binding.kind = BindingKind::FLOAT_TEXTURE;
	} else if (in_scalar == "i32") {
		out_binding.kind = BindingKind::SINT_TEXTURE;
	} else if (in_scalar == "u32") {
		out_binding.kind = BindingKind::UINT_TEXTURE;
	} else {
		return false;
	}
	return true;
}

// The type after "texture_": [depth_][multisampled_]dimension<arguments>, or storage_dimension<format, access>.
bool parse_texture(std::string_view in_type_arg, WgslBinding &out_binding) {
	const std::string_view head = take_until(in_type_arg, '<');
	std::string_view name = head;
	const bool storage = consume(name, "storage_");
	const bool depth = consume(name, "depth_");
	out_binding.multisampled = consume(name, "multisampled_");
	if (!parse_dimension(name, out_binding)) {
		return false;
	}
	if (storage) {
		out_binding.kind = BindingKind::STORAGE_TEXTURE;
		return parse_storage_arguments(take_until(in_type_arg, '>'), out_binding);
	}
	if (depth) {
		out_binding.kind = BindingKind::DEPTH_TEXTURE;
		return true;
	}
	return parse_sampled_kind(take_until(in_type_arg, '>'), out_binding);
}

bool parse_type(std::string_view in_type_arg, WgslBinding &out_binding) {
	if (in_type_arg == "sampler") {
		out_binding.kind = BindingKind::SAMPLER;
		return true;
	}
	if (in_type_arg == "sampler_comparison") {
		out_binding.kind = BindingKind::COMPARISON_SAMPLER;
		return true;
	}
	return consume(in_type_arg, "texture_") && parse_texture(in_type_arg, out_binding);
}

// After "var": the space is "<uniform>" or "<storage, read>", or absent for a texture or a sampler.
bool parse_space(std::string_view &out_text, WgslBinding &out_binding) {
	if (!consume(out_text, "<")) {
		return true;
	}
	const std::string_view space = take_until(out_text, '>');
	if (space == "uniform") {
		out_binding.kind = BindingKind::UNIFORM_BUFFER;
	} else if (space == "storage, read") {
		out_binding.kind = BindingKind::READ_ONLY_STORAGE_BUFFER;
	} else {
		out_binding.kind = BindingKind::STORAGE_BUFFER;
		return space == "storage, read_write";
	}
	return true;
}

std::string_view trim_leading(std::string_view in_text) {
	const size_t first = in_text.find_first_not_of(" \t");
	return first == std::string_view::npos ? std::string_view() : in_text.substr(first);
}

// One line that starts with @group. A buffer has a space after var and its type is a struct the layout does not need.
bool parse_declaration(std::string_view in_line, WgslBinding &out_binding) {
	if (!consume(in_line, "@group(") || !read_number(in_line, out_binding.group) || !consume(in_line, ") @binding(") || !read_number(in_line, out_binding.slot) || !consume(in_line, ") var")) {
		return false;
	}
	const bool buffer = in_line.substr(0, 1) == "<";
	if (!parse_space(in_line, out_binding)) {
		return false;
	}
	take_until(in_line, ':');
	return buffer || parse_type(trim_leading(take_until(in_line, ';')), out_binding);
}

bool same_resource(const WgslBinding &in_a_arg, const WgslBinding &in_b_arg) {
	return in_a_arg.kind == in_b_arg.kind && in_a_arg.dimension == in_b_arg.dimension && in_a_arg.multisampled == in_b_arg.multisampled && in_a_arg.access == in_b_arg.access && in_a_arg.storage_format == in_b_arg.storage_format;
}

std::string describe(const WgslBinding &in_binding) {
	return "kind " + std::to_string(static_cast<int>(in_binding.kind)) + " dimension " + std::to_string(static_cast<int>(in_binding.dimension)) + " multisampled " + std::to_string(in_binding.multisampled) + " access " + std::to_string(static_cast<int>(in_binding.access)) + " format " + std::to_string(static_cast<int>(in_binding.storage_format));
}

} //namespace

bool wgsl_parse_bindings(std::string_view in_wgsl, std::vector<WgslBinding> &out_bindings, std::string &out_error_arg) {
	while (!in_wgsl.empty()) {
		const std::string_view line = trim_leading(take_until(in_wgsl, '\n'));
		if (line.substr(0, 7) != "@group(") {
			continue;
		}
		WgslBinding binding;
		if (!parse_declaration(line, binding)) {
			out_error_arg = "A resource declaration is not one the driver knows: " + std::string(line);
			return false;
		}
		out_bindings.push_back(binding);
	}
	return true;
}

bool wgsl_merge_bindings(const std::vector<WgslBinding> &in_stage_bindings, uint32_t in_stage, std::vector<StageBinding> &out_merged, std::string &out_error_arg) {
	for (const WgslBinding &binding : in_stage_bindings) {
		StageBinding *found = nullptr;
		for (StageBinding &merged : out_merged) {
			if (merged.binding.group == binding.group && merged.binding.slot == binding.slot) {
				found = &merged;
				break;
			}
		}
		if (found == nullptr) {
			out_merged.push_back({ binding, in_stage });
		} else if (same_resource(found->binding, binding)) {
			found->stages |= in_stage;
		} else {
			out_error_arg = "Two stages declare @group(" + std::to_string(binding.group) + ") @binding(" + std::to_string(binding.slot) + ") as different types. " + describe(found->binding) + " against " + describe(binding) + ".";
			return false;
		}
	}
	return true;
}

std::vector<uint32_t> wgsl_parse_override_ids(std::string_view in_wgsl) {
	std::vector<uint32_t> ids;
	while (!in_wgsl.empty()) {
		std::string_view line = trim_leading(take_until(in_wgsl, '\n'));
		uint32_t id = 0;
		if (consume(line, "@id(") && read_number(line, id) && consume(line, ") override ")) {
			ids.push_back(id);
		}
	}
	return ids;
}

BindGroupLayoutEntry wgsl_layout_entry(const WgslBinding &in_binding, uint32_t in_stages, bool in_dynamic, bool in_filtering) {
	const uint32_t slot = in_binding.slot;
	const uint32_t dimension = static_cast<uint32_t>(in_binding.dimension);
	const uint32_t multisampled = in_binding.multisampled ? 1 : 0;
	// Sample types, in the order of sample_types in library_webgpu.js.
	constexpr uint32_t FLOAT = 0, UNFILTERABLE = 1, DEPTH = 2, SINT = 3, UINT = 4;
	switch (in_binding.kind) {
		case BindingKind::UNIFORM_BUFFER:
			return BindGroupLayoutEntry::buffer(slot, in_stages, BufferBindingType::UNIFORM, in_dynamic);
		case BindingKind::STORAGE_BUFFER:
			return BindGroupLayoutEntry::buffer(slot, in_stages, BufferBindingType::STORAGE, in_dynamic);
		case BindingKind::READ_ONLY_STORAGE_BUFFER:
			return BindGroupLayoutEntry::buffer(slot, in_stages, BufferBindingType::READ_ONLY_STORAGE, in_dynamic);
		case BindingKind::SAMPLER:
			return { slot, in_stages, BindGroupLayoutEntry::Kind::SAMPLER, 0, 0, 0 };
		case BindingKind::COMPARISON_SAMPLER:
			return { slot, in_stages, BindGroupLayoutEntry::Kind::SAMPLER, 2, 0, 0 };
		case BindingKind::FLOAT_TEXTURE:
			// A multisampled texture cannot be filtered.
			return { slot, in_stages, BindGroupLayoutEntry::Kind::TEXTURE, in_filtering && !in_binding.multisampled ? FLOAT : UNFILTERABLE, dimension, multisampled };
		case BindingKind::SINT_TEXTURE:
			return { slot, in_stages, BindGroupLayoutEntry::Kind::TEXTURE, SINT, dimension, multisampled };
		case BindingKind::UINT_TEXTURE:
			return { slot, in_stages, BindGroupLayoutEntry::Kind::TEXTURE, UINT, dimension, multisampled };
		case BindingKind::DEPTH_TEXTURE:
			return { slot, in_stages, BindGroupLayoutEntry::Kind::TEXTURE, DEPTH, dimension, multisampled };
		case BindingKind::STORAGE_TEXTURE:
			return { slot, in_stages, BindGroupLayoutEntry::Kind::STORAGE_TEXTURE, static_cast<uint32_t>(in_binding.access), static_cast<uint32_t>(in_binding.storage_format), dimension };
	}
	return {};
}

} //namespace WebGPU
