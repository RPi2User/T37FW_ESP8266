#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include "Arduino.h"
#include "tty.h"
#include "terminal.h"
#include "to_manager.h"
#include "symbolbuffer.h"

Teletype tty;

// shared buffers
char str_main[STR_MAIN_SIZE];
symbol_t sbf_main[SBF_MAIN_SIZE];
const symbol_t SBF_TERMINATOR = -1;

// System variables
uint8_t READ_TIMEOUT = 100;	// Timeout of 1000ms

char* fox = "\r\nthe quick brown fox jumps over the lazy dog";

const symbol_t SBF_FOX[] = {
	cr, lf, ltrs, t, h, e, space, q, u, i, c, k, space,
	b, r, o, w, n, space, f, o, x, space, j, u, m, p, s, space,
	o, v, e, r, space, t, h, e, space, l, a, z, y, space,
	d, o, g, -1
};

const symbol_t SBF_DEFAULTS_LOADED[] = {
	cr, lf, figs, bell, ltrs, 
	d, e, f, a, u, l, t, space, s, e, t, t, i, n, g, s, 
	space, l, o, a, d, e, d, figs, period, cr, lf, ltrs,
	-1
};

const symbol_t SBF_MEM_ERROR[] = {
	cr, lf, ltrs, m, e, m, o, r, y, space, e, r, r, o, r, figs,
	comma, ltrs, space, r, e, s, e, t, t, i, n, g, space,
	c, p, u, figs, period, bell, bell, bell, bell, bell, ltrs, -1
};

// --- private function definitions --------------------------------

uint8_t majority(Databit d);

void _print_defaults_restored();
void TTY_moveToPrev();
void TTY_applyPins();

static uint8_t line_width(void);
static void line_reset(void);
static void line_feed(void);
static void line_track(symbol_t sym);
static void tty_newline(void);
static void tty_wrap(void);

void TTY_DelayMS(uint32_t ms);
void TTY_Delay(float cycles);
void TTY_Startbit();
void TTY_Stopbit();

void setTTY(uint8_t state);
symbol_t readTTY();

// -----------------------------------------------------------------
void TTY_Init(void){
	// Defaults only - the EEPROM is not touched before the boot prompt
	// has timed out (see BOOTY_Boot).
	TO_defaultTTY(&tty);
	TTY_applyPins();
	setTTY(0);	// line idle
	line_reset();
}

void TTY_LoadConfig(void){
	Teletype loaded;
	TO_readTTY_Object(&loaded);

	if (loaded.loadState != TO_VER1_0) {
		TO_storeDefault();
		TO_defaultTTY(&tty);
		TTY_applyPins();
		_print_defaults_restored();
	}
	else {
		tty = loaded;
		TTY_applyPins();
	}

	// runtime state never comes from flash: the keyboard mechanics
	// always start in LTRS, so do we.
	tty.tty_mode = TTY_LETTERS;
	tty.carriage_pos = 0;
	tty.last_linefeed = 0;
}

void TTY_applyPins(){
	pinMode(tty.TTY_SEND, OUTPUT);
	pinMode(tty.TTY_READ_INHIBIT, OUTPUT);
	pinMode(tty.TTY_RECV, INPUT);
	TTY_SetBusy(1);	// until the state machine listens
}

void TTY_SetBusy(uint8_t busy){
	digitalWrite(tty.TTY_READ_INHIBIT, busy ? HIGH : LOW);
}

// -----------------------------------------------------------------
// Debug functions
void TTY_Fox(void){
	TTY_WriteSbf(SBF_FOX);
}

// -----------------------------------------------------------------

void TTY_WriteSymbol(symbol_t _sym){
	if (_sym == -1) return;

	TTY_Startbit();

    for (uint8_t i = 0; i < 5; i++) {	// send data, bit by bit
        uint8_t bit = ((_sym >> i) & 0x01) ^ 1;
        setTTY(bit);
        TTY_Delay(1);
    }

	TTY_Stopbit();
}

void TTY_WriteSbf(const symbol_t* _sbf){
	for (uint16_t ix = 0; _sbf[ix] != SBF_TERMINATOR; ix++)
		TTY_PutSymbol(_sbf[ix]);
}

void TTY_PutSymbol(symbol_t sym){
	TTY_WriteSymbol(sym);
	line_track(sym);
}

/*	==== PRINT PATH (terminal + WLAN) ==============================
 *
 * Every byte from the print queue goes through TTY_PrintChar(). It
 * shares the line state with the keyboard path, so text sent over the
 * terminal or WLAN continues in whatever column the carriage is in.
 *
 *	- CR is CR and LF is LF: a bare CR lets the line be overtyped (the
 *	  line buffer keeps the corrected text), a bare LF staircases
 *	- a printing char that finds the line full first gets CR LF plus
 *	  len_autoNewLineIndent spaces (hard wrap, words are split)
 *	- TTY_CHAR_LTRS forces LTRS; every WLAN job starts with it
 *	- TTY_CHAR_NEWDOC starts a document on an empty line, then LTRS
 */
