/**************************************************************************/
/*  wgsl_emitter.h                                                        */

#pragma once

#include "spirv_module.h"
#include "spirv_to_wgsl.h"

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"

struct WgslImageInfo {
	uint32_t sampled_type = 0;
	spv::Dim dim = spv::Dim::Dim2D;
	bool depth = false;
	bool arrayed = false;
	bool multisampled = false;
	// A subpass input. It is a plain 2D texture here, read at the position of the fragment.
	bool subpass = false;
	uint32_t sampled = 0;
	spv::ImageFormat format = spv::ImageFormat::Unknown;
};

// The ids of an image instruction's optional operands. Zero means the operand is absent.
struct WgslImageOperands {
	uint32_t bias = 0;
	uint32_t lod = 0;
	uint32_t grad_x = 0;
	uint32_t grad_y = 0;
	uint32_t offset = 0;
	uint32_t sample = 0;
};

// The image and the sampler a loaded value came from, as ids of variables or parameters. Zero means none.
// `index` is the id of the element index when the image sits in an array. Zero means it does not.
struct WgslOrigin {
	uint32_t image = 0;
	uint32_t sampler = 0;
	uint32_t index = 0;
};

// The WGSL names that one image instruction reads, and what is known about the texture behind them.
struct WgslTarget {
	String texture;
	String sampler;
	WgslImageInfo info;
	bool depth = false;
};

struct WgslLayout {
	uint32_t size = 0;
	uint32_t align = 1;
};

// One member of a stage interface struct and the place it copies from or to.
struct WgslIoEntry {
	String place;
	uint32_t type = 0;
	bool is_builtin = false;
	spv::BuiltIn builtin = spv::BuiltIn::Position;
	uint32_t location = 0;
	String interpolation;
};

// Joins call arguments and parameters with commas.
inline void append_argument(String &out_list, const String &in_argument) {
	out_list += String(out_list.is_empty() ? "" : ", ") + in_argument;
}

// One struct member as a hash key.
inline uint64_t member_key(uint32_t in_struct, uint32_t in_member) {
	return (uint64_t(in_struct) << 32) | in_member;
}

// The WGSL built-in for an atomic instruction, or null for any other instruction.
[[nodiscard]] const char *atomic_function(spv::Op in_op);

// Turns a parsed module into WGSL text. The first problem it meets is recorded, emission goes on
// with placeholders and the caller drops the text. That keeps the emit functions free of status returns.
class WgslEmitter {
public:
	WgslEmitter(const SpirvModule &in_module, const WgslOptions &in_options) :
			module(in_module), options(in_options) {}

	[[nodiscard]] WgslResult emit();

private:
	struct Frame {
		enum Kind {
			SELECTION,
			SWITCH,
			LOOP,
			CONTINUING,
		};
		Kind kind = SELECTION;
		uint32_t merge = 0;
		// The continue target of a loop, or the header of its continuing block.
		uint32_t target = 0;
	};

	enum Jump {
		JUMP_FALL,
		JUMP_BREAK,
		JUMP_CONTINUE,
		JUMP_INLINE,
		JUMP_FAIL,
	};

	const SpirvModule &module;
	const WgslOptions &options;
	String error;

	// Module scope text. WGSL allows its declarations in any order.
	String structs;
	String consts;
	String globals;
	String functions;
	String entries;

	HashMap<uint32_t, String> type_cache;
	HashMap<uint32_t, String> const_cache;
	HashMap<uint32_t, String> global_names;
	HashMap<uint32_t, WgslOrigin> origins;
	// Pointers to one element of an array of images, by the id of the access chain.
	HashMap<uint32_t, WgslOrigin> element_pointers;
	// Calls that pass an image or a sampler, so the kind a callee needs reaches the caller's variable.
	LocalVector<const SpirvInstruction *> resource_calls;
	bool uses_derivatives = false;
	// Whether the module reads a subpass input, so the fragment stage has to keep its own position.
	bool reads_subpass_input = false;
	bool uses_float_bits = false;
	// Bit N is set when a matrix of N columns is inverted. WGSL has no inverse built-in.
	uint32_t inverse_sizes = 0;
	HashSet<uint32_t> depth_textures;
	HashSet<uint32_t> comparison_samplers;
	// Global variables that any instruction stores to. WGSL forbids a writable storage buffer in a vertex stage, so a buffer nothing writes is declared read only.
	HashMap<uint32_t, uint32_t> pointer_roots;
	HashSet<uint32_t> written_variables;
	// Global variables that any instruction names. A resource a stage never names is left out of that stage's module.
	HashSet<uint32_t> used_variables;
	// WGSL types a value that an atomic touches as atomic<T>, so the declaration has to know before anything is written.
	// A pointer to one member of a struct is keyed by the id of its access chain.
	HashMap<uint32_t, uint64_t> member_pointers;
	HashSet<uint64_t> atomic_members;
	HashSet<uint32_t> atomic_variables;
	// Whether struct layouts follow the uniform address space rules or the storage ones.
	bool uniform_layout = false;

