/*
 * kernel/task.c - Task/Process Implementation
 *
 * Implements process abstractions (structure definitions, not scheduling yet).
 */

#include "kernel/task.h"
#include "kernel/scheduler.h"
#include "mm/heap.h"
#include "mm/pmm.h"
#include "mm/paging.h"
#include "mm/constants.h"
#include "bb_api.h"
#include "x86.h"
#include "serial.h"
#include "fs/elf.h"
#include "fs/vfs.h"
#include "arch/x86/pit.h"
#include <string.h>

#define TASK_USER_STACK_BOTTOM 0xBFFFE000u
#define TASK_USER_STACK_TOP    0xC0000000u

/* Global task counter for PID assignment */
static uint32_t next_pid = 1;
static task_t *task_registry[TASK_MAX_COUNT];

static bool task_registry_add(task_t *task) {
    for (uint32_t i = 0; i < TASK_MAX_COUNT; i++) {
        if (task_registry[i] == NULL) {
            task_registry[i] = task;
            return true;
        }
    }
    return false;
}

static void task_registry_remove(task_t *task) {
    for (uint32_t i = 0; i < TASK_MAX_COUNT; i++) {
        if (task_registry[i] == task) {
            task_registry[i] = NULL;
            return;
        }
    }
}

/* =========================================================================
 * TASK LIFECYCLE
 * ========================================================================= */

task_t *task_create(const char *name, uint32_t entry_point, uint32_t flags) {
    uint32_t user_stack_frame1 = 0;
    uint32_t user_stack_frame2 = 0;

    /* Allocate task structure from kernel heap */
    task_t *task = (task_t *)kcalloc(sizeof(task_t));
    if (task == NULL) {
        serial_puts("[ERROR] task_create: Out of memory\n");
        return NULL;
    }
    
    /* Initialize basic fields */
    task->pid = next_pid++;
    task->ppid = 0;  /* TODO: parent process ID */
    task->state = TASK_STATE_CREATED;
    task->priority = 20;  /* Default medium priority */
    task->flags = flags;
    task->uid = 0;
    task->gid = 0;
    task->euid = 0;
    task->egid = 0;
    task->umask = 0022;
    task->entry_point = entry_point;
    task->cpu_time = 0;
    task->created_time = 0;  /* TODO: get current tick */
    task->exit_code = 0;
    task->queued = false;
    task->sleeping = false;
    task->wake_tick = 0;
    for (uint32_t i = 0; i < BB_FD_TABLE_SIZE; i++) {
        task->fd_table[i] = -1;
    }
    task->next = NULL;

    if (!task_registry_add(task)) {
        serial_puts("[ERROR] task_create: task table is full\n");
        kfree(task);
        return NULL;
    }
    
    /* Copy task name */
    strncpy(task->name, name ? name : "unnamed", sizeof(task->name) - 1);
    task->name[sizeof(task->name) - 1] = '\0';
    
    /* Initialize CPU context for new task
     * When scheduled, CPU will jump to entry_point
     */
    memset(&task->context, 0, sizeof(cpu_context_t));
    task->context.eip = entry_point;
    task->context.eflags = 0x00000202;  /* IF (interrupts enabled) + reserved bit */
    task->context.cs = (flags & TASK_FLAG_USER_MODE) ? 0x1B : 0x08;
    
    /* Allocate kernel stack (2 pages = 8KB for now) */
    uint32_t stack_frame1 = pmm_alloc_frame();
    uint32_t stack_frame2 = pmm_alloc_frame();
    
    if (stack_frame1 == 0 || stack_frame2 == 0) {
        serial_puts("[ERROR] task_create: Out of memory for stack\n");
        task_registry_remove(task);
        if (stack_frame1 != 0) {
            pmm_free_frame(stack_frame1);
        }
        if (stack_frame2 != 0) {
            pmm_free_frame(stack_frame2);
        }
        kfree(task);
        return NULL;
    }
    
    /* Map stack in kernel space (temporary location)
     * TODO: Use proper kernel memory region
     */
    uint32_t stack_virt = 0x00200000 + (task->pid * 8192);
    paging_map_page(stack_virt, stack_frame1, PAGE_KERNEL);
    paging_map_page(stack_virt + PAGE_SIZE, stack_frame2, PAGE_KERNEL);
    
    task->kernel_stack = stack_virt + (2 * PAGE_SIZE);  /* Top of stack */
    task->context.esp = task->kernel_stack;
    task->context.ebp = task->kernel_stack;
    
    /* Kernel stacks stay supervisor-only; user stacks get separate frames. */
    if (flags & TASK_FLAG_USER_MODE) {
        task->page_dir = paging_create_user_directory(&task->page_dir_virtual);
        if (task->page_dir == 0) {
            serial_puts("[ERROR] task_create: user address space failed\n");
            task_destroy(task);
            return NULL;
        }

        user_stack_frame1 = pmm_alloc_frame();
        if (user_stack_frame1 == 0 ||
            !paging_map_page_in_directory(task->page_dir_virtual,
                                           0xBFFFE000, user_stack_frame1,
                                           PAGE_USER_RW)) {
            if (user_stack_frame1 != 0) {
                pmm_free_frame(user_stack_frame1);
            }
            serial_puts("[ERROR] task_create: user stack allocation failed\n");
            task_destroy(task);
            return NULL;
        }

        user_stack_frame2 = pmm_alloc_frame();
        if (user_stack_frame2 == 0 ||
            !paging_map_page_in_directory(task->page_dir_virtual,
                                           0xBFFFF000, user_stack_frame2,
                                           PAGE_USER_RW)) {
            if (user_stack_frame2 != 0) {
                pmm_free_frame(user_stack_frame2);
            }
            serial_puts("[ERROR] task_create: user stack allocation failed\n");
            task_destroy(task);
            return NULL;
        }

        task->kernel_stack = stack_virt + (2 * PAGE_SIZE);
        task->context.useresp = 0xC0000000;
        task->context.userss = 0x23;
    } else {
        task->page_dir = paging_get_page_dir();
        task->page_dir_virtual = (page_directory_t *)task->page_dir;
    }

    task->context.cr3 = task->page_dir;
    
    serial_printf("[TASK] Created task %u: '%s' at 0x%x\n", 
                  task->pid, task->name, entry_point);
    
    return task;
}

