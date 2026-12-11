/**************************************************************************/
/*  spirv_module.cpp                                                      */

#include "spirv_module.h"

String spirv_read_string(const uint32_t *in_words, uint32_t in_count, uint32_t &out_words) {
	CharString text;
	out_words = 0;
	for (uint32_t i = 0; i < in_count; i++) {
		out_words++;
		for (uint32_t shift = 0; shift < 32; shift += 8) {
			const char c = char((in_words[i] >> shift) & 0xff);
			if (c == 0) {
				return String::utf8(text.get_data(), text.length());
			}
			text += c;
		}
	}
	return String::utf8(text.get_data(), text.length());
}

int SpirvFunction::find_block(uint32_t in_label) const {
	for (uint32_t i = 0; i < blocks.size(); i++) {
		if (blocks[i].label == in_label) {
			return int(i);
		}
	}
	return -1;
}

// The result id is the first operand, or the second when a result type comes first.
static uint32_t result_id(const SpirvInstruction &in_inst) {
	bool has_result = false;
	bool has_type = false;
	spv::HasResultAndType(in_inst.op, &has_result, &has_type);
	if (!has_result) {
		return 0;
	}
	return in_inst.operand(has_type ? 1 : 0);
}

bool SpirvModule::has_decoration(uint32_t in_id_arg, spv::Decoration in_kind, int in_member) const {
	const LocalVector<SpirvDecoration> *list = decorations.getptr(key(in_id_arg, in_member));
	if (list == nullptr) {
		return false;
	}
	for (const SpirvDecoration &d : *list) {
		if (d.kind == in_kind) {
			return true;
		}
	}
	return false;
}

uint32_t SpirvModule::decoration_argument(uint32_t in_id_arg, spv::Decoration in_kind, int in_member) const {
	const LocalVector<SpirvDecoration> *list = decorations.getptr(key(in_id_arg, in_member));
	if (list == nullptr) {
		return 0;
	}
	for (const SpirvDecoration &d : *list) {
		if (d.kind == in_kind) {
			return d.argument;
		}
	}
	return 0;
}

String SpirvModule::name(uint32_t in_id_arg, int in_member) const {
	const String *found = names.getptr(key(in_id_arg, in_member));
	return found == nullptr ? String() : *found;
}

bool SpirvModule::parse(const Vector<uint8_t> &in_bytes_arg, String &out_error_arg) {
	if (in_bytes_arg.size() < 20 || in_bytes_arg.size() % 4 != 0) {
		out_error_arg = "Not a SPIR-V module: the size is not a whole number of words.";
		return false;
	}
	words.resize(in_bytes_arg.size() / 4);
	memcpy(words.ptrw(), in_bytes_arg.ptr(), in_bytes_arg.size());
	if (words[0] != spv::MagicNumber) {
		out_error_arg = "Not a SPIR-V module: the magic number is wrong.";
		return false;
	}
	bound = words[3];
	// Every id a module defines costs at least two words, so a bound far beyond the size is a hostile header.
	if (bound > uint32_t(words.size()) * 2) {
		out_error_arg = "Broken SPIR-V: the id bound is larger than the module can use.";
		return false;
	}
	defs.resize(bound);
	uint32_t cursor = 5;
	while (cursor < uint32_t(words.size())) {
		const uint32_t head = words[cursor];
		const uint32_t count = head >> 16;
		if (count == 0 || cursor + count > uint32_t(words.size())) {
			out_error_arg = "Broken SPIR-V: an instruction runs past the end.";
			return false;
		}
		SpirvInstruction inst;
		inst.op = spv::Op(head & 0xffff);
		inst.words = words.ptr() + cursor + 1;
		inst.count = count - 1;
		cursor += count;
		if (!parse_instruction(inst, out_error_arg)) {
			return false;
		}
	}
	return true;
}

