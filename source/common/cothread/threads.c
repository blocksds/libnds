// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2023-2026 Antonio Niño Díaz

#include <assert.h>
#include <errno.h>
#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARM9
#include <nds/arm9/cp15.h>
#include <nds/arm9/tcm_alloc.h>
#endif
#include <nds/bios.h>
#include <nds/cothread.h>
#include <nds/exceptions.h>
#include <nds/interrupts.h>
#include <nds/ipc.h>
#include <nds/memory.h>
#include <nds/ndstypes.h>
#include <nds/system.h>
#include <nds/system_counter.h>
#include <nds/timers.h>

#include "common/cothread/context.h"
#include "common/cothread/threads.h"

// Generate a reference to __retarget_lock_acquire(). This will force the linker
// to add the version of the function included in libnds.
//
// picolibc has a placeholder implementation of the __retarget_lock family of
// functions. libnds has the actual implementation we need. This family of
// functions is used in multithreaded environments by some libc functions
// (stdio, malloc, etc).
//
// If we add this reference to libnds, the linker will take the functions from
// libnds, even if they aren't directly used by libnds. Then, when picolibc is
// linked, it won't try to find them again as they are already found. Note that
// it's only required to add a reference to one of the symbols for the rest of
// the symbols to be added correctly.
//
// If we don't add this reference to libnds, the linker will realize that
// nothing in libnds uses the functions directly, and it will remove them. Then,
// when picolibc is linked, it will detect that the functions are actually
// called, but it will take them from picolibc (the placeholder version).
//
// For this reference trick to work, the file needs to always be linked in if
// the library is used. Currently, cothread_start() is called from the crt0, and
// the cothread functions are the ones that require the __retarget_lock
// functions. By leaving this reference here, we only add the functions to
// binaries that call cothread_start(). Currently, both the ARM9 and ARM7
// binaries use it by default.
__asm__(".equ __retarget_lock_acquire_reference, __retarget_lock_acquire");

#define DEFAULT_STACK_SIZE_CHILD (1 * 1024)

// This is a trick so that the garbage collector of the linker can remove free()
// from any application that doesn't actually create any thread. This pointer is
// set to free() when any thread is created. At that point, free is needed to
// clean the resources used by the newly created thread. The main() thread is
// never freed, so this is only needed when a second thread is created.
static void (*free_fn)(void *) = NULL;

// This is the context of the main thread, which can't be freed (if the main
// thread ends, the program ends).
static cothread_info_t DTCM_BSS_VAR(main_thread_ctx) = { 0 };

// This is the sleep thread context, which always has the lowest possible
// priority, and it runs whenever there are no more threads awake.
static cothread_info_t DTCM_BSS_VAR(sleep_thread_ctx) = { 0 };

// This is the stack used by the sleep thread.
ALIGN(8) static uint8_t DTCM_BSS_VAR(sleep_stack)[192];

// Linked lists of threads. The first entry in cothread_list_active is the
// next active thread.
static volatile cothread_info_t *DTCM_BSS_VAR(cothread_list_active);
static volatile cothread_info_t *DTCM_BSS_VAR(cothread_list_waiting);
static volatile cothread_info_t *DTCM_BSS_VAR(cothread_list_finished);

// Current active thread
volatile cothread_info_t *DTCM_BSS_VAR(cothread_active);

bool cothread_preemption_enabled = false;

// When an interrupt is handled and there are no threads waiting for it, the bit
// is set in the following variables. The next time thread yields trying to wait
// for one of the unhandled interrupts, it will be waken up right away.
static uint32_t unhandled_irq_mask;
#ifdef ARM7
static uint32_t unhandled_irq_aux_mask;
#endif

//-------------------------------------------------------------------

// Linker symbols
extern char __tls_size[];

// This is a reference TLS data section that is used to initialize the TLS of
// threads after boot.
extern char __tdata_start[];
extern char __tdata_size[];

//extern char __tbss_start[];
extern char __tbss_size[];

__attribute__((noinline))
static void init_tls(void *__tls)
{
    // Copy reference TLS data to the new TLS context, and clear the new TLS bss

    char *tls = __tls;

    char *tdata_start = tls;
    // The linker places tbss right after tdata
    char *tbss_start = tls + (uintptr_t)__tdata_size;

    // Copy tdata
    memcpy(tdata_start, __tdata_start, (uintptr_t)__tdata_size);

    // Clear tbss
    memset(tbss_start, 0, (uintptr_t)__tbss_size);
}

