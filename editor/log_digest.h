/**************************************************************************/
/*  log_digest.h                                                          */
/**************************************************************************/

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

enum class LogSeverity {
	PLAIN,
	WARNING,
	ERROR,
};

// One line the Output panel holds.
struct LogEntry {
	String text;
	String clock;
	LogSeverity severity = LogSeverity::PLAIN;
	bool from_game = false;
	bool rich = false;
	// The line before it is part of the same message.
	bool continuation = false;
	int count = 1;
};

// An error or a warning, with the place in the project it came from.
struct LogProblem {
	String title;
	String path;
	int line = 0;
	bool warning = false;
	int count = 1;
};

// What the Output panel shows first: the problems, what the game printed, and how much the engine said.
struct LogDigest {
	// shortcut: only the first 50 different problems get a card, page them if a project needs more.
	static constexpr int MAX_PROBLEMS = 50;
	static constexpr int MAX_SAID = 50;

	Vector<LogProblem> problems;
	Vector<LogEntry> said;
	int engine_lines = 0;
	// Problems that came after the cards ran out.
	int unlisted = 0;
	// Changes when `said` does, so it is drawn again only then.
	int said_revision = 0;

	void add(const LogEntry &in_entry);

private:
	void _add_problem(const LogProblem &in_problem);
	void _add_said(const LogEntry &in_entry);
};

// Reads "[url]file:line[/url] - message", as the error handler writes it, or a message alone.
[[nodiscard]] LogProblem read_problem(const String &in_text, bool in_warning);
// A graph script names the function after the file, as in "res://door.ograph#open".
[[nodiscard]] String problem_function(const String &in_path);
// The file of a place, without the function a graph script names.
[[nodiscard]] String problem_file(const String &in_path);
[[nodiscard]] String problem_place(const LogProblem &in_problem);
