/**************************************************************************/
/*  ai_link_service.cpp                                                   */

#include "ai_link_service.h"

#include "editor/ai/ai_link_record.h"

namespace {

const char *ON_ENTRY = "link_on";
const char *ON_VALUE = "yes";

} // namespace

AiLinkService::AiLinkService(AiCatalogue &in_catalogue, const AiLinkSetup &in_setup) :
		server(in_catalogue, in_setup.version),
		log(in_setup.get_time),
		store(in_setup.store),
		record_file(in_setup.record_file) {
	server.set_on_call([this](const String &in_tool, bool in_ok_arg) { log.add(in_tool, in_ok_arg); });
}

AiLinkService::~AiLinkService() {
	_stop();
}

// The record is written last, so a client that finds it finds a link that is listening.
Error AiLinkService::_start() {
	if (link.is_on()) {
		return OK;
	}
	const String token = AiLinkRecord::make_token();
	if (token.is_empty()) {
		return ERR_UNAVAILABLE;
	}
	const Error started = link.start(token, [this](const String &in_message) { return server.handle(in_message); });
	if (started != OK) {
		return started;
	}
	const Error written = AiLinkRecord(link.get_port(), token).write(record_file);
	if (written != OK) {
		link.stop();
	}
	return written;
}

// Only a link this service started has a record to take away. Another editor on the same project may hold its own.
void AiLinkService::_stop() {
	if (link.is_on()) {
		link.stop();
		AiLinkRecord::remove(record_file);
	}
}

Error AiLinkService::restore() {
	return store.get(ON_ENTRY).is_empty() ? OK : _start();
}

Error AiLinkService::set_on(bool in_on) {
	Error changed = OK;
	if (in_on) {
		changed = _start();
	} else {
		_stop();
	}
	return changed == OK ? store.set(ON_ENTRY, in_on ? String(ON_VALUE) : String()) : changed;
}
