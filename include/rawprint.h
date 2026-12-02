/*
 * rawprint.h
 *
 * Raw printing on TCP port 9100 ("AppSocket" / "JetDirect"), the way network
 * printers take jobs: a job is everything a client sends until it closes its
 * side. The bytes go to the print queue exactly as sent (CR is CR, LF is LF)
 * and are read only while the queue has room, so TCP holds a long job back -
 * there is no length limit. Every job starts on an empty line (CR LF first
 * if the carriage's line holds anything, e.g. the IP greeting), then LTRS.
 *
 * One job at a time; further clients wait in the listen backlog. The
 * connection is closed once the job is on paper, so the sender (e.g. CUPS)
 * knows when it is done. A client that sends nothing for RAW_IDLE_MS is
 * dropped.
 *
 *    sed 's/$/\r/' brief.txt | nc t37.local 9100
 */
#ifndef INC_RAWPRINT_H_
#define INC_RAWPRINT_H_

#include <stdint.h>

#define RAW_PORT	9100
#define RAW_IDLE_MS	60000

#ifdef __cplusplus
extern "C" {
#endif

void RAW_Init(void);

// Accepts a job, moves its bytes into the print queue, ends it. Called
// from SM_READ_API.
void RAW_Poll(void);

// A raw job is being received or printed.
uint8_t RAW_JobActive(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_RAWPRINT_H_ */
