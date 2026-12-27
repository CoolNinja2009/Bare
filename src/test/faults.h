/* faults.h: did what this process needed come from the disk or from the system's cache (bare time)? */
#pragma once

/* How often it has waited for the disk because a page of a file wasn't in memory (hard page faults). -1: unknown. */
long bare__hard_faults(void);
