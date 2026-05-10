---
title: 'int_stack.ko: chardev stack with ioctl size config'
subtitle: 'Source: [GitHub](https://github.com/mashfeii/kernel-modules)'
author: 'Timofei Mashenkov (t.mashenkov@innopolis.university)'
date: 2026-05-10
geometry: margin=2cm
fontsize: 11pt
linkcolor: '#0b5ea8'
---

```{=typst}
#show heading: it => {
  it
  v(0.8em, weak: true)
}
#show raw.where(block: true): set text(size: 9pt)
```

# Summary

`int_stack.ko` is an ARM 32-bit Linux kernel module that exposes a
fixed-capacity stack of `int` over `/dev/int_stack` via the standard
`open` / `read` / `write` / `ioctl` `file_operations`

Userspace CLI **`kernel_stack`** wraps the chardev with four subcommands
(`set-size`, `push`, `pop`, `unwind`) so the slide-rubric session is
reproducible from the shell

The module is cross-compiled against the **Linux 6.6 LTS** source
tree from Lab 3 (`vexpress_defconfig`), deployed into the BusyBox
1.36 rootfs, and loaded with `insmod` after the qemu vexpress-a9
boot

A single `struct mutex` serialises every state-touching op

# Environment

| Layer               | Software                                                 |
| ------------------- | -------------------------------------------------------- |
| Host                | macOS / Apple Silicon                                    |
| VM                  | OrbStack Ubuntu 24.04 (amd64 userspace, Rosetta)         |
| Cross toolchain     | `gcc-arm-linux-gnueabihf` (ARM 32-bit, ARMv7-A)          |
| Target board (qemu) | `vexpress-a9`, `-smp 4`, 512 MiB RAM, TCG (no KVM)       |
| Bootloader / kernel | Reused from Lab 3: u-boot v2022.01, Linux 6.6 LTS        |
| Userspace           | Reused from Lab 3: BusyBox 1.36.1 (static), `insmod` etc |
| Storage delivery    | SD-card image (FAT32 boot + ext2 rootfs from Lab 3)      |

The Lab 3 pipeline (`scripts/build-sd.sh`, `scripts/run-qemu.sh`) is
left untouched except for adding `-smp 4` to the qemu invocation, so
the concurrency demonstration can show real cross-CPU contention

```{=typst}
#pagebreak()
```

# Module design

## Data structure

```c
struct int_stack {
    int   *data;        /* dynamically allocated array (kmalloc_array)  */
    size_t size;        /* current count                                */
    size_t capacity;    /* max, set via ioctl                           */
    struct mutex lock;  /* serialises every state-touching op           */
};
```

## `file_operations`

| op               | behaviour                                        |
| ---------------- | ------------------------------------------------ |
| `open`           | no-op (return 0)                                 |
|                  | shared global state                              |
| `release`        | no-op                                            |
| `read` (= pop)   | take lock                                        |
|                  | if `size==0` return 0 (EOF, → CLI prints `NULL`) |
|                  | else copy top `int` to user, decrement `size`    |
| `write` (= push) | take lock                                        |
|                  | if `size>=capacity` return `-ERANGE`             |
|                  | else copy `int` from user, increment `size`      |
| `unlocked_ioctl` | only `INT_STACK_SET_SIZE`                        |
|                  | validate `>0`                                    |
|                  | reject if new cap < current size                 |
|                  | `krealloc_array`                                 |

The mutex is acquired with `mutex_lock_interruptible` so a user
hitting Ctrl-C while a long contention spike runs gets a clean
`-EINTR` instead of an uninterruptible wait

## ioctl interface

A single shared header keeps the module and the CLI in lockstep:

```c
#define INT_STACK_IOC_MAGIC 'S'
#define INT_STACK_SET_SIZE  _IOW(INT_STACK_IOC_MAGIC, 1, unsigned int)
```

Argument is a pointer to `unsigned int`. Returns 0 on success,
`-EINVAL` for size 0 or smaller than the current count (which would
silently lose pushed values), `-ENOMEM` if `krealloc_array` fails

## Lifecycle

`__init` performs `alloc_chrdev_region` → `cdev_add` → `class_create`
(single-arg form, Linux 6.4+) → `device_create("int_stack")`, then
`kmalloc_array` for the initial 16-slot buffer

`class.devnode` callback sets the new node to mode `0666` so unprivileged userspace
can use the device immediately, without a separate `chmod`

`__exit` reverses the order, freeing the buffer and destroying the
device, class, and cdev allocations

```{=typst}
#pagebreak()
```

# Locking strategy

`read` is `pop` — it mutates `size`

`write` is `push` — it mutates `size`

`ioctl(SET_SIZE)` is a writer too

`rw_semaphore` would have an empty fast path, a single `struct mutex`
is therefore the correct minimum — every op acquires it on entry
and releases it on exit

```c
ssize_t ist_read(struct file *f, char __user *buf, size_t len, loff_t *off)
{
    int v;
    if (len < sizeof(v)) return -EINVAL;
    if (mutex_lock_interruptible(&stk.lock)) return -EINTR;

    if (stk.size == 0) { mutex_unlock(&stk.lock); return 0; }

    v = stk.data[--stk.size];
    mutex_unlock(&stk.lock);

    if (copy_to_user(buf, &v, sizeof(v))) return -EFAULT;

    return sizeof(v);
}
```

Two invariants:

