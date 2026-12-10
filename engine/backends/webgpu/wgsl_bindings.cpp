/**************************************************************************/
/*  wgsl_bindings.cpp                                                     */
/**************************************************************************/

#include "engine/backends/webgpu/wgsl_bindings.h"

namespace WebGPU {

namespace {

using BindingKind = WgslBinding::Kind;

bool consume(std::string_view &r_text, std::string_view p_prefix) {
	if (r_text.substr(0, p_prefix.size()) != p_prefix) {
		return false;
	}
	r_text.remove_prefix(p_prefix.size());
	return true;
}

bool read_number(std::string_view &r_text, uint32_t &r_number) {
	size_t length = 0;
	uint32_t value = 0;
	while (length < r_text.size() && r_text[length] >= '0' && r_text[length] <= '9') {
		value = value * 10 + static_cast<uint32_t>(r_text[length] - '0');
		length++;
	}
	if (length == 0) {
		return false;
	}
	r_number = value;
	r_text.remove_prefix(length);
	return true;
}

// Returns the text before p_stop and leaves the rest after it. The whole text is taken when there is no stop.
std::string_view take_until(std::string_view &r_text, char p_stop) {
	const size_t at = r_text.find(p_stop);
	const std::string_view head = r_text.substr(0, at);
	r_text = at == std::string_view::npos ? std::string_view() : r_text.substr(at + 1);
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

bool parse_dimension(std::string_view p_name, WgslBinding &r_binding) {
	for (const NamedDimension &entry : DIMENSIONS) {
		if (p_name == entry.name) {
			r_binding.dimension = entry.dimension;
			return true;
		}
	}
	return false;
}

bool parse_storage_arguments(std::string_view p_arguments, WgslBinding &r_binding) {
	const std::string_view format = take_until(p_arguments, ',');
	bool known = false;
	for (const NamedFormat &entry : STORAGE_FORMATS) {
		if (format == entry.name) {
			r_binding.storage_format = entry.format;
			known = true;
			break;
		}
	}
	if (p_arguments == " write") {
		r_binding.access = WgslBinding::Access::WRITE;
	} else if (p_arguments == " read") {
		r_binding.access = WgslBinding::Access::READ;
	} else {
		known = known && p_arguments == " read_write";
		r_binding.access = WgslBinding::Access::READ_WRITE;
	}
	return known;
}

bool parse_sampled_kind(std::string_view p_scalar, WgslBinding &r_binding) {
	if (p_scalar == "f32") {
		r_binding.kind = BindingKind::FLOAT_TEXTURE;
	} else if (p_scalar == "i32") {
		r_binding.kind = BindingKind::SINT_TEXTURE;
	} else if (p_scalar == "u32") {
		r_binding.kind = BindingKind::UINT_TEXTURE;
	} else {
		return false;
	}
	return true;
}

// The type after "texture_": [depth_][multisampled_]dimension<arguments>, or storage_dimension<format, access>.
bool parse_texture(std::string_view p_type, WgslBinding &r_binding) {
	const std::string_view head = take_until(p_type, '<');
	std::string_view name = head;
	const bool storage = consume(name, "storage_");
	const bool depth = consume(name, "depth_");
	r_binding.multisampled = consume(name, "multisampled_");
	if (!parse_dimension(name, r_binding)) {
		return false;
	}
	if (storage) {
		r_binding.kind = BindingKind::STORAGE_TEXTURE;
		return parse_storage_arguments(take_until(p_type, '>'), r_binding);
	}
	if (depth) {
		r_binding.kind = BindingKind::DEPTH_TEXTURE;
		return true;
	}
	return parse_sampled_kind(take_until(p_type, '>'), r_binding);
}

bool parse_type(std::string_view p_type, WgslBinding &r_binding) {
	if (p_type == "sampler") {
		r_binding.kind = BindingKind::SAMPLER;
		return true;
	}
	if (p_type == "sampler_comparison") {
		r_binding.kind = BindingKind::COMPARISON_SAMPLER;
		return true;
	}
	return consume(p_type, "texture_") && parse_texture(p_type, r_binding);
}

// After "var": the space is "<uniform>" or "<storage, read>", or absent for a texture or a sampler.
bool parse_space(std::string_view &r_text, WgslBinding &r_binding) {
	if (!consume(r_text, "<")) {
		return true;
	}
	const std::string_view space = take_until(r_text, '>');
	if (space == "uniform") {
		r_binding.kind = BindingKind::UNIFORM_BUFFER;
	} else if (space == "storage, read") {
		r_binding.kind = BindingKind::READ_ONLY_STORAGE_BUFFER;
	} else {
		r_binding.kind = BindingKind::STORAGE_BUFFER;
		return space == "storage, read_write";
	}
	return true;
}

std::string_view trim_leading(std::string_view p_text) {
	const size_t first = p_text.find_first_not_of(" \t");
	return first == std::string_view::npos ? std::string_view() : p_text.substr(first);
}

// One line that starts with @group. A buffer has a space after var and its type is a struct the layout does not need.
bool parse_declaration(std::string_view p_line, WgslBinding &r_binding) {
	if (!consume(p_line, "@group(") || !read_number(p_line, r_binding.group) || !consume(p_line, ") @binding(") || !read_number(p_line, r_binding.slot) || !consume(p_line, ") var")) {
		return false;
	}
	const bool buffer = p_line.substr(0, 1) == "<";
	if (!parse_space(p_line, r_binding)) {
		return false;
	}
	take_until(p_line, ':');
	return buffer || parse_type(trim_leading(take_until(p_line, ';')), r_binding);
}

bool same_resource(const WgslBinding &p_a, const WgslBinding &p_b) {
	return p_a.kind == p_b.kind && p_a.dimension == p_b.dimension && p_a.multisampled == p_b.multisampled && p_a.access == p_b.access && p_a.storage_format == p_b.storage_format;
}

std::string describe(const WgslBinding &p_binding) {
	return "kind " + std::to_string(static_cast<int>(p_binding.kind)) + " dimension " + std::to_string(static_cast<int>(p_binding.dimension)) + " multisampled " + std::to_string(p_binding.multisampled) + " access " + std::to_string(static_cast<int>(p_binding.access)) + " format " + std::to_string(static_cast<int>(p_binding.storage_format));
}

} //namespace

bool wgsl_parse_bindings(std::string_view p_wgsl, std::vector<WgslBinding> &r_bindings, std::string &r_error) {
	while (!p_wgsl.empty()) {
		const std::string_view line = trim_leading(take_until(p_wgsl, '\n'));
		if (line.substr(0, 7) != "@group(") {
			continue;
		}
		WgslBinding binding;
		if (!parse_declaration(line, binding)) {
			r_error = "A resource declaration is not one the driver knows: " + std::string(line);
			return false;
		}
		r_bindings.push_back(binding);
	}
	return true;
}

bool wgsl_merge_bindings(const std::vector<WgslBinding> &p_stage_bindings, uint32_t p_stage, std::vector<StageBinding> &r_merged, std::string &r_error) {
	for (const WgslBinding &binding : p_stage_bindings) {
		StageBinding *found = nullptr;
		for (StageBinding &merged : r_merged) {
			if (merged.binding.group == binding.group && merged.binding.slot == binding.slot) {
				found = &merged;
				break;
			}
		}
		if (found == nullptr) {
			r_merged.push_back({ binding, p_stage });
		} else if (same_resource(found->binding, binding)) {
			found->stages |= p_stage;
		} else {
			r_error = "Two stages declare @group(" + std::to_string(binding.group) + ") @binding(" + std::to_string(binding.slot) + ") as different types. " + describe(found->binding) + " against " + describe(binding) + ".";
			return false;
		}
	}
	return true;
}

std::vector<uint32_t> wgsl_parse_override_ids(std::string_view p_wgsl) {
	std::vector<uint32_t> ids;
	while (!p_wgsl.empty()) {
		std::string_view line = trim_leading(take_until(p_wgsl, '\n'));
		uint32_t id = 0;
		if (consume(line, "@id(") && read_number(line, id) && consume(line, ") override ")) {
			ids.push_back(id);
		}
	}
	return ids;
}

BindGroupLayoutEntry wgsl_layout_entry(const WgslBinding &p_binding, uint32_t p_stages, bool p_dynamic, bool p_filtering) {
	const uint32_t slot = p_binding.slot;
	const uint32_t dimension = static_cast<uint32_t>(p_binding.dimension);
	const uint32_t multisampled = p_binding.multisampled ? 1 : 0;
	// Sample types, in the order of sample_types in library_webgpu.js.
	constexpr uint32_t FLOAT = 0, UNFILTERABLE = 1, DEPTH = 2, SINT = 3, UINT = 4;
	switch (p_binding.kind) {
		case BindingKind::UNIFORM_BUFFER:
			return BindGroupLayoutEntry::buffer(slot, p_stages, BufferBindingType::UNIFORM, p_dynamic);
		case BindingKind::STORAGE_BUFFER:
			return BindGroupLayoutEntry::buffer(slot, p_stages, BufferBindingType::STORAGE, p_dynamic);
		case BindingKind::READ_ONLY_STORAGE_BUFFER:
			return BindGroupLayoutEntry::buffer(slot, p_stages, BufferBindingType::READ_ONLY_STORAGE, p_dynamic);
		case BindingKind::SAMPLER:
			return { slot, p_stages, BindGroupLayoutEntry::Kind::SAMPLER, 0, 0, 0 };
		case BindingKind::COMPARISON_SAMPLER:
			return { slot, p_stages, BindGroupLayoutEntry::Kind::SAMPLER, 2, 0, 0 };
		case BindingKind::FLOAT_TEXTURE:
			// A multisampled texture cannot be filtered.
			return { slot, p_stages, BindGroupLayoutEntry::Kind::TEXTURE, p_filtering && !p_binding.multisampled ? FLOAT : UNFILTERABLE, dimension, multisampled };
		case BindingKind::SINT_TEXTURE:
			return { slot, p_stages, BindGroupLayoutEntry::Kind::TEXTURE, SINT, dimension, multisampled };
		case BindingKind::UINT_TEXTURE:
			return { slot, p_stages, BindGroupLayoutEntry::Kind::TEXTURE, UINT, dimension, multisampled };
		case BindingKind::DEPTH_TEXTURE:
			return { slot, p_stages, BindGroupLayoutEntry::Kind::TEXTURE, DEPTH, dimension, multisampled };
		case BindingKind::STORAGE_TEXTURE:
			return { slot, p_stages, BindGroupLayoutEntry::Kind::STORAGE_TEXTURE, static_cast<uint32_t>(p_binding.access), static_cast<uint32_t>(p_binding.storage_format), dimension };
	}
	return {};
}

} //namespace WebGPU
