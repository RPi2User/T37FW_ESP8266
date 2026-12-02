/*
 * api.h
 *
 * WLAN + HTTP interface. The teletype is the resource "/":
 *
 *    POST /   prints the request body (text/plain), or the form field
 *             "text" when sent as application/x-www-form-urlencoded.
 *             202 queued | 400 empty | 413 too long | 503 backlog full
 *             or a raw print job (port 9100) is running
 *    GET  /   the line the carriage is on, as ASCII (text/plain).
 *             Header X-TTY-Column: carriage column, 0 = left margin.
 *
 * Long texts and print spoolers go to the raw print port 9100 instead, see
 * rawprint.h.
 *
 * Reachable as http://t37.local/ (mDNS) or by IP. Once the WLAN is up the
 * TTY prints the IP once per boot as <CR><FIGS>192.168.69.X<LTRS>; it is
 * also logged on the USB serial port (115200 Bd).
 */
#ifndef INC_API_H_
#define INC_API_H_

#ifdef __cplusplus
extern "C" {
#endif

// Starts connecting in the background - returns immediately.
void API_Init(void);

// SM_READ_API: serves the raw print port and at most one pending HTTP
// request.
void API_Poll(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_API_H_ */
