/*
 * stateMachine.h
 *
 *  Created on: Jul 12, 2026
 *      Author: florian
 */
#include "tty_types.h"

#ifndef INC_STATEMACHINE_H_
#define INC_STATEMACHINE_H_

#ifdef __cplusplus
extern "C" {
#endif

/*
 This state machine executes each step in the following order, fastest
 interface first on the read side and slowest first on the write side:

    1. Listen
        1.1 READ_API  (WLAN/HTTP, see api.h)
        1.2 READ_SER  (9600 Bd, host terminal)
        1.3 READ_TTY  (~50 Bd, operator keystrokes)
    2. Process
        2.1 COMP      - moves data between the read/write side buffers
    3. Print
        3.1 WRITE_TTY (~50 Bd, prints the queued backlog)
        3.2 WRITE_SER (reserved for future use)
        3.3 WRITE_API (reserved for future use)

 SM_Run() advances exactly one state per call and is meant to be polled
 from the main loop. A timeout in any READ state is the normal case
 (nothing was sent) and simply falls through to the next state.
 */
typedef enum {
	SM_READ_API = 0,
	SM_READ_SER,
	SM_READ_TTY,

	SM_COMP,

	SM_WRITE_TTY,
	SM_WRITE_SER,
	SM_WRITE_API,

	SM_STATE_COUNT
} SM_State;

void SM_Init(void);
void SM_Run(void);

// Queues a print job whole: an LTRS marker (TTY_CHAR_LTRS), then the text.
// Returns 0 and queues nothing when the backlog has no room for it now.
uint8_t SM_EnqueueJob(const char* text, uint32_t len);

// Same, without the LTRS marker: the text goes out exactly as given.
uint8_t SM_EnqueueText(const char* text, uint32_t len);

// Largest job SM_EnqueueJob() can take (with an empty backlog).
uint16_t SM_JobCapacity(void);

// Bytes waiting to be printed.
uint16_t SM_QueueCount(void);

// Bytes the print queue can still take.
uint16_t SM_QueueFree(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_STATEMACHINE_H_ */
