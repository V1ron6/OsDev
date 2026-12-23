/*
 * kernel/main.c - Kernel Entry Point
 *
 * Initializes core kernel subsystems in proper order:
 * 1. VGA terminal (output device)
 * 2. Serial port (debugging/logging)
 * 3. Interrupt descriptor table (interrupt handling)
 *
 * After initialization, kernel waits for interrupts or panics
 * on critical errors.
 */

#include "kernel.h"
#include "vga.h"
#include "serial.h"
#include "keyboard.h"
#include "mouse.h"
#include "framebuffer.h"
#include "idt.h"
#include "pic.h"
#include "irq.h"
#include "x86.h"
#include "stdarg.h"
#include "mm/pmm.h"
#include "mm/paging.h"
#include "mm/heap.h"
#include "arch/x86/gdt.h"
#include "arch/x86/tss.h"
#include "arch/x86/pit.h"
#include "kernel/syscall.h"
#include "kernel/scheduler.h"
#include "kernel/console.h"
#include "fs/vfs.h"
#include "fs/registry.h"

void kernel_main(void) {
    /* Stage 1: Initialize VGA for visual feedback */
    vga_init();
    vga_puts("=== ByteBandit OS Bootstrap ===\n\n");
    
    /* Stage 2: Initialize serial port for reliable debugging
     *
     * Serial output is essential for:
     * - Early boot diagnostics
     * - Debugging paging/interrupt setup
     * - Logging when VGA is unavailable
     */
    serial_init();
    serial_puts("[SERIAL] COM1 initialized at 115200 baud\n");
    vga_puts("        [OK] Serial port ready\n\n");

    framebuffer_init();
    framebuffer_fill_rect(20, 20, 280, 160, 1);
    framebuffer_fill_rect(30, 30, 260, 140, 2);
    framebuffer_draw_string(48, 84, "BYTEBANDIT", 3, 2);
    framebuffer_draw_string(72, 96, "OS 0.3", 3, 2);
    framebuffer_flip();
    
    /* Stage 3: Initialize GDT (Global Descriptor Table)
     *
     * GDT defines memory segments for protected mode:
     * - Kernel code/data (ring 0)
     * - User code/data (ring 3) for future privilege transitions
     * - TSS descriptor for task state segment
     *
     * Must be set up before IDT so we can use user/kernel selectors.
     */
    vga_puts("[3/5] Initializing GDT (Global Descriptor Table)...\n");
    gdt_init();
    vga_puts("        [OK] GDT loaded with user/kernel segments\n\n");
    
    /* Stage 4: Initialize interrupt system
     *
     * IDT must be set up before PIC, so we know where to install IRQ handlers.
     */
    vga_puts("[4/5] Initializing IDT and exception handlers...\n");
    idt_init();
    vga_puts("        [OK] IDT installed, 256 entries ready\n\n");
    
    /* Stage 5: Remap PIC to non-conflicting vectors
     *
     * PIC must be remapped before IRQ system can install handlers.
     * This moves hardware IRQs from vectors 8-15 (conflicts with exceptions)
     * to vectors 0x20-0x2F (standard x86 location).
     */
    vga_puts("[5/6] Initializing PIC (remapping interrupts)...\n");
    pic_init();
    vga_puts("        [OK] PIC remapped to vectors 0x20-0x2F\n\n");
    
    /* Stage 6: Initialize hardware IRQ handler infrastructure
     *
     * Installs IRQ stubs in IDT for all 16 hardware interrupts.
     * Does not enable any specific IRQs yet (drivers will do that).
     */
    vga_puts("[6/6] Initializing IRQ handler system...\n");
    irq_init();
    vga_puts("        [OK] 16 IRQ handlers ready\n\n");
    
    /* Stage 7: Initialize syscall interface
     *
     * Installs int 0x80 handler for software interrupts.
     * User-space programs use "int 0x80" to request kernel services.
     */
    vga_puts("[7/9] Initializing syscall interface (int 0x80)...\n");
    syscall_init();
    vga_puts("        [OK] Syscall handler ready\n\n");
    
        /* Stage 8: Initialize physical memory manager
         *
         * PMM tracks which 4KB frames are allocated/free.
         * Must be initialized before paging (which allocates page tables).
         * Reserves kernel, bootloader, VRAM, and BIOS regions.
         */
        vga_puts("[8/9] Initializing physical memory manager...\n");
        pmm_init();
        serial_printf("[PMM] Free frames: %u (%.1f MB available)\n",
                      pmm_get_free_frames(), 
                      (pmm_get_free_frames() * 4096) / (1024.0 * 1024.0));
        vga_puts("        [OK] PMM ready\n\n");
    
        /* Stage 6: Initialize paging infrastructure
         *
         * Sets up page tables for identity mapping (virt == phys).
         * After init, paging structures are ready but not yet enabled.
         * Pages are allocated from PMM for page tables.
         */
        vga_puts("[9/9] Initializing paging infrastructure...\n");
        paging_init();
        vga_puts("        [OK] Paging structures ready\n");
        vga_puts("[9.5/9] Enabling paging...\n");
        paging_enable();
        vga_puts("        [OK] Virtual memory active\n\n");
    
        /* Stage 7: Initialize kernel heap allocator
         *
         * After paging is enabled, we can allocate dynamic memory.
         * Heap allocator uses PMM to get frames for heap expansion.
         */
        heap_init();
        vga_puts("        [OK] Heap ready\n\n");

        vfs_init();
        registry_init();
        
        /* Stage 10: Initialize Task State Segment (TSS)
         *
         * TSS is used for privilege transitions between ring 0 (kernel)
         * and ring 3 (user mode). When user code triggers an interrupt,
         * the CPU loads the kernel stack pointer from the TSS.
         *
         * Must be initialized after heap (uses kmalloc for TSS structure).
         */
        vga_puts("[10/12] Initializing TSS for privilege transitions...\n");
        tss_init();
        vga_puts("        [OK] TSS ready for user mode transitions\n\n");
        
        /* Stage 11: Initialize process scheduler
         *
         * The scheduler manages the ready queue of tasks and decides
         * which task gets the CPU on each timer interrupt.
         * Creates the idle task which runs when no other work is available.
         *
         * Must be initialized after heap (creates idle task).
         */
        vga_puts("[11/12] Initializing process scheduler...\n");
        scheduler_init();
        vga_puts("        [OK] Scheduler ready (ready queue initialized)\n\n");
        
        /* Stage 12: Initialize PIT timer for preemptive scheduling
         *
         * The PIT generates periodic interrupts (IRQ0) which drive
         * task preemption and scheduling. Set for 100 Hz (10ms ticks).
         * Task switching happens on each timer interrupt.
         *
         * Must be initialized after scheduler (needs scheduler for IRQ0 handler).
         */
        vga_puts("[12/12] Initializing PIT timer for preemptive multitasking...\n");
        pit_init();
        vga_puts("        [OK] PIT enabled (100 Hz, task switching active)\n\n");
        keyboard_init();
        vga_puts("        [OK] PS/2 keyboard IRQ1 ready\n\n");
        mouse_init();
        vga_puts("        [OK] PS/2 mouse IRQ12 ready\n\n");
    
    /* Bootstrap complete - display status */
    vga_puts("Bootstrap complete\n\n");
    
    vga_puts("System Information:\n");
    vga_printf("  CR0: 0x%x (protected mode: %s)\n",
               read_cr0(), (read_cr0() & 0x1) ? "YES" : "NO");
    vga_puts("  GDT: installed\n");
    vga_puts("  IDT: 256 entries, 32 exceptions + 16 IRQs\n");
    vga_puts("  PIC: remapped (master 0x20-0x27, slave 0x28-0x2F)\n");
    vga_puts("  Serial: COM1 115200 baud\n");
    vga_puts("  VGA: 80x25 text mode\n\n");
        vga_printf("  CR3: 0x%x (page directory)\n", read_cr3());
        vga_printf("  Paging: %s\n", (read_cr0() & 0x80000000) ? "ENABLED" : "DISABLED");
        vga_printf("  Physical RAM: ~%.1f MB\n", 
                   (pmm_get_total_frames() * 4096) / (1024.0 * 1024.0));
        vga_printf("  Free memory: %.1f MB\n",
                   (pmm_get_free_frames() * 4096) / (1024.0 * 1024.0));
    
        uint32_t heap_used, heap_free;
        heap_get_stats(&heap_used, &heap_free);
        vga_printf("  Kernel heap: %u bytes used, %u free\n", heap_used, heap_free);
        vga_puts("\n");
    
    /* Test message to verify all outputs work */
    vga_puts(">>> System initialization test:\n");
    serial_puts("[KERNEL] Bootstrap sequence complete\n");
    serial_puts("[KERNEL] System is ready for hardware interrupts\n");
    serial_puts("[KERNEL] Virtual memory is active\n");
    serial_puts("[KERNEL] Kernel heap allocator initialized\n");
    serial_puts("[KERNEL] Process scheduler initialized\n");
    serial_puts("[KERNEL] PIT timer configured (100 Hz)\n");
    vga_puts("    Messages sent to serial port\n\n");
    
    vga_puts("Enabling interrupts for preemptive multitasking...\n");
    enable_interrupts();
    vga_puts("    [OK] Interrupts enabled\n\n");

    console_init();
    
    vga_puts("System running. Waiting for input or activity.\n");
    vga_puts("(Processor halting until next interrupt)\n\n");
    
    /* Halt and wait for interrupts
     *
     * The system is now ready for preemptive multitasking:
     * 1. PIT timer generates 100 Hz interrupts (10ms each)
     * 2. Each timer interrupt (IRQ0) triggers task scheduling
     * 3. idle_task runs when no other tasks are ready
     * 4. When tasks are created, they will be scheduled by the PIT
     *
     * Processor will wake on each interrupt and execute the IRQ handler.
     */
    while (1) {
        console_poll();
        halt();
    }
}