// Size of a thread control block. TLS relocations are generated relative to a
// location before tdata and tbss.
#define TCB_SIZE 8

// This holds the pointer to the TLS of the current thread for __aeabi_read_tp.
// It doesn't hold the pointer to the start of the TLS data, but to to the
// beginning of the thread control block.
//
// On the ARM9 it's placed in ITCM because it's closer to the code accessing it.
// Also, placing it in DTCM would force users to hardcode the size of DTCM in
// the linker (by setting __dtcm_data_size). If not, this variable would be
// placed at the start of DTCM, so the stack wouldn't be able to grow to main
// RAM if it runs out of space in DTCM.
//
// It starts as NULL so that any usage of TLS before initializing the threading
// system causes a crash.
void *ITCM_DATA_VAR(__tls) = (char *)NULL - TCB_SIZE;

static inline void set_tls(void *tls)
{
    __tls = (uint8_t *)tls - TCB_SIZE;
}

void cothread_set_active_thread(volatile cothread_info_t *ctx)
{
    cothread_active = ctx;

    set_tls(ctx->tls);
}

//-------------------------------------------------------------------

#ifndef NDEBUG
ARM_CODE static bool cothread_are_irqs_disabled(void)
{
    return (REG_IME == 0) || (getCPSR() & CPSR_FLAG_IRQ_DIS);
}
#endif

//-------------------------------------------------------------------

static void free_anywhere(void *ptr)
{
#ifdef ARM9
    uintptr_t address = (uintptr_t)ptr;

    if ((DTCM_START <= address) && (address < DTCM_END))
    {
        dtcm_free(ptr);
        return;
    }

    if ((ITCM_START <= address) && (address < ITCM_END))
    {
        itcm_free(ptr);
        return;
    }
#endif

    free(ptr);
}

//-------------------------------------------------------------------

// This can add new contexts anywhere in the list, even if the list is empty or
// before the first node of the list. Note that the current active thread is in
// `cothread_active`, not in this list.
// Note: Keep this as ARM code to speed up calls from the IRQ handler.
ARM_CODE void ITCM_FUNC(cothread_list_active_add_ctx)(volatile cothread_info_t *ctx)
{
#ifndef NDEBUG
    if (!cothread_are_irqs_disabled())
        libndsCrash(__func__);
#endif

    if (cothread_list_active == NULL)
    {
        ctx->next = NULL;
        cothread_list_active = ctx;
        return;
    }

    int8_t new_ctx_priority = ctx->priority;

    if (cothread_list_active->priority < new_ctx_priority)
    {
        ctx->next = (cothread_info_t *)cothread_list_active;
        cothread_list_active = ctx;
        return;
    }

    // Add context to the list after the first one.

    volatile cothread_info_t *p = cothread_list_active;

    while (1)
    {
        cothread_info_t *next = p->next;

        if (next == NULL)
            break;

        if (next->priority < new_ctx_priority)
            break;

        p = next;
    }

    ctx->next = p->next;
    p->next = (cothread_info_t *)ctx;
}

// It removes the first context from the list and returns it
ARM_CODE volatile cothread_info_t *ITCM_FUNC(cothread_list_active_get_and_remove_first_ctx)(void)
{
    assert(cothread_list_active);

#ifndef NDEBUG
    if (!cothread_are_irqs_disabled())
        libndsCrash(__func__);
#endif

    volatile cothread_info_t *old_head = cothread_list_active;

    // Make the head point to the next element
    cothread_list_active = cothread_list_active->next;

#ifndef NDEBUG
    old_head->next = NULL;
#endif

    return old_head;
}

static void ITCM_FUNC(cothread_list_waiting_add_ctx)(volatile cothread_info_t *ctx)
{
#ifndef NDEBUG
    if (!cothread_are_irqs_disabled())
        libndsCrash(__func__);
#endif

    // Add new waiting contexts to the front of the list. It doesn't matter
    // where they are added because they all have to be checked when an
    // interrupt or signal happens.

    if (cothread_list_waiting)
        cothread_list_waiting->prev = (cothread_info_t *)ctx;

    ctx->next = (cothread_info_t *)cothread_list_waiting;
    ctx->prev = NULL;

    cothread_list_waiting = ctx;
}

