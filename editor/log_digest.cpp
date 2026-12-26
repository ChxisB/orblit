/**************************************************************************/
/*  log_digest.cpp                                                        */
/**************************************************************************/

#include "editor/log_digest.h"

#include "core/variant/variant.h"

namespace {

constexpr const char *PLACE_START = "[url]";
constexpr const char *PLACE_END = "[/url] - ";
constexpr const char *GRAPH_MARK = ".ograph#";

} // namespace

void LogDigest::add(const LogEntry &in_entry) {
	if (in_entry.severity != LogSeverity::PLAIN) {
		if (!in_entry.continuation) {
			LogProblem problem = read_problem(in_entry.text, in_entry.severity == LogSeverity::WARNING);
			problem.count = in_entry.count;
			_add_problem(problem);
		}
	} else if (in_entry.from_game) {
		_add_said(in_entry);
	} else {
		engine_lines += in_entry.count;
	}
}

void LogDigest::_add_problem(const LogProblem &in_problem) {
	for (int i = 0; i < problems.size(); i++) {
		const LogProblem &known = problems[i];
		if (known.title == in_problem.title && known.path == in_problem.path && known.line == in_problem.line && known.warning == in_problem.warning) {
			problems.write[i].count += in_problem.count;
			return;
		}
	}
	if (problems.size() >= MAX_PROBLEMS) {
		unlisted += in_problem.count;
		return;
	}
	problems.push_back(in_problem);
}

void LogDigest::_add_said(const LogEntry &in_entry) {
	said_revision++;
	if (!said.is_empty() && said[said.size() - 1].text == in_entry.text) {
		LogEntry &last = said.write[said.size() - 1];
		last.count += in_entry.count;
		last.clock = in_entry.clock;
		return;
	}
	if (said.size() >= MAX_SAID) {
		said.remove_at(0);
	}
	said.push_back(in_entry);
}

LogProblem read_problem(const String &in_text, bool in_warning) {
	LogProblem problem;
	problem.warning = in_warning;
	problem.title = in_text;
	const int end = in_text.find(PLACE_END);
	if (in_text.begins_with(PLACE_START) && end > 0) {
		const int start = String(PLACE_START).length();
		const String place = in_text.substr(start, end - start).replace("[lb]", "[");
		problem.title = in_text.substr(end + String(PLACE_END).length());
		// The engine's own source is not a place in the project.
		if (place.begins_with("res://")) {
			const int colon = place.rfind_char(':');
			problem.path = place.substr(0, colon);
			problem.line = place.substr(colon + 1).to_int();
		}
	}
	problem.title = problem.title.replace("[lb]", "[");
	return problem;
}

String problem_function(const String &in_path) {
	const int mark = in_path.find(GRAPH_MARK);
	return mark < 0 ? String() : in_path.substr(mark + String(GRAPH_MARK).length());
}

String problem_file(const String &in_path) {
	const String function = problem_function(in_path);
	return function.is_empty() ? in_path : in_path.trim_suffix("#" + function);
}

String problem_place(const LogProblem &in_problem) {
	const String file = problem_file(in_problem.path).get_file();
	if (problem_function(in_problem.path).is_empty()) {
		return vformat(TTR("%s, line %d"), file, in_problem.line);
	}
	return vformat(TTR("%s, at step %d"), file, in_problem.line);
}
