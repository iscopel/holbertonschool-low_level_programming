# Valgrind Analysis

## 0. Setup

Environment: `gcc 13.3.0`, `glibc 2.39`, `Valgrind 3.22.0`, x86-64 Linux.

Command used for every program:

```
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./<program>
```

| Flag | Why it is needed |
|---|---|
| `--leak-check=full` | with the default (`summary`), Valgrind only prints totals, without the allocation stack trace of each leaked block. It also does **not** count leaks in the `ERROR SUMMARY` (for `heap_example` the default run says `0 errors` while the full run says `1 errors`) |
| `--show-leak-kinds=all` | also shows "still reachable" blocks, which is needed to explain the 4,096-byte block in `crash_example` |
| `--track-origins=yes` | if a "use of uninitialised value" occurs, Valgrind reports where the uninitialised memory came from |

`aliasing_example` does not compile with the provided Makefile (GCC 12+ reports
`-Wuse-after-free` and `-Werror` turns it into an error). It was compiled once
without `-Werror` so its runtime behaviour could be analysed:

```
gcc -Wall -Wextra -pedantic -std=gnu89 -g -o aliasing_example aliasing_example.c
```

### Results overview

| Program | Errors | Leak summary | Uninitialised-value errors |
|---|---|---|---|
| `stack_example` | 0 | 0 bytes in use at exit | 0 |
| `heap_example` | 1 (leak) | **6 bytes definitely lost** | 0 |
| `aliasing_example` | 3 (2 invalid reads, 1 invalid write) | 0 bytes in use at exit | 0 |
| `crash_example` | 1 (invalid write) + SIGSEGV | 4,096 bytes still reachable (libc, see 4.2) | 0 |

---

## 1. `heap_example.c`: leak due to lost ownership

### 1.1 Valgrind report

```
HEAP SUMMARY:
    in use at exit: 6 bytes in 1 blocks
  total heap usage: 5 allocs, 4 frees, 4,138 bytes allocated

6 bytes in 1 blocks are definitely lost in loss record 1 of 1
   at malloc
   by person_new (heap_example.c:21)
   by main (heap_example.c:51)
```

### 1.2 Classification

**Memory leak: "definitely lost"**, caused by **lost ownership**. When the program
exits, no pointer anywhere in memory (stack, globals or other heap blocks) holds the
address of this block.

### 1.3 Which object

- `heap_example.c:21` → `p->name = malloc(len + 1)`, the name buffer.
- `main:51` → the call `person_new("Alice", 30)`.
- 6 bytes = `strlen("Alice") + 1` = 5 characters + `'\0'`.

The leaked object is therefore **Alice's name buffer** (`"Alice\0"`, 6 bytes).

### 1.4 Allocation accounting (checks the numbers)

| # | Allocation | Size | Freed by | Status |
|---|---|---|---|---|
| 1 | Alice's `Person` struct (line 14) | 16 (`char *` 8 + `int` 4 + 4 padding) | `person_free_partial(alice)`, line 41 | freed |
| 2 | Alice's name (line 21) | 6 | **nobody** | **leaked** |
| 3 | Bob's `Person` struct (line 14) | 16 | `free(bob)`, line 67 | freed |
| 4 | Bob's name (line 21) | 4 (`"Bob\0"`) | `free(bob->name)`, line 66 | freed |
| 5 | `stdout` buffer (allocated by libc on the first `printf`) | 4,096 | libc at `exit()` | freed |

16 + 6 + 16 + 4 + 4,096 = **4,138 bytes**, 5 allocs, 4 frees. This matches the
HEAP SUMMARY exactly.

### 1.5 Ownership chain and why it is lost

```
STACK (main)            HEAP
alice ──▶ ┌─ Person (16 B) ─┐
          │ name ───────────┼──▶ "Alice\0" (6 B)
          │ age = 30        │
          └─────────────────┘
```

- `main` owns the struct through `alice`.
- The struct owns the name buffer through its `name` field. That field is the **only**
  pointer to `"Alice\0"`.
- `person_free_partial(alice)` calls only `free(p)`. The struct's lifetime ends, and
  with it the `name` field, which was the only reference to the name buffer.
- From that moment the 6-byte block is still allocated, but **unreachable**. Ownership
  was not transferred, it was destroyed.

Bob does not leak because `main` frees in the correct order: first the child
(`bob->name`, line 66), then the parent (`bob`, line 67).

**Why "definitely" and not "indirectly" lost:** "indirectly lost" means the only
pointer to a block is inside **another leaked block**. Here the parent struct was
**freed**, not leaked, so no block holds a pointer to the name buffer. Nothing points
to it at all, so it is "definitely lost".

### 1.6 Other issues in this program

