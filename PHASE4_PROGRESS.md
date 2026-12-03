# ByteBandit OS - Phase 4 Progress

**Updated**: 2026-12-03
**Status**: Spawn argument delivery, blocking wait/reap, and heap reclamation
are implemented; the expanded QEMU smoke test is pending execution in an
environment with the documented toolchain and emulator

## Scope

Phase 4 moves the OS from a kernel-only execution model toward a multi-process runtime. The implementation is aligned with the public contract described in [BYTEBANDIT_API.md](BYTEBANDIT_API.md) and [CLI_APP_DEVELOPMENT.md](CLI_APP_DEVELOPMENT.md): version `0.1` system info, `int 0x80` syscall dispatch, RAM-backed filesystem access, and kernel-managed task metadata.

## Current API / ABI Coverage

| Layer | Status | Evidence |
|---|---|---|
| API version and status codes | Implemented | `include/bb_api.h` defines `BB_API_MAJOR`, `BB_API_MINOR`, and the `BB_STATUS_*` values |
| Kernel API info functions | Implemented | `kernel/bb_api.c` implements `bb_api_get_info()` and `bb_api_print_version()` |
| Syscall ABI | Implemented | `kernel/syscall.c` installs the `0x80` handler and dispatches the system calls |
| User wrappers | Implemented | `include/bb_syscall.h` exposes `bb_read`, `bb_write`, `bb_getpid`, `bb_sleep_ms`, `bb_get_system_info`, and registry calls |
| Console shell | Implemented | `kernel/console.c` handles `help`, `version`, `info`, `ps`, `free`, `mount`, `echo`, and related commands |
| VFS and registry | Implemented | `fs/vfs.c` and `fs/registry.c` provide RAM-backed file and registry operations with inode metadata and ownership checks |
| Task registry and lifecycle | Implemented | `kernel/task.c` tracks task objects, PIDs, states, and ELF-backed task creation |
| Scheduler loop | Implemented | `kernel/scheduler.c` contains the ready queue and round-robin selection logic |

## Implemented

- TSS allocation and GDT registration for kernel stack transitions
- Ring 3-compatible GDT descriptors and user-mode transition scaffolding
- `int 0x80` syscall installation and dispatcher logic
- User buffer validation before copy-in/copy-out operations
- Per-process page directory creation and separate user-space mappings
- Private user stack layout below `0xC0000000`
- ELF32 validation, section lookup, PT_LOAD processing, and ELF-backed task creation
- Task registry with PID assignment, state tracking, and task destruction cleanup
- Scheduler ready queue using round-robin selection and current-task tracking
- Scheduler queue lifecycle hardening: duplicate enqueue prevention, terminated-task rejection, explicit removal, and retained task exit codes
- Explicit `task_spawn()` boundary for moving created tasks into the ready queue; scheduler selection now skips terminated entries
- Timer-switch bookkeeping now updates the TSS ring-0 stack pointer for the selected task
- Timer context switching now preserves privilege-aware CS, user ESP, and user
  SS metadata and builds ring-0 or ring-3 interrupt return frames accordingly
- User-mode CPU faults now terminate the faulting task and switch through a
  replacement context; kernel-mode faults retain the panic path
- Added `user/smoke.asm`, a minimal freestanding ELF workload that exits via
  `int 0x80`; `make user-smoke` produces it for launch-path validation
- Added `make smoke-image`, which creates a fresh persistent ByteFS image with
  the smoke ELF installed at `/bin/smoke`
- Syscall task exit now selects a replacement task and transfers through a
  privilege-aware return frame instead of halting indefinitely
- Deferred reaping now removes terminated tasks after a safe context switch and
  releases their user-owned physical mappings
- User address directories and page tables are allocated as PMM-managed 4 KiB
  frames so teardown can reclaim them explicitly.
- `paging_release_user_directory()` now clears only user-owned mappings,
  releases private page tables and user frames, and preserves shared kernel
  mappings.
- Task creation now rolls back individually allocated stack frames when a
  stack or user address-space allocation fails.
- Address-space reclamation now unmaps private page-table and directory identity
  mappings before freeing their PMM frames.
- The operator console can now load and queue a ByteFS ELF image with
  `exec PATH`; user buffer checks use the active address space
