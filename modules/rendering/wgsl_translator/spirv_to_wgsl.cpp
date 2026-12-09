/**************************************************************************/
/*  spirv_to_wgsl.cpp                                                     */

#include "spirv_to_wgsl.h"

#include "wgsl_emitter.h"

WgslResult WgslEmitter::emit() {
	scan_resources();
	declare_globals();
	for (const SpirvFunction &function : module.functions) {
		emit_function(function);
	}
	if (module.entry_points.is_empty()) {
		fail("The module has no entry point.");
	}
	for (uint32_t i = 0; i < module.entry_points.size(); i++) {
		emit_entry_point(i);
	}
	WgslResult result;
	if (error.is_empty()) {
		result.code = assemble();
	} else {
		result.error = error;
	}
	return result;
}

// WGSL allows module scope declarations in any order, so the pieces only need to be joined.
String WgslEmitter::assemble() const {
	return consts + (consts.is_empty() ? String() : String("\n")) + structs + globals + "\n" + functions + entries;
}

WgslResult spirv_to_wgsl(const Vector<uint8_t> &in_spirv, const WgslOptions &in_options) {
	SpirvModule module;
	WgslResult result;
	if (!module.parse(in_spirv, result.error)) {
		return result;
	}
	return WgslEmitter(module, in_options).emit();
}
