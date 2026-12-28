/* Stand-in for ft8_lib's header, which host/build.sh fetches and a fresh checkout has not: what the GUI's own headers
 * name of it, with its values. No harness here decodes or encodes */
#pragma once
#define FT8_SLOT_TIME (15.0f)
#define FT4_SLOT_TIME (7.5f)
typedef enum { FTX_PROTOCOL_FT4 = 0, FTX_PROTOCOL_FT8 = 1 } ftx_protocol_t;
