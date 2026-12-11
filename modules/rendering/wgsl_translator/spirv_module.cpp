/**************************************************************************/
/*  spirv_module.cpp                                                      */

#include "spirv_module.h"

String spirv_read_string(const uint32_t *p_words, uint32_t p_count, uint32_t &r_words) {
	CharString text;
	r_words = 0;
	for (uint32_t i = 0; i < p_count; i++) {
		r_words++;
		for (uint32_t shift = 0; shift < 32; shift += 8) {
			const char c = char((p_words[i] >> shift) & 0xff);
			if (c == 0) {
				return String::utf8(text.get_data(), text.length());
			}
			text += c;
		}
	}
	return String::utf8(text.get_data(), text.length());
}

int SpirvFunction::find_block(uint32_t p_label) const {
	for (uint32_t i = 0; i < blocks.size(); i++) {
		if (blocks[i].label == p_label) {
			return int(i);
		}
	}
	return -1;
}

// The result id is the first operand, or the second when a result type comes first.
static uint32_t result_id(const SpirvInstruction &p_inst) {
	bool has_result = false;
	bool has_type = false;
	spv::HasResultAndType(p_inst.op, &has_result, &has_type);
	if (!has_result) {
		return 0;
	}
	return p_inst.operand(has_type ? 1 : 0);
}

bool SpirvModule::has_decoration(uint32_t p_id, spv::Decoration p_kind, int p_member) const {
	const LocalVector<SpirvDecoration> *list = decorations.getptr(key(p_id, p_member));
	if (list == nullptr) {
		return false;
	}
	for (const SpirvDecoration &d : *list) {
		if (d.kind == p_kind) {
			return true;
		}
	}
	return false;
}

uint32_t SpirvModule::decoration_argument(uint32_t p_id, spv::Decoration p_kind, int p_member) const {
	const LocalVector<SpirvDecoration> *list = decorations.getptr(key(p_id, p_member));
	if (list == nullptr) {
		return 0;
	}
	for (const SpirvDecoration &d : *list) {
		if (d.kind == p_kind) {
			return d.argument;
		}
	}
	return 0;
}

String SpirvModule::name(uint32_t p_id, int p_member) const {
	const String *found = names.getptr(key(p_id, p_member));
	return found == nullptr ? String() : *found;
}

bool SpirvModule::parse(const Vector<uint8_t> &p_bytes, String &r_error) {
	if (p_bytes.size() < 20 || p_bytes.size() % 4 != 0) {
		r_error = "Not a SPIR-V module: the size is not a whole number of words.";
		return false;
	}
	words.resize(p_bytes.size() / 4);
	memcpy(words.ptrw(), p_bytes.ptr(), p_bytes.size());
	if (words[0] != spv::MagicNumber) {
		r_error = "Not a SPIR-V module: the magic number is wrong.";
		return false;
	}
	bound = words[3];
	// Every id a module defines costs at least two words, so a bound far beyond the size is a hostile header.
	if (bound > uint32_t(words.size()) * 2) {
		r_error = "Broken SPIR-V: the id bound is larger than the module can use.";
		return false;
	}
	defs.resize(bound);
	uint32_t cursor = 5;
	while (cursor < uint32_t(words.size())) {
		const uint32_t head = words[cursor];
		const uint32_t count = head >> 16;
		if (count == 0 || cursor + count > uint32_t(words.size())) {
			r_error = "Broken SPIR-V: an instruction runs past the end.";
			return false;
		}
		SpirvInstruction inst;
		inst.op = spv::Op(head & 0xffff);
		inst.words = words.ptr() + cursor + 1;
		inst.count = count - 1;
		cursor += count;
		if (!parse_instruction(inst, r_error)) {
			return false;
		}
	}
	return true;
}

