/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <exec/memory.h>
#include <proto/exec.h>
#include "sysinfo.h"

long sysinfo_free_memory(void)
{
   return AvailMem(MEMF_FAST);
}
