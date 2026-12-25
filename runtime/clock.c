/* Virtual time. The game's clock only depends on the work it does and on its waits, never on the real clock, so a
 * run is reproducible from its inputs. The window host paces real time to match (host_sdl.c). */
#include "rt.h"
#include "snap.h"
static uint64_t vtime;
void clock_init(void) { snap_region(&vtime, sizeof vtime); }
uint64_t host_time_us(void) { return vtime += CPU_US_PER_POLL; }
uint64_t clock_now(void) { return vtime; }                       /* read without advancing */
void host_sleep_us(uint64_t us) { vtime += us; }