bool task_spawn(task_t *task) {
    if (task == NULL || task->state == TASK_STATE_DYING ||
        task->state == TASK_STATE_DEAD) {
        return false;
    }

    scheduler_enqueue(task);
    return task->queued;
}

void task_set_identity(task_t *task, uint32_t uid, uint32_t gid) {
    if (task == NULL) {
        return;
    }
    task->uid = uid;
    task->gid = gid;
    task->euid = uid;
    task->egid = gid;
}

uint32_t task_get_current_uid(void) {
    task_t *current = scheduler_current();
    return current ? current->euid : 0;
}

uint32_t task_get_current_gid(void) {
    task_t *current = scheduler_current();
    return current ? current->egid : 0;
}

uint32_t task_get_current_euid(void) {
    task_t *current = scheduler_current();
    return current ? current->euid : 0;
}

uint32_t task_get_current_egid(void) {
    task_t *current = scheduler_current();
    return current ? current->egid : 0;
}

bool task_current_has_access(uint32_t owner_uid, uint32_t owner_gid,
                            uint32_t mode, uint32_t requested_access) {
    uint32_t uid = task_get_current_uid();
    uint32_t gid = task_get_current_gid();
    uint32_t mask = 0;

    if (uid == 0 || uid == owner_uid) {
        mask = (mode >> 6) & 0x7;
    } else if (gid == owner_gid) {
        mask = (mode >> 3) & 0x7;
    } else {
        mask = mode & 0x7;
    }

    return (mask & requested_access) == requested_access;
}

task_t *task_find(uint32_t pid) {
    for (uint32_t i = 0; i < TASK_MAX_COUNT; i++) {
        if (task_registry[i] != NULL && task_registry[i]->pid == pid) {
            return task_registry[i];
        }
    }
    return NULL;
}