static void ITCM_FUNC(cothread_list_finished_add_ctx)(volatile cothread_info_t *ctx)
{
#ifndef NDEBUG
    if (!cothread_are_irqs_disabled())
        libndsCrash(__func__);
#endif

    // Add new waiting contexts to the front of the list. It doesn't matter
    // where they are added because they will all be deleted at the same time.

    ctx->next = (cothread_info_t *)cothread_list_finished;

    cothread_list_finished = ctx;
}

static void ITCM_FUNC(cothread_list_waiting_remove_ctx)(volatile cothread_info_t *ctx)
{
#ifndef NDEBUG
    if (!cothread_are_irqs_disabled())
        libndsCrash(__func__);
#endif

    cothread_info_t *prev = ctx->prev;
    cothread_info_t *next = ctx->next;

    if (prev)
        prev->next = next;
    else
        cothread_list_waiting = next;

    if (next)
        next->prev = prev;

#ifndef NDEBUG
    ctx->next = NULL;
    ctx->prev = NULL;
#endif
}

//-------------------------------------------------------------------

#ifndef NDEBUG
static void cothread_write_canaries(volatile cothread_info_t *ctx)
{
    uint32_t *canary;

    canary = ctx->stack_top;
    canary[-1] = 0xFEDCBA98;
    canary[-2] = 0xFEDCBA98;

    canary = ctx->stack_base;
    canary[0] = 0x12345678;
    canary[1] = 0x12345678;
}

// Keep this function as ARM code so that the IRQ handler can call this easier
ARM_CODE void ITCM_FUNC(cothread_check_canaries)(volatile cothread_info_t *ctx)
{
    uint32_t *canary;

    canary = ctx->stack_top;
    if ((canary[-1] != 0xFEDCBA98) || (canary[-2] != 0xFEDCBA98))
        libndsCrash("Thread stack underflow");

    canary = ctx->stack_base;
    if ((canary[0] != 0x12345678) || (canary[1] != 0x12345678))
        libndsCrash("Thread stack overflow");
}
#endif // NDEBUG

//-------------------------------------------------------------------

// This is private, only available inside libnds
void cothread_main_thread_set_stack_base(void *base)
{
    main_thread_ctx.stack_base = base;

#ifndef NDEBUG
    cothread_write_canaries(&main_thread_ctx);
#endif
}

//-------------------------------------------------------------------

__attribute__((noinline))
static void cothread_delete_internal(volatile cothread_info_t *ctx)
{
    if (ctx->flags & COTHREAD_ALLOCATED_STACK)
        free_fn(ctx->stack_base);

    free_fn(ctx->tls);

    if (ctx->flags & COTHREAD_ALLOCATED_CONTEXT)
        free_fn((void *)ctx);
}

static void cothread_delete_all_finished_threads(void)
{
    // Get a pointer to the start of the list and immediately set it to NULL so
    // that threads can start being added to the list right away. After setting
    // it to NULL it's safe to delete the thread contexts at our own pace.

    cpsrDisableInterrupts();

    volatile cothread_info_t *ctx = cothread_list_finished;
    cothread_list_finished = NULL;

    cpsrEnableInterrupts();

    while (ctx)
    {
        cothread_info_t *next = ctx->next;

        cothread_delete_internal(ctx);

        ctx = next;
    }
}

// Only for non-detached threads, and only for finished threads
int cothread_delete(cothread_t thread)
{
    cothread_info_t *ctx = (cothread_info_t *)thread;

    int oldIME = enterCriticalSection();

    int ret;

    if ((ctx->flags & COTHREAD_JOINED) == 0)
    {
        errno = EINVAL;
        ret = -1;
    }
    else
    {
        cothread_delete_internal(ctx);
        ret = 0;
    }

    leaveCriticalSection(oldIME);

    return ret;
}

