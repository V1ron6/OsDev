# Changelog

All notable ByteBandit OS development milestones are recorded here. Dates are
based on the repository history and the project progress reports.

## [Unreleased] - 2026-12-23

### Added

- Added PS/2 keyboard IRQ1 support with scancode Set 1 translation, modifier
  tracking, an event ring buffer, and console input integration.
- Added PS/2 mouse IRQ12 support with controller initialization and 3-byte
  packet parsing for relative movement and button state.
- Added VGA mode 13h boot selection and a 320x200x8 software framebuffer API
  for palette setup, pixel drawing, and rectangle fills.
- Added a bounded 5x7 framebuffer text renderer for uppercase letters,
  digits, strings, and newline placement.
- Added `make test-keyboard` QEMU coverage for sending PS/2 keys and executing
  `help` through the operator console.

- Expanded the ring-3 smoke workload from two concurrent children to four
  concurrently queued children that sleep to exercise timer-driven overlap.
- Updated smoke assertions to require four spawn, wait, exit-status, and
  deferred-reaping results before serial-console resumption.
- Added scheduler-backed timed sleeps and PIT wakeups so ring-3 tasks can block
  without disabling timer-driven context switching.
- The live four-child validation now passes with repeated spawn/wait/reap cycles
  and serial-console resumption.

- Added per-process VFS descriptor tables for syscall open/read/write/close
  handling and automatic descriptor release during task destruction.

- Added PMM-backed process page-directory and private page-table allocation.
- Added address-space teardown for user ELF mappings, private page tables,
  process directories, and task stack frames.
- Added task stack-frame rollback for partial task creation failures.
- Documented and corrected private page-table/page-directory identity-mapping
  reclamation discovered during multi-task stress work.
- Verified ring-3 exit, deferred task destruction, serial-console resumption,
  and the `SMOKE_RETURNED` marker after reclamation changes.
- Completed bounded `argv` copying for `bb_spawn()` and defined the ELF-entry
  argument register contract.
- Fixed `bb_wait()` to sleep with timer interrupts enabled and added smoke
  assertions for child exit-status collection and reaping.
- Released temporary ELF image buffers on all process-spawn outcomes.
- Implemented kernel-heap block reuse and adjacent-block coalescing so task
  metadata and temporary executable buffers can be reclaimed.
- Extended `make test-smoke` with a parent/child spawn-and-wait cycle, child
  argument and exit-status checks, and console-return assertions.
- Passed the expanded QEMU smoke test with two concurrently queued children,
  checking argument delivery, exit status 42, parent wait/reap, and
  serial-console resumption.

### Fixed

- Separated user stacks from kernel interrupt stacks so syscall entry no longer
  overwrites user arguments.
- Preserved the syscall result on the syscall-entry stack until normal register
  restoration, keeping the ring-3 `iret` frame aligned.

- Added `setup.sh` for idempotent Debian/Ubuntu dependency installation.
- Added validation and installation of the `i686-elf-*` toolchain wrappers used
  by the Makefile.
- Added this changelog to preserve the project history and current state.
- Fixed interrupt context switching so restore scratch values do not overwrite
  the suspended kernel stack.
- Added `make test-smoke` to verify ring-3 ELF launch, syscall exit, and
  successful return to the serial console in QEMU.

### Current state

- The project builds a BIOS-bootable 32-bit x86 kernel image and runs it in
  QEMU.
- On 2026-11-16, `./setup.sh` installed the missing host dependencies and
  `make clean && make` completed successfully, producing the kernel, ISO, and
  persistent disk image. Existing compiler and linker warnings remain
  non-fatal.
- Added privilege-aware timer context metadata and interrupt return-frame
  construction for both ring-0 and ring-3 tasks.
- Added scheduler-aware syscall exit handoff so an exiting task selects a
  replacement context instead of halting in the syscall entry path.
- Added deferred task reaping on timer interrupts, including release of
  user-owned page frames while preserving the task's kernel stack.
- Added the console `exec PATH` command to load an ELF image from ByteFS and
  queue it as a user task.
- Updated user-buffer validation to inspect the active page directory during
  user syscalls.
- Implemented the public `bb_spawn(path, argv)` syscall. It loads a ByteBandit
  ELF image from ByteFS, inherits the caller identity, queues the child, and
  returns its PID as a process handle.
- Implemented blocking `bb_wait(process, status)`. Waiting parents enter the
  blocked state, child exit wakes them, and the completed child is reaped with
  its exit status.
- User-mode exceptions now terminate only the faulting task and transfer
  through the scheduler to a replacement context; kernel faults still panic.
- Added a minimal freestanding ring-3 smoke ELF and `make user-smoke` target
  for exercising the ELF launch and syscall-exit paths.
- Versioned ISO generation, persistent ByteFS storage, an operator shell,
  permissions, registry persistence, syscalls, user-mode scaffolding, task
  lifecycle tracking, and scheduler bookkeeping are implemented.
- The Phase 4 runtime still needs stress testing across multiple user tasks,
  complete address-space reclamation, controlled page-fault recovery, and
  complete process API semantics.

## 2026-11-07

### Changed

- Hardened task switching lifecycle handling.
- Updated timer task selection to maintain the TSS kernel stack pointer.
- Routed syscall exit through common task termination bookkeeping.
- Added guarded task reaping for post-switch cleanup.
- Preserved the selected task stack pointer through the IRQ restore path.
- Expanded development and Phase 4 progress reports with verification results,
  limitations, and the next implementation steps.

## 2026-10-11

### Added

- Added persistent ByteFS storage backed by an ATA disk image.
- Added MBR partition creation and kernel-side partition discovery.
- Added alternating committed volume slots with generation and CRC validation.
- Added persistent registry storage and Linux-style ownership and permission
  checks.
- Added the operator shell commands for filesystem, process, registry, identity,
  timing, and power-management workflows.
- Added the public ByteBandit API and CLI application development contracts.
- Added the staged desktop roadmap while keeping the kernel and filesystem
  model independent of presentation.

### Changed

- Added versioned ISO builds and a one-command QEMU launcher.
- Added persistent disk preservation across normal builds and explicit reset
  support.
- Extended the bootloader kernel-sector capacity and added segment rollover
  handling.

## 2026-05-16 – 2026-05-17

### Added

- Implemented the Phase 4 foundation: TSS setup, ring-3 transition scaffolding,
  the `int 0x80` syscall interface, task structures, and scheduler foundations.
- Added ELF loading support, user stack setup, process metadata, PIT timing,
  sleep support, and kernel-managed task lifecycle operations.

## 2026-05-14

### Added

- Completed the Phase 1 bootable kernel foundation with a BIOS bootloader,
  protected-mode transition, kernel entry, VGA output, serial logging, linker
  layout, and build documentation.
- Completed the Phase 2 interrupt foundation with IDT setup, CPU exception
  handlers, PIC configuration, and hardware IRQ support.
- Completed the Phase 3 memory-management foundation with physical allocation,
  paging, virtual-memory helpers, and heap support.

## Initial project

- Created the ByteBandit OS repository as an educational, modular 32-bit x86
  operating-system kernel project.