void TTY_PrintChar(char ch){
	switch (ch){
		case '\r':
			TTY_PutSymbol(cr);
			return;

		case '\n':
			TTY_PutSymbol(lf);
			return;

		case TTY_CHAR_LTRS:
			TTY_PutSymbol(ltrs);
			return;

		case TTY_CHAR_NEWDOC:
			if (str_main[0] != '\0')	// line not empty - even after a bare CR
				tty_newline();
			TTY_PutSymbol(ltrs);
			return;

		case '\t': {	// spaces up to the next tab stop
			uint8_t width = tty.tabWidth ? tty.tabWidth : 1;
			for (uint8_t ix = 0; ix < width; ix++){
				TTY_PrintChar(' ');
				if (tty.carriage_pos % width == 0) break;
			}
			return;
		}

		case '\f':	// form feed: new line plus 9 more LF
			tty_newline();
			for (uint8_t ix = 0; ix < 9; ix++)
				TTY_PutSymbol(lf);
			return;
	}

	symbol_t shift;
	symbol_t sym = sbf_charToSym(ch, &shift);
	if (sym == SBF_TERMINATOR)
		return;	// no Baudot equivalent - dropped

	tty_mode_t mode = (shift == figs) ? TTY_FIGURES
	                : (shift == ltrs) ? TTY_LETTERS
	                : tty.tty_mode;

	// Wrap only when a char actually needs a column: text that fills
	// the line exactly and then sends CR LF gets no extra empty line.
	if (sbf_symToChar(sym, mode) != 0 && tty.carriage_pos >= line_width())
		tty_wrap();

	if (shift != SBF_TERMINATOR && mode != tty.tty_mode)
		TTY_PutSymbol(shift);

	TTY_PutSymbol(sym);
}

const char* TTY_CurrentLine(void){
	return str_main;
}

uint32_t TTY_Column(void){
	return tty.carriage_pos;
}

static void tty_newline(void){
	TTY_PutSymbol(cr);
	TTY_PutSymbol(lf);
}

static void tty_wrap(void){
	tty_newline();

	uint8_t indent = tty.len_autoNewLineIndent;
	if (indent >= line_width())
		indent = line_width() - 1;

	for (uint8_t ix = 0; ix < indent; ix++)
		TTY_PutSymbol(space);
}

/*	==== LINE STATE ================================================
 *
 * sbf_main / str_main hold the line the carriage is on: the raw symbols
 * (incl. LTRS/FIGS) and their ASCII equivalent. tty.carriage_pos is the
 * index into str_main. CR LF - typed on the TTY, sent by the terminal or
 * over WLAN - starts a new line with index 0.
 *
 * Invariant: tty.carriage_pos <= strlen(str_main) <= line_width().
 */
static uint8_t line_width(void){
	return tty.linewidth ? tty.linewidth : 1;	// uint8_t: always < STR_MAIN_SIZE
}

static void line_reset(void){
	tty.carriage_pos = 0;
	line_feed();
}

// LF moves the paper, not the carriage. After a CR that is column 0 and
// the new line is empty; after a bare LF it starts with carriage_pos
// blank columns.
static void line_feed(void){
	uint32_t pos = tty.carriage_pos;

	sbf_main[0] = SBF_TERMINATOR;
	for (uint32_t ix = 0; ix < pos; ix++){
		str_main[ix] = ' ';
		sbf_appendSym(space);
	}
	str_main[pos] = '\0';
}

// Mirrors a symbol that went over the line into the line buffers.
static void line_track(symbol_t sym){
	switch (sym){
		case null:	return;
		case cr:	tty.carriage_pos = 0;	return;
		case lf:	line_feed();		return;
		case ltrs:	tty.tty_mode = TTY_LETTERS;	sbf_appendSym(sym);	return;
		case figs:	tty.tty_mode = TTY_FIGURES;	sbf_appendSym(sym);	return;
		default:	break;
	}

	sbf_appendSym(sym);

	char ch = sbf_symToChar(sym, tty.tty_mode);
	if (ch == 0)
		return;	// bell, WRU: the carriage does not move

	if (tty.lettercase == UPPERCASE)
		ch = (char)toupper((unsigned char)ch);

	uint32_t pos = tty.carriage_pos;
	if (pos >= line_width())
		pos = line_width() - 1;	// carriage at the margin: overstrike
	else
		tty.carriage_pos++;

	if (str_main[pos] == '\0')	// appending, not overtyping after a CR
		str_main[pos + 1] = '\0';
	str_main[pos] = ch;
}
// =================================================================

/*	==== READ OPERATIONS ===========================================
 *
 * This section contains all functions regarding reading Data from
 * the Teletype. I tried to keep this section clean but some stuff
 * is quite necessary for a stable "API" like infrastructure.
 *
 *	- TTY_ReadKey() is the main function, this reads a single Symbol
 *				    and converts it into a char
 */