// Internal function
__attribute__((noinline))
cothread_t cothread_create_internal(cothread_info_t *ctx,
                                    int (*entrypoint)(void *), void *arg,
                                    void *stack_base, void *stack_top,
                                    void *tls, int8_t priority, uint16_t flags)
{
    init_tls(tls);

    ctx->stack_base = stack_base;
    ctx->stack_top = stack_top;
    ctx->priority = priority;
    ctx->flags = flags;
    ctx->tls = tls;
    ctx->wait_signal_id = COTHREAD_NO_SIGNAL;

#ifndef NDEBUG
    cothread_write_canaries(ctx);
    // Reduce size of the stack by 8 bytes to preserve the alignment to 8 bytes
    stack_top = (void *)((uint32_t *)stack_top - 2);
#endif

    // Initialize context
    cothread_context_initialize(ctx, stack_top, entrypoint, arg);

    return (cothread_t)ctx;
}

cothread_t cothread_create_priority_manual(int (*entrypoint)(void *), void *arg,
                                           void *stack_base, size_t stack_size,
                                           int8_t priority, uint16_t flags)
{
    if ((stack_base == NULL) || (stack_size == 0) || (entrypoint == NULL))
        goto invalid_args;

    // AAPCS wants the stack to be aligned to 8 bytes

    if (((stack_size & 7) != 0) || (((uintptr_t)stack_base & 7) != 0))
        goto invalid_args;

    // Setup context

    cothread_info_t *ctx;

#ifdef ARM9
    if (flags & COTHREAD_CONTEXT_IN_ITCM)
        ctx = itcm_calloc(1, sizeof(cothread_info_t));
    else if (flags & COTHREAD_CONTEXT_IN_DTCM)
        ctx = dtcm_calloc(1, sizeof(cothread_info_t));
    else
#endif
        ctx = calloc(1, sizeof(cothread_info_t));

    if (ctx == NULL)
    {
        errno = ENOMEM;
        return -1;
    }
    ctx->flags |= COTHREAD_ALLOCATED_CONTEXT;

    // Create a new thread-local storage

    void *tls = malloc((size_t)__tls_size);
    if (tls == NULL)
    {
        free_anywhere(ctx);
        errno = ENOMEM;
        return -1;
    }

    // Assign the free() function to the pointer because now we are sure that we
    // will need to free the resources of the newly created thread eventually.

    free_fn = free_anywhere;

    void *stack_top = (void *)((uintptr_t)stack_base + stack_size);

    cothread_t id = cothread_create_internal(ctx, entrypoint, arg,
                                             stack_base, stack_top, tls,
                                             priority, flags);

    // Add main thread to the list of active threads
    int oldIME = enterCriticalSection();
    cothread_list_active_add_ctx(ctx);
    leaveCriticalSection(oldIME);

    return id;

invalid_args:
    errno = EINVAL;
    return -1;
}

cothread_t cothread_create_manual(int (*entrypoint)(void *), void *arg,
                                  void *stack_base, size_t stack_size,
                                  uint16_t flags)
{
    // Inherit the priority of the parent thread
    int8_t priority = cothread_active->priority;

    return cothread_create_priority_manual(entrypoint, arg, stack_base, stack_size,
                                           priority, flags);
}

cothread_t cothread_create_priority(cothread_entrypoint_t entrypoint, void *arg,
                                    size_t stack_size, int8_t priority, uint16_t flags)
{
    // Setup stack

    if ((stack_size & 7) != 0)
    {
        errno = EINVAL;
        return -1;
    }

    if (stack_size == 0)
        stack_size = DEFAULT_STACK_SIZE_CHILD;

    // The stack must be aligned to 8 bytes
    void *stack_base;

#ifdef ARM9
    if (flags & COTHREAD_STACK_IN_ITCM)
        stack_base = itcm_memalign(8, stack_size);
    else if (flags & COTHREAD_STACK_IN_DTCM)
        stack_base = dtcm_memalign(8, stack_size);
    else
#endif
        stack_base = memalign(8, stack_size);

    if (stack_base == NULL)
    {
        errno = ENOMEM;
        return -1;
    }
    flags |= COTHREAD_ALLOCATED_STACK;

    // Create thread

    cothread_t id = cothread_create_priority_manual(entrypoint, arg,
                                                    stack_base, stack_size,
                                                    priority, flags);
    if (id == -1)
    {
        free_fn(stack_base);
        return -1;
    }

    return id;
}

cothread_t cothread_create(int (*entrypoint)(void *), void *arg,
                           size_t stack_size, uint16_t flags)
{
    // Inherit the priority of the parent thread
    int8_t priority = cothread_active->priority;

    return cothread_create_priority(entrypoint, arg, stack_size, priority, flags);
}

