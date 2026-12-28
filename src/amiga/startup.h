/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Being started from Workbench or a Shell. */
#ifndef AMIGA_STARTUP_H
#define AMIGA_STARTUP_H

/* Goes to the program's own directory, from a Workbench icon. */
void startup_directory(void);
/* From Workbench, says something in a requester. Returns 0 from a Shell. */
int startup_complain(const char *text);

#endif
