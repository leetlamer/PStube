#pragma once
#include <stdint.h>
namespace pstube_native {
// Normally the clock covers just the submitted 1024-sample block. At a
// confirmed clean drain, let the last picture follow real elapsed time
// for at most another 50 ms. Never advance through a stall or cancellation.
inline uint64_t audioClockElapsed(uint64_t elapsed,bool finalPicture,bool drained){
    const uint64_t limit=21333+(finalPicture && drained?50000:0);
    return elapsed<limit?elapsed:limit;
}
}
