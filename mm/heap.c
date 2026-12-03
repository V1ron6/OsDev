/*
 * mm/heap.c - Kernel Heap Allocator Implementation
 *
 * Small first-fit allocator for the initial kernel heap.
 */

#include "mm/heap.h"
#include "mm/constants.h"
#include "mm/pmm.h"
#include "mm/paging.h"
#include "serial.h"
#include "vga.h"
#include <string.h>

/* =========================================================================
 * INTERNAL STATE
 * ========================================================================= */

/* Kernel heap base address (starts after kernel code/data/stack) */
#define KERNEL_HEAP_BASE    0x00100000
#define KERNEL_HEAP_SIZE    0x00100000  /* 1 MB mapped heap */
#define KERNEL_HEAP_END     (KERNEL_HEAP_BASE + KERNEL_HEAP_SIZE)

typedef struct heap_block {
    uint32_t size;
    bool free;
    struct heap_block *next;
} heap_block_t;

static void *heap_ptr = (void *)KERNEL_HEAP_BASE;
static heap_block_t *heap_blocks;

/* Track initialized state */
static bool heap_initialized = false;

static uint32_t heap_lock(void) {
    uint32_t flags;

    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) :: "memory", "cc");
    return flags;
}

static void heap_unlock(uint32_t flags) {
    if (flags & 0x200) {
        __asm__ volatile ("sti" ::: "memory", "cc");
    }
}

/* =========================================================================
 * PUBLIC API
 * ========================================================================= */

void heap_init(void) {
    if (heap_initialized) {
        return;
    }
    
    serial_puts("[HEAP] Initializing kernel heap allocator\n");
    vga_puts("[HEAP] Initializing...\n");
    
    serial_printf("[HEAP] Heap base: 0x%x\n", KERNEL_HEAP_BASE);
    serial_printf("[HEAP] Heap size: %.1f MB\n", KERNEL_HEAP_SIZE / (1024.0 * 1024.0));
    serial_printf("[HEAP] Heap end:  0x%x\n", KERNEL_HEAP_END);
    
    /* Pre-map the entire region managed by the allocator. */
    for (uint32_t addr = KERNEL_HEAP_BASE; addr < KERNEL_HEAP_END;
         addr += PAGE_SIZE) {
        uint32_t frame = pmm_alloc_frame();
        if (frame == 0) {
            serial_puts("[ERROR] heap_init: Out of memory\n");
            return;
        }
        paging_map_page(addr, frame, PAGE_KERNEL);
    }
    
    vga_puts("[HEAP] Mapped 1MB\n");
    
    heap_ptr = (void *)KERNEL_HEAP_BASE;
    heap_blocks = NULL;
    heap_initialized = true;
    
    serial_puts("[HEAP] Ready for allocation\n");
}

void *kmalloc(size_t size) {
    heap_block_t *block;
    heap_block_t *previous;
    uint32_t flags;
    size_t aligned_size;

    if (!heap_initialized) {
        serial_puts("[ERROR] kmalloc() called before heap_init()\n");
        return NULL;
    }
    
    if (size == 0) {
        return NULL;  /* Allocate zero bytes is undefined */
    }
    
    if (size > KERNEL_HEAP_SIZE - sizeof(heap_block_t) - 3) {
        return NULL;
    }
    aligned_size = (size + 3) & ~(size_t)3;
    flags = heap_lock();
    
    previous = NULL;
    for (block = heap_blocks; block != NULL; block = block->next) {
        if (block->free && block->size >= aligned_size) {
            size_t remainder = block->size - aligned_size;

            if (remainder > sizeof(heap_block_t) + 3) {
                heap_block_t *split =
                    (heap_block_t *)((uint8_t *)(block + 1) + aligned_size);
                split->size = (uint32_t)(remainder - sizeof(heap_block_t));
                split->free = true;
                split->next = block->next;
                block->next = split;
                block->size = (uint32_t)aligned_size;
            }
            block->free = false;
            heap_unlock(flags);
            return block + 1;
        }
        previous = block;
    }

    if ((uintptr_t)heap_ptr > KERNEL_HEAP_END - sizeof(heap_block_t) ||
        aligned_size > KERNEL_HEAP_END - (uintptr_t)heap_ptr -
                       sizeof(heap_block_t)) {
        heap_unlock(flags);
        serial_printf("[ERROR] kmalloc(%u) - heap exhausted\n",
                      (uint32_t)size);
        return NULL;
    }

    block = (heap_block_t *)heap_ptr;
    block->size = (uint32_t)aligned_size;
    block->free = false;
    block->next = NULL;
    if (previous != NULL) {
        previous->next = block;
    } else {
        heap_blocks = block;
    }
    heap_ptr = (void *)((uintptr_t)(block + 1) + aligned_size);
    heap_unlock(flags);
    return block + 1;
}

void *kcalloc(size_t size) {
    void *ptr = kmalloc(size);
    if (ptr != NULL) {
        memset(ptr, 0, size);
    }
    return ptr;
}

void kfree(void *ptr) {
    heap_block_t *block;
    heap_block_t *previous = NULL;
    uint32_t flags;

    if (ptr == NULL || !heap_initialized) {
        return;
    }

    flags = heap_lock();
    for (block = heap_blocks; block != NULL; block = block->next) {
        if ((void *)(block + 1) == ptr) {
            if (block->free) {
                heap_unlock(flags);
                serial_printf("[WARN] kfree(0x%x) - double free\n",
                              (uint32_t)ptr);
                return;
            }

            block->free = true;
            if (block->next != NULL && block->next->free) {
                heap_block_t *next = block->next;
                block->size += sizeof(heap_block_t) + next->size;
                block->next = next->next;
            }
            if (previous != NULL && previous->free) {
                previous->size += sizeof(heap_block_t) + block->size;
                previous->next = block->next;
            }
            heap_unlock(flags);
            return;
        }
        previous = block;
    }

    heap_unlock(flags);
    serial_printf("[WARN] kfree(0x%x) - invalid allocation\n",
                  (uint32_t)ptr);
}

void heap_get_stats(uint32_t *used, uint32_t *free) {
    if (heap_initialized) {
        uint32_t flags = heap_lock();
        uint32_t allocated = 0;
        uint32_t available = KERNEL_HEAP_END - (uintptr_t)heap_ptr;

        for (heap_block_t *block = heap_blocks; block != NULL;
             block = block->next) {
            if (block->free) {
                available += block->size + sizeof(heap_block_t);
            } else {
                allocated += block->size + sizeof(heap_block_t);
            }
        }
        *used = allocated;
        *free = available;
        heap_unlock(flags);
    } else {
        *used = 0;
        *free = 0;
    }
}