void TTY_ReadKey(uint8_t max_wait_bits){
	// This one processes all symbols that can be processed without contextual data

	symbol_t sym = readSymbol(max_wait_bits);

	if (sym == SBF_TERMINATOR)
		return; // no key within this cycle's window - normal case, do nothing

	if (sym == null)
		return; // discard illegal symbol

	// The loopback has already put the key on the paper; from here on it
	// is only mirrored into the line buffers. No auto-wrap here: the echo
	// is out before we know the symbol, an overflowing key overstrikes at
	// the margin like on the bare machine.

	if ((sym == ltrs && tty.tty_mode == TTY_LETTERS) ||
	    (sym == figs && tty.tty_mode == TTY_FIGURES))
		return;	// discard duplicate shift

	if (sym == cr && tty.carriage_pos == 0){
		// editor (WIP) - first cr: do cr, second: enable edit mode (advance
		// with spaces) third: goto sbf_main[-2]
		TERM_sendHome();
		TTY_moveToPrev();	// move carriage to the last typed symbol "xyCz-1" so C can overtype "z"
		return;
	}

	if (sym == lf && tty.carriage_pos == 0)
		TERM_sendLineTerm();	// CR LF typed: line done

	line_track(sym);
}

symbol_t readSymbol(uint8_t max_wait_bits) {
	// TODO: Calc offsets from baudrate
	// wait for Symbol-Trigger, but only for max_wait_bits bit-periods.
	// A caller-driven scheduler needs this call to return promptly when
	// the operator simply isn't typing. Edge detection itself must stay
	// fine-grained (a few ms) - polling in whole bit-periods (20ms @ 50Bd)
	// makes the detected edge jitter by up to a full bit, which throws off
	// every fixed-offset sample taken further down.
	const uint32_t POLL_MS = 2;
	uint32_t max_wait_ms = (uint32_t)(max_wait_bits * (1000.0f / tty.baudrate));
	for (uint32_t waited_ms = 0; readTTY() == 0; waited_ms += POLL_MS){
		if (waited_ms >= max_wait_ms) return SBF_TERMINATOR;
		TTY_DelayMS(POLL_MS);
	}
	// read start-bit
	// pattern: 20ms startbit, 5x20ms Databit, 1.n stopbits
	// STARTBIT is 20ms HIGH
	TTY_DelayMS(10);	// Wait 10ms
	uint8_t beg = readTTY();
	TTY_DelayMS(15);	// Wait 5 + 10ms
	// NOTE: the additional delay (above) is the SAMPLING OFFSET!

	Databit databit[5];
	for (uint8_t i = 0; i < 5; i++){
		databit[i].s1 = readTTY();
		TTY_DelayMS(5); // 5ms Delay
		databit[i].s2 = readTTY();
		TTY_DelayMS(5); // 5ms Delay
		databit[i].s3 = readTTY();
		TTY_DelayMS(10); // 10ms delay
	}

	TTY_DelayMS(5);

	uint8_t end = readTTY();

	if ((beg + end) != 1)
		return SBF_TERMINATOR;
    
	symbol_t out = 0;

    if (majority(databit[0]) == 0) out += 1;
    if (majority(databit[1]) == 0) out += 2;
    if (majority(databit[2]) == 0) out += 4;
    if (majority(databit[3]) == 0) out += 8;
    if (majority(databit[4]) == 0) out += 16;

	if (tty.loopback == LOOPBACK_SLOW)
		TTY_WriteSymbol(out);

    return out;
}

// === System Functions ============================================
void setTTY(uint8_t state){
	digitalWrite(tty.TTY_SEND, 
		state ? HIGH : LOW);
}

int8_t readTTY(){
	int8_t out = -1;
	out =  digitalRead(tty.TTY_RECV) ?	// invert high/low for this chip
         HIGH : LOW;
	if (tty.loopback == LOOPBACK_NORM) setTTY(out);
	return out;
}

// === Private Functions ===========================================
uint8_t majority(Databit d) {
    return (d.s1 + d.s2 + d.s3) >= 2 ? 1 : 0;
}

void TTY_moveToPrev(){
	return;	// TODO
}

void _print_defaults_restored(){
	TTY_WriteSbf(SBF_DEFAULTS_LOADED);
}

// --- Timing ------------------------------------------------------
void TTY_DelayMS(uint32_t ms){
	unsigned long start = millis();
	while ((millis() - start) < ms) {
		yield();
	}
}

void TTY_Delay(float cycles){
	uint32_t delay_ms = (cycles * ( 1000 / tty.baudrate));
	TTY_DelayMS(delay_ms);
}

void TTY_Startbit(){
	setTTY(1);
	TTY_Delay(1.0);
}

void TTY_Stopbit(){
	setTTY(0);
	TTY_Delay(tty.stopbit_cnt);
}