/* The game's cooperative task scheduler, on host coroutines.
 *
 * The original gave every task the same 16 KB stack and used setjmp/longjmp, copying the live part of the
 * stack to the heap whenever a task slept. Here each task has its own host coroutine and its own emulated
 * stack. The game keeps creating, finding and killing tasks with its own code, on its own linked list; only
 * running, sleeping and the final jump out of a killed task are replaced. */
#include <stdio.h>
#include "coro.h"
#include "cpu.h"
#include "rt.h"
#include "snap.h"
#include "recomp_sj.h"

/* task record */
#define T_NEXT  0x00 /* dword */
#define T_ID    0x08 /* word */
#define T_DELAY 0x0a /* word: frames left to sleep; negative = suspended */
#define T_FUNC  0x1b /* dword */
#define T_SLEPT 0x57 /* dword: -1 until the task first sleeps */

#define TASK_HEAD     G(0x150030u)
#define TASK_CUR      G(0x150038u) /* 0 when no task is running */
#define SCHED_JMPBUF  G(0x1504ecu)
#define FN_KILL_TASKS F_0002e1c0

#define NTASK  300 /* the game's own limit */
#define TSTACK 0x4000u

static struct {
    uint32_t task;
    int co;
    Cpu cpu;
    uint32_t last_ret;
} slot[NTASK]; /* co: it has a coroutine, CORO_TASK + its place */

static int running = -1, finished;

static int slot_find(uint32_t task) {
    int i;
    for (i = 0; i < NTASK; i++)
        if (slot[i].co && slot[i].task == task) return i;
    return -1;
}

static void slot_free(int i) {
    coro_free(CORO_TASK + i);
    slot[i].co = 0;
    slot[i].task = 0;
}

void tasks_init(void) {
    snap_region(slot, sizeof slot);
    snap_region(&running, sizeof running);
    snap_region(&finished, sizeof finished);
}

static void task_main(int i) {
    uint32_t t = slot[i].task;
    R(0) = RD16(t + T_ID);
    R(2) = t;
    R(3) = 0;
    if (R(0) & 0x8000u) R(0) |= 0xffff0000u;
    PUSH32(G(0x2e3d8u));
    rt_call(RD32(t + T_FUNC));
    CHKRET(G(0x2e3d8u));
    R(0) = 0;
    R(2) = 0;
    R(3) = 0; /* a task that returns kills itself */
    PUSH32(G(0x2e3e1u));
    FN_KILL_TASKS();
    rt_fatal("finished task was not killed");
}

/* run the current task until it sleeps (0) or is killed (1) */
static int run_task(uint32_t t) {
    Cpu save = cpu;
    uint32_t lr = last_ret;
    int i = slot_find(t);
    if (RD32(t + T_SLEPT) == 0xffffffffu) { /* new task (a freed record may have been reused) */
        if (i >= 0) slot_free(i);
        for (i = 0; i < NTASK && slot[i].co; i++) {
        }
        if (i == NTASK || !(slot[i].co = coro_new(CORO_TASK + i, task_main, i))) rt_fatal("cannot start a task");
        slot[i].task = t;
        R(4) = TASK_STACKS + (uint32_t)(i + 1) * TSTACK;
    } else {
        if (i < 0) rt_fatal("sleeping task without a coroutine");
        cpu = slot[i].cpu;
        last_ret = slot[i].last_ret;
    }
    running = i;
    finished = 0;
    coro_run(CORO_TASK + i);
    running = -1;
    if (finished) slot_free(i);
    cpu = save;
    last_ret = lr;
    return finished;
}

/* void process_tasks(void): one scheduler pass */
void F_0002e2e0(void) {
    if (RD32(R(4)) == G(0x1760fu)) loading_count();
    uint32_t t;
    int killed = 0;
    if (!RD32(TASK_CUR)) {
        WR32(TASK_CUR, RD32(TASK_HEAD));
        while ((t = RD32(TASK_CUR)) != 0) {
            int16_t d = (int16_t)RD16(t + T_DELAY);
            if (d > 0 || (killed && d != 0)) WR16(t + T_DELAY, (uint16_t)--d);
            /* a killed task has already moved TASK_CUR to its successor. (When the last task killed itself,
             * the original popped its registers off the wrong stack here; ending the pass is what was meant.)
             */
            killed = d == 0 ? run_task(t) : 0;
            if (!killed) WR32(TASK_CUR, RD32(RD32(TASK_CUR) + T_NEXT));
        }
    }
    RET(0);
}

/* void sleep_task(short frames) */
void F_0002e454(void) {
    uint32_t t = RD32(TASK_CUR);
    if (t) {
        int i = running;
        if (i < 0 || slot[i].task != t) rt_fatal("sleep_task outside a task");
        WR16(t + T_DELAY, W(0));
        WR32(t + T_SLEPT, 0);
        slot[i].cpu = cpu;
        slot[i].last_ret = last_ret;
        coro_yield();
        R(0) = t;
    }
    RET(0);
}

/* int kill_task(task *): drop the coroutine of a task killed by another one */
void F_0002e0e8(void) {
    uint32_t t = R(0);
    int i = slot_find(t);
    F_0002e0e8_orig();
    if (i >= 0 && i != running && R(0) == 1) slot_free(i);
}

/* longjmp(buf, value): the only remaining user is a task that killed itself, jumping back to the scheduler */
void F_0007e9ed(void) {
    if (R(0) != SCHED_JMPBUF || R(2) != 2 || running < 0) rt_fatal("unexpected longjmp");
    finished = 1;
    coro_yield();
}
