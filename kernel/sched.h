#ifndef KERNEL_SCHED_H
#define KERNEL_SCHED_H

#include <stdint.h>
#include <stddef.h>

#define TASK_STATE_READY   0
#define TASK_STATE_RUNNING 1
#define TASK_STATE_BLOCKED 2
#define TASK_STATE_ZOMBIE  3

#define TASK_MODE_KERNEL 0
#define TASK_MODE_USER    1

typedef struct task {
    uint64_t id;
    const char *name;
    uint8_t mode;              /* kernel or user */
    uint64_t rsp;              /* saved kernel stack pointer for context switch */
    uint64_t kernel_stack;     /* base of kernel stack */
    size_t stack_size;
    uint8_t state;
    uint8_t priority;
    uint64_t quantum_left;
    struct task *next;
} task_t;

void scheduler_init(void);
uint64_t task_create(const char *name, void (*fn)(void *), void *arg, size_t stack_size);
uint64_t task_create_user(const char *name, size_t stack_size);
void task_exit(void);
void task_yield(void);
void scheduler_tick(void);
void task_block(void);
void task_unblock(uint64_t id);
task_t *task_current(void);
void scheduler_dump(void);
void scheduler_list(void (*emit)(const char *line));

#endif