None. No invalid reads or writes and no uninitialised reads: `person_new` reads
`name[len]` only up to the `'\0'` of a valid string literal, and it writes all
`len + 1` bytes of the buffer.

---

## 2. `aliasing_example.c`: use-after-free through an alias

### 2.1 Valgrind report (3 errors)

```
Invalid read of size 4   at main (aliasing_example.c:42)
  Address 0x4a7f088 is 8 bytes inside a block of size 20 free'd
Invalid write of size 4  at main (aliasing_example.c:44)
  Address 0x4a7f08c is 12 bytes inside a block of size 20 free'd
Invalid read of size 4   at main (aliasing_example.c:45)
  Address 0x4a7f08c is 12 bytes inside a block of size 20 free'd

  (each one:) free'd at main (aliasing_example.c:38)
              alloc'd at make_numbers (aliasing_example.c:12), called from main:30
```

### 2.2 Memory object

One heap block, **H**: 20 bytes = `5 × sizeof(int)`, created in `make_numbers`
(line 12). Ownership moves to `a` through the return value. `b = a` (line 34) creates
an **alias**: two stack pointers, one heap block. `free(a)` (line 38) ends H's
lifetime **for both pointers**, because they hold the same address.

### 2.3 Each error

| Line | Code | Classification | Offset → element | Explanation |
|---|---|---|---|---|
| 42 | `b[2]` (read) | **use-after-free (invalid read)** | 8 bytes = `2 × 4` → `b[2]` | `b` is a dangling alias. The block it points to was freed through `a` |
| 44 | `b[3] = 1234` | **use-after-free (invalid write)** | 12 bytes = `3 × 4` → `b[3]` | writes 4 bytes into memory that now belongs to the allocator. This is the most dangerous of the three, because it can corrupt allocator metadata or a future allocation |
| 45 | `b[3]` (read) | **use-after-free (invalid read)** | 12 bytes → `b[3]` | reads back the value written by the invalid write |

- `size 4` = one `int`.
- "inside a block … free'd" is Valgrind's signature of a use-after-free. Valgrind
  remembers freed blocks (the "freed-blocks queue"), so it can say **which** block
  the address used to belong to, **where** it was freed and **where** it was allocated.

### 2.4 What Valgrind does not report (and why)

- **Line 40** (`printf("%p", b)`) is not reported. It uses the pointer's **value**
  but does not access the memory **behind** it. Memcheck checks memory accesses, so
  it cannot see this. GCC does flag it (`-Wuse-after-free`), because after `free` the
  pointer value is indeterminate in standard C.
- **No leak**: H was freed exactly once and the `stdout` buffer is freed at `exit`
  (2 allocs, 2 frees).

### 2.5 Consistency with the memory maps (`memory_maps.md`, section 2)

- The map at A7 shows `a` and `b` both dangling, with the same address. Valgrind's
  "free'd at line 38 … accessed at line 42 through `b`" confirms that one `free` through
  `a` invalidates the alias `b`.
- The map shows H was allocated in a frame (`make_numbers`) that no longer exists when
  the error happens. Valgrind's "alloc'd at `make_numbers`" plus "invalid read at `main`"
  confirms that heap lifetime is independent of the frame that created the block.

---

## 3. `stack_example.c`: no errors

```
total heap usage: 1 allocs, 1 frees, 4,096 bytes allocated
ERROR SUMMARY: 0 errors from 0 contexts
```

- **No invalid accesses.** `p_local` points to `local_int` in the **same** frame and is
  never used after that frame returns.
- **No uninitialised reads.** `local_buf[2..15]` are never written, but they are also
  never **read**. `printf("%c", local_buf[0])` reads only index 0. Memcheck reports
  uninitialised memory only when its value **affects** the program (a conditional
  jump, a syscall argument or an address). Merely existing is not an error.
- The single 4,096-byte allocation is not made by the program: it is the `stdout`
  buffer allocated by libc (see Correction 1).

---

## 4. `crash_example.c`: invalid write at address 0x0

```
Invalid write of size 4
   at main (crash_example.c:32)
 Address 0x0 is not stack'd, malloc'd or (recently) free'd

Process terminating with default action of signal 11 (SIGSEGV)
 Access not within mapped region at address 0x0
```

### 4.1 Classification

**Invalid write of size 4 through a NULL pointer (NULL pointer dereference).** This is
not a use-after-free: "not stack'd, malloc'd or (recently) free'd" means the address
never belonged to any object. The full causal chain is in `crash_report.md`.

### 4.2 The "still reachable" block is not a program leak

```
4,096 bytes in 1 blocks are still reachable
   at malloc
   by _IO_file_doallocate … by puts … by main (crash_example.c:27)
```

