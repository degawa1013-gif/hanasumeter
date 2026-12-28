#pragma once
#include <stddef.h>
typedef int mz_bool; typedef enum { TDEFL_STATUS_BAD_PARAM = -2, TDEFL_STATUS_PUT_BUF_FAILED = -1, TDEFL_STATUS_OKAY = 0, TDEFL_STATUS_DONE = 1 } tdefl_status;
typedef enum { TDEFL_NO_FLUSH = 0, TDEFL_FINISH = 4 } tdefl_flush;
typedef int (*tdefl_put_buf_func_ptr)(const void *, int, void *);
typedef struct { char box[167744]; } tdefl_compressor;
tdefl_status tdefl_init(tdefl_compressor *, tdefl_put_buf_func_ptr, void *, int), tdefl_compress_buffer(tdefl_compressor *, const void *, size_t, tdefl_flush);
/* the other way round */
typedef unsigned char mz_uint8; typedef unsigned int mz_uint32;
typedef enum { TINFL_STATUS_FAILED = -1, TINFL_STATUS_DONE = 0 } tinfl_status;
enum { TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF = 4 };
typedef struct { int m_state; char box[11000]; } tinfl_decompressor;
#define tinfl_init(r) do { (r)->m_state = 0; } while (0)
tinfl_status tinfl_decompress(tinfl_decompressor *, const mz_uint8 *, size_t *, mz_uint8 *, mz_uint8 *, size_t *, mz_uint32);