static bool task_copy_user_arguments(task_t *task, uint32_t argc,
                                     const char *const argv[]) {
    uint32_t argument_addresses[BB_SPAWN_MAX_ARGS];
    uint32_t stack_pointer = TASK_USER_STACK_TOP;
    uint32_t stack_size;
    uint32_t saved_cr3;

    if (task == NULL || argc > BB_SPAWN_MAX_ARGS ||
        (argc != 0 && argv == NULL)) {
        return false;
    }

    saved_cr3 = read_cr3();
    paging_load_page_dir(task->page_dir);

    for (uint32_t i = argc; i > 0; i--) {
        uint32_t length = 0;
        const char *argument = argv[i - 1];

        if (argument == NULL) {
            paging_load_page_dir(saved_cr3);
            return false;
        }
        while (length < BB_SPAWN_ARG_MAX && argument[length] != '\0') {
            length++;
        }
        if (length == BB_SPAWN_ARG_MAX ||
            length + 1 > stack_pointer - TASK_USER_STACK_BOTTOM) {
            paging_load_page_dir(saved_cr3);
            return false;
        }

        stack_pointer -= length + 1;
        memcpy((void *)stack_pointer, argument, length + 1);
        argument_addresses[i - 1] = stack_pointer;
    }

    stack_pointer &= ~3u;
    stack_size = (argc + 1) * sizeof(uint32_t);
    if (stack_size > stack_pointer - TASK_USER_STACK_BOTTOM) {
        paging_load_page_dir(saved_cr3);
        return false;
    }
    stack_pointer -= stack_size;
    for (uint32_t i = 0; i < argc; i++) {
        memcpy((void *)(stack_pointer + i * sizeof(uint32_t)),
               &argument_addresses[i], sizeof(uint32_t));
    }
    {
        uint32_t terminator = 0;
        memcpy((void *)(stack_pointer + argc * sizeof(uint32_t)),
               &terminator, sizeof(terminator));
    }

    paging_load_page_dir(saved_cr3);
    task->context.eax = argc;
    task->context.ebx = stack_pointer;
    return true;
}

task_t *task_create_from_elf_with_args(const char *name, void *image,
                                       uint32_t image_size, uint32_t argc,
                                       const char *const argv[]) {
    elf_header_t *header = (elf_header_t *)image;
    task_t *task;

    if (argc > BB_SPAWN_MAX_ARGS || (argc != 0 && argv == NULL) ||
        image == NULL || image_size < sizeof(elf_header_t) ||
        !elf_validate_header(header)) {
        return NULL;
    }

    task = task_create(name, header->e_entry, TASK_FLAG_USER_MODE);
    if (task == NULL || !elf_load_segments(image, image_size,
                                            task->page_dir_virtual,
                                            &task->entry_point)) {
        if (task != NULL) {
            task_destroy(task);
        }
        return NULL;
    }

    if (!task_copy_user_arguments(task, argc, argv)) {
        task_destroy(task);
        return NULL;
    }

    task->context.eip = task->entry_point;
    task->context.cr3 = task->page_dir;
    return task;
}

task_t *task_create_from_elf(const char *name, void *image,
                             uint32_t image_size) {
    return task_create_from_elf_with_args(name, image, image_size, 0, NULL);
}

void task_destroy(task_t *task) {
    uint32_t stack_base;
    uint32_t frame1;
    uint32_t frame2;

    if (task == NULL) {
        return;
    }
    
    serial_printf("[TASK] Destroying task %u: '%s'\n", task->pid, task->name);
    scheduler_remove(task);
    task_registry_remove(task);
    vfs_release_descriptors(task->fd_table);

    stack_base = task->kernel_stack - (2 * PAGE_SIZE);
    frame1 = paging_get_mapping(stack_base);
    frame2 = paging_get_mapping(stack_base + PAGE_SIZE);
    if (task->flags & TASK_FLAG_USER_MODE) {
        paging_release_user_directory(task->page_dir_virtual);
    }
    paging_unmap_page(stack_base);
    paging_unmap_page(stack_base + PAGE_SIZE);
    if (frame1 != 0) {
        pmm_free_frame(frame1);
    }
    if (frame2 != 0) {
        pmm_free_frame(frame2);
    }
    
    kfree(task);
}

