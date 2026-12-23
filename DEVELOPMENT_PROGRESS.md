# ByteBandit OS Development Progress

**Updated**: 2026-12-23
**Current ISO**: `output/bytebandit.iso`
**Current phase**: Ring-3 spawn/wait and argument support are implemented and
the expanded QEMU smoke test passes; broader Phase 4 runtime validation remains
pending

## Completed

### Build and boot workflow

- Added versioned ISO builds through `builder.sh`.
- Added `run.sh` for one-command QEMU execution.
- `run.sh` automatically selects the newest versioned ISO.
- Added `--no-build` and `--reset-disk` launcher options.
- Added a stable writable disk image at `output/bytebandit-data.img`.
- QEMU boots from the ISO while using the hard disk for persistent data.
- Extended the bootloader from 128 to 200 kernel sectors.
- Added segment rollover handling for kernels larger than 64 KiB.

### Persistent ByteFS storage

- Replaced the flat VFS model with an inode-style tree.
- Added root and directory nodes with parent relationships.
- Added path, owner, group, mode, type, length, and payload metadata.
- Added ATA PIO sector reads and writes.
- Added MBR partition creation with ByteFS beginning at LBA 2048.
- Added kernel-side partition discovery with raw-disk fallback.
- Added two alternating persistent volume slots.
- Added generation-based committed-slot selection.
- Added CRC32 validation for metadata and file payload sectors.
- Added persistence for file create, write, truncate, mkdir, unlink, and chmod.
- Added `sync` to explicitly commit the current filesystem state.

### Registry and permissions

- Added persistent registry storage in `/etc/registry.db`.
- Registry falls back to defaults when no writable disk is present.
- Added Linux-style owner/group/other VFS permission checks.
- Path traversal requires directory execute access.
- Create, delete, and mkdir require parent write and execute access.
- Only root may change UID/GID through syscalls.
- Only root may modify registry values.
- `kill` is restricted to root or same-effective-UID targets.

### Operator shell

Implemented and documented:

- `help`, `version`, `info`, `mem`, `free`
- `ls`, `files`, `stat`, `cat`, `head`
- `touch`, `write`, `cp`, `mkdir`, `rm`, `sync`
- `registry`, `env`, `mount`
- `ps`, `tasks`, `kill`, `sleep`, `uptime`
- `whoami`, `id`, `uname`, `pwd`
- `echo`, `clear`, `true`, `false`
- `shutdown`, `poweroff`, `reboot`, `restart`, `halt`

## Verification completed

- `builder.sh` successfully produced versioned ISO images through `v035`.
- `./run.sh --no-build` reaches the `bb>` prompt.
- Persistent ByteFS loads successfully after reboot.
- `shutdown` exits QEMU cleanly.
- `stat /etc/motd` reports correct metadata.
- `sync` reports successful filesystem synchronization.
- Added a four-child `make test-smoke` gate with copied argument validation,
  sleep-based timer overlap, exit status 42 for all children, deferred reaping,
  and serial-console resumption.   and live validation now passes in QEMU.
- `bash -n run.sh builder.sh` passes.
- `git diff --check` passes.
- Touched kernel files report no language-server errors.

Expected non-fatal build warnings remain in older code, including unused syscall
parameters, signedness checks, and the missing GNU-stack assembler note.

## Current limitations

- The filesystem uses fixed-size inode slots and fixed-size file payloads.
- The volume has no journaling or transactional recovery beyond alternating slots.
- There is no full directory-entry index or efficient path lookup.
- The smoke harness now checks two spawned children, copied arguments, child
  exit-status collection, and parent resumption; this expanded run passes,
  while broader multiprocess preemption/stress validation remains incomplete.
- Descriptor slots are now owned by each task and released when the task is
  destroyed.
- Address-space, page-table, and task-metadata reclamation need broader
  validation.
- Signals are only partially represented; full signal delivery is not implemented.
- Keyboard input is still serial-based.
- Registry permissions are root-only rather than per-key ownership metadata.
- No GUI or graphics subsystem exists yet.

## Latest Development Changes

The process runtime now separates user descriptor state:

- Each task owns a 16-entry descriptor slot table.
- `open`, `read`, `write`, and `close` syscalls resolve descriptors through
  the current task instead of a process-shared table.
- Task destruction releases descriptors that remain open when a process exits.
- The ring-3 smoke workload verifies `open(3)` and `close()` in both the
  parent and each child process.

The timer context-switch path now preserves privilege-transition state:

- Task contexts retain code-segment, user-stack, and user-stack-segment values.
- Timer interrupts save the correct frame boundary for kernel and user
  interruptions.
- IRQ return logic constructs the appropriate three-word ring-0 or five-word
  ring-3 `IRET` frame for the selected task.
- Context-switch scratch values now use discarded interrupt-frame slots rather
  than overwriting the suspended kernel stack.
- User and kernel stacks now use separate physical frames, preventing syscall
  entry from overwriting the caller's `argv` vector.
