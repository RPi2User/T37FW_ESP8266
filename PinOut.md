# ESP8266 / Siemens T37h

## High Level overview

Core Features:

- ASCII / Baudot conversion with bit-banging
- UART for all types of common (dumb) terminals
- WebAPI for simple GET / POST request

## Design Goal

I want to have a old Teletype and an vintage Glass Terminal side-by-side talking to each other, while a Computer can send data over WiFi to both of them.
In Context of an ASR33: You can punch your paper Tape via HTTP with zero hustle

## WebAPI

WLAN credentials live in `include/secrets.h` (git-ignored, template: `include/secrets.example.h`).
The teletype is the resource `/` on `http://t37.local/` (mDNS). Once per boot, when the WLAN is up, the teletype prints its address as `<CR><FIGS>192.168.69.X<LTRS>`; it is also logged on the USB serial port at 115200 Bd.

| Method | Path | Effect |
| --     | --   | --     |
| POST | `/` | Print the body (`text/plain`) or the form field `text`. `202` queued, `400` empty, `413` too long (max 1022 chars), `503` backlog full (`Retry-After`) |
| GET  | `/` | The line the carriage is on, as ASCII. Header `X-TTY-Column`: carriage column, 0 = left margin |

```sh
curl --data-urlencode "text=Dies ist ein Test." http://t37.local/
curl -H 'Content-Type: text/plain' --data-binary @brief.txt http://t37.local/
curl http://t37.local/
```

Printing rules (all inputs - terminal, WLAN - share one line state with the keyboard):

- Every WLAN job starts with LTRS; the backlog always ends in LTRS.
- CR is CR and LF is LF. A bare CR sets the line index to 0, so the line can be overtyped and the line buffer holds the corrected text; a bare LF staircases. Send `\r\n` for a new line.
- A printing char that finds the line full (`linewidth`, default 69) first gets CR LF plus `len_autoNewLineIndent` spaces - a hard wrap, words are split.
- Chars without a Baudot equivalent (e.g. umlauts, `@`, `!`) are dropped.

## State machine

One cycle reads the sources fast to slow, processes, then writes slow to fast:

`READ_API` -> `READ_SER` -> `READ_TTY` -> `COMP` -> `WRITE_TTY` -> `WRITE_SER` -> `WRITE_API`

While text waits to be printed, the INHIBIT LED (D1, busy flag) tells the operator to wait and the keyboard is not polled, so the TTY prints back to back at full speed (50 Bd, 150 ms per symbol). With an empty queue the keyboard is polled for 4 bit-periods per cycle. The LED is also on from boot until the state machine first listens.

CTS (D8) is high only inside the terminal's read window in `READ_SER`: up to 20 bit-periods (about 2 ms at 9600 Bd), and it drops as soon as a start bit arrives, so the terminal sends exactly one byte per cycle and never while nobody listens. A terminal must start its byte within those 2 ms after CTS rises (`SM_SER_POLL_BITS`). While text waits to be printed the window stays shut.

## BooTY

During the design phase it dawns to have a small user interface to change settings.
Keep in mind that the following assumptions has been made:

I. Assumptions regarding the Teletype hardware:
    1. works with at least 5Bit Baudot (CCITT-2)
    2. has a default symbol rate of 45.45Bd.
    3. Can tolerate a 1.5 Stopbit
    4. A single Line is not longer then 255 Characters
    5. A logic HIGH is represented as V+ and LOW is 0V
        - You need to provide a current loop interrupter yourself 
    6. User want loopback mode
II. UART
    1. The console works with 9600Bd 8N1
    2. Hardware Flow Control 
        - Firmware (CTE) sends CTS for syncing with the TTY
    1. A Teletype shall at least support 5-Bit Baudot



BooTY is a terse user interface directly on the teletype for customization.
Changing system properties via the Teletype-Object-Manager (TO-Manager / to_manager.h) is only meant to get started.


## Pin definitions

![ESP8266 D1 Mini Pinout Copyright mischianti.org](image.png)

| PIN | LABEL | DIRECTION | FUNCTION |
| --  | --    | --        | --       |
| D0 | TTY_RECV | INPUT | Receive Pin for TTY |
| D5 | TTY_SEND | OUTPUT | Send Pin for TTY |
| D6 | SER_RX | INPUT | Receive Pin for UART |
| D7 | SER_TX | OUTPUT | Send Pin for UART |
| D8 | SER_CTS | OUTPUT | CLEAR-TO-SEND for HW-Flow Control |
| D1 | TTY_INHIBIT | OUTPUT | BSY-Flag from µC for TTY-Operator |
| D2 | BOOTY | INPUT | Start into BooTY after RST |
| D3 | --- | UNUSED | --- |
| RST| RESET | RESET | Reset Pin 
