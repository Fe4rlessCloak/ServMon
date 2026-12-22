#ifndef SERVMON_SOURCE_LINUX_H
#define SERVMON_SOURCE_LINUX_H

#include "source.h"

/* The caller owns proc_root and keeps it alive for the Source lifetime. */
Source source_linux(const char *proc_root);

#endif
