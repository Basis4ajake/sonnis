// logserver: while the Network log screen is open, serves the debug log
// read-only over HTTP on the LAN (http://<2ds-ip>:8080/) so it can be pulled
// from a PC without removing the SD card. Runs on its own thread, serves one
// request at a time and drops slow or silent clients after a few seconds.
//
// Dev builds only (make DEV=1, defines SONNIS_DEV): GET /dumps lists Luma3DS
// ARM11 crash dumps, GET /dump/<name> downloads one, PUT /install saves the
// app to sdmc:/3ds/sonnis/sonnis.3dsx and PUT /sounds/<name>.wav adds a sound
// bite (known event names only). Request names never become paths: uploads go
// to fixed names, dumps only by a name the dump folder lists. They are off
// until armed on the console (logserver_dev_arm) and then need the session
// token shown there:
//   curl -H "X-Sonnis-Token: <token>" -T file http://<2ds-ip>:8080/install
// Release builds compile all of it out and answer "not available in this
// build".
#pragma once
#include <stdbool.h>

#ifndef LOGSERVER_PORT // the host tests pick a free port
#define LOGSERVER_PORT 8080
#endif

void logserver_start(void);
// Stops the server. Returns false if its thread did not finish in time and
// may still be using sockets (so the socket service must not be shut down);
// true once it has joined or was not running. Safe to call again.
bool logserver_stop(void);
bool logserver_running(void);
int logserver_hits(void); // number of requests answered

#ifdef SONNIS_DEV
#define LOGSERVER_TOKEN_LEN 8 // 8 symbols of 5 bits: 40 bits, with a 5-guess lockout

// Arms the dev endpoints for this session and makes a fresh random token.
// Must be called by the person at the console (a button press), never as a
// side effect of opening the screen.
void logserver_dev_arm(void);
bool logserver_dev_armed(void);
// Copies the current token ("" when not armed).
void logserver_dev_token(char out[LOGSERVER_TOKEN_LEN + 1]);
#endif