int8_t cothread_get_priority(cothread_t thread)
{
    int oldIME = enterCriticalSection();

    if (thread == 0)
        thread = cothread_get_current();

    cothread_info_t *ctx = (cothread_info_t *)thread;

    int ret;

    if ((ctx->flags & COTHREAD_JOINED) == 0)
    {
        ret = ctx->priority;
    }
    else
    {
        errno = EINVAL;
        ret = -128;
    }

    leaveCriticalSection(oldIME);

    return ret;
}

int cothread_set_priority(cothread_t thread, int8_t priority)
{
    int oldIME = enterCriticalSection();

    if (thread == 0)
        thread = cothread_get_current();

    cothread_info_t *ctx = (cothread_info_t *)thread;

    int ret;

    if ((ctx->flags & COTHREAD_JOINED) == 0)
    {
        ctx->priority = priority;
        ret = 0;
    }
    else
    {
        errno = EINVAL;
        ret = -1;
    }

    // TODO: If we're changing the priority of any thread other than the active
    // thread, we could rearrange the list of active threads. However, that
    // requires cothread_list_active to become a doubly linked list, which is
    // a bit slower and more complicated.

    leaveCriticalSection(oldIME);

    return ret;
}

int cothread_detach(cothread_t thread)
{
    int oldIME = enterCriticalSection();

    cothread_info_t *ctx = (cothread_info_t *)thread;

    int ret;

    if ((ctx->flags & COTHREAD_JOINED) == 0)
    {
        ctx->flags |= COTHREAD_DETACHED;
        ret = 0;
    }
    else
    {
        errno = EINVAL;
        ret = -1;
    }

    leaveCriticalSection(oldIME);

    return ret;
}

bool cothread_is_detached(cothread_t thread)
{
    int oldIME = enterCriticalSection();

    cothread_info_t *ctx = (cothread_info_t *)thread;

    bool ret;

    if (ctx->flags & COTHREAD_DETACHED)
        ret = true;
    else
        ret = false;

    leaveCriticalSection(oldIME);

    return ret;
}

bool cothread_has_joined(cothread_t thread)
{
    bool joined;
    cothread_info_t *ctx = (cothread_info_t *)thread;

    int oldIME = enterCriticalSection();

    if (ctx->flags & COTHREAD_JOINED)
    {
        joined = true;
    }
    else
    {
        errno = EINVAL;
        joined = false;
    }

    leaveCriticalSection(oldIME);

    return joined;
}

int cothread_get_exit_code(cothread_t thread)
{
    int ret;
    cothread_info_t *ctx = (cothread_info_t *)thread;

    int oldIME = enterCriticalSection();

    if (ctx->flags & COTHREAD_JOINED)
    {
        ret = ctx->exit_code;
    }
    else
    {
        errno = EINVAL;
        ret = -1;
    }

    leaveCriticalSection(oldIME);

    return ret;
}

void cothread_yield(void)
{
#ifndef NDEBUG
    if (REG_IME == 0)
        libndsCrash(__func__);
#endif

    // We can't yield from inside an interrupt handler
    if ((getCPSR() & CPSR_MODE_MASK) != CPSR_MODE_SYSTEM)
        libndsCrash("yield from IRQ");

    // Disable interrupts until the thread is rescheduled
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    volatile cothread_info_t *ctx = cothread_active;

#ifndef NDEBUG
    // Check canaries before leaving the thread
    cothread_check_canaries(ctx);
#endif

    cothread_list_active_add_ctx(ctx);

    cothread_context_save_and_load_next_active_thread();

    cpsrCriticalSectionEnd(old_cpsr);
}

void ITCM_FUNC(cothread_yield_irq)(uint32_t mask)
{
#ifndef NDEBUG
    if (REG_IME == 0)
        libndsCrash(__func__);
#endif

    // We can't yield from inside an interrupt handler
    if ((getCPSR() & CPSR_MODE_MASK) != CPSR_MODE_SYSTEM)
        libndsCrash("yield from IRQ");

    // Disable interrupts until the thread is moved to the right list
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    volatile cothread_info_t *ctx = cothread_active;

#ifndef NDEBUG
    // Check canaries before leaving the thread
    cothread_check_canaries(ctx);
#endif

    if (unhandled_irq_mask & mask)
    {
        // If there's an unhandled interrupt of this type, don't wait.
        unhandled_irq_mask &= ~mask;
        cothread_list_active_add_ctx(ctx);
    }
    else
    {
        ctx->wait_signal_id = COTHREAD_NO_SIGNAL;
        ctx->wait_irq_mask = mask;
#ifdef ARM7
        ctx->wait_irq_aux_mask = 0;
#endif
        cothread_list_waiting_add_ctx(ctx);
    }

    cothread_context_save_and_load_next_active_thread();

    cpsrCriticalSectionEnd(old_cpsr);
}

