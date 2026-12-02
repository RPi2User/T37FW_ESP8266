#include "tty_types.h"

#ifndef TTY_H
#define TTY_H

#ifdef __cplusplus
extern "C" {
#endif


extern Teletype tty;

// Compiled-in defaults only, no EEPROM access. Enough to print the boot
// prompt; the stored object is applied later by TTY_LoadConfig().
void TTY_Init(void);

// Reads the Teletype object from EEPROM (restores and stores defaults if
// it is missing or from another version). Runtime state never comes from
// flash: mode is LTRS, carriage position 0.
void TTY_LoadConfig(void);

// ASCII SI ("shift in") - TTY_PrintChar() sends LTRS for it, whatever
// mode the TTY is in. Every WLAN job starts with it.
#define TTY_CHAR_LTRS	'\x0F'

// ASCII STX ("start of text") - a document starts here: CR LF first unless
// the carriage is on an empty line, then LTRS. Checked when it is printed,
// not when it is queued, since queued text may still move the carriage.
#define TTY_CHAR_NEWDOC	'\x02'

void TTY_Fox(void);
void TTY_Loopback(void);

// The operator's INHIBIT LED (TTY_READ_INHIBIT): on = busy, don't type.
// On from TTY_Init() until the state machine first listens.
void TTY_SetBusy(uint8_t busy);

// Puts a symbol on the line only. Use TTY_PutSymbol() unless the line
// buffers must not see it (loopback echo).
void TTY_WriteSymbol(symbol_t _sym);

// Puts a symbol on the line and mirrors it into the line buffers.
void TTY_PutSymbol(symbol_t sym);

// Writes a SBF_TERMINATOR-terminated symbol buffer as-is (tracked). The
// caller is responsible for leaving the stream in LTRS.
void TTY_WriteSbf(const symbol_t* _sbf);

// Prints one ASCII char: LTRS/FIGS as needed, CR and LF as they are, and
// when the line is full a CR LF plus len_autoNewLineIndent spaces before
// the char (hard wrap at tty.linewidth).
void TTY_PrintChar(char ch);

// The line the carriage is on as ASCII (str_main), and the carriage
// column (0 = left margin). CR LF starts a new, empty line.
const char* TTY_CurrentLine(void);
uint32_t TTY_Column(void);

// max_wait_bits: how many bit-periods to poll for a start-bit before giving
// up for this cycle. A timeout is the normal case (operator typed nothing)
// and simply returns without side effects.
void TTY_ReadKey(uint8_t max_wait_bits);
symbol_t readSymbol(uint8_t max_wait_bits);

#ifdef __cplusplus
}
#endif

#endif // TTY_H