	// State of the function being written.
	const SpirvFunction *fn = nullptr;
	String out;
	int depth = 0;
	HashSet<uint32_t> emitted;
	// Values that a later block reads from outside the scope that defines them, so they become function level vars.
	HashSet<uint32_t> hoisted;
	LocalVector<Frame> frames;
	HashMap<uint32_t, String> places;
	uint32_t return_type = 0;

	// wgsl_types.cpp
	void fail(const String &in_what);
	[[nodiscard]] String describe(const SpirvInstruction &in_inst) const;
	[[nodiscard]] String ident(const char *in_prefix, uint32_t in_id_arg) const;
	[[nodiscard]] String member_name(uint32_t in_struct, uint32_t in_index) const;
	[[nodiscard]] String number(uint32_t in_value) const { return String::num_uint64(in_value); }
	[[nodiscard]] uint32_t pointee(uint32_t in_pointer_type) const { return module.defs[in_pointer_type].operand(2); }
	[[nodiscard]] uint32_t value_type(uint32_t in_id_arg) const;
	[[nodiscard]] uint32_t component_type(uint32_t in_type_arg) const;
	[[nodiscard]] uint32_t component_count(uint32_t in_type_arg) const;
	[[nodiscard]] String scalar_name(uint32_t in_scalar_type);
	[[nodiscard]] String with_component(uint32_t in_type_arg, const String &in_component);
	[[nodiscard]] String convert(const String &in_expr, uint32_t in_type_arg, const String &in_component, bool in_bitcast);
	[[nodiscard]] String type_name(uint32_t in_id_arg);
	[[nodiscard]] String build_type_name(uint32_t in_id_arg);
	[[nodiscard]] String address_space(spv::StorageClass in_class);
	[[nodiscard]] uint32_t array_length(uint32_t in_length_id);
	[[nodiscard]] String declare_struct(uint32_t in_id_arg);
	[[nodiscard]] WgslLayout layout_of(uint32_t in_type_arg);
	[[nodiscard]] uint32_t array_stride(uint32_t in_array_type);
	[[nodiscard]] String float_literal(float in_value);
	[[nodiscard]] String constant_literal(const SpirvInstruction &in_const);
	[[nodiscard]] String const_expr(uint32_t in_id_arg);
	[[nodiscard]] String build_const_expr(const SpirvInstruction &in_const);
	void check_module_initializer(const String &in_expr, const String &in_name_arg);
	[[nodiscard]] String zero(uint32_t in_type_arg);
	[[nodiscard]] String value(uint32_t in_id_arg);
	[[nodiscard]] bool is_constant(uint32_t in_id_arg) const;

