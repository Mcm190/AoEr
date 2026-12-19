#include <stdint.h>
#include <immintrin.h>
#define _byteswap_ulong __builtin_bswap32
#define _byteswap_ushort __builtin_bswap16
#define _byteswap_uint64 __builtin_bswap64
#define _rotl __builtin_rotateleft32
#define _BitScanReverse(p,x) (*(p) = 31-__builtin_clz(x))
#define _BitScanForward(p,x) (*(p) = __builtin_ctz(x))
#define _M_X64 1
