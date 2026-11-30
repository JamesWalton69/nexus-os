#include "sched.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "cpu.h"
#include "printf.h"
#include "heap.h"

#define DEFAULT_QUANTUM 12 /* ticks (0.25s at 250Hz -> ~48ms) */
#define MAX_TASKS 64
#define TASK_STACK_SIZE 65536

static uint8_t task_stacks[MAX_TASKS][TASK_STACK_SIZE] __attribute__((aligned(4096)));

extern void context_switch(uint64_t *old_rsp, uint64_t new_rsp);

static task_t tasks[MAX_TASKS];
static uint64_t task_count = 0;
static task_t *current = NULL;
static task_t *runnable_head = NULL;
static uint64_t next_id = 1;
static uint64_t schedule_forced = 0;

static void task_append(task_t *t) {
    if (!runnable_head) {
        runnable_head = t;
        t->next = t;
        return;
    }
    t->next = runnable_head->next;
    runnable_head->next = t;
}

static void task_remove(task_t *t) {
    if (!runnable_head) return;
    task_t *p = runnable_head;
    do {
        if (p->next == t) {
            if (p->next == p) {
                runnable_head = NULL; /* last one */
            } else {
                p->next = t->next;
                if (runnable_head == t) runnable_head = t->next;
            }
            t->next = NULL;
            return;
        }
        p = p->next;
    } while (p != runnable_head);
}

static void task_wrapper(void) {
    /* set by stack init: fn + arg live just below the fake return address */
    void (*fn)(void *) = (void (*)(void *))((uint64_t *)current->kernel_stack)[1];
    void *arg = (void *)((uint64_t *)current->kernel_stack)[0];
    fn(arg);
    task_exit();
}

static void task_stack_init(task_t *t, void (*fn)(void *), void *arg) {
    uint64_t *sp = (uint64_t *)(t->kernel_stack + t->stack_size);
    /* fake frame for context_switch restore:
       push rbp,rbx,r12..r15; ret pops to task_wrapper */
    *--sp = (uint64_t)arg;         /* [0] arg */
    *--sp = (uint64_t)fn;          /* [1] fn */
    *--sp = (uint64_t)task_wrapper;/* return address (RIP) */
    *--sp = 0; /* rbp */
    *--sp = 0; /* rbx */
    *--sp = 0; *--sp = 0; *--sp = 0; *--sp = 0; /* r12-r15 */
    t->rsp = (uint64_t)sp;
}

void scheduler_init(void) {
    /* task 0 = current boot context, becomes idle */
    memset(tasks, 0, sizeof(tasks));
    task_t *idle = &tasks[0];
    idle->id = 0;
    idle->name = "idle";
    idle->state = TASK_STATE_RUNNING;
    idle->next = NULL;
    current = idle;
    serial_printf("[sched] initialized, idle task 0\n");
}

uint64_t task_create(const char *name, void (*fn)(void *), void *arg, size_t stack_size) {
    cli();
    if (task_count + 1 >= MAX_TASKS) { sti(); return 0; }
    task_t *t = &tasks[task_count++];
    memset(t, 0, sizeof(*t));
    t->id = next_id++;
    t->name = name;
    t->stack_size = MIN(TASK_STACK_SIZE, ALIGN_UP(stack_size, 16));
    t->kernel_stack = (uint64_t)task_stacks[task_count - 1];
    t->state = TASK_STATE_READY;
    t->priority = 1;
    t->quantum_left = DEFAULT_QUANTUM;
    task_stack_init(t, fn, arg);
    task_append(t);
    serial_printf("[sched] task %llu '%s' created (stack %p+%u)\n",
                  t->id, name, (void *)t->kernel_stack, (unsigned)t->stack_size);
    sti();
    return t->id;
}

void task_exit(void) {
    cli();
    task_t *t = current;
    t->state = TASK_STATE_ZOMBIE;
    task_remove(t);
    serial_printf("[sched] task %llu '%s' exited\n", t->id, t->name);
    /* switch to next runnable; we never come back */
    if (!runnable_head) {
        serial_printf("[sched] no runnable tasks, halting\n");
        for (;;) hlt();
    }
    task_t *next = runnable_head;
    current = next;
    current->state = TASK_STATE_RUNNING;
    current->quantum_left = DEFAULT_QUANTUM;
    sti();
    context_switch(&t->rsp, next->rsp);
    /* unreachable */
    for (;;) hlt();
}

static void do_schedule(void) {
    if (!runnable_head) return;
    task_t *old = current;

    if (old->state == TASK_STATE_RUNNING) {
        old->state = TASK_STATE_READY;
        task_append(old);
    }
    task_t *next = runnable_head;
    task_remove(next);
    next->state = TASK_STATE_RUNNING;
    next->quantum_left = DEFAULT_QUANTUM;
    current = next;

    if (old != next) {
        sti();
        context_switch(&old->rsp, next->rsp);
    }
}

void scheduler_tick(void) {
    /* called from PIT IRQ0 */
    task_t *t = current;
    if (!t) return;
    if (t->state == TASK_STATE_RUNNING) {
        if (--t->quantum_left == 0) {
            schedule_forced = 1;
        }
    }
    if (schedule_forced) {
        schedule_forced = 0;
        do_schedule();
    }
}

void task_yield(void) {
    cli();
    schedule_forced = 1;
    do_schedule();
}

void task_block(void) {
    cli();
    task_t *t = current;
    t->state = TASK_STATE_BLOCKED;
    task_remove(t);
    if (!runnable_head) {
        serial_printf("[sched] all tasks blocked, halting\n");
        for (;;) hlt();
    }
    task_t *next = runnable_head;
    task_remove(next);
    next->state = TASK_STATE_RUNNING;
    next->quantum_left = DEFAULT_QUANTUM;
    current = next;
    sti();
    context_switch(&t->rsp, next->rsp);
}

void task_unblock(uint64_t id) {
    cli();
    for (uint64_t i = 0; i < task_count; i++) {
        if (tasks[i].id == id && tasks[i].state == TASK_STATE_BLOCKED) {
            tasks[i].state = TASK_STATE_READY;
            task_append(&tasks[i]);
            break;
        }
    }
    sti();
}

task_t *task_current(void) { return current; }

void scheduler_dump(void) {
    serial_printf("[sched] tasks: %llu total\n", task_count);
    for (uint64_t i = 0; i < task_count; i++) {
        serial_printf("  #%llu %-12s state=%u stack=%p\n",
                      tasks[i].id, tasks[i].name, tasks[i].state,
                      (void *)tasks[i].kernel_stack);
    }
}
