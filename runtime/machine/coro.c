#include <stdlib.h>
#include <string.h>
#include "coro.h"
#define GAME_STACK (8u << 20)
#define TASK_STACK (1u << 20)
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#endif

/* Saves the registers a function must keep on the stack, the stack pointer in *from, and goes on at `to`. */
void coro_switch(void **from, void *to);

static struct {
    void *sp;
    uint8_t *base;
    size_t size;
    int live;
} co[NCORO];

static int cur = CORO_HOST; /* what runs, or runs next when the host lets it */
static void (*first_fn)(int);
static int first_arg;

#if defined(_WIN32) && defined(__x86_64__) || defined(_M_X64) /* coro_win64.asm: 10 xmm, 3 thread words, 8 registers, return address */
#define FRAME_WORDS (20 + 3 + 8 + 1)

static void first_frame(uint64_t *f, uint8_t *base, uint8_t *top, void (*entry)(void)) {
    f[20] = f[21] = (uint64_t)base;
    f[22] = (uint64_t)top;
    f[31] = (uint64_t)entry;
}
#ifndef _MSC_VER /* the same for the other compilers on Windows */
__asm__(".intel_syntax noprefix\n.text\n.globl coro_switch\ncoro_switch:\n"
        "push rbx\n"
        "push rbp\n"
        "push rdi\n"
        "push rsi\n"
        "push r12\n"
        "push r13\n"
        "push r14\n"
        "push r15\n"
        "mov rax, qword ptr gs:[8]\n"
        "push rax\n"
        "mov rax, qword ptr gs:[16]\n"
        "push rax\n"
        "mov rax, qword ptr gs:[5240]\n"
        "push rax\n"
        "sub rsp, 160\n"
        "movups [rsp], xmm6\n"
        "movups [rsp+16], xmm7\n"
        "movups [rsp+32], xmm8\n"
        "movups [rsp+48], xmm9\n"
        "movups [rsp+64], xmm10\n"
        "movups [rsp+80], xmm11\n"
        "movups [rsp+96], xmm12\n"
        "movups [rsp+112], xmm13\n"
        "movups [rsp+128], xmm14\n"
        "movups [rsp+144], xmm15\n"
        "mov [rcx], rsp\n"
        "mov rsp, rdx\n"
        "movups xmm6, [rsp]\n"
        "movups xmm7, [rsp+16]\n"
        "movups xmm8, [rsp+32]\n"
        "movups xmm9, [rsp+48]\n"
        "movups xmm10, [rsp+64]\n"
        "movups xmm11, [rsp+80]\n"
        "movups xmm12, [rsp+96]\n"
        "movups xmm13, [rsp+112]\n"
        "movups xmm14, [rsp+128]\n"
        "movups xmm15, [rsp+144]\n"
        "add rsp, 160\n"
        "pop rax\n"
        "mov qword ptr gs:[5240], rax\n"
        "pop rax\n"
        "mov qword ptr gs:[16], rax\n"
        "pop rax\n"
        "mov qword ptr gs:[8], rax\n"
        "pop r15\n"
        "pop r14\n"
        "pop r13\n"
        "pop r12\n"
        "pop rsi\n"
        "pop rdi\n"
        "pop rbp\n"
        "pop rbx\n"
        "ret\n"
        ".att_syntax\n");
#endif
#elif defined(__x86_64__)
#define FRAME_WORDS 7
__asm__(".text\n.globl coro_switch\n.globl _coro_switch\ncoro_switch:\n_coro_switch:\n push %rbx\n push "
        "%rbp\n push %r12\n push %r13\n push %r14\n push %r15\n"
        " mov %rsp,(%rdi)\n mov %rsi,%rsp\n pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbp\n pop "
        "%rbx\n ret\n");

static void first_frame(uint64_t *f, uint8_t *base, uint8_t *top, void (*entry)(void)) {
    (void)base;
    (void)top;
    f[6] = (uint64_t)entry;
}
#elif defined(__aarch64__)
#define FRAME_WORDS 20
__asm__(".text\n.balign 4\n.globl coro_switch\n.globl _coro_switch\ncoro_switch:\n_coro_switch:\n sub "
        "sp,sp,#160\n stp x19,x20,[sp]\n stp x21,x22,[sp,#16]\n stp x23,x24,[sp,#32]\n"
        " stp x25,x26,[sp,#48]\n stp x27,x28,[sp,#64]\n stp x29,x30,[sp,#80]\n stp d8,d9,[sp,#96]\n stp "
        "d10,d11,[sp,#112]\n stp d12,d13,[sp,#128]\n stp d14,d15,[sp,#144]\n"
        " mov x9,sp\n str x9,[x0]\n mov sp,x1\n ldp x19,x20,[sp]\n ldp x21,x22,[sp,#16]\n ldp "
        "x23,x24,[sp,#32]\n ldp x25,x26,[sp,#48]\n ldp x27,x28,[sp,#64]\n"
        " ldp x29,x30,[sp,#80]\n ldp d8,d9,[sp,#96]\n ldp d10,d11,[sp,#112]\n ldp d12,d13,[sp,#128]\n ldp "
        "d14,d15,[sp,#144]\n add sp,sp,#160\n ret\n");