	// wgsl_globals.cpp
	void scan_resources();
	void scan_instruction(const SpirvInstruction &in_inst);
	void note_used_variables(const SpirvInstruction &in_inst);
	void scan_load(const SpirvInstruction &in_inst);
	void scan_access_chain(const SpirvInstruction &in_inst);
	void scan_call(const SpirvInstruction &in_inst);
	void scan_atomic(const SpirvInstruction &in_inst);
	[[nodiscard]] bool is_atomic_pointer(uint32_t in_id_arg) const;
	void note_written(uint32_t in_pointer);
	void propagate_resource_kinds();
	[[nodiscard]] bool propagate_call(const SpirvInstruction &in_call);
	[[nodiscard]] uint32_t resource_type(uint32_t in_var_arg) const;
	[[nodiscard]] uint32_t resource_count(uint32_t in_var_arg);
	[[nodiscard]] bool is_resource_pointer(uint32_t in_id_arg) const;
	[[nodiscard]] bool is_unused_resource(uint32_t in_id_arg) const;
	[[nodiscard]] WgslOrigin resource_origin(uint32_t in_var_arg, uint32_t in_index) const;
	[[nodiscard]] String sampler_type(uint32_t in_var_id) const { return comparison_samplers.has(in_var_id) ? "sampler_comparison" : "sampler"; }
	[[nodiscard]] String resource_parameters(uint32_t in_id_arg);
	[[nodiscard]] String resource_arguments(uint32_t in_id_arg);
	[[nodiscard]] WgslImageInfo image_info(uint32_t in_image_type) const;
	[[nodiscard]] bool is_depth_texture(uint32_t in_var_arg, const WgslImageInfo &in_info) const { return in_info.depth || depth_textures.has(in_var_arg); }
	void declare_globals();
	void declare_global(uint32_t in_id_arg);
	void declare_resource(uint32_t in_id_arg);
	void declare_images(uint32_t in_id_arg, const WgslImageInfo &in_info, bool in_arrayed);
	[[nodiscard]] String resource_error(uint32_t in_id_arg, spv::Op in_kind, bool in_arrayed);
	void declare_block(uint32_t in_id_arg);
	void declare_plain(uint32_t in_id_arg);
	[[nodiscard]] String binding_attributes(uint32_t in_id_arg, uint32_t in_half, int in_element = -1);
	[[nodiscard]] String texture_type(uint32_t in_var_id, const WgslImageInfo &in_info);
	[[nodiscard]] String storage_access(uint32_t in_var_id);
	[[nodiscard]] String texture_name(uint32_t in_var_id) const { return ident("t", in_var_id); }
	[[nodiscard]] String sampler_name(uint32_t in_var_id) const { return ident("s", in_var_id); }
	void emit_entry_point(uint32_t in_index);
	[[nodiscard]] String entry_inputs(const String &in_prefix, const LocalVector<WgslIoEntry> &in_inputs, bool in_fragment, String &out_copies);
	[[nodiscard]] String entry_outputs(const String &in_prefix, const LocalVector<WgslIoEntry> &in_outputs, bool in_vertex, String &out_writes);
	void collect_io(const SpirvEntryPoint &in_entry, spv::StorageClass in_class, LocalVector<WgslIoEntry> &out_entries);
	[[nodiscard]] String add_subpass_position(LocalVector<WgslIoEntry> &out_inputs);
	[[nodiscard]] uint32_t float4_type();
	void add_io_entry(uint32_t in_owner, int in_member, uint32_t in_type_arg, const String &in_place_arg, LocalVector<WgslIoEntry> &out_entries);
	void add_io_array(uint32_t in_id_arg, uint32_t in_array_type, LocalVector<WgslIoEntry> &out_entries);
	[[nodiscard]] String io_member(const WgslIoEntry &in_entry, const String &in_name_arg, bool in_vertex_output, bool in_fragment_input);
	[[nodiscard]] String builtin_attribute(spv::BuiltIn in_builtin, String &out_type_arg);
	[[nodiscard]] String workgroup_size(const SpirvEntryPoint &in_entry);

	// wgsl_ops.cpp
	void emit_instruction(const SpirvInstruction &in_inst);
	void emit_value(const SpirvInstruction &in_inst, const String &in_expr);
	void emit_memory(const SpirvInstruction &in_inst);
	void emit_access_chain(const SpirvInstruction &in_inst);
	void emit_call(const SpirvInstruction &in_inst);
	[[nodiscard]] const WgslOrigin *dynamic_element_argument(const SpirvInstruction &in_inst) const;
	[[nodiscard]] String call_text(const SpirvInstruction &in_inst, uint32_t in_element, uint32_t in_switched);
	void emit_insert(const SpirvInstruction &in_inst);
	void emit_barrier(const SpirvInstruction &in_inst);
	[[nodiscard]] bool is_glsl_instruction(const SpirvInstruction &in_inst, uint32_t in_code_arg) const;
	void emit_modf(const SpirvInstruction &in_inst);
	void emit_atomic(const SpirvInstruction &in_inst);
	[[nodiscard]] String pure_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String arithmetic_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String comparison_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String conversion_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String shift_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String unary_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String signed_mod_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String float_class_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String logical_copy_expr(const String &in_source, uint32_t in_to, uint32_t in_from);
	[[nodiscard]] String bit_field_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String composite_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String swizzle_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String ext_inst_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String matrix_inverse_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String spec_op_expr(const SpirvInstruction &in_inst);
	[[nodiscard]] String operand_as(uint32_t in_id_arg, const String &in_scalar);
	[[nodiscard]] String retype(const String &in_expr, uint32_t in_type_arg, const String &in_computed);
	[[nodiscard]] String place(uint32_t in_id_arg);
	[[nodiscard]] String pointer_argument(uint32_t in_id_arg);
	[[nodiscard]] String member_path(uint32_t in_type_arg, const SpirvInstruction &in_inst, uint32_t in_first, bool in_literal);

