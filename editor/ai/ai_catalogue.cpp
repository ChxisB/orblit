/**************************************************************************/
/*  ai_catalogue.cpp                                                      */

#include "ai_catalogue.h"

namespace {

const char *BATCH_TOOL = "batch";

} // namespace

AiCatalogue::AiCatalogue(AiUndo &in_undo) :
		undo(in_undo) {
	Dictionary call_schema;
	call_schema["type"] = "object";
	Dictionary properties;
	Dictionary tool_name;
	tool_name["type"] = "string";
	tool_name["description"] = "The tool's name.";
	Dictionary tool_args;
	tool_args["type"] = "object";
	tool_args["description"] = "The tool's arguments.";
	properties["tool"] = tool_name;
	properties["args"] = tool_args;
	call_schema["properties"] = properties;
	Array required;
	required.push_back("tool");
	call_schema["required"] = required;

	AiTool batch;
	batch.name = BATCH_TOOL;
	batch.description = "Runs calls in order as one undo step. If one fails, every call before it is taken back. Scene file tools, graph script tools and nested batches are refused, because a graph script has its own undo history.";
	batch.args.push_back(AiArg::array("calls", "The calls to run, each with a tool name and its args.").with_items(call_schema));
	batch.kind = AiKind::EDIT;
	batch.run = [this](const AiArgs &in_args) { return _run_batch(in_args); };
	add(batch);
}

void AiCatalogue::add(const AiTool &in_tool) {
	RETURN_IF_MSG(tools.has(in_tool.name), vformat("The tool %s is added twice.", in_tool.name));
	tools.insert(in_tool.name, in_tool);
	order.push_back(in_tool.name);
}

const AiTool *AiCatalogue::get_tool(const String &in_name_arg) const {
	return tools.getptr(in_name_arg);
}

AiResult AiCatalogue::_run(const AiTool &in_tool, const Dictionary &in_args) const {
	const AiResult checked = in_tool.check(in_args);
	if (checked.is_error()) {
		return checked;
	}
	return in_tool.run(AiArgs(in_args));
}

AiResult AiCatalogue::call(const String &in_name_arg, const Dictionary &in_args) {
	AiResult result;
	if (!tools.has(in_name_arg)) {
		result = AiResult::fail("unknown_tool", vformat("There is no tool named %s. The tool list has the names.", in_name_arg));
	} else {
		const AiTool &tool = tools[in_name_arg];
		result = _run(tool, in_args);
		if (tool.kind == AiKind::EDIT) {
			if (result.is_error()) {
				undo.cancel();
			} else {
				undo.commit("AI: " + in_name_arg);
			}
		}
	}
	if (on_called) {
		on_called(in_name_arg, !result.is_error());
	}
	return result;
}

AiResult AiCatalogue::_check_for_batch(const String &in_name_arg, const Dictionary &in_args, const AiTool **out_tool) const {
	if (!tools.has(in_name_arg)) {
		return AiResult::fail("unknown_tool", vformat("There is no tool named %s. The tool list has the names.", in_name_arg));
	}
	const AiTool &tool = tools[in_name_arg];
	if (tool.slow) {
		return AiResult::fail("refused", vformat("%s cannot run inside a batch, because it runs apart from the editor.", in_name_arg));
	}
	if (tool.kind == AiKind::WRITES_FILE || tool.kind == AiKind::GRAPH || in_name_arg == BATCH_TOOL) {
		return AiResult::fail("refused", vformat("%s cannot run inside a batch, because it cannot be taken back.", in_name_arg));
	}
	*out_tool = &tool;
	return tool.check(in_args);
}

AiResult AiCatalogue::_run_batch(const AiArgs &in_args) {
	Array results;
	const Array calls = in_args.get_array("calls");
	for (int i = 0; i < calls.size(); i++) {
		const String where = vformat("Call %d", i + 1);
		if (calls[i].get_type() != Variant::DICTIONARY) {
			return AiResult::fail("bad_argument", where + " must be an object with a tool and args.");
		}
		const AiArgs call(calls[i]);
		const String name = call.get_text("tool");
		if (call.has("args") && call.get_raw("args").get_type() != Variant::DICTIONARY) {
			return AiResult::fail("bad_argument", "The args of a call must be an object.");
		}
		const Dictionary inner = call.get_object("args");
		const AiTool *tool = nullptr;
		AiResult answer = _check_for_batch(name, inner, &tool);
		if (!answer.is_error()) {
			answer = tool->run(AiArgs(inner));
		}
		if (answer.is_error()) {
			return AiResult::fail(answer.get_code(), vformat("%s (%s) failed and the batch was taken back. %s", where, name, answer.get_message()));
		}
		Dictionary entry;
		entry["tool"] = name;
		entry["result"] = answer.get_value();
		results.push_back(entry);
	}
	Dictionary done;
	done["results"] = results;
	return AiResult::ok(done);
}
