#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "include/secrets.h missing: copy include/secrets.example.h and fill in the WLAN"
#endif

#include "api.h"
#include "rawprint.h"
#include "tty.h"
#include "stateMachine.h"

#define API_HOSTNAME	"t37"

static ESP8266WebServer server(80);
static bool api_online = false;
static bool api_greeted = false;	// IP printed on the TTY, once per boot

// Announces the raw print port the way network printers do (Bonjour
// printing, _pdl-datastream._tcp), so print dialogs and CUPS find the T37.
static void api_advertise() {
	MDNSResponder::hMDNSService svc =
		MDNS.addService("Siemens T37h", "pdl-datastream", "tcp", RAW_PORT);
	MDNS.addServiceTxt(svc, "txtvers", "1");
	MDNS.addServiceTxt(svc, "qtotal", "1");
	MDNS.addServiceTxt(svc, "pdl", "text/plain");
	MDNS.addServiceTxt(svc, "ty", "Siemens T37h");
	MDNS.addServiceTxt(svc, "product", "(Siemens T37h)");
	MDNS.addServiceTxt(svc, "note", "Fernschreiber, 69 Spalten");
}

static void api_getLine() {
	server.sendHeader(F("X-TTY-Column"), String(TTY_Column()));
	server.send(200, F("text/plain; charset=utf-8"), TTY_CurrentLine());
}

static void api_print() {
	String text = server.hasArg(F("text")) ? server.arg(F("text"))
	                                       : server.arg(F("plain"));

	if (text.length() == 0) {
		server.send(400, F("text/plain"), F("no text\n"));
		return;
	}

	if (text.length() > SM_JobCapacity()) {
		server.send(413, F("text/plain"),
			String(F("too long, max ")) + SM_JobCapacity() + F(" chars\n"));
		return;
	}

	if (RAW_JobActive()) {	// don't cut into a print job from port 9100
		server.sendHeader(F("Retry-After"), F("10"));
		server.send(503, F("text/plain"), F("busy, print job on port 9100\n"));
		return;
	}

	if (!SM_EnqueueJob(text.c_str(), text.length())) {
		server.sendHeader(F("Retry-After"), F("10"));
		server.send(503, F("text/plain"),
			String(F("busy, ")) + SM_QueueCount() + F(" chars waiting\n"));
		return;
	}

	server.send(202, F("text/plain"),
		String(F("queued, ")) + SM_QueueCount() + F(" chars waiting\n"));
}

void API_Init(void) {
	Serial.begin(115200);	// USB, debug only - TTY and terminal are bit-banged

	WiFi.persistent(false);	// don't rewrite the flash config on every boot
	WiFi.mode(WIFI_STA);
	WiFi.hostname(API_HOSTNAME);
	WiFi.setAutoReconnect(true);
	WiFi.begin(WIFI_SSID, WIFI_PASS);

	server.on(F("/"), HTTP_GET, api_getLine);
	server.on(F("/"), HTTP_POST, api_print);
	server.begin();

	RAW_Init();
}

void API_Poll(void) {
	if (!api_online && WiFi.status() == WL_CONNECTED) {
		api_online = true;
		MDNS.begin(API_HOSTNAME);
		api_advertise();
		Serial.printf("WLAN up: http://%s/ or http://%s.local/\n",
			WiFi.localIP().toString().c_str(), API_HOSTNAME);
	}

	// Greeting: <CR><FIGS>192.168.69.X<LTRS> - the FIGS comes with the
	// first digit, the LTRS with the drained backlog. Retried next cycle
	// if the backlog has no room right now.
	if (api_online && !api_greeted) {
		String greeting = String('\r') + WiFi.localIP().toString();
		api_greeted = SM_EnqueueText(greeting.c_str(), greeting.length());
	}

	if (api_online)
		MDNS.update();

	RAW_Poll();
	server.handleClient();
}
