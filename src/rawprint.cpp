#include <Arduino.h>
#include <ESP8266WiFi.h>

#include "rawprint.h"
#include "stateMachine.h"
#include "tty.h"

static WiFiServer raw_server(RAW_PORT);
static WiFiClient raw_client;
static uint8_t raw_active = 0;
static uint8_t raw_marked = 0;		// the job's document marker is queued
static uint32_t raw_seen_ms = 0;	// last sign of life: data, or still printing

void RAW_Init(void) {
	raw_server.begin();
}

uint8_t RAW_JobActive(void) {
	return raw_active;
}

static void raw_end(void) {
	raw_client.stop();
	raw_active = 0;
}

void RAW_Poll(void) {
	if (!raw_active) {
		raw_client = raw_server.accept();
		if (!raw_client)
			return;
		raw_active = 1;
		raw_marked = 0;
		raw_seen_ms = millis();
	}

	// A job is a document: it starts on an empty line, then LTRS.
	if (!raw_marked) {
		const char newdoc = TTY_CHAR_NEWDOC;
		raw_marked = SM_EnqueueText(&newdoc, 1);
	}

	// Take only what the print queue has room for - TCP holds the rest.
	uint8_t buf[64];
	while (raw_marked) {
		int avail = raw_client.available();
		uint16_t room = SM_QueueFree();
		if (avail <= 0 || room == 0)
			break;

		size_t want = (size_t)avail;
		if (want > room) want = room;
		if (want > sizeof(buf)) want = sizeof(buf);

		size_t got = raw_client.read(buf, want);
		if (got == 0)
			break;
		SM_EnqueueText((const char*)buf, got);
		raw_seen_ms = millis();
	}

	if (SM_QueueCount() > 0)
		raw_seen_ms = millis();	// still printing - the client isn't idle

	// The client closed its side and everything is read: hold the
	// connection until the job is on paper, then close it.
	if (!raw_client.connected()) {
		if (SM_QueueCount() == 0)
			raw_end();
		return;
	}

	if (millis() - raw_seen_ms > RAW_IDLE_MS)
		raw_end();	// a silent client must not block the printer
}