static void first_frame(uint64_t *f, uint8_t *base, uint8_t *top, void (*entry)(void)) {
    (void)base;
    (void)top;
    f[11] = (uint64_t)entry;
}
#else
#error "coro_switch is not written for this processor"
#endif

static void entry(void) {
    void (*fn)(int) = first_fn;
    fn(first_arg);
    abort();
}

static void go(int c) {
    int from = cur;
    cur = c;
    coro_switch(&co[from].sp, co[c].sp);
}

int coro_new(int c, void (*fn)(int), int arg) {
    uint64_t *f;
    uint8_t *top;
    int back = cur;
    if (!co[c].base) { /* kept for good: a rewind may need it again at the same place */
        co[c].size = c == CORO_GAME ? GAME_STACK : TASK_STACK;
#ifdef _WIN32
        co[c].base = VirtualAlloc(NULL, co[c].size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
        co[c].base = mmap(NULL, co[c].size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (co[c].base == MAP_FAILED) co[c].base = NULL;
#endif
        if (!co[c].base) return 0;
    }
    top = co[c].base + co[c].size;
    f = (uint64_t *)(top - 128) - FRAME_WORDS;
    f += ((uintptr_t)(f + FRAME_WORDS) & 15) ? 1 : 0; /* the entry's stack: 16 n + 8, as after a call */
#if !defined(__aarch64__)
    f = (uint64_t *)(((uintptr_t)(top - 128) & ~(uintptr_t)15) + 8) - FRAME_WORDS;
#else
    f = (uint64_t *)((uintptr_t)(top - 128) & ~(uintptr_t)15) - FRAME_WORDS;
#endif
    memset(f, 0, FRAME_WORDS * 8);
    first_frame(f, co[c].base, top, entry);
    co[c].sp = f;
    co[c].live = 1;
    (void)back;
    first_fn = fn;
    first_arg = arg; /* read at once: a new coroutine is started right away (tasks.c, game.c) */
    return 1;
}

void coro_reset(void) {
    int c;
    for (c = 1; c < NCORO; c++) co[c].live = 0;
    cur = CORO_HOST;
}

void coro_run(int c) { go(c); }

void coro_yield(void) { go(CORO_GAME); }

void coro_free(int c) { co[c].live = 0; }

void coro_to_host(void) { coro_switch(&co[cur].sp, co[CORO_HOST].sp); }

void coro_to_game(void) {
    if (cur == CORO_HOST) cur = CORO_GAME;
    coro_switch(&co[CORO_HOST].sp, co[cur].sp);
}

/* { current, first call pending } then { number, bytes, sp, stack } for each, then number 0 */
size_t coro_save(uint8_t *out, size_t max) {
    size_t n = 16;
    int c;
    uint64_t h[3];
    for (c = 1; c < NCORO; c++)
        if (co[c].live) n += 24 + (size_t)(co[c].base + co[c].size - (uint8_t *)co[c].sp);
    n += 24;
    if (n > max) return n;
    memcpy(out, &cur, sizeof cur);
    out += 16;
    for (c = 1; c < NCORO; c++)
        if (co[c].live) {
            h[0] = (uint64_t)c;
            h[1] = (uint64_t)(co[c].base + co[c].size - (uint8_t *)co[c].sp);
            h[2] = (uint64_t)co[c].sp;
            memcpy(out, h, 24);
            memcpy(out + 24, co[c].sp, (size_t)h[1]);
            out += 24 + h[1];
        }
    memset(out, 0, 24);
    return n;
}

void coro_restore(const uint8_t *in) {
    int c;
    uint64_t h[3];
    memcpy(&cur, in, sizeof cur);
    in += 16;
    for (c = 1; c < NCORO; c++) co[c].live = 0;
    for (;;) {
        memcpy(h, in, 24);
        if (!h[0]) return;
        co[h[0]].live = 1;
        co[h[0]].sp = (void *)h[2];
        memcpy(co[h[0]].sp, in + 24, (size_t)h[1]);
        in += 24 + h[1];
    }
}