- This is libc's `stdout` buffer. It is allocated on the first output call. The
  compiler turned `printf("...\n")` with no format arguments into `puts`, which is why
  the stack trace shows `puts`.
- In the other programs this buffer is freed during `exit()`. Here the process is
  **killed by SIGSEGV**, so `exit()` cleanup never runs. A pointer to the buffer still
  exists (inside the `stdout` FILE struct), so Valgrind classifies it as "still
  reachable", **not** "definitely lost".
- Also: `total heap usage: 1 allocs` proves that `malloc` in `allocate_numbers`
  (line 12) was **never called**. The only allocation is the libc buffer. This is used
  as evidence in `crash_report.md`.

---

## 5. AI usage and corrections

**How AI was used:** Claude (Anthropic) was used to (a) produce a first-pass
prediction of the Valgrind results from the source code alone, before running anything,
and (b) suggest interpretations of the reports. Every claim was then checked against
the actual Valgrind output, the source line numbers and `memory_maps.md`.

AI first-pass predictions (written before running Valgrind):

```
heap_example:     1 leak, 6 bytes definitely lost (alice->name), alloc'd in person_new; 5 allocs.
aliasing_example: invalid read l.42, invalid write l.44, invalid read l.45; no leaks.
stack_example:    0 errors.
crash_example:    invalid write of size 4 at nums[0]=42, address 0x0, SIGSEGV.
```

These were correct at the level of "which error, which line". The mistakes were in
the **memory-model details** around them.

### Correction 1: "stack_example uses no heap memory" (incomplete)

**AI claim** (first version of the Task 0 memory map): *"This program uses no heap memory."* (the map now carries a note pointing here)

**Evidence:** Valgrind reports `1 allocs, 1 frees, 4,096 bytes allocated` for
`stack_example`.

**Why it is wrong:** the program's **own code** makes no heap allocation, but the C
library does. The first `printf` makes libc allocate a 4,096-byte buffer for `stdout`
on the heap, and libc frees it at `exit()`. The correct statement is: *"The program
code allocates no heap memory; the only heap block is libc's stdout buffer, which libc
owns and frees."* The same buffer explains the "extra" allocation in every other
program (it is the 5th alloc in `heap_example` and the 2nd in `aliasing_example`).

### Correction 2: the crash_example prediction omitted the 4,096-byte block

**AI omission:** the first-pass prediction for `crash_example` listed only the invalid
write and the SIGSEGV, and said nothing about the heap. The real output also shows
"in use at exit: 4,096 bytes in 1 blocks". Read without the stack trace, that line looks
like "the program leaks memory".

**Why that is wrong:** the block is libc's `stdout` buffer (the stack trace ends in
`puts` / `_IO_file_doallocate`, not in any user `malloc`). It is still referenced by
the `stdout` FILE object, which is why it is "still reachable" and not "definitely
lost". It was never freed only because the process was killed before `exit()` cleanup.
It is a **consequence of the crash**, not a separate leak.

### Correction 3: "Valgrind prints b[2]=22, so freed memory keeps its old contents"

**AI claim** (Task 0): freed bytes "may remain", which is why use-after-free code
"seems to work". Under Valgrind the program indeed printed `reading b[2]=22`.

**Why it is misleading:** without Valgrind the same line printed `1060348694` and then
`-557916077` (different on each run). glibc's tcache writes a `next` pointer
(bytes 0–7) and a random `key` (bytes 8–15) into a freed chunk, and `b[2]` is at offset
8. Valgrind **replaces** `malloc`/`free` with its own allocator, which does not write
that metadata. So the program's output under Valgrind is **not** a reliable picture of
its normal behaviour. Only the **error reports** are meaningful, not the values that
were printed.

---

## 6. Summary table

| Program | Line | Valgrind message | Precise classification | Object | Lifetime / ownership violation |
|---|---|---|---|---|---|
| heap | 21 (from 51) | 6 bytes definitely lost | leak due to lost ownership | Alice's name buffer | parent struct freed before its child; the only pointer to the child was destroyed |
| aliasing | 42 | invalid read, size 4 | use-after-free (read) | heap block H, `b[2]` | accessed through alias `b` after `free(a)` |
| aliasing | 44 | invalid write, size 4 | use-after-free (write) | heap block H, `b[3]` | same; also corrupts freed memory |
| aliasing | 45 | invalid read, size 4 | use-after-free (read) | heap block H, `b[3]` | same |
| crash | 32 | invalid write, size 4, address 0x0 + SIGSEGV | NULL pointer dereference | no object (address 0) | write through a pointer that never pointed to an object |
| crash | 27 | 4,096 bytes still reachable | not a program leak | libc `stdout` buffer | not freed because the process was killed |
| stack | — | none | — | — | — |
