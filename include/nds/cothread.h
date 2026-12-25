// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2023-2026 Antonio Niño Díaz

#ifndef LIBNDS_NDS_COTHREAD_H__
#define LIBNDS_NDS_COTHREAD_H__

#ifdef __cplusplus
extern "C" {
#endif

/// @file nds/cothread.h
///
/// @brief Preemptive multithreading system
///
/// Available on both CPUs.

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include <nds/ndstypes.h>
#include <nds/cothread_asm.h>

/// Thread ID
typedef int cothread_t;
/// Mutex
typedef volatile uint8_t comutex_t;
/// Semaphore (counting, not binary)
typedef volatile uint32_t cosema_t;
/// Message queue (FIFO)
typedef volatile uintptr_t comq_t;
/// Thread entrypoint
typedef int (*cothread_entrypoint_t)(void *);

// Internal helper to create a signal ID from a comutex_t
static inline uint32_t comutex_to_signal_id(comutex_t *mutex)
{
    // Note: This must match the implementation in mutex.s
    return BIT(31) | (uintptr_t)mutex;
}

// Internal helper to create a signal ID from a cosema_t
static inline uint32_t cosema_to_signal_id(cosema_t *sema)
{
    // Note: This must match the implementation in semaphore.s
    return BIT(31) | (uintptr_t)sema;
}

/// Creates a thread with a specific priority and allocates the stack for it.
///
/// This stack will be freed when the thread is deleted.
///
/// Important: If this thread is going to do filesystem accesses, you need to
/// assign it a reasonably big stack size.
///
/// @param entrypoint
///     Function to be run. The argument is the value of 'arg' passed to
///     cothread_create().
/// @param arg
///     Argument to be passed to entrypoint.
/// @param stack_size
///     Size of the stack. If it is set to zero it will use a default value. If
///     non-zero, it must be aligned to 64 bit.
/// @param priority
///     Priority of the new thread. By default, threads are created with
///     priority 0. The maximum (highest priority) is 127, the minimum (lowest
///     priority) is -128.
/// @param flags
///     ORed option flags (COTHREAD_DETACHED, COTHREAD_CONTEXT_IN_DTCM...).
///
/// @return
///     On success, it returns a non-negative value representing the thread ID.
///     On failure, it returns -1 and sets errno.
cothread_t cothread_create_priority(cothread_entrypoint_t entrypoint, void *arg,
                                    size_t stack_size, int8_t priority, uint16_t flags);

/// Creates a thread and allocates the stack for it.
///
/// Important: If this thread is going to do filesystem accesses, you need to
/// assign it a reasonably big stack size.
///
/// The new thread inherits the priority of the thread that created it (main()
/// starts with priority 0).
///
/// @param entrypoint
///     Function to be run. The argument is the value of 'arg' passed to
///     cothread_create().
/// @param arg
///     Argument to be passed to entrypoint.
/// @param stack_size
///     Size of the stack. If it is set to zero it will use a default value. If
///     non-zero, it must be aligned to 64 bit.
/// @param flags
///     ORed option flags (COTHREAD_DETACHED, COTHREAD_CONTEXT_IN_DTCM...).
///
/// @return
///     On success, it returns a non-negative value representing the thread ID.
///     On failure, it returns -1 and sets errno.
cothread_t cothread_create(cothread_entrypoint_t entrypoint, void *arg,
                           size_t stack_size, uint16_t flags);

/// Create a thread with a specific priority and a pre-allocated stack.
///
/// The stack is owned by the caller of this function, and it has to be freed
/// manually after the thread ends.
///
/// @param entrypoint
///     Function to be run. The argument is the value of 'arg' passed to
///     cothread_create_manual().
/// @param arg
///     Argument to be passed to entrypoint.
/// @param stack_base
///     Pointer to the base of the memory to be used as stack.  It must be
///     aligned to 64 bit.
/// @param stack_size
///     Size of the stack. Must be aligned to 64 bit.
/// @param priority
///     Priority of the thread. By default, threads are created with priority 0.
///     The maximum priority is 127 (highest priority) and the lowest priority
///     is -128.
/// @param flags
///     ORed option flags (COTHREAD_DETACHED, COTHREAD_CONTEXT_IN_DTCM...).
///
/// @return
///     On success, it returns a non-negative value representing the thread ID.
///     On failure, it returns -1 and sets errno.
cothread_t cothread_create_priority_manual(cothread_entrypoint_t entrypoint, void *arg,
                                           void *stack_base, size_t stack_size,
                                           int8_t priority, uint16_t flags);

/// Create a thread with a pre-allocated stack..
///
/// The stack is owned by the caller of this function, and it has to be freed
/// manually after the thread ends.
///
/// The new thread inherits the priority of the thread that created it (main()
/// starts with priority 0).
///
/// @param entrypoint
///     Function to be run. The argument is the value of 'arg' passed to
///     cothread_create_manual().
/// @param arg
///     Argument to be passed to entrypoint.
/// @param stack_base
///     Pointer to the base of the memory to be used as stack.  It must be
///     aligned to 64 bit.
/// @param stack_size
///     Size of the stack. Must be aligned to 64 bit.
/// @param flags
///     ORed option flags (COTHREAD_DETACHED, COTHREAD_CONTEXT_IN_DTCM...).
///
/// @return
///     On success, it returns a non-negative value representing the thread ID.
///     On failure, it returns -1 and sets errno.
cothread_t cothread_create_manual(cothread_entrypoint_t entrypoint, void *arg,
                                  void *stack_base, size_t stack_size,
                                  uint16_t flags);

/// Initializes a timer to setup time slicing.
///
/// This function isn't normally required. Every time an IRQ is handled by the
/// global interrupt dispatcher, the active thread is saved and the next thread
/// in the list is resumed.
///
/// This function sets up a timer to cause IRQs at a regular frequency to force
/// more thread changes even if the thread hasn't manually yielded or there
/// hasn't been any other IRQ.
///
/// @note
///     Thread changes are relatively slow, so having a high preemption
///     frequency can slow down programs that are CPU-bound.
///
/// @warning
///     Use cothread_setup_time_slicing_system_counter() instead unless you
///     really want to use a hardware timer.
///
/// @param timer
///     Hardware timer to use (0-3).
/// @param irqs_per_second
///     Number of interruptions per second. A sensible value would be 60 * 10 or
///     60 * 20. 0 disables the timer and the interrupt associated to it.
void cothread_setup_time_slicing(int timer, uint16_t irqs_per_second);

/// Initializes a system counter task to do time slicing.
///
/// This function isn't normally required. Every time an IRQ is handled by the
/// global interrupt dispatcher, the active thread is saved and the next thread
/// in the list is resumed.
///
/// This function sets up a task to cause IRQs at a regular frequency to force
/// more thread changes even if the thread hasn't manually yielded or there
/// hasn't been any other IRQ.
///
/// @note
///     Thread changes are relatively slow, so having a high preemption
///     frequency can slow down programs that are CPU-bound.
///
/// @param irqs_per_second
///     Number of interruptions per second. A sensible value would be 60 * 10 or
///     60 * 20. 0 disables the task.
void cothread_setup_time_slicing_system_counter(uint16_t irqs_per_second);

/// Gets the priority of the specified thread.
///
/// @param thread
///     The thread to get the priority of. If this is 0, it will return the
///     priority of the current active thread.
///
/// @return
///     On success, it returns the priority of the thread. On failure, it
///     returns -128 (the minimum possible priority) and it sets errno.
int8_t cothread_get_priority(cothread_t thread);

/// Sets the priority of the specified thread.
///
/// Threads inherit the priority of the thread that created them. The main()
/// thread starts with priority 0 (base priority).
///
/// @note
///     If you change the priority of the active thread (or a thread that is
///     waiting for an IRQ/signal), the priority is updated right away. If you
///     change the priority of a thread that is already scheduled, the priority
///     change only has effect after the next time it is scheduled.
///
/// @warning
///     If a thread with high priority never yields for IRQs or events, it will
///     starve lower priority threads.
///
/// @param thread
///     The thread to modify. If this is 0, it will change the priority of the
///     current active thread.
/// @param priority
///     New priority. The maximum (highest priority) is 127, the minimum (lowest
///     priority) is -128.
///
/// @return
///     On success, it returns 0. On failure, it returns -1 and sets errno.
int cothread_set_priority(cothread_t thread, int8_t priority);

/// Detach the specified thread.
///
/// @param thread
///     The thread to detach.
///
/// @return
///     On success, it returns 0. On failure, it returns -1 and sets errno.
int cothread_detach(cothread_t thread);

/// Checks whether a thread is detached or not.
///
/// @param thread
///     The thread to check.
///
/// @return
///     If the thread is detached it returns true. If not, false.
bool cothread_is_detached(cothread_t thread);

/// Used to determine if a thread is running or if it has ended (joined).
///
/// Don't call this if the thread is detached. It will always return false
/// because as soon as the thread ends all information associated to it will be
/// deleted (and, at that point, it won't exist, so the function will return
/// false along an error code).
///
/// @param thread
///     Thread ID.
///
/// @return
///     Returns true if the thread has ended, false otherwise. It can also set
///     errno.
bool cothread_has_joined(cothread_t thread);

/// Terminates the current thread.
///
/// Terminating the main() thread causes the application to end.
///
/// @param exit_code
///     Exit code returned in non-detached threads.
LIBNDS_NORETURN void cothread_exit(int exit_code);

/// If the thread has ended, this function returns the exit code.
///
/// Don't call this if the thread is detached, it will never return an exit code
/// because the thread information will be deleted as soon as the thread ends
/// (and, at that point, it won't exist, so the function will return an error
/// code).
///
/// @param thread
///     Thread ID.
///
/// @return
///     Returns the exit code if the thread has finished, -1 otherwise. It will
///     set errno as well (for example, if the thread is still running, it will
///     set errno to EBUSY).
int cothread_get_exit_code(cothread_t thread);

/// Deletes a running thread and frees all memory used by it.
///
/// It isn't possible to delete the currently running thread.
///
/// @param thread
///     Thread ID.
///
/// @return
///     On success, it returns 0. On failure, it returns -1 and sets errno.
int cothread_delete(cothread_t thread);

/// Yields the current thread.
///
/// @note
///     main() also runs inside a thread.
///
/// @warning
///     This function can't be called from an IRQ handler.
void cothread_yield(void);

/// Yields the current thread and makes it sleep until an IRQ or more happen.
///
/// If an IRQ is handled by the global IRQ dispatcher (even if it doesn't have a
/// user handler) but it doesn't wake up any thread, it is saved. The next
/// thread that yields waiting for that IRQ is woken up right away and clears
/// the saved flag.
///
/// @warning
///     This function can't be called from an IRQ handler.
///
/// @param mask
///     Mask of IRQ flags to wait for (IRQ_VBLANK, IRQ_VCOUNT, IRQ_ALL, etc).
void cothread_yield_irq(uint32_t mask);

#ifdef ARM7
/// Yields the current thread and makes it sleep until an ARM7 AUX IRQ or more
/// happen.
///
/// If an IRQ is handled by the global IRQ dispatcher (even if it doesn't have a
/// user handler) but it doesn't wake up any thread, it is saved. The next
/// thread that yields waiting for that IRQ is woken up right away and clears
/// the saved flag.
///
/// @warning
///     This function can't be called from an IRQ handler.
///
/// @note
///     ARM7 only.
///
/// @param flag
///     Mask of AUX IRQ flags to wait for.
void cothread_yield_irq_aux(uint32_t mask);
#endif

/// Yields the current thread and makes it sleep until the specified signal ID
/// is received.
///
/// The thread will sleep until cothread_send_signal() is called with the same
/// signal ID.
///
/// User-defined signal IDs aren't allowed to use numbers greater than
/// 0x7FFFFFFF. Bit 31 is reserved for system signal IDs.
///
/// @warning
///     This function can't be called from an IRQ handler.
///
/// @param signal_id
///     A user-defined number.
void cothread_yield_signal(uint32_t signal_id);

/// Yields the current thread and makes it sleep until an IRQ or more happen, or
/// until the specified signal ID is received.
///
/// If an IRQ is handled by the global IRQ dispatcher (even if it doesn't have a
/// user handler) but it doesn't wake up any thread, it is saved. The next
/// thread that yields waiting for that IRQ is woken up right away and clears
/// the saved flag.
///
/// @warning
///     This function can't be called from an IRQ handler.
///
/// @param mask
///     Mask of IRQ flags to wait for (IRQ_VBLANK, IRQ_VCOUNT, IRQ_ALL, etc).
/// @param signal_id
///     A user-defined number (zero isn't a valid ID).
void cothread_yield_irq_or_signal(uint32_t mask, uint32_t signal_id);

/// Awake threads waiting for the provided signal ID.
///
/// All threads waiting for this signal ID will wake up.
///
/// User-defined signal IDs aren't allowed to use numbers greater than
/// 0x7FFFFFFF. Bit 31 is reserved for system signal IDs.
///
/// @param signal_id
///     A user-defined number.
///
/// @return
///     It returns true if any thread has received the signal, false if not.
bool cothread_send_signal(uint32_t signal_id);

/// Awake a number threads waiting for the provided signal ID.
///
/// Threads waiting for this signal ID will wake up, but only up to the
/// requested number of threads.
///
/// User-defined signal IDs aren't allowed to use numbers greater than
/// 0x7FFFFFFF. Bit 31 is reserved for system signal IDs.
///
/// @param signal_id
///     A user-defined number.
/// @param count
///     Number of threads to wake up.
///
/// @return
///     It returns true if any thread has received the signal, false if not.
bool cothread_send_signal_count(uint32_t signal_id, uint32_t count);

/// Returns ID of the thread that is running currently.
///
/// @return
///     Thread ID of the current thread.
cothread_t cothread_get_current(void);

/// Initializes a mutex.
///
/// @param mutex
///     Pointer to the mutex.
///
/// @return
///     It returns true if the mutex has been initialized, false if not.
bool comutex_init(comutex_t *mutex);

/// Tries to acquire a mutex without blocking execution.
///
/// @param mutex
///     Pointer to the mutex.
///
/// @return
///     It returns true if the mutex has been acquired, false if not.
bool comutex_try_acquire(comutex_t *mutex);

/// Waits in a loop until the mutex is available.
///
/// The main body of the loop yields after each try so that other threads can
/// take control of the CPU and eventually release the mutex.
///
/// @param mutex
///     Pointer to the mutex.
void comutex_acquire(comutex_t *mutex);

/// Waits in a loop until the mutex is available or it runs out of time.
///
/// The main body of the loop yields after each try so that other threads can
/// take control of the CPU and eventually release the mutex.
///
/// @param mutex
///     Pointer to the mutex.
/// @param timeout_us
///     Maximum time to wait in microseconds. If 0, it waits forever.
///
/// @return
///     It returns true if the mutex has been acquired, false if not (timeout).
bool comutex_acquire_timeout(comutex_t *mutex, uint32_t timeout_us);

/// Releases a mutex.
///
/// It also sends a signal to all threads that may be waiting for this mutex.
///
/// @param mutex
///     Pointer to the mutex.
void comutex_release(comutex_t *mutex);

/// Initializes a counting semaphore to the desired value.
///
/// @param sema
///     Pointer to the semaphore.
/// @param init_val
///     Initial value (zero or a positive integer).
///
/// @return
///     It returns true if the semaphore has been initialized, false if not.
bool cosema_init(cosema_t *sema, uint32_t init_val);

/// Signals a semaphore.
///
/// It increases the semaphore counter so that other threads can access the
/// resources protected by the semaphore. It also sends a signal to all threads
/// that may be waiting for this semaphore.
///
/// @param sema
///     Pointer to the semaphore.
void cosema_signal(cosema_t *sema);

/// Checks if a semaphore has been signalled.
///
/// It checks the value of the semaphore and returns right away instead of
/// waiting for the semaphore to be signalled.
///
/// @param sema
///     Pointer to the semaphore.
///
/// @return
///     If the semaphore has been signalled it returns true. If not, false.
bool cosema_try_wait(cosema_t *sema);

/// Waits in a loop until the semaphore is signalled.
///
/// The main body of the loop yields after each try so that other threads can
/// take control of the CPU and eventually signal the semaphore.
///
/// @param sema
///     Pointer to the semaphore.
void cosema_wait(cosema_t *sema);

/// Waits in a loop until the semaphore is signalled or it runs out of time.
///
/// The main body of the loop yields after each try so that other threads can
/// take control of the CPU and eventually signal the semaphore.
///
/// @param sema
///     Pointer to the semaphore.
///
/// @return
///     If the semaphore has been signalled it returns true. If not, false
///     (timeout).
bool cosema_wait_timeout(cosema_t *sema, uint32_t timeout_us);

/// Operation completed without errors.
#define COTHREAD_OK              0
/// Invalid value provided as input.
#define COTHREAD_INVALID_VALUE  -1
/// Not enough memory to complete the operation.
#define COTHREAD_NO_MEMORY      -2
/// Operation timed out.
#define COTHREAD_TIMEOUT        -3
/// The object is full and it doesn't accept more data.
#define COTHREAD_FULL           -4
/// The object is empty and it doesn't have any available data to be read.
#define COTHREAD_EMPTY          -5
/// The object isn't empty but it should be empty to complete the operation.
#define COTHREAD_NOT_EMPTY      -6

/// Initializes a FIFO message queue that can hold uintptr_t values.
///
/// It doesn't support doing any cleanup when messages are fetched, all memory
/// management related to the messages is the responsibility of the user.
///
/// @param mq
///     Message queue handler.
/// @param size
///     Max number of messages to hold in the queue.
///
/// @return
///     COTHREAD_OK if it was created successfully. COTHREAD_NO_MEMORY if there
///     isn't enough memory to allocate the queue. COTHREAD_INVALID_VALUE if the
///     arguments are invalid.
int comq_init(comq_t *mq, size_t size);

/// Tries to post a message in the message queue and returns if it can't do it.
///
/// @param mq
///     Message queue handler.
/// @param msg
///     Value to be posted.
///
/// @return
///     COTHREAD_OK if the message was posted correctly. COTHREAD_FULL if the
///     queue is full and it can't accept the message. COTHREAD_INVALID_VALUE
///     if the arguments are invalid.
int comq_try_post(comq_t *mq, uintptr_t msg);

/// Blocks the thread until it posts a message to a message queue.
///
/// @param mq
///     Message queue handler.
/// @param msg
///     Value to be posted.
///
/// @return
///     COTHREAD_OK if the message was posted correctly. COTHREAD_INVALID_VALUE
///     if the arguments are invalid.
int comq_post(comq_t *mq, uintptr_t msg);

/// Waits for some time trying to post a message to a message queue.
///
/// @param mq
///     Message queue handler.
/// @param msg
///     Value to be posted.
/// @param timeout_us
///     Maximum amount of time (in microseconds) to wait.
///
/// @return
///     COTHREAD_OK if the message was posted correctly. COTHREAD_TIMEOUT if it
///     wasn't possible to post the message in the specified time.
///     COTHREAD_INVALID_VALUE if the arguments are invalid.
int comq_post_timeout(comq_t *mq, uintptr_t msg, uint32_t timeout_us);

/// Tries to fetch a message from the message queue and returns if it can't do it.
///
/// @param mq
///     Message queue handler.
/// @param msg
///     Pointer to store the received value. If NULL, the value is removed from
///     the queue instead of returning it to the caller.
///
/// @return
///     COTHREAD_OK if a message was fetched correctly. COTHREAD_EMPTY if the
///     queue is empty and there is nothing to read. COTHREAD_INVALID_VALUE
///     if the arguments are invalid.
int comq_try_fetch(comq_t *mq, uintptr_t *msg);

/// Blocks the thread until it fetches a message from the message queue.
///
/// @param mq
///     Message queue handler.
/// @param msg
///     Pointer to store the received value. If NULL, the value is removed from
///     the queue instead of returning it to the caller.
///
/// @return
///     COTHREAD_OK if a message was fetched correctly. COTHREAD_INVALID_VALUE
///     if the arguments are invalid.
int comq_fetch(comq_t *mq, uintptr_t *msg);

/// Waits for some time trying to fetch a message from the message queue.
///
/// @param mq
///     Message queue handler.
/// @param msg
///     Pointer to store the received value. If NULL, the value is removed from
///     the queue instead of returning it to the caller.
///
/// @return
///     COTHREAD_OK if a message was fetched correctly. COTHREAD_TIMEOUT if it
///     wasn't possible to post the message in the specified time.
///     COTHREAD_INVALID_VALUE if the arguments are invalid.
int comq_fetch_timeout(comq_t *mq, uintptr_t *msg, uint32_t timeout_us);

/// Deinitializes a FIFO message queue.
///
/// @param mq
///     Message queue handler.
///
/// @return
///     COTHREAD_OK if it was deleted successfully. COTHREAD_NOT_EMPTY if there
///     are messages left to be read. COTHREAD_INVALID_VALUE if the argument is
///     invalid.
int comq_free(comq_t *mq);

// Private thread information. It is private to the library, but exposed here
// to make it possible to write tests for cothread.
typedef struct
{
    // Context of the thread while it's sleeping
    struct
    {
        uint32_t r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12;
        uint32_t sp, lr, pc;
        uint32_t cpsr;
    }
    cpu;

    // Value returned by a thread. Detached threads never give the user the
    // possibility to read it because the context is freed right after it ends.
    uint32_t exit_code;

    void *stack_base;
    void *stack_top;
    void *tls;

    // Previous and next thread in the linked list the thread belogs to
    void *next;
    void *prev;

    // Flags like COTHREAD_DETACHED, COTHREAD_ALLOCATED_CONTEXT...
    uint16_t flags;

    // Thread priority. Maximum priority is 127, base priority is 0, minimum
    // priority is -128.
    int8_t priority;

    // Currently unused
    uint8_t padding;

    uint32_t wait_signal_id; // Signal ID the thread is waiting for (0 = no signal)
    uint32_t wait_irq_mask; // Mask of IRQ bits the thread is waiting for
#ifdef ARM7
    uint32_t wait_irq_aux_mask; // Extended ARM7 interrupts
#endif
}
cothread_info_t;

static_assert(offsetof(cothread_info_t, cpu) == COTHREAD_INFO_CPU_OFFSET);
static_assert(offsetof(cothread_info_t, cpu.r4) == COTHREAD_INFO_CPU_R4_OFFSET);
static_assert(offsetof(cothread_info_t, cpu.r12) == COTHREAD_INFO_CPU_R12_OFFSET);
static_assert(offsetof(cothread_info_t, cpu.sp) == COTHREAD_INFO_CPU_SP_OFFSET);
static_assert(offsetof(cothread_info_t, cpu.lr) == COTHREAD_INFO_CPU_LR_OFFSET);
static_assert(offsetof(cothread_info_t, cpu.pc) == COTHREAD_INFO_CPU_PC_OFFSET);
static_assert(offsetof(cothread_info_t, cpu.cpsr) == COTHREAD_INFO_CPU_CPSR_OFFSET);

#ifdef __cplusplus
}
#endif

#endif // LIBNDS_NDS_COTHREAD_H__
