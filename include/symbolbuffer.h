/*
 * symbolbuffer.h
 *
 *  Created on: Sep 28, 2025
 *      Author: florian
 */
#include "tty_types.h"

#ifndef INC_SYMBOLBUFFER_H_
#define INC_SYMBOLBUFFER_H_

#ifdef __cplusplus
extern "C" {
#endif

// --- Basic manipulation ------------------------------------------
uint32_t sbf_len();

// Appends to sbf_main; drops the symbol when the buffer is full.
void sbf_appendSym(symbol_t sym);

// --- CONVERT -----------------------------------------------------

// One ASCII char -> symbol. *_shift is ltrs or figs when the symbol needs
// that mode, SBF_TERMINATOR when it works in both (space). Returns
// SBF_TERMINATOR for chars without a Baudot equivalent.
symbol_t sbf_charToSym(char _ch, symbol_t* _shift);

// ASCII for a symbol that moves the carriage, 0 for one that doesn't
// (null, CR, LF, LTRS, FIGS, and in FIGS: bell and WRU).
char sbf_symToChar(symbol_t _sym, tty_mode_t _mode);

int8_t sbf_convertToChar(symbol_t symbol, char* target, char* _newLine, tty_mode_t* current_mode, uint32_t* carriage_pos, uint32_t* last_lf);
void sbf_charToSymbolBuffer(char _c, tty_mode_t* _currentMode);
char* sbf_convertToString(sbf_t _inSbf, char* _outStr, uint16_t outSize, char* _newLine);
void sbf_convertToSymbolBuffer(char* _inStr, sbf_t _out);

#ifdef __cplusplus
}
#endif

#endif /* INC_SYMBOLBUFFER_H_ */
