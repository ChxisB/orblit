/**************************************************************************/
/*  wgsl_flow.cpp                                                         */

#include "wgsl_emitter.h"

namespace {

// Marks every value that `in_inst` reads from a block other than `in_label`.
// The scan reads every operand word, so a literal that equals a value id hoists that value too. That costs a
// variable and nothing else.
void hoist_uses(const SpirvInstruction &in_inst, uint32_t in_label, const HashMap<uint32_t, uint32_t> &in_defined_in, HashSet<uint32_t> &out_hoisted) {
	// An access chain is written out where it is used, so its indices must be visible there.
	const bool chain = in_inst.op == spv::Op::OpAccessChain || in_inst.op == spv::Op::OpInBoundsAccessChain;
	for (uint32_t i = 0; i < in_inst.count; i++) {
		const uint32_t *home = in_defined_in.getptr(in_inst.operand(i));
		if (home != nullptr && (*home != in_label || chain)) {
			out_hoisted.insert(in_inst.operand(i));
		}
	}
}

} // namespace

void WgslEmitter::line(const String &in_text) {
	out += String("\t").repeat(depth) + in_text + "\n";
}

void WgslEmitter::open(const String &in_text) {
	line(in_text);
	depth++;
}

void WgslEmitter::close() {
	depth--;
	line("}");
}

bool WgslEmitter::defines_value(const SpirvInstruction &in_inst) const {
	bool has_result = false;
	bool has_type = false;
	spv::HasResultAndType(in_inst.op, &has_result, &has_type);
	if (!has_result || !has_type || module.op_of(in_inst.operand(0)) == spv::Op::OpTypeVoid) {
		return false;
	}
	switch (in_inst.op) {
		case spv::Op::OpNop:
		case spv::Op::OpUndef:
		case spv::Op::OpSampledImage:
		case spv::Op::OpImage:
		case spv::Op::OpVariable:
		case spv::Op::OpAccessChain:
		case spv::Op::OpInBoundsAccessChain:
			return false;
		case spv::Op::OpLoad:
			return !origins.has(in_inst.operand(1));
		default:
			return true;
	}
}

// WGSL scopes a `let` to its block. A value that another block reads becomes a variable at the top of the function.
void WgslEmitter::find_hoisted() {
	HashMap<uint32_t, uint32_t> defined_in;
	// Values of the entry block sit at function scope, so every later block can see them.
	for (uint32_t b = 1; b < fn->blocks.size(); b++) {
		for (const SpirvInstruction &inst : fn->blocks[b].body) {
			if (defines_value(inst)) {
				defined_in[inst.operand(1)] = fn->blocks[b].label;
			}
		}
	}
	for (const SpirvBlock &block : fn->blocks) {
		for (const SpirvInstruction &inst : block.body) {
			hoist_uses(inst, block.label, defined_in, hoisted);
		}
		hoist_uses(block.terminator, block.label, defined_in, hoisted);
		for (const SpirvInstruction &phi : block.phis) {
			// A phi value is read on the edge, in the block it comes from.
			for (uint32_t i = 2; i + 1 < phi.count; i += 2) {
				const uint32_t *home = defined_in.getptr(phi.operand(i));
				if (home != nullptr && *home != phi.operand(i + 1)) {
					hoisted.insert(phi.operand(i));
				}
			}
		}
	}
}

void WgslEmitter::declare_function_vars() {
	for (const SpirvBlock &block : fn->blocks) {
		for (const SpirvInstruction &phi : block.phis) {
			line("var phi" + number(phi.operand(1)) + ": " + type_name(phi.operand(0)) + ";");
		}
		for (const SpirvInstruction &inst : block.body) {
			if (defines_value(inst) && hoisted.has(inst.operand(1))) {
				line("var _" + number(inst.operand(1)) + ": " + type_name(inst.operand(0)) + ";");
			}
		}
	}
}

void WgslEmitter::emit_function(const SpirvFunction &in_function) {
	fn = &in_function;
	out = String();
	depth = 1;
	emitted.clear();
	hoisted.clear();
	frames.clear();
	places.clear();
	return_type = module.defs[in_function.id].operand(0);
	if (in_function.blocks.is_empty()) {
		fail("A function has no body.");
		return;
	}
	String params;
	for (const SpirvInstruction &param : in_function.params) {
		if (is_resource_pointer(param.operand(1))) {
			append_argument(params, resource_parameters(param.operand(1)));
			continue;
		}
		const bool pointer = module.op_of(param.operand(0)) == spv::Op::OpTypePointer;
		append_argument(params, String(pointer ? "p" : "a") + number(param.operand(1)) + ": " + type_name(param.operand(0)));
	}
	const bool is_void = module.op_of(return_type) == spv::Op::OpTypeVoid;
	const String header = "fn " + ident("f", in_function.id) + "(" + params + ")" + (is_void ? String() : " -> " + type_name(return_type)) + " {\n";
	find_hoisted();
	declare_function_vars();
	emit_block(in_function.blocks[0].label);
	if (!is_void) {
		// WGSL needs a return on every path, including the ones the structure analysis cannot see end.
		line("return " + zero(return_type) + ";");
	}
	functions += header + out + "}\n\n";
}

const SpirvBlock *WgslEmitter::block_for(uint32_t in_label) const {
	const int index = fn->find_block(in_label);
	return index < 0 ? nullptr : &fn->blocks[index];
}

void WgslEmitter::emit_block(uint32_t in_label) {
	const SpirvBlock *block = block_for(in_label);
	if (block == nullptr) {
		fail("A branch goes to a block that does not exist.");
		return;
	}
	if (emitted.has(in_label)) {
		fail("The control flow is not structured: a block is reached twice, which a fallthrough or a goto does.");
		return;
	}
	emitted.insert(in_label);
	if (block->is_loop) {
		emit_loop(*block);
		return;
	}
	emit_plain_block(*block);
	emit_terminator(*block);
}

void WgslEmitter::emit_plain_block(const SpirvBlock &in_block_arg) {
	for (const SpirvInstruction &inst : in_block_arg.body) {
		emit_instruction(inst);
	}
}

void WgslEmitter::emit_return_zero() {
	line(module.op_of(return_type) == spv::Op::OpTypeVoid ? String("return;") : "return " + zero(return_type) + ";");
}

void WgslEmitter::emit_terminator(const SpirvBlock &in_block_arg) {
	const SpirvInstruction &t = in_block_arg.terminator;
	switch (t.op) {
		case spv::Op::OpBranch:
			emit_transfer(in_block_arg, t.operand(0), true);
			return;
		case spv::Op::OpBranchConditional:
			if (in_block_arg.merge != 0 && !in_block_arg.is_loop) {
				emit_selection(in_block_arg);
			} else if (!frames.is_empty() && frames[frames.size() - 1].kind == Frame::CONTINUING) {
				emit_break_if(in_block_arg);
			} else {
				emit_conditional_exit(in_block_arg);
			}
			return;
		case spv::Op::OpSwitch:
			emit_switch(in_block_arg);
			return;
		case spv::Op::OpReturn:
			line("return;");
			return;
		case spv::Op::OpReturnValue:
			line("return " + value(t.operand(0)) + ";");
			return;
		case spv::Op::OpKill:
		case spv::Op::OpTerminateInvocation:
			line("discard;");
			emit_return_zero();
			return;
		default:
			emit_return_zero();
			return;
	}
}

// Where a branch to `in_target` goes from the construct being written: nowhere because the construct ends
// there, out of it with break or continue, into the block itself, or nowhere WGSL can express.
WgslEmitter::Jump WgslEmitter::classify(uint32_t in_target) const {
	if (frames.is_empty()) {
		return JUMP_INLINE;
	}
	const Frame &top = frames[frames.size() - 1];
	if (top.kind == Frame::CONTINUING) {
		// A continuing block repeats by itself and can only leave through break if.
		if (in_target == top.target) {
			return JUMP_FALL;
		}
		return in_target == top.merge ? JUMP_FAIL : JUMP_INLINE;
	}
	if (in_target == top.merge) {
		return top.kind == Frame::LOOP ? JUMP_BREAK : JUMP_FALL;
	}
	if (top.kind == Frame::LOOP && in_target == top.target) {
		return JUMP_FALL;
	}
	// A break leaves the nearest loop or switch, and a continue the nearest loop. Anything between them in the way fails.
	bool breakable_above = top.kind == Frame::LOOP || top.kind == Frame::SWITCH;
	bool loop_above = top.kind == Frame::LOOP;
	for (int i = int(frames.size()) - 2; i >= 0; i--) {
		const Frame &frame = frames[i];
		const bool breakable = frame.kind == Frame::LOOP || frame.kind == Frame::SWITCH;
		if (in_target == frame.merge) {
			return breakable && !breakable_above ? JUMP_BREAK : JUMP_FAIL;
		}
		if (in_target == frame.target && frame.kind == Frame::LOOP) {
			return loop_above ? JUMP_FAIL : JUMP_CONTINUE;
		}
		if (in_target == frame.target && frame.kind == Frame::CONTINUING) {
			return JUMP_FAIL;
		}
		breakable_above = breakable_above || breakable;
		loop_above = loop_above || frame.kind == Frame::LOOP || frame.kind == Frame::CONTINUING;
	}
	return JUMP_INLINE;
}

bool WgslEmitter::is_exit(uint32_t in_target) const {
	const Jump jump = classify(in_target);
	return jump == JUMP_BREAK || jump == JUMP_CONTINUE;
}

void WgslEmitter::emit_transfer(const SpirvBlock &in_from, uint32_t in_target, bool in_assign_phis) {
	if (in_assign_phis) {
		emit_phi_assignments(in_from, in_target);
	}
	switch (classify(in_target)) {
		case JUMP_FALL:
			return;
		case JUMP_BREAK:
			line("break;");
			return;
		case JUMP_CONTINUE:
			line("continue;");
			return;
		case JUMP_INLINE:
			emit_block(in_target);
			return;
		case JUMP_FAIL:
			fail("A branch jumps out of more than one construct, which WGSL cannot express.");
			return;
	}
}

// A phi becomes a variable that each incoming edge assigns. When one incoming value is another phi
// of the same block, every value is read before any is written.
void WgslEmitter::emit_phi_assignments(const SpirvBlock &in_from, uint32_t in_target) {
	const SpirvBlock *target = block_for(in_target);
	if (target == nullptr) {
		return;
	}
	LocalVector<uint32_t> ids;
	LocalVector<uint32_t> values;
	for (const SpirvInstruction &phi : target->phis) {
		for (uint32_t i = 2; i + 1 < phi.count; i += 2) {
			if (phi.operand(i + 1) == in_from.label) {
				ids.push_back(phi.operand(1));
				values.push_back(phi.operand(i));
			}
		}
	}
	bool overlaps = false;
	for (const uint32_t v : values) {
		overlaps = overlaps || ids.find(v) >= 0;
	}
	for (uint32_t i = 0; i < ids.size(); i++) {
		line(overlaps ? "let tmp" + number(ids[i]) + " = " + value(values[i]) + ";" : "phi" + number(ids[i]) + " = " + value(values[i]) + ";");
	}
	for (uint32_t i = 0; overlaps && i < ids.size(); i++) {
		line("phi" + number(ids[i]) + " = tmp" + number(ids[i]) + ";");
	}
}

void WgslEmitter::emit_arm(const SpirvBlock &in_from, uint32_t in_target, const Frame &in_frame_arg) {
	frames.push_back(in_frame_arg);
	emit_transfer(in_from, in_target, true);
	frames.remove_at(frames.size() - 1);
}

void WgslEmitter::emit_selection(const SpirvBlock &in_block_arg) {
	const SpirvInstruction &t = in_block_arg.terminator;
	const uint32_t merge = in_block_arg.merge;
	const SpirvBlock *merge_block = block_for(merge);
	open("if (" + value(t.operand(0)) + ") {");
	emit_arm(in_block_arg, t.operand(1), Frame{ Frame::SELECTION, merge, 0 });
	// Without an else arm the false edge goes straight to the merge, and a phi there still needs its assignment.
	if (t.operand(2) != merge || (merge_block != nullptr && !merge_block->phis.is_empty())) {
		close();
		open("else {");
		emit_arm(in_block_arg, t.operand(2), Frame{ Frame::SELECTION, merge, 0 });
	}
	close();
	emit_transfer(in_block_arg, merge, false);
}

// A conditional branch without a merge is a loop exit or a continue, so it becomes an if that leaves.
void WgslEmitter::emit_conditional_exit(const SpirvBlock &in_block_arg) {
	const SpirvInstruction &t = in_block_arg.terminator;
	const String condition = value(t.operand(0));
	const uint32_t on_true = t.operand(1);
	const uint32_t on_false = t.operand(2);
	const bool exit_true = is_exit(on_true);
	const bool exit_false = is_exit(on_false);
	if (!exit_true && !exit_false) {
		fail("A conditional branch has no merge and does not leave a loop.");
		return;
	}
	open("if (" + String(exit_true ? "" : "!") + condition + ") {");
	emit_transfer(in_block_arg, exit_true ? on_true : on_false, true);
	if (exit_true && exit_false) {
		close();
		open("else {");
		emit_transfer(in_block_arg, on_false, true);
	}
	close();
	if (!(exit_true && exit_false)) {
		emit_transfer(in_block_arg, exit_true ? on_false : on_true, true);
	}
}

