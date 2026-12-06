/**************************************************************************/
/*  ai_link_record.h                                                      */

#pragma once

#include "core/error/error_list.h"
#include "core/string/ustring.h"

// How a program outside the editor finds the live link: the port it listens on and the token it asks for. The file
// sits in a folder of the signed in person, not in the project, so a token never lands in version control. Only its
// owner can read it.
class AiLinkRecord {
	int port = 0;
	String token;

public:
	// A record with no port is a link that is not there.
	AiLinkRecord() = default;
	// A port outside 1 to 65535 or an empty token gives the record of a link that is not there.
	AiLinkRecord(int in_port_arg, const String &in_token);

	bool is_open() const { return port != 0; }
	int get_port() const { return port; }
	const String &get_token() const { return token; }

	// A token nobody else on the machine can guess, or an empty string when the editor has no source of randomness.
	static String make_token();
	// The folder of the signed in person that holds the record of every project's link.
	static String get_folder();
	// One file for each project, named by a hash of the project's full path, so two open editors never share one.
	static String get_path_for(const String &in_folder, const String &in_project);

	Error write(const String &in_file) const;
	// The record, or one that is not open when there is no editor listening for the project.
	static AiLinkRecord read(const String &in_file);
	static void remove(const String &in_file);
};