#ifdef ARM7
void cothread_yield_irq_aux(uint32_t mask)
{
#ifndef NDEBUG
    if (REG_IME == 0)
        libndsCrash(__func__);
#endif

    // We can't yield from inside an interrupt handler
    if ((getCPSR() & CPSR_MODE_MASK) != CPSR_MODE_SYSTEM)
        libndsCrash("yield from IRQ");

    // Disable interrupts until the thread is moved to the right list
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    volatile cothread_info_t *ctx = cothread_active;

#ifndef NDEBUG
    // Check canaries before leaving the thread
    cothread_check_canaries(ctx);
#endif

    if (unhandled_irq_aux_mask & mask)
    {
        // If there's an unhandled interrupt of this type, don't wait.
        unhandled_irq_aux_mask &= ~mask;
        cothread_list_active_add_ctx(ctx);
    }
    else
    {
        ctx->wait_signal_id = COTHREAD_NO_SIGNAL;
        ctx->wait_irq_mask = 0;
        ctx->wait_irq_aux_mask = mask;
        cothread_list_waiting_add_ctx(ctx);
    }

    cothread_context_save_and_load_next_active_thread();

    cpsrCriticalSectionEnd(old_cpsr);
}
#endif

void ITCM_FUNC(cothread_yield_signal)(uint32_t signal_id)
{
#ifndef NDEBUG
    if (REG_IME == 0)
        libndsCrash(__func__);
#endif

    // We can't yield from inside an interrupt handler
    if ((getCPSR() & CPSR_MODE_MASK) != CPSR_MODE_SYSTEM)
        libndsCrash("yield from IRQ");

    assert(signal_id != COTHREAD_NO_SIGNAL);
    if (signal_id == COTHREAD_NO_SIGNAL)
        return;

    // Disable interrupts until the thread is moved to the right list
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    volatile cothread_info_t *ctx = cothread_active;

#ifndef NDEBUG
    // Check canaries before leaving the thread
    cothread_check_canaries(ctx);
#endif

    ctx->wait_signal_id = signal_id;
    ctx->wait_irq_mask = 0;
#ifdef ARM7
    ctx->wait_irq_aux_mask = 0;
#endif
    cothread_list_waiting_add_ctx(ctx);

    cothread_context_save_and_load_next_active_thread();

    cpsrCriticalSectionEnd(old_cpsr);
}

void ITCM_FUNC(cothread_yield_irq_or_signal)(uint32_t mask, uint32_t signal_id)
{
#ifndef NDEBUG
    if (REG_IME == 0)
        libndsCrash(__func__);
#endif

    // We can't yield from inside an interrupt handler
    if ((getCPSR() & CPSR_MODE_MASK) != CPSR_MODE_SYSTEM)
        libndsCrash("yield from IRQ");

    assert(signal_id != COTHREAD_NO_SIGNAL);
    if (signal_id == COTHREAD_NO_SIGNAL)
        return;

    // Disable interrupts until the thread is moved to the right list
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    volatile cothread_info_t *ctx = cothread_active;

#ifndef NDEBUG
    // Check canaries before leaving the thread
    cothread_check_canaries(ctx);
#endif

    if (unhandled_irq_mask & mask)
    {
        // If there's an unhandled interrupt of this type, don't wait.
        unhandled_irq_mask &= ~mask;
        cothread_list_active_add_ctx(ctx);
    }
    else
    {
        ctx->wait_signal_id = signal_id;
        ctx->wait_irq_mask = mask;
#ifdef ARM7
        ctx->wait_irq_aux_mask = 0;
#endif
        cothread_list_waiting_add_ctx(ctx);
    }

    cothread_context_save_and_load_next_active_thread();

    cpsrCriticalSectionEnd(old_cpsr);
}

//-------------------------------------------------------------------