// F2: the opcodes here are a list of cases, so the switch is data.
bool SpirvModule::parse_instruction(const SpirvInstruction &p_inst, String &r_error) {
	if (function_open) {
		return parse_function_instruction(p_inst, r_error);
	}
	uint32_t used = 0;
	switch (p_inst.op) {
		case spv::Op::OpName:
			names[key(p_inst.operand(0), -1)] = spirv_read_string(p_inst.words + 1, p_inst.count - 1, used);
			return true;
		case spv::Op::OpMemberName:
			names[key(p_inst.operand(0), int(p_inst.operand(1)))] = spirv_read_string(p_inst.words + 2, p_inst.count - 2, used);
			return true;
		case spv::Op::OpDecorate:
			decorations[key(p_inst.operand(0), -1)].push_back({ spv::Decoration(p_inst.operand(1)), p_inst.operand(2) });
			return true;
		case spv::Op::OpMemberDecorate:
			decorations[key(p_inst.operand(0), int(p_inst.operand(1)))].push_back({ spv::Decoration(p_inst.operand(2)), p_inst.operand(3) });
			return true;
		case spv::Op::OpEntryPoint:
			parse_entry_point(p_inst);
			return true;
		case spv::Op::OpExecutionMode:
		case spv::Op::OpExecutionModeId:
			parse_execution_mode(p_inst);
			return true;
		case spv::Op::OpExtInstImport:
			imports[p_inst.operand(0)] = spirv_read_string(p_inst.words + 1, p_inst.count - 1, used);
			return true;
		case spv::Op::OpFunction:
			functions.push_back(SpirvFunction());
			functions[functions.size() - 1].id = p_inst.operand(1);
			function_open = true;
			return set_def(p_inst.operand(1), p_inst, r_error);
		case spv::Op::OpDecorationGroup:
		case spv::Op::OpGroupDecorate:
		case spv::Op::OpGroupMemberDecorate:
			r_error = String("Decoration groups are not supported: ") + spv::OpToString(p_inst.op);
			return false;
		default:
			break;
	}
	const uint32_t id = result_id(p_inst);
	if (id != 0 && id < bound && p_inst.op != spv::Op::OpString) {
		defs[id] = p_inst;
		globals.push_back(id);
	}
	return true;
}

bool SpirvModule::set_def(uint32_t p_id, const SpirvInstruction &p_inst, String &r_error) {
	if (p_id >= bound) {
		r_error = String("Broken SPIR-V: the id ") + itos(p_id) + " is not below the bound " + itos(bound) + ".";
		return false;
	}
	defs[p_id] = p_inst;
	return true;
}

bool SpirvModule::parse_function_instruction(const SpirvInstruction &p_inst, String &r_error) {
	SpirvFunction &fn = functions[functions.size() - 1];
	if (p_inst.op == spv::Op::OpFunctionEnd) {
		function_open = false;
		return true;
	}
	if (p_inst.op == spv::Op::OpFunctionParameter) {
		fn.params.push_back(p_inst);
		return set_def(p_inst.operand(1), p_inst, r_error);
	}
	if (p_inst.op == spv::Op::OpLabel) {
		SpirvBlock block;
		block.label = p_inst.operand(0);
		fn.blocks.push_back(block);
		return set_def(block.label, p_inst, r_error);
	}
	if (fn.blocks.is_empty()) {
		r_error = String("Broken SPIR-V: ") + spv::OpToString(p_inst.op) + " before the first label.";
		return false;
	}
	SpirvBlock &block = fn.blocks[fn.blocks.size() - 1];
	switch (p_inst.op) {
		case spv::Op::OpLine:
		case spv::Op::OpNoLine:
			return true;
		case spv::Op::OpPhi:
			block.phis.push_back(p_inst);
			return set_def(p_inst.operand(1), p_inst, r_error);
		case spv::Op::OpSelectionMerge:
			block.merge = p_inst.operand(0);
			return true;
		case spv::Op::OpLoopMerge:
			block.merge = p_inst.operand(0);
			block.continue_target = p_inst.operand(1);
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
			block.terminator = p_inst;
			return true;
		default:
			break;
	}
	const uint32_t id = result_id(p_inst);
	if (id != 0 && id < bound) {
		defs[id] = p_inst;
	}
	block.body.push_back(p_inst);
	return true;
}

void SpirvModule::parse_entry_point(const SpirvInstruction &p_inst) {
	SpirvEntryPoint entry;
	entry.model = spv::ExecutionModel(p_inst.operand(0));
	entry.function = p_inst.operand(1);
	uint32_t used = 0;
	entry.name = spirv_read_string(p_inst.words + 2, p_inst.count - 2, used);
	for (uint32_t i = 2 + used; i < p_inst.count; i++) {
		entry.interface.push_back(p_inst.words[i]);
	}
	entry_points.push_back(entry);
}

void SpirvModule::parse_execution_mode(const SpirvInstruction &p_inst) {
	for (SpirvEntryPoint &entry : entry_points) {
		if (entry.function != p_inst.operand(0)) {
			continue;
		}
		const spv::ExecutionMode mode = spv::ExecutionMode(p_inst.operand(1));
		for (uint32_t i = 0; i < 3; i++) {
			if (mode == spv::ExecutionMode::LocalSize) {
				entry.local_size[i] = p_inst.operand(2 + i);
			} else if (mode == spv::ExecutionMode::LocalSizeId) {
				entry.local_size_ids[i] = p_inst.operand(2 + i);
			}
		}
	}
}