	// wgsl_images.cpp
	void emit_image(const SpirvInstruction &in_inst);
	void emit_switched_image(const SpirvInstruction &in_inst, const WgslOrigin &in_origin);
	[[nodiscard]] String image_text(const SpirvInstruction &in_inst, const WgslTarget &in_target);
	[[nodiscard]] String image_store_text(const SpirvInstruction &in_inst, const WgslTarget &in_target);
	[[nodiscard]] WgslTarget target_of(const WgslOrigin &in_origin, uint32_t in_element) const;
	[[nodiscard]] WgslImageOperands image_operands(const SpirvInstruction &in_inst, uint32_t in_mask_index);
	[[nodiscard]] String sample_arguments(const SpirvInstruction &in_inst, const WgslTarget &in_target, const WgslImageOperands &in_operands);
	[[nodiscard]] String depth_read_expr(const SpirvInstruction &in_inst, const WgslTarget &in_target, const WgslImageOperands &in_operands);
	[[nodiscard]] String image_sample_expr(const SpirvInstruction &in_inst, const WgslTarget &in_target);
	[[nodiscard]] String sample_extra(const SpirvInstruction &in_inst, const WgslImageOperands &in_operands, const WgslTarget &in_target);
	[[nodiscard]] String projected_coordinates(const WgslImageInfo &in_info, uint32_t in_coord);
	[[nodiscard]] String projected_reference(const WgslImageInfo &in_info, const SpirvInstruction &in_inst);
	[[nodiscard]] WgslImageInfo var_image_info(uint32_t in_var_arg) const;
	[[nodiscard]] String image_texel_expr(const SpirvInstruction &in_inst, const WgslTarget &in_target);
	[[nodiscard]] String image_query_expr(const SpirvInstruction &in_inst, const WgslTarget &in_target);
	[[nodiscard]] String texture_coordinates(const WgslImageInfo &in_info, uint32_t in_coord, String &out_layer);
	[[nodiscard]] String constant_operand(uint32_t in_id_arg);
	[[nodiscard]] const WgslOrigin *origin_of(uint32_t in_id_arg);

	// wgsl_flow.cpp
	void emit_function(const SpirvFunction &in_function);
	void emit_block(uint32_t in_label);
	void emit_plain_block(const SpirvBlock &in_block_arg);
	void emit_terminator(const SpirvBlock &in_block_arg);
	void emit_selection(const SpirvBlock &in_block_arg);
	void emit_switch(const SpirvBlock &in_block_arg);
	void emit_loop(const SpirvBlock &in_block_arg);
	void emit_conditional_exit(const SpirvBlock &in_block_arg);
	void emit_break_if(const SpirvBlock &in_block_arg);
	void emit_guarded_phis(const SpirvBlock &in_from, uint32_t in_target, const String &in_condition);
	void emit_arm(const SpirvBlock &in_from, uint32_t in_target, const Frame &in_frame_arg);
	void emit_transfer(const SpirvBlock &in_from, uint32_t in_target, bool in_assign_phis);
	void emit_phi_assignments(const SpirvBlock &in_from, uint32_t in_target);
	void emit_return_zero();
	void find_hoisted();
	void declare_function_vars();
	[[nodiscard]] bool defines_value(const SpirvInstruction &in_inst) const;
	[[nodiscard]] Jump classify(uint32_t in_target) const;
	[[nodiscard]] bool is_exit(uint32_t in_target) const;
	[[nodiscard]] const SpirvBlock *block_for(uint32_t in_label) const;
	void line(const String &in_text);
	void open(const String &in_text);
	void close();

	[[nodiscard]] String assemble() const;
	[[nodiscard]] String helper_functions() const;
};
