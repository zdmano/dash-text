/* fw.h - the few structures of Windows' fwpmtypes.h (32 bits) that feed.c and log.c hand to the unit's network filter */
#pragma once
#include "app.h"

typedef struct { u32 a; unsigned short b, c; u8 d[8]; } guid;
typedef struct { u32 type; union { u32 number; const void *pointer; } v; } fw_value;      /* 1: 8 bits, 2: 16 bits, 3: 32 bits, 4: points at 64 bits */
typedef struct { guid field; u32 match; fw_value value; } fw_condition;
typedef struct { guid key; const wchar_t *name, *text; u32 flags, wait, process; const void *sid; const wchar_t *user; int kernel; } fw_session;
typedef struct { guid key; const wchar_t *name, *text; u32 flags; const void *provider; u32 blob[2]; unsigned short weight, pad; } fw_sublayer;
typedef struct {
  guid key; const wchar_t *name, *text; u32 flags; const void *provider; u32 blob[2];
  guid layer, sublayer; fw_value weight; u32 conditions; const fw_condition *condition; u32 action; guid callout;
  u32 pad; u32 context[4]; void *reserved; u32 pad2; u32 id[2]; fw_value effective;
} fw_filter;
_Static_assert(sizeof(fw_condition) == 28 && sizeof(fw_session) == 48 && sizeof(fw_sublayer) == 44 && sizeof(fw_filter) == 152, "fwpmtypes.h");
_Static_assert(__builtin_offsetof(fw_filter, weight) == 72 && __builtin_offsetof(fw_filter, action) == 88 && __builtin_offsetof(fw_filter, id) == 136, "fwpmtypes.h");