- `bb_spawn(path, argv)` loads and queues an ELF child, copies a bounded
  NULL-terminated argument vector into its user stack, and returns its PID
- ELF entry receives `argc` in EAX and a user-space `argv` pointer in EBX
- `bb_wait(process, status)` sleeps with timer interrupts enabled, wakes on
  child exit, returns its exit status, and reaps the completed child
- Task exit records the exit code through the common task lifecycle path and exposes a guarded reap entry point for post-switch cleanup
- PIT tick/time accounting and sleep support through the API layer
- RAM-backed VFS and registry support for console and file metadata workflows
- Inode-backed ByteFS foundation with parent links, directory semantics, and owner/group metadata
- ATA-backed ByteFS persistence with alternating committed volume slots
- MBR partition creation and kernel-side partition discovery at LBA 2048
- Registry persistence through the ByteFS data partition
- Parent-directory write/execute enforcement for VFS mutations and traversal
- Root/owner enforcement for registry writes, identity changes, and signals
- Basic console power commands: shutdown, reboot, poweroff, restart, and halt
- Operator utilities for stat, sync, sleep, and permission-aware kill
- `bb_api_get_info()` and `bb_system_info_t` reporting for kernel stats

## Previously Verified Build Baseline

The earlier single-task smoke test passed before the spawn-argument and heap
changes in this update. The expanded test below has not yet been executed.

## Expanded Smoke Coverage

`make test-smoke` is configured to build a seeded image, boot it, issue
`exec /bin/smoke` at the serial console, and check for a ring-3 parent/child
spawn-and-wait cycle, argument delivery, child exit status 42, and
kernel-console resumption. The expanded test remains pending execution in this
environment.

```bash
make clean && make test-smoke
```

## Remaining Work

Remaining process-runtime work includes stress testing preemption across
multiple user tasks, broader address-space and page-table reclamation
validation, implementing controlled user page-fault recovery, and replacing
global file descriptors with per-process tables.

## Latest Development Changes

The scheduler transition path was extended in three related areas:

- `arch/x86/pit.c` updates the TSS `esp0` whenever the timer selects a new
  task, keeping future ring-3-to-ring-0 interrupts on the selected task's
  kernel stack.
- `kernel/syscall.c` routes `exit()` through `task_exit()` so the task state
  and exit code use the same lifecycle bookkeeping as other termination paths.
- `kernel/task.c` adds `task_reap()` as a guarded post-switch cleanup boundary;
  it refuses to reclaim the current task or any task that has not entered the
  dying state.
- `kernel/task.c` and `mm/paging.c` now reclaim user-owned frames and page
  structures after a task exits, while keeping the task teardown deferred until
  it is no longer the current execution context.
- `mm/paging.c` now allocates process directories and private page tables from
  PMM frames instead of aligned heap memory.

The first end-to-end run exposed that IRQ context switching wrote temporary
restore values above the saved interrupt frame, overwriting the suspended
kernel stack. The IRQ, syscall, and exception switch paths now keep these
values in saved-register slots that are discarded during the switch.
The expanded smoke harness covers spawn argument copying, blocking wait with
timer interrupts re-enabled, child exit-status collection, deferred cleanup,
and the kernel-to-user-to-kernel return path; it fails on CPU exceptions or a
panic when run.
The kernel heap now reuses and coalesces freed blocks, and its managed range is
limited to the 1 MiB actually mapped during initialization.

The current environment lacks the `i686-elf-*` wrappers, 32-bit host headers,
NASM, and QEMU, so `make test-smoke` could not run. Install the documented
prerequisites with `./setup.sh`, then rerun the smoke target.

## Risk Areas

The new spawn/wait and heap changes still need an end-to-end run. Beyond that,
the principal risks are multi-task preemption, page-directory restoration,
resource reclamation under stress, and controlled exception recovery.

## Build Validation

Use the repo's standard build path after each major subsystem change:

```bash
make clean && make
```

This preserves the production build flow defined in [Makefile](Makefile) and generates the bootable image in `output/`.

Validation attempted for the latest changes on 2026-11-16:

```text
make clean && make
```

The command completed successfully with non-fatal compiler and linker warnings.