- The syscall return path keeps the saved result in its register slot until
  normal restoration, preserving the five-word ring-3 `IRET` frame.
- `syscall_exit()` now selects the next runnable task and transfers directly
  through the syscall entry path instead of halting the CPU.
- Terminated tasks are now reaped on a later timer interrupt, and user-owned
  mappings are released independently of the task's kernel stack.
- User address directories and page tables are now allocated from PMM frames,
  replacing heap-backed page structures that could not be reclaimed safely.
- Deferred teardown now releases user ELF mappings, private user page tables,
  the user page directory, and the task stack frames while preserving shared
  kernel mappings.
- Stack allocation rollback now returns each successfully allocated stack
  frame to the PMM when task creation fails.
- Added and investigated multi-task preemption stress attempts. The kernel
  teardown fix now unmaps reclaimed page-table and directory identity mappings
  before returning their frames to the PMM.
- Earlier stress attempts exposed context and reclamation faults; the
  clean four-child timer/wait/reap smoke now passes after the scheduler sleep
  and teardown fixes.
- Added `exec PATH` to load a ByteFS ELF image into an isolated user address
  space and enqueue it for execution.
- User syscall buffer validation now follows the active page directory.
- Implemented `bb_spawn()` for ByteFS ELF images; child tasks inherit the
  caller identity and return their PID as the process handle.
- Implemented blocking `bb_wait()` with parent blocking, child-exit wakeup, and
  completed-child reaping.
- Completed bounded `argv` copying for `bb_spawn()` and the ELF-entry register
  contract (`EAX=argc`, `EBX=argv`).
- Kept timer interrupts enabled while `bb_wait()` sleeps, preventing the
  syscall interrupt gate from leaving the blocked parent unable to wake.
- Expanded the concurrent QEMU smoke scenario to four children that check copied
  arguments, sleep to overlap timer slices, verify exit status 42, and confirm
  that the parent resumes the serial console.
- Released the temporary executable image buffer on every spawn success and
  failure path.
- Implemented reusable, coalescing kernel-heap blocks and limited allocation
  to the 1 MiB region mapped by `heap_init()`.

The process-runtime work now includes:

- Updating the TSS kernel stack pointer on every timer-driven task selection,
  so later user-mode interrupts can enter the selected task's kernel stack.
- Routing `syscall_exit()` through `task_exit()` to preserve termination state
  and exit codes consistently.
- Adding a guarded `task_reap()` lifecycle boundary for reclaiming a dying task
  only after it is no longer the current task.
- Preserving the timer switch target stack pointer while the IRQ assembly path
  restores registers and builds the interrupt-return frame.

The expanded parent/child smoke scenario now queues four timer-sleeping
children after separating user and kernel stack frames and correcting syscall
return-stack balance. This live stress gate passes across spawn, sleep, wait,
exit, deferred reclamation, and console resumption.

## Next course of action

1. **Stabilize process runtime**
   - Stress timer-driven context switching across multiple user tasks.
   - Save and restore registers, `ESP`, `EIP`, and `CR3` safely.
   - Broaden reclamation validation across multiple users, page-table reuse,
     task creation failures, and task metadata lifetime.

2. **Complete user process APIs**
   - Stress `spawn`, `wait`, and `exit` across multiple concurrent children.
   - Validate descriptor isolation and automatic release across repeated
     parent/child cycles.
   - Add descriptor inheritance and rights for future `fork` and IPC support.
   - Add controlled page-fault and general-protection-fault handling.

3. **Strengthen filesystem behavior**
   - Add directory-entry indexing and proper tree traversal.
   - Add file size/stat APIs to the user syscall ABI.
   - Add volume validation tools and clearer corruption diagnostics.
   - Consider a journal or copy-on-write metadata transaction layer.

4. **Expand hardware support**
   - Add a keyboard driver while retaining serial input for debugging.
   - Add a block-device abstraction above ATA.
   - Add a simple device registry and mount model.

5. **Only after the kernel is stable: graphical shell**
   - Follow the staged graphics, input, window-server, compositor, desktop-shell, and application plan in `DESKTOP_ROADMAP.md`.
   - Keep macOS-inspired presentation separate from Linux-like process, filesystem, permissions, and scripting behavior.

## Resume commands

```bash
cd /workspaces/OsDev
./builder.sh
./run.sh
```

For a fast reboot without rebuilding:

```bash
./run.sh --no-build
```

Run `make test-smoke` after installing the documented prerequisites with
`./setup.sh` to validate spawn argument delivery, wait/status handling, heap
reclamation, and console resumption.

To intentionally reset persistent storage:

```bash
./run.sh --reset-disk
```

The public contracts and subsystem details remain documented in:

- `BYTEBANDIT_API.md`
- `CLI_APP_DEVELOPMENT.md`
- `DEBUGGING.md`
- `ARCHITECTURE.md`
- `PHASE4_PROGRESS.md`
- `DESKTOP_ROADMAP.md`