// Internal function
ARM_CODE void ITCM_FUNC(cothread_send_irq)(uint32_t irq_mask)
{
#ifndef NDEBUG
    if (!cothread_are_irqs_disabled())
        libndsCrash(__func__);
#endif

    volatile cothread_info_t *ctx = cothread_list_waiting;

    bool handled = false;

    while (ctx != NULL)
    {
        volatile cothread_info_t *next = ctx->next;

        // Check if the IRQ mask contains the received IRQ mask
        if (ctx->wait_irq_mask & irq_mask)
        {
            // TODO: Optimize removing so that we don't need a doubly linked list
            cothread_list_waiting_remove_ctx(ctx);
            cothread_list_active_add_ctx(ctx);
            handled = true;
        }

        ctx = next;
    }

    if (!handled)
        unhandled_irq_mask |= irq_mask;
}

#ifdef ARM7
// Internal function
ARM_CODE void ITCM_FUNC(cothread_send_irq_aux)(uint32_t irq_mask)
{
#ifndef NDEBUG
    if (!cothread_are_irqs_disabled())
        libndsCrash(__func__);
#endif

    volatile cothread_info_t *ctx = cothread_list_waiting;

    bool handled = false;

    while (ctx != NULL)
    {
        volatile cothread_info_t *next = ctx->next;

        // Check if the IRQ mask contains the received IRQ mask
        if (ctx->wait_irq_aux_mask & irq_mask)
        {
            // TODO: Optimize removing so that we don't need a doubly linked list
            cothread_list_waiting_remove_ctx(ctx);
            cothread_list_active_add_ctx(ctx);
            handled = true;
        }

        ctx = next;
    }

    if (!handled)
        unhandled_irq_aux_mask |= irq_mask;
}
#endif // ARM7

bool ITCM_FUNC(cothread_send_signal)(uint32_t signal_id)
{
    bool received = false;

    int oldIME = enterCriticalSection();

    volatile cothread_info_t *ctx = cothread_list_waiting;

    while (ctx != NULL)
    {
        volatile cothread_info_t *next = ctx->next;

        // Check if the signal ID matches
        if (ctx->wait_signal_id == signal_id)
        {
            // TODO: Optimize removing so that we don't need a doubly linked list
            cothread_list_waiting_remove_ctx(ctx);
            cothread_list_active_add_ctx(ctx);
            received = true;
        }

        ctx = next;
    }

    leaveCriticalSection(oldIME);

    return received;
}

//-------------------------------------------------------------------

// This thread runs whenever there are no more active threads, its purpose is to
// always remain in active state and to sleep whenever it runs.
__attribute__((noreturn))
ARM_CODE static int ITCM_FUNC(cothread_sleep)(void *arg)
{
    (void)arg;

    while (1)
    {
        // While in the sleep thread, do garbage collection of all detached
        // threads that have ended.
        cothread_delete_all_finished_threads();

#if defined(ARM9)
        CP15_WaitForInterrupt();
#elif defined(ARM7)
        swiHalt();
#endif
        if (!cothread_preemption_enabled)
            cothread_yield();
    }
}

//-------------------------------------------------------------------

static system_counter_task_t cothread_time_slice_task;

static uint32_t cothread_setup_time_slicing_task(void *arg)
{
    return (uint32_t)arg;
}

void cothread_setup_time_slicing_system_counter(uint16_t irqs_per_second)
{
    int oldIME = enterCriticalSection();

    if (systemCounterTaskIsActive(&cothread_time_slice_task))
        systemCounterTaskRemove(&cothread_time_slice_task);

    if (irqs_per_second > 0)
    {
        uint32_t ticks = systemCounterUsecsToTicks(1000000 / irqs_per_second);

        // Pass the number of ticks to the handler so that the task is repeated
        // regularly.
        systemCounterTaskNew(&cothread_time_slice_task,
                            cothread_setup_time_slicing_task,
                            (void *)ticks, ticks);
    }

    leaveCriticalSection(oldIME);
}

void cothread_setup_time_slicing(int timer, uint16_t irqs_per_second)
{
    assert((timer >= 0) && (timer < 4));

    TIMER_CR(timer) = 0; // Stop it before setting it up

    if (irqs_per_second > 0)
    {
        TIMER_DATA(timer) = TIMER_FREQ_256(irqs_per_second);
        irqEnable(IRQ_TIMER(timer));
        TIMER_CR(timer) = TIMER_IRQ_REQ | ClockDivider_256 | TIMER_ENABLE;
    }
    else
    {
        irqDisable(IRQ_TIMER(timer));
    }
}