// F2: the opcodes here are a list of cases, so the switch is data.
bool SpirvModule::parse_instruction(const SpirvInstruction &in_inst, String &out_error_arg) {
	if (function_open) {
		return parse_function_instruction(in_inst, out_error_arg);
	}
	uint32_t used = 0;
	switch (in_inst.op) {
		case spv::Op::OpName:
			names[key(in_inst.operand(0), -1)] = spirv_read_string(in_inst.words + 1, in_inst.count - 1, used);
			return true;
		case spv::Op::OpMemberName:
			names[key(in_inst.operand(0), int(in_inst.operand(1)))] = spirv_read_string(in_inst.words + 2, in_inst.count - 2, used);
			return true;
		case spv::Op::OpDecorate:
			decorations[key(in_inst.operand(0), -1)].push_back({ spv::Decoration(in_inst.operand(1)), in_inst.operand(2) });
			return true;
		case spv::Op::OpMemberDecorate:
			decorations[key(in_inst.operand(0), int(in_inst.operand(1)))].push_back({ spv::Decoration(in_inst.operand(2)), in_inst.operand(3) });
			return true;
		case spv::Op::OpEntryPoint:
			parse_entry_point(in_inst);
			return true;
		case spv::Op::OpExecutionMode:
		case spv::Op::OpExecutionModeId:
			parse_execution_mode(in_inst);
			return true;
		case spv::Op::OpExtInstImport:
			imports[in_inst.operand(0)] = spirv_read_string(in_inst.words + 1, in_inst.count - 1, used);
			return true;
		case spv::Op::OpFunction:
			functions.push_back(SpirvFunction());
			functions[functions.size() - 1].id = in_inst.operand(1);
			function_open = true;
			return set_def(in_inst.operand(1), in_inst, out_error_arg);
		case spv::Op::OpDecorationGroup:
		case spv::Op::OpGroupDecorate:
		case spv::Op::OpGroupMemberDecorate:
			out_error_arg = String("Decoration groups are not supported: ") + spv::OpToString(in_inst.op);
			return false;
		default:
			break;
	}
	const uint32_t id = result_id(in_inst);
	if (id != 0 && id < bound && in_inst.op != spv::Op::OpString) {
		defs[id] = in_inst;
		globals.push_back(id);
	}
	return true;
}

bool SpirvModule::set_def(uint32_t in_id_arg, const SpirvInstruction &in_inst, String &out_error_arg) {
	if (in_id_arg >= bound) {
		out_error_arg = String("Broken SPIR-V: the id ") + itos(in_id_arg) + " is not below the bound " + itos(bound) + ".";
		return false;
	}
	defs[in_id_arg] = in_inst;
	return true;
}

bool SpirvModule::parse_function_instruction(const SpirvInstruction &in_inst, String &out_error_arg) {
	SpirvFunction &fn = functions[functions.size() - 1];
	if (in_inst.op == spv::Op::OpFunctionEnd) {
		function_open = false;
		return true;
	}
	if (in_inst.op == spv::Op::OpFunctionParameter) {
		fn.params.push_back(in_inst);
		return set_def(in_inst.operand(1), in_inst, out_error_arg);
	}
	if (in_inst.op == spv::Op::OpLabel) {
		SpirvBlock block;
		block.label = in_inst.operand(0);
		fn.blocks.push_back(block);
		return set_def(block.label, in_inst, out_error_arg);
	}
	if (fn.blocks.is_empty()) {
		out_error_arg = String("Broken SPIR-V: ") + spv::OpToString(in_inst.op) + " before the first label.";
		return false;
	}
	SpirvBlock &block = fn.blocks[fn.blocks.size() - 1];
	switch (in_inst.op) {
		case spv::Op::OpLine:
		case spv::Op::OpNoLine:
			return true;
		case spv::Op::OpPhi:
			block.phis.push_back(in_inst);
			return set_def(in_inst.operand(1), in_inst, out_error_arg);
		case spv::Op::OpSelectionMerge:
			block.merge = in_inst.operand(0);
			return true;
		case spv::Op::OpLoopMerge:
			block.merge = in_inst.operand(0);
			block.continue_target = in_inst.operand(1);
			block.is_loop = true;
			return true;
		case spv::Op::OpBranch:
		case spv::Op::OpBranchConditional:
		case spv::Op::OpSwitch:
		case spv::Op::OpReturn:
		case spv::Op::OpReturnValue:
		case spv::Op::OpKill:
		case spv::Op::OpTerminateInvocation:
		case spv::Op::OpUnreachable:
			block.terminator = in_inst;
			return true;
		default:
			break;
	}
	const uint32_t id = result_id(in_inst);
	if (id != 0 && id < bound) {
		defs[id] = in_inst;
	}
	block.body.push_back(in_inst);
	return true;
}

void SpirvModule::parse_entry_point(const SpirvInstruction &in_inst) {
	SpirvEntryPoint entry;
	entry.model = spv::ExecutionModel(in_inst.operand(0));
	entry.function = in_inst.operand(1);
	uint32_t used = 0;
	entry.name = spirv_read_string(in_inst.words + 2, in_inst.count - 2, used);
	for (uint32_t i = 2 + used; i < in_inst.count; i++) {
		entry.interface.push_back(in_inst.words[i]);
	}
	entry_points.push_back(entry);
}

void SpirvModule::parse_execution_mode(const SpirvInstruction &in_inst) {
	for (SpirvEntryPoint &entry : entry_points) {
		if (entry.function != in_inst.operand(0)) {
			continue;
		}
		const spv::ExecutionMode mode = spv::ExecutionMode(in_inst.operand(1));
		for (uint32_t i = 0; i < 3; i++) {
			if (mode == spv::ExecutionMode::LocalSize) {
				entry.local_size[i] = in_inst.operand(2 + i);
			} else if (mode == spv::ExecutionMode::LocalSizeId) {
				entry.local_size_ids[i] = in_inst.operand(2 + i);
			}
		}
	}
}
