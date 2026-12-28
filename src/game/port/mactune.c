/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mactune.h"

Boolean gTuneDone, gReadyToQueue;

int MacTuneInit(void) { return -1; }
void MacTuneShutdown(void) {}
int MacTuneLoadTheme(int theme) { return 0; }
void MacTuneStartCurrentTheme(void) {}
void MacTuneKillCurrentTheme(void) {}
void MacTuneQueueTune(int tune) {}
void MacTunePrimeTimer(void) {}
void MacTuneSetVolume(int percent) {}