void task_exit(task_t *task, int exit_code) {
    task_t *parent;

    if (task == NULL) {
        return;
    }
    
    serial_printf("[TASK] Task %u exiting with code %d\n", task->pid, exit_code);
    
    task->state = TASK_STATE_DYING;
    task->exit_code = exit_code;
    scheduler_remove(task);

    parent = task_find(task->ppid);
    if (parent != NULL && parent->state == TASK_STATE_BLOCKED) {
        scheduler_unblock(parent);
    }
}

void task_reap(task_t *task) {
    if (task == NULL || task == scheduler_current() ||
        task->state != TASK_STATE_DYING) {
        return;
    }

    task->state = TASK_STATE_DEAD;
    task_destroy(task);
}

void task_sleep(task_t *task, uint32_t milliseconds) {
    uint32_t ticks = (milliseconds + 9) / 10;

    if (task == NULL) {
        return;
    }
    if (ticks == 0) {
        ticks = 1;
    }
    task->sleeping = true;
    task->wake_tick = pit_get_ticks() + ticks;
    scheduler_block(task, "sleep");
}

void task_wake_sleeping(uint32_t current_tick) {
    for (uint32_t i = 0; i < TASK_MAX_COUNT; i++) {
        task_t *task = task_registry[i];
        if (task != NULL && task->sleeping &&
            (int32_t)(current_tick - task->wake_tick) >= 0) {
            task->sleeping = false;
            task->wake_tick = 0;
            scheduler_unblock(task);
        }
    }
}

void task_reap_deferred(void) {
    for (uint32_t i = 0; i < TASK_MAX_COUNT; i++) {
        task_t *task = task_registry[i];
        if (task != NULL && task != scheduler_current() &&
            task->state == TASK_STATE_DYING &&
            (task->ppid == 0 || task_find(task->ppid) == NULL)) {
            task_reap(task);
        }
    }
}

void task_dump(task_t *task) {
    if (task == NULL) {
        serial_puts("[TASK] NULL task\n");
        return;
    }
    
    serial_puts("\n");
    serial_puts("╔════════════════════════════════════════════════════╗\n");
    serial_puts("║                   TASK DUMP                        ║\n");
    serial_puts("╚════════════════════════════════════════════════════╝\n");
    
    serial_printf("PID:           %u\n", task->pid);
    serial_printf("Name:          %s\n", task->name);
    serial_printf("Parent PID:    %u\n", task->ppid);
    serial_printf("State:         %u\n", task->state);
    serial_printf("Priority:      %u\n", task->priority);
    serial_printf("Flags:         0x%x\n", task->flags);
    
    serial_puts("\nCPU Context:\n");
    serial_printf("  EAX:         0x%x\n", task->context.eax);
    serial_printf("  EBX:         0x%x\n", task->context.ebx);
    serial_printf("  ECX:         0x%x\n", task->context.ecx);
    serial_printf("  EDX:         0x%x\n", task->context.edx);
    serial_printf("  ESI:         0x%x\n", task->context.esi);
    serial_printf("  EDI:         0x%x\n", task->context.edi);
    serial_printf("  EBP:         0x%x\n", task->context.ebp);
    serial_printf("  ESP:         0x%x\n", task->context.esp);
    serial_printf("  EIP:         0x%x\n", task->context.eip);
    serial_printf("  EFLAGS:      0x%x\n", task->context.eflags);
    serial_printf("  CR3:         0x%x\n", task->context.cr3);
    
    serial_printf("\nKernel Stack: 0x%x\n", task->kernel_stack);
    serial_printf("Entry Point:  0x%x\n", task->entry_point);
    
    serial_puts("\n════════════════════════════════════════════════════\n\n");
}

void task_list_dump(void) {
    serial_puts("\n=== Task List ===\n");
    for (uint32_t i = 0; i < TASK_MAX_COUNT; i++) {
        task_t *task = task_registry[i];
        if (task != NULL) {
            serial_printf("PID %u: %s (state %u)\n",
                          task->pid, task->name, task->state);
        }
    }
}