// A phi on an edge of a conditional branch is assigned under that edge's condition.
void WgslEmitter::emit_guarded_phis(const SpirvBlock &in_from, uint32_t in_target, const String &in_condition) {
	const SpirvBlock *target = block_for(in_target);
	if (target == nullptr || target->phis.is_empty()) {
		return;
	}
	open("if (" + in_condition + ") {");
	emit_phi_assignments(in_from, in_target);
	close();
}

// The last block of a do-while loop leaves with `break if`, which cannot carry an assignment.
void WgslEmitter::emit_break_if(const SpirvBlock &in_block_arg) {
	const Frame &frame = frames[frames.size() - 1];
	const SpirvInstruction &t = in_block_arg.terminator;
	const bool leave_on_true = t.operand(1) == frame.merge && t.operand(2) == frame.target;
	const bool leave_on_false = t.operand(2) == frame.merge && t.operand(1) == frame.target;
	if (!leave_on_true && !leave_on_false) {
		fail("A loop ends with a conditional branch that does not go to the loop header and the loop merge.");
		return;
	}
	const String condition = value(t.operand(0));
	const String leave = leave_on_true ? condition : "!" + condition;
	emit_guarded_phis(in_block_arg, leave_on_true ? t.operand(1) : t.operand(2), leave);
	emit_guarded_phis(in_block_arg, leave_on_true ? t.operand(2) : t.operand(1), "!" + leave);
	line("break if " + leave + ";");
}

void WgslEmitter::emit_switch(const SpirvBlock &in_block_arg) {
	const SpirvInstruction &t = in_block_arg.terminator;
	const bool is_signed = module.defs[value_type(t.operand(0))].operand(2) != 0;
	LocalVector<uint32_t> targets;
	HashMap<uint32_t, String> labels;
	// Cases that share a body share one case clause, because WGSL has no fallthrough.
	const auto add_label = [&](uint32_t in_target, const String &in_label) {
		if (labels.has(in_target)) {
			labels[in_target] += ", " + in_label;
			return;
		}
		targets.push_back(in_target);
		labels[in_target] = in_label;
	};
	for (uint32_t i = 2; i + 1 < t.count; i += 2) {
		const String literal = is_signed ? String::num_int64(int32_t(t.operand(i))) + "i" : number(t.operand(i)) + "u";
		add_label(t.operand(i + 1), literal);
	}
	add_label(t.operand(1), "default");
	open("switch (" + value(t.operand(0)) + ") {");
	for (const uint32_t target : targets) {
		open("case " + labels[target] + " {");
		emit_arm(in_block_arg, target, Frame{ Frame::SWITCH, in_block_arg.merge, 0 });
		close();
	}
	close();
	emit_transfer(in_block_arg, in_block_arg.merge, false);
}

// The loop body runs from the header to the continue block. The continue block becomes `continuing`,
// unless it does nothing but go back to the header.
void WgslEmitter::emit_loop(const SpirvBlock &in_header) {
	const uint32_t merge = in_header.merge;
	const uint32_t continue_label = in_header.continue_target;
	frames.push_back(Frame{ Frame::LOOP, merge, continue_label });
	open("loop {");
	emit_plain_block(in_header);
	const bool single_block = continue_label == in_header.label;
	if (!single_block) {
		emit_terminator(in_header);
	}
	frames.remove_at(frames.size() - 1);
	frames.push_back(Frame{ Frame::CONTINUING, merge, in_header.label });
	const SpirvBlock *continue_block = single_block ? &in_header : block_for(continue_label);
	const bool trivial = !single_block && continue_block != nullptr && continue_block->body.is_empty() && continue_block->phis.is_empty() && continue_block->terminator.op == spv::Op::OpBranch && continue_block->terminator.operand(0) == in_header.label && in_header.phis.is_empty();
	if (single_block) {
		open("continuing {");
		emit_terminator(in_header);
		close();
	} else if (trivial) {
		emitted.insert(continue_label);
	} else {
		open("continuing {");
		emit_block(continue_label);
		close();
	}
	close();
	frames.remove_at(frames.size() - 1);
	emit_transfer(in_header, merge, false);
}
