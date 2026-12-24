// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Forced in front of every engine file (-include): the C library headers that
// the engine includes itself only on the systems it knows.
#pragma once
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __cplusplus
extern "C"
#endif
void stdPlatform_PrintHeapStats();