//-------------------------------------------------------------------

LIBNDS_NORETURN void cothread_exit(int exit_code)
{
    cpsrDisableInterrupts();

    volatile cothread_info_t *ctx = cothread_active;

    // Save return value
    ctx->exit_code = exit_code;

    // If this is the main() thread, exit the whole program with the exit code
    // returned by main().
    if (ctx == &main_thread_ctx)
        exit(ctx->exit_code);

    if (ctx->flags & COTHREAD_DETACHED)
    {
        // It isn't safe to use free() on the resources of the active thread, so
        // we need to make the sleep thread do the garbage collection of
        // detached threads that have ended.
        cothread_list_finished_add_ctx(ctx);
    }
    else
    {
        ctx->flags |= COTHREAD_JOINED;
    }

    // Load next thread without saving the context of this one
    cothread_context_load_next_active_thread();
}

//-------------------------------------------------------------------

cothread_t cothread_get_current(void)
{
    return (cothread_t)cothread_active;
}

#ifdef ARM9
typedef struct
{
    int argc;
    char **argv;
} main_args_t;

// Allocate this in main RAM instead of the stack so that it doesn't get
// corrupted when cothread_start() jumps to the first thread.
static main_args_t main_args;
#endif

int cothread_main(void *arg)
{
    (void)arg;

    extern void __libc_init_array(void); // This is in picolibc
    extern int main(int argc, char **argv, char *envp[]); // This is in user code

#ifdef ARM9
    // Initialize hardware
    extern void initSystem(void); // This is in libnds
    initSystem();

    // Initialize global constructors after threads are working
    __libc_init_array();
#else
    // Initialize global constructors after threads are working
    __libc_init_array();

    // Checks if the argv struct has been passed to the application. If not,
    // it constructs one from the device list (if any). We need to do this
    // before the ARM9 can fully setup main().
    extern void check_device_list(void); // This is in libnds
    check_device_list();

    // Send 0x7 to the ARM9 to tell it that we are ready to enter main().
    REG_IPC_SYNC = 0x7 << 8;

    // Wait until the ARM9 has read our message and it sends 0x7 to allow us
    // to enter main().
    while ((REG_IPC_SYNC & 0xF) != 0x7);
#endif

    // Enable this by default. libnds uses it for basic FIFO services
    cothread_preemption_enabled = true;

#ifdef ARM9
    return main(main_args.argc, main_args.argv, NULL);
#else
    return main(0, NULL, NULL);
#endif
}

__attribute__((noreturn))
int cothread_start(int argc, char **argv)
{
#ifdef ARM9
    main_args.argc = argc;
    main_args.argv = argv;
#endif
#ifdef ARM7
    (void)argc;
    (void)argv;
#endif

    // Make sure that interrupts are disabled while we do all of this
    cpsrDisableInterrupts();

    // Setup main thread
    // -----------------

    extern char __tls_start[];

    // It uses all the user stack (so it overrides the stack used by
    // cothread_start() after the thread runs for the first time.
    extern char __sp_usr[];

    // It starts with priority 0 (base priority).
    cothread_create_internal(&main_thread_ctx,
                             cothread_main, NULL,
                             getHeapLimit(), __sp_usr,
                             __tls_start, 0, 0);

    cothread_list_active_add_ctx(&main_thread_ctx);

    // Setup sleep thread
    // ------------------

    extern char __tls_sleep_start[];

    // It has the minimum possible priority (-128) so that it only runs if there
    // are no other active threads.
    cothread_create_internal(&sleep_thread_ctx,
                             cothread_sleep, NULL,
                             &sleep_stack[0], &sleep_stack[sizeof(sleep_stack)],
                             __tls_sleep_start, -128, 0);

    cothread_list_active_add_ctx(&sleep_thread_ctx);

    // Start multithreading
    // --------------------

    // Load the first thread (the main() thread) without saving the current CPU
    // context because we don't expect to return here. After the call to this
    // function, the context of cothread_start() is corrupted because the stack
    // used in the main thread context is the same stack used for
    // cothread_start().
    cothread_context_load_next_active_thread();
}