1. `stk.size` and `stk.data` are read or written **only** under
   `stk.lock`, the `copy_to_user` after the unlock is intentional —
   it operates on a stack-local `int v` already extracted under the
   lock, so it cannot race
2. the lock is released before any path returns to userspace,
   error paths (`copy_to_user` fault, EOF, ENOMEM) all hold or
   release the lock symmetrically

The empirical proof is below: 200 concurrent
pushes interleaved with 200 concurrent pops on a 4-core qemu
vexpress-a9, followed by `dmesg | tail` showing zero `BUG` /
`WARN_ON` / `oops`

# Userspace tool

```c
int main(int argc, char **argv) {
    int fd = open("/dev/int_stack", O_RDWR);
    if      (!strcmp(argv[1], "set-size")) return do_set_size(fd, argv[2]);
    else if (!strcmp(argv[1], "push"))     return do_push(fd, argv[2]);
    else if (!strcmp(argv[1], "pop"))      return do_pop(fd);
    else if (!strcmp(argv[1], "unwind"))   return do_unwind(fd);
}
```

Errno → exit code mapping:

| condition                | output                               | exit code                 |
| ------------------------ | ------------------------------------ | ------------------------- |
| `set-size N` with `N<=0` | `ERROR: size should be > 0` (stderr) | `1`                       |
| `push V` on full stack   | `ERROR: stack is full` (stderr)      | `-ERANGE` (= 222 in `$?`) |
| `pop` on empty stack     | `NULL` (stdout)                      | `0`                       |
| `pop` returning value    | the integer (stdout)                 | `0`                       |
| `unwind`                 | one int per line, top first          | `0`                       |

The slide's `echo $?  →  -34` line is consistent with this: the CLI
exits with `-ERANGE`, which is `-34` as a signed int and `222` as
the unsigned `mod 256` value bash prints for `$?`

The userspace binary is built **statically** (`-static`) because the
Lab 3 BusyBox rootfs has no glibc to dynamic-link against

```{=typst}
#pagebreak()
```

# Build & deploy

Two Makefiles, one orchestrating script.

- `int_stack/Makefile` (kbuild, defaults to ARM cross-compile against `~/lab3/linux`):
- `kernel_stack/Makefile` (plain Makefile, ARM gcc, static):

`scripts/deploy.sh` runs both builds, installs the artefacts into
`~/lab3/rootfs/{root,usr/local/bin}`, regenerates `rootfs.ext2` and
`sd.img`

```sh
scripts/deploy.sh
cd ~/lab3 && scripts/run-qemu.sh sd.img u-boot/u-boot
```

Inside the qemu BusyBox shell, the bundled `inside-qemu.sh` produces
each labelled section in turn

```{=typst}
#pagebreak()
```

# Demonstration

## Cross-compile produced ARM-format artefacts

`make -C int_stack` followed by `make -C kernel_stack`. `file` confirms both are 32-bit ARM

`modinfo` exposes the module metadata (`license`, `author`, `description`, the `vermagic` that must match the running kernel)

![cross-compile output: `file *.ko` and `file kernel_stack` show ARM 32-bit](images/build-arm.png)

## qemu boots the Lab 3 chain

The Lab 3 SD-image flow stays identical — u-boot loads `zImage` /
`uInitrd` / dtb from the FAT partition, switch_root pivots into the
ext2 rootfs, busybox `init` drops the shell prompt

The new artefacts sit in `/root/int_stack.ko` and `/usr/local/bin/kernel_stack`

![BusyBox `~ #` prompt in the qemu vexpress-a9 rootfs](images/qemu-shell.png)

## Loading the module

`insmod` triggers the `__init` path: chardev region allocated, class
created, `/dev/int_stack` published with mode 0666 (the `.devnode`
hook), default 16-slot buffer kmalloc'd

The pr_info line is the single proof that init ran end-to-end

![`insmod` + `dmesg | tail` + `ls -l /dev/int_stack`](images/insmod-dmesg.png)

```{=typst}
#pagebreak()
```

## Slide example, column 1 — set-size 2 / push×3 / pop×3

Capacity 2, three pushes (the third hits `-ERANGE`), three pops
(the third hits empty-stack and prints `NULL`)

![`kernel_stack` reproducing slide column 1](images/cli-set-size-push-pop.png)

## Slide example, column 2 — unwind

Capacity 3, three pushes, then `unwind` pops everything in LIFO order
on its own — 3, 2, 1

![`kernel_stack unwind` reproducing slide column 2](images/cli-unwind.png)

## Slide example, column 3 — error cases

`set-size 0` and `set-size -1` hit the userspace early validation
("ERROR: size should be > 0")

After a valid `set-size 2` and two pushes, the third push hits `-ERANGE`, `echo $?` on the next line shows the exit code (the slide writes it as `-34`, the shell prints
`222` — same `ERANGE` value, signed vs `mod 256` unsigned)

![error paths: `set-size <=0`, full push, `echo $?`](images/cli-errors.png)

```{=typst}
#pagebreak()
```

## Concurrency under SMP

200 parallel pushes interleaved with 200 parallel pops on `-smp 4`
qemu vexpress-a9

The `wait` waits for both subshells to finish

`dmesg | tail` after them is the verifier — zero `BUG`, zero `WARN_ON`, zero `oops`

![200×push ‖ 200×pop, `dmesg | tail` clean afterwards](images/concurrency.png)
