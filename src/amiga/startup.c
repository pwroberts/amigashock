/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <workbench/startup.h>
#include <intuition/intuition.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include "startup.h"

/* For the Version command. */
const char startup_version[] __attribute__((used)) = "$VER: SystemShock 0.24 (31.12.2026)";

/* The C library moves to a stack of this size if the one it got is smaller. */
unsigned long __stack = 100000;
extern void __stkinit(void);
void *startup_uses_stack = __stkinit;

extern struct WBStartup *_WBenchMsg;

void startup_directory(void)
{
   if (_WBenchMsg != NULL && _WBenchMsg->sm_NumArgs > 0 && _WBenchMsg->sm_ArgList[0].wa_Lock != 0)
      CurrentDir(_WBenchMsg->sm_ArgList[0].wa_Lock);
}

int startup_complain(const char *text)
{
   static struct EasyStruct easy = { sizeof(easy), 0, (STRPTR)"System Shock", (STRPTR)"%s", (STRPTR)"OK" };

   if (_WBenchMsg == NULL)
      return 0;
   EasyRequest(NULL, &easy, NULL, (ULONG)text);
   return 1;
}
