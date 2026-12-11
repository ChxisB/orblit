/**************************************************************************/
/*  spirv_module.h                                                        */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The utility code has HasResultAndType and the name tables.
#define SPV_ENABLE_UTILITY_CODE
#include "spirv.hpp11"

struct SpirvInstruction {
	spv::Op op = spv::Op::OpNop;
	// The operand words, after the opcode word. The module owns them.
	const uint32_t *words = nullptr;
	uint32_t count = 0;

	[[nodiscard]] uint32_t operand(uint32_t in_index) const { return in_index < count ? words[in_index] : 0; }
};

struct SpirvBlock {
	uint32_t label = 0;
	LocalVector<SpirvInstruction> phis;
	// Every instruction between the label and the terminator, except phis and merges.
	LocalVector<SpirvInstruction> body;
	SpirvInstruction terminator;
	uint32_t merge = 0;
	uint32_t continue_target = 0;
	bool is_loop = false;
};

struct SpirvFunction {
	uint32_t id = 0;
	LocalVector<SpirvInstruction> params;
	LocalVector<SpirvBlock> blocks;

	[[nodiscard]] int find_block(uint32_t in_label) const;
};

struct SpirvDecoration {
	spv::Decoration kind = spv::Decoration::RelaxedPrecision;
	uint32_t argument = 0;
};

struct SpirvEntryPoint {
	spv::ExecutionModel model = spv::ExecutionModel::Vertex;
	uint32_t function = 0;
	String name;
	LocalVector<uint32_t> interface;
	uint32_t local_size[3] = { 1, 1, 1 };
	uint32_t local_size_ids[3] = {};
};

// A parsed module. `parse` is the only way to fill one in.
struct SpirvModule {
	Vector<uint32_t> words;
	uint32_t bound = 0;
	// The instruction that defines each id, for types, constants, variables and values.
	LocalVector<SpirvInstruction> defs;
	// Types, constants and variables in module order.
	LocalVector<uint32_t> globals;
	LocalVector<SpirvFunction> functions;
	LocalVector<SpirvEntryPoint> entry_points;
	HashMap<uint32_t, String> imports;

	[[nodiscard]] bool parse(const Vector<uint8_t> &in_bytes_arg, String &out_error_arg);

	// A member of -1 asks about the id itself.
	[[nodiscard]] bool has_decoration(uint32_t in_id_arg, spv::Decoration in_kind, int in_member = -1) const;
	[[nodiscard]] uint32_t decoration_argument(uint32_t in_id_arg, spv::Decoration in_kind, int in_member = -1) const;
	[[nodiscard]] String name(uint32_t in_id_arg, int in_member = -1) const;
	[[nodiscard]] spv::Op op_of(uint32_t in_id_arg) const { return in_id_arg < defs.size() ? defs[in_id_arg].op : spv::Op::OpNop; }

private:
	bool function_open = false;
	HashMap<uint64_t, LocalVector<SpirvDecoration>> decorations;
	HashMap<uint64_t, String> names;

	static uint64_t key(uint32_t in_id_arg, int in_member) { return (uint64_t(in_id_arg) << 32) | uint64_t(in_member + 1); }

	bool parse_instruction(const SpirvInstruction &in_inst, String &out_error_arg);
	bool parse_function_instruction(const SpirvInstruction &in_inst, String &out_error_arg);
	bool set_def(uint32_t in_id_arg, const SpirvInstruction &in_inst, String &out_error_arg);
	void parse_entry_point(const SpirvInstruction &in_inst);
	void parse_execution_mode(const SpirvInstruction &in_inst);
};

// Reads a nul terminated literal string packed into words. `out_words` gets the number of words it took.
[[nodiscard]] String spirv_read_string(const uint32_t *in_words, uint32_t in_count, uint32_t &out_words);
