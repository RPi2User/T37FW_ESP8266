#include "Arduino.h"
#include "stateMachine.h"
#include "tty.h"
#include "terminal.h"
#include "api.h"

// How many bit-periods a READ state polls for a start-bit before moving on.
// Deliberately small (a few bits, not a whole symbol) so the operator gets
// checked on every idle cycle without ever blocking the automaton for the
// duration of a full character. While text waits to be printed the keyboard
// is not polled at all, so the TTY prints at full speed.
#define SM_TTY_POLL_BITS	4

// The terminal's read window is longer: CTS is only high inside it, so the
// terminal has to see CTS rise and start its byte within the window. 20 bits
// are about 2 ms (two character times) at 9600 Bd.
#define SM_SER_POLL_BITS	20

// Backlog of bytes from the terminal and from WLAN jobs, waiting to be
// printed on the TTY. While anything is in it the TTY is busy: the terminal's
// read window stays shut, and the operator's INHIBIT LED is on. The terminal
// adds at most one byte per cycle and WRITE_TTY prints it in the
// same cycle, so this costs it no speed. WLAN jobs are queued whole or
// refused.
#define SM_PQ_SIZE		1024

static char sm_print_queue[SM_PQ_SIZE];
static uint16_t sm_pq_head = 0;	// next byte to print
static uint16_t sm_pq_tail = 0;	// next free slot

static SM_State sm_state = SM_READ_API;

static uint16_t sm_pq_count(void) {
	return (sm_pq_tail - sm_pq_head + SM_PQ_SIZE) % SM_PQ_SIZE;
}

static uint8_t sm_pq_push(char c) {
	uint16_t next = (sm_pq_tail + 1) % SM_PQ_SIZE;
	if (next == sm_pq_head) return 0;	// full, drop
	sm_print_queue[sm_pq_tail] = c;
	sm_pq_tail = next;
	return 1;
}

static int16_t sm_pq_pop(void) {
	if (sm_pq_head == sm_pq_tail) return -1;	// empty
	char c = sm_print_queue[sm_pq_head];
	sm_pq_head = (sm_pq_head + 1) % SM_PQ_SIZE;
	return (uint8_t)c;
}

// --- READ ----------------------------------------------------------------

static void sm_state_readAPI(void) {
	API_Poll();	// WLAN: may queue a job via SM_EnqueueJob()
}

static void sm_state_readSer(void) {
	if (sm_pq_count() > 0)
		return;	// text waits to be printed: CTS stays low until it is on paper

	int16_t c = TERM_read(SM_SER_POLL_BITS);	// CTS is high only in here
	if (c >= 0)
		sm_pq_push((char)c);
}

static void sm_state_readTTY(void) {
	uint8_t busy = sm_pq_count() > 0;

	TTY_SetBusy(busy);	// INHIBIT LED: the operator waits while text is queued
	if (busy)
		return;	// busy printing: the keyboard is not polled

	TTY_ReadKey(SM_TTY_POLL_BITS);			// timeout -> no-op, that's fine
}

// --- PROCESS ---------------------------------------------------------------

static void sm_state_comp(void) {
	// Placeholder for cross-buffer bookkeeping. Both TTY keystrokes and
	// terminal bytes already land in their respective buffers as part of
	// the READ states; nothing further to reconcile yet.
}

// --- WRITE -----------------------------------------------------------------

static void sm_state_writeTTY(void) {
	int16_t ch = sm_pq_pop();
	if (ch < 0) return;	// nothing queued - normal case

	// The INHIBIT LED was set in READ_TTY and stays on while this prints.

	TTY_PrintChar((char)ch);	// shifts, CR/LF and the line wrap

	// Backlog drained: always leave the data stream in LTRS - that is
	// the state the keyboard mechanics are in.
	if (sm_pq_count() == 0 && tty.tty_mode != TTY_LETTERS)
		TTY_PutSymbol(ltrs);
}

static void sm_state_writeSer(void) {
	// reserved for future use
}

static void sm_state_writeAPI(void) {
	// reserved for future use
}

// ---------------------------------------------------------------------------

// --- Print jobs (WLAN) ------------------------------------------------------

uint16_t SM_JobCapacity(void) {
	return SM_PQ_SIZE - 2;	// the ring keeps one slot free, one is the LTRS marker
}

uint16_t SM_QueueCount(void) {
	return sm_pq_count();
}

uint16_t SM_QueueFree(void) {
	return SM_PQ_SIZE - 1 - sm_pq_count();	// the ring keeps one slot free
}

static uint8_t sm_pq_pushAll(const char* text, uint32_t len, uint8_t ltrs_first) {
	uint32_t free_slots = SM_PQ_SIZE - 1 - sm_pq_count();
	if (len + ltrs_first > free_slots) return 0;

	if (ltrs_first)
		sm_pq_push(TTY_CHAR_LTRS);
	for (uint32_t ix = 0; ix < len; ix++)
		sm_pq_push(text[ix]);
	return 1;
}

uint8_t SM_EnqueueJob(const char* text, uint32_t len) {
	return sm_pq_pushAll(text, len, 1);
}

uint8_t SM_EnqueueText(const char* text, uint32_t len) {
	return sm_pq_pushAll(text, len, 0);
}

// ---------------------------------------------------------------------------

void SM_Init(void) {
	sm_pq_head = 0;
	sm_pq_tail = 0;
	sm_state = SM_READ_API;
	TERM_setCTS(0);
}

void SM_Run(void) {
	switch (sm_state) {
		case SM_READ_API:	sm_state_readAPI();	break;
		case SM_READ_SER:	sm_state_readSer();	break;
		case SM_READ_TTY:	sm_state_readTTY();	break;
		case SM_COMP:		sm_state_comp();	break;
		case SM_WRITE_TTY:	sm_state_writeTTY();	break;
		case SM_WRITE_SER:	sm_state_writeSer();	break;
		case SM_WRITE_API:	sm_state_writeAPI();	break;
		default: break;
	}

	sm_state = (SM_State)((sm_state + 1) % SM_STATE_COUNT);
}