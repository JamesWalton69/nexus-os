#include "sched.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "cpu.h"
#include "printf.h"
#include "heap.h"
#include "vmm.h"
#include "pmm.h"
#include "gdt.h"
#include "timer.h"

#define DEFAULT_QUANTUM 12 /* ticks (0.25s at 250Hz -> ~48ms) */
#define MAX_TASKS 64
#define TASK_STACK_SIZE 65536

#define USER_BASE    0x0000000040000000ULL /* user code region */
#define USER_STACK   0x0000000040200000ULL /* user stack region */

static uint8_t task_stacks[MAX_TASKS][TASK_STACK_SIZE] __attribute__((aligned(4096)));

extern void context_switch(uint64_t *old_rsp, uint64_t new_rsp);
extern void task_enter_user(void);          /* asm: iretq to ring 3 */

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
    /* store arg/fn at the base; task_wrapper reads them there */
    ((uint64_t *)t->kernel_stack)[0] = (uint64_t)arg;
    ((uint64_t *)t->kernel_stack)[1] = (uint64_t)fn;
    uint64_t *sp = (uint64_t *)(t->kernel_stack + t->stack_size);
    /* fake frame for context_switch restore:
       push rbp,rbx,r12..r15; ret pops to task_wrapper */
    *--sp = (uint64_t)task_wrapper;/* return address (RIP) */
    *--sp = 0; /* rbp */
    *--sp = 0; /* rbx */
    *--sp = 0; *--sp = 0; *--sp = 0; *--sp = 0; /* r12-r15 */
    t->rsp = (uint64_t)sp;
}

static void task_user_stack_init(task_t *t, uint64_t entry, uint64_t user_sp) {
    uint64_t *sp = (uint64_t *)(t->kernel_stack + t->stack_size);
    /* iretq frame (top of stack at entry) + fake callee-saved + ret to
     * task_enter_user. context_switch pops callee-saved, ret -> enter_user,
     * iretq -> ring 3. */
    *--sp = 0x20;                 /* SS (user data) */
    *--sp = user_sp;              /* RSP (user stack) */
    *--sp = 0x202;                /* RFLAGS (IF=1) */
    *--sp = 0x18;                 /* CS (user code) */
    *--sp = entry;                /* RIP */
    /* GP regs (zero) */
    for (int i = 0; i < 15; i++) *--sp = 0;
    *--sp = 0; /* rbp */
    *--sp = 0; /* rbx */
    *--sp = 0; *--sp = 0; *--sp = 0; *--sp = 0; /* r12-r15 */
    *--sp = (uint64_t)task_enter_user;  /* return address */
    t->rsp = (uint64_t)sp;
}

extern const unsigned char userprog_bin[];
extern const unsigned int userprog_bin_len;

void scheduler_init(void) {
    memset(tasks, 0, sizeof(tasks));
    task_t *idle = &tasks[0];
    idle->id = 0;
    idle->name = "idle";
    idle->state = TASK_STATE_RUNNING;
    idle->quantum_left = DEFAULT_QUANTUM;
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
    t->mode = TASK_MODE_KERNEL;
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

uint64_t task_create_user(const char *name, size_t stack_size) {
    cli();
    if (task_count + 1 >= MAX_TASKS) { sti(); return 0; }
    task_t *t = &tasks[task_count++];
    memset(t, 0, sizeof(*t));
    t->id = next_id++;
    t->name = name;
    t->mode = TASK_MODE_USER;
    t->stack_size = MIN(TASK_STACK_SIZE, ALIGN_UP(stack_size, 16));
    t->kernel_stack = (uint64_t)task_stacks[task_count - 1];
    t->state = TASK_STATE_READY;
    t->priority = 1;
    t->quantum_left = DEFAULT_QUANTUM;

    /* map user code + stack with user flag */
    size_t prog_len = userprog_bin_len;
    size_t code_pages = (prog_len + 4095) / 4096;
    size_t stack_pages = (stack_size + 4095) / 4096;
    for (size_t i = 0; i < stack_pages; i++) {
        if (vmm_alloc_page_in(USER_STACK + i * 4096,
                              PAGE_USER | PAGE_WRITABLE | PAGE_NX) == 0) {
            serial_printf("[sched] user stack alloc failed\n");
            sti();
            return 0;
        }
    }
    uint64_t code_phys = pmm_alloc_frames(code_pages);
    if (!code_phys || vmm_map_pages(USER_BASE, code_phys, code_pages,
                                    PAGE_USER | PAGE_WRITABLE | PAGE_NX) != 0) {
        serial_printf("[sched] user code map failed\n");
        sti();
        return 0;
    }
    memcpy((void *)(USER_BASE), userprog_bin, prog_len);

    task_user_stack_init(t, USER_BASE, USER_STACK + stack_size - 8);
    task_append(t);
    serial_printf("[sched] user task %llu '%s' (%zu bytes code)\n",
                  t->id, name, prog_len);
    sti();
    return t->id;
}

void task_exit(void) {
    cli();
    task_t *t = current;
    t->state = TASK_STATE_ZOMBIE;
    task_remove(t);
    serial_printf("[sched] task %llu '%s' exited\n", t->id, t->name);
    if (!runnable_head) {
        serial_printf("[sched] no runnable tasks, halting\n");
        for (;;) hlt();
    }
    task_t *next = runnable_head;
    current = next;
    current->state = TASK_STATE_RUNNING;
    current->quantum_left = DEFAULT_QUANTUM;
    if (current->mode == TASK_MODE_USER) gdt_load_tss(current->kernel_stack + current->stack_size);
    sti();
    context_switch(&t->rsp, next->rsp);
    for (;;) hlt();
}

static void do_schedule(void) {
    if (!runnable_head) return;
    task_t *old = current;
    serial_printf("[sched] switch %llu -> runnable\n", old->id);

    if (old->state == TASK_STATE_RUNNING) {
        old->state = TASK_STATE_READY;
        task_append(old);
    }
    task_t *next = runnable_head;
    task_remove(next);
    next->state = TASK_STATE_RUNNING;
    next->quantum_left = DEFAULT_QUANTUM;
    current = next;
    if (next->mode == TASK_MODE_USER) gdt_load_tss(next->kernel_stack + next->stack_size);

    if (old != next) {
        sti();
        context_switch(&old->rsp, next->rsp);
    }
}

void scheduler_tick(void) {
    task_t *t = current;
    if (!t) return;
    if (t->state == TASK_STATE_RUNNING) {
        /* force a schedule when the quantum is exhausted or already zero
         * (e.g. after a switch with an empty run queue) */
        if (t->quantum_left == 0 || --t->quantum_left == 0) {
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
    if (next->mode == TASK_MODE_USER) gdt_load_tss(next->kernel_stack + next->stack_size);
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
    serial_printf("[sched] tasks: %llu total, current #%llu\n",
                  task_count, current ? current->id : 0);
    for (uint64_t i = 0; i < task_count; i++) {
        serial_printf("  #%llu %-12s %s state=%u stack=%p\n",
                      tasks[i].id, tasks[i].name,
                      tasks[i].mode == TASK_MODE_USER ? "USER" : "KERNEL",
                      tasks[i].state, (void *)tasks[i].kernel_stack);
    }
}

void scheduler_list(void (*emit)(const char *line)) {
    char buf[128];
    snprintf(buf, sizeof(buf), "%llu task(s), current #%llu\n",
             task_count, current ? current->id : 0);
    emit(buf);
    for (uint64_t i = 0; i < task_count; i++) {
        snprintf(buf, sizeof(buf), "#%llu %-10s %s state=%u\n",
                 tasks[i].id, tasks[i].name,
                 tasks[i].mode == TASK_MODE_USER ? "USER" : "KERNEL",
                 tasks[i].state);
        emit(buf);
    }
}
