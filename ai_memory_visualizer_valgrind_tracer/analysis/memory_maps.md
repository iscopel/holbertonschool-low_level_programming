# Memory Maps — AI Memory Visualizer

Environment used for every observation below:
`gcc 13.3.0`, `glibc 2.39`, `Valgrind 3.22.0`, x86-64 Linux, flags from the Makefile
(`-Wall -Wextra -Werror -pedantic -std=gnu89 -g`).

Addresses are real values taken from one run. Because of **ASLR**, the absolute
addresses change on every run, but the **relative offsets** between them stay the
same for the same binary. The offsets are what the analysis depends on.

Conventions:

- **STACK** = automatic storage. A function's frame is created when the function is
  called and becomes invalid when it returns.
- **HEAP** = dynamic storage. A block exists from `malloc` until `free`, whatever
  happens to the frame that allocated it.
- `──▶` = "holds the address of".
- The stack grows **downward** (deeper calls have lower addresses).

---

## 1. `stack_example.c` (recursion and stack frames)

This program code makes **no heap allocation**. Every object is either an automatic local
variable (stack) or a string literal (read-only data segment, `.rodata`).

> Correction found in Task 1 (`valgrind_analysis.md`, Correction 1): Valgrind shows
> `1 allocs, 4,096 bytes`. That block is libc's `stdout` buffer, which is allocated by
> the first `printf` and freed by libc at `exit()`. It is not owned by the program's code.

### 1.1 Key execution points

| # | Line / event | Memory change |
|---|---|---|
| P0 | `main` starts | `main` frame pushed (no locals) |
| P1 | `walk_stack(0, 3)` | frame `walk_stack#0` pushed: `depth=0`, `max_depth=3`, `marker=0` |
| P2 | `dump_frame("enter", 0)` | frame `dump_frame` pushed above `walk_stack#0`: `local_int`, `local_buf[16]`, `p_local` |
| P3 | `dump_frame` returns | its frame is popped; `local_int`, `local_buf`, `p_local` lifetimes **end** |
| P4 | `walk_stack(1, 3)` → `walk_stack(2, 3)` → `walk_stack(3, 3)` | one new frame per call, each with its **own** `depth` and `marker` |
| P5 | depth 3: `depth < max_depth` is false | base case, no further recursion |
| P6 | `dump_frame("exit", d)` | a **new** `dump_frame` call, a new frame at the same address as the "enter" one |
| P7 | `walk_stack#d` returns | frame popped, `marker` of that level dies |
| P8 | `main` returns 0 | stack is unwound completely |

### 1.2 Observed output (addresses)

```
[enter] depth=0  &local_int=0x7ffdf4b69684  local_buf=0x7ffdf4b69690  &marker=0x7ffdf4b696d4
[enter] depth=1  &local_int=0x7ffdf4b69654  local_buf=0x7ffdf4b69660  &marker=0x7ffdf4b696a4
[enter] depth=2  &local_int=0x7ffdf4b69624  local_buf=0x7ffdf4b69630  &marker=0x7ffdf4b69674
[enter] depth=3  &local_int=0x7ffdf4b695f4  local_buf=0x7ffdf4b69600  &marker=0x7ffdf4b69644
[exit]  depth=3 .. 0 : exactly the same addresses as the matching [enter] line
```

What the numbers show:

- `&marker` drops by **0x30 (48 bytes)** at each recursion level, so each
  `walk_stack` frame (with its saved return address and frame pointer) takes
  48 bytes in this build.
- `&marker − &local_int = 0x50 (80 bytes)` at every level, so the `dump_frame` frame is
  always placed directly **below** (deeper than) the `walk_stack` frame that called it.
- `local_buf − &local_int = 0xc`, so both locals are in the same `dump_frame` frame.
- `p_local == &local_int` on every line: `p_local` is a **stack pointer to a stack
  object in the same frame**. This is safe because both die at the same moment.

### 1.3 Memory map at the deepest point (P5, inside `dump_frame("enter", 3)`)

```
 high addresses
┌──────────────────────────────────────────┐
│ main()            (no locals)            │
├──────────────────────────────────────────┤
│ walk_stack#0  depth=0 max=3 marker=0     │ &marker = ...96d4
├──────────────────────────────────────────┤
│ walk_stack#1  depth=1 max=3 marker=10    │ &marker = ...96a4
├──────────────────────────────────────────┤
│ walk_stack#2  depth=2 max=3 marker=20    │ &marker = ...9674
├──────────────────────────────────────────┤
│ walk_stack#3  depth=3 max=3 marker=30    │ &marker = ...9644
├──────────────────────────────────────────┤
│ dump_frame    label ──▶ "enter" (.rodata)│
│               depth=3                    │
│               local_int=103              │ ...95f4
│               p_local ──▶ local_int      │ (same frame)
│               local_buf[0]='D' [1]='\0'  │ ...9600
│               local_buf[2..15] = indeterminate (never written)
└──────────────────────────────────────────┘
 low addresses            HEAP: (empty, nothing allocated)
```

Maximum simultaneous frames: `main` + 4 × `walk_stack` + 1 × `dump_frame` = **6**.

### 1.4 Memory map during unwinding (P6 at depth 2)

```
┌─ main ─┐
├─ walk_stack#0 marker=0 ─┤
├─ walk_stack#1 marker=10 ┤
├─ walk_stack#2 marker=20 ┤  ← still alive, marker unchanged
├─ dump_frame("exit", 2)  ┤  ← NEW call, reuses the region where walk_stack#3 lived
└─────────────────────────┘
   walk_stack#3 : popped → its marker (30) no longer exists
```

### 1.5 Lifetimes

| Object | Storage | Lifetime starts | Lifetime ends |
|---|---|---|---|
| `depth`, `max_depth`, `marker` (each level) | stack, `walk_stack#d` | call to `walk_stack(d, …)` | return from that call |
| `local_int`, `local_buf`, `p_local` | stack, `dump_frame` | each call of `dump_frame` | return of that call (two separate lifetimes per level: enter + exit) |
| `label` (parameter) | stack, `dump_frame` | call | return |
| `"enter"`, `"exit"`, format strings | `.rodata` (static) | program start | program end |

### 1.6 Aliasing in this program

There is only one alias: `p_local` and `&local_int` refer to the same 4 bytes. No
pointer to a local ever leaves its frame (nothing is returned or stored globally), so
**no dangling pointer is possible** here. The program has no memory errors.

---

## 2. `aliasing_example.c` (aliasing and use-after-free)

### 2.1 Key execution points

| # | Line | Event | Memory change |
|---|---|---|---|
| A0 | 23–25 | `main` frame | `a=NULL`, `b=NULL`, `n=5` (stack) |
| A1 | 30 → 4 | call `make_numbers(5)` | frame pushed: `n=5`, `i=0`, `arr=NULL` |
| A2 | 12 | `malloc(5 * sizeof(int))` | **heap block H, 20 bytes** created; `arr ──▶ H` |
| A3 | 16–17 | loop | H = `{0, 11, 22, 33, 44}` |
| A4 | 19 → 30 | `return arr` | the **value** of `arr` is copied into `a`; the `make_numbers` frame is popped (`arr`, `i`, `n` die) but **H survives**. Ownership of H moves to `a` |
| A5 | 34 | `b = a` | **alias created**: two stack pointers, one heap block |
| A6 | 36 | print | `a == b`, `a[2] == b[2] == 22` (valid read) |
| A7 | 38 | `free(a)` | H's lifetime **ends**. `a` and `b` still hold the same numeric address, but both are now **dangling** |
| A8 | 40 | print `b` | uses the value of a dangling pointer (see 2.5) |
| A9 | 42 | `b[2]` | **invalid read of size 4**, use-after-free |
| A10 | 44 | `b[3] = 1234` | **invalid write of size 4**, use-after-free |
| A11 | 45 | `b[3]` | **invalid read of size 4** |
| A12 | 47 | return 0 | no leak (H was freed exactly once) |

### 2.2 Memory map at A2–A3 (inside `make_numbers`)

```
STACK                                       HEAP
┌─ main ──────────────────┐
│ a = NULL                │
│ b = NULL                │
│ n = 5                   │
├─ make_numbers ──────────┤                ┌──────── H (20 bytes) ────────┐
│ n   = 5  (its own copy) │                │ [0]=0 [1]=11 [2]=22          │
│ i   = 0 → 5             │                │ [3]=33 [4]=44                │
│ arr = 0x...2b0 ─────────┼──────────────▶ │ owner: arr                   │
└─────────────────────────┘                └──────────────────────────────┘
```

### 2.3 Memory map at A5–A6 (after `b = a`)

```
STACK                                       HEAP
┌─ main ──────────────────┐
│ a = 0x...2b0 ───────────┼──┐             ┌──────── H (20 bytes) ────────┐
│ b = 0x...2b0 ───────────┼──┴──────────▶  │ {0, 11, 22, 33, 44}          │
│ n = 5                   │                │ owner: a   alias: b          │
└─────────────────────────┘                └──────────────────────────────┘
(make_numbers frame popped: arr, i, n(param) no longer exist)
```

Observed: `a=0x558dbc2e02b0 b=0x558dbc2e02b0 a[2]=22 b[2]=22`.

Ownership: exactly **one** `free` must be called on H, through **either** `a` or `b`,
not both. After that call, **neither** pointer may be dereferenced.

### 2.4 Memory map at A7 (after `free(a)`)

```
STACK                                       HEAP
┌─ main ──────────────────┐                ┌──── 20 bytes, FREED ─────────┐
│ a = 0x...2b0 (dangling) │──X──▶          │ returned to the allocator    │
│ b = 0x...2b0 (dangling) │──X──▶          │ bytes 0–7 : tcache "next"    │
│ n = 5                   │                │ bytes 8–15: tcache "key"     │
└─────────────────────────┘                │ bytes 16–19: old value 44    │
                                           └──────────────────────────────┘
```

`free(a)` receives a **copy** of `a` (pass by value), so it **cannot** change `a` or `b`.
Both still contain `0x...2b0`. The program no longer owns the memory they point to.

### 2.5 Mapping Valgrind output to the map

```
Invalid read of size 4  at main (aliasing_example.c:42)
  Address 0x4a7f088 is 8 bytes inside a block of size 20 free'd
Invalid write of size 4 at main (aliasing_example.c:44)
  Address 0x4a7f08c is 12 bytes inside a block of size 20 free'd
Invalid read of size 4  at main (aliasing_example.c:45)
  Address 0x4a7f08c is 12 bytes inside a block of size 20 free'd
  free'd at main (aliasing_example.c:38)
  alloc'd at make_numbers (aliasing_example.c:12)
HEAP SUMMARY: 2 allocs, 2 frees — no leaks are possible
```

- `8 bytes inside` = `b + 2` → `2 × sizeof(int) = 8`, i.e. `b[2]` (line 42).
- `12 bytes inside` = `b + 3` → `3 × 4 = 12`, i.e. `b[3]` (lines 44 and 45).
- `size 4` = one `int` was read or written.
- `block of size 20` = `5 × sizeof(int)`, i.e. block H.
- The "alloc'd" trace points to `make_numbers` line 12, even though the bad access is
  in `main`. This confirms that H outlived the frame that created it.
- 2 allocs: H plus the `stdout` buffer that `printf` allocates. No leak.
- **Line 40 is not reported by Valgrind**, because it only prints the pointer's value and
  does not access memory. Valgrind detects bad **accesses**, not bad pointer **values**.

---

## 3. AI explanation errors and corrections

### Correction 1: "Freed memory keeps its old contents, so `b[2]` will still print 22"

**AI claim.** The initial AI explanation said that `free` does not erase memory, that
the old bytes "may remain", and that this is why code with a use-after-free often seems
to work. Applied to this program, that reasoning predicts `reading b[2]=22`.

**What actually happened (normal run, twice):**

```
reading b[2]=1060348694
reading b[2]=-557916077
```

A different garbage value on each run, and not 22.

**Why the AI was wrong.** glibc 2.39 puts a small freed chunk into the **tcache**, and
it **writes its own metadata into the user area of the chunk**:

- bytes 0–7 → `next` pointer of the tcache list (overwrites `b[0]`, `b[1]`)
- bytes 8–15 → `key` field, a random per-process value used to detect double frees
  (overwrites `b[2]`, `b[3]`)

`b[2]` is exactly at offset 8, so it reads half of a random key. The value changes on
every run, which matches the observation. `b[4]` (offset 16) is not touched, so only
that element would still read 44.

**Why it prints 22 under Valgrind.** Valgrind replaces `malloc`/`free` with its own
allocator, which does not write tcache metadata and keeps freed blocks out of reuse
for a while. So "works under Valgrind, garbage without it" is expected behaviour and
not a contradiction.

**Corrected statement.** After `free`, the contents are **indeterminate**. They may be
unchanged, partly overwritten by allocator metadata, or reused by a later `malloc`.
None of these can be relied on, because reading them is undefined behaviour.

### Correction 2: "The program compiles and runs; Valgrind will catch the bug"

**AI claim.** The generated walkthrough assumed `make` builds `aliasing_example` and
then went straight to the runtime analysis.

**What actually happened.** With the provided Makefile on GCC 13, the build **fails**:

```
aliasing_example.c:40:5:  error: pointer 'b' used after 'free' [-Werror=use-after-free]
aliasing_example.c:42:36: error: pointer 'b' used after 'free' [-Werror=use-after-free]
aliasing_example.c:44:6:  error: pointer 'b' used after 'free' [-Werror=use-after-free]
aliasing_example.c:45:34: error: pointer 'b' used after 'free' [-Werror=use-after-free]
cc1: all warnings being treated as errors
```

GCC 12+ has `-Wuse-after-free` (enabled by `-Wall`), and `-Werror` makes it fatal.
The compiler also tracks the alias: the warnings name `b` even though `free` was
called on `a`. To observe the runtime behaviour, I compiled once **without `-Werror`**:

```
gcc -Wall -Wextra -pedantic -std=gnu89 -g -o aliasing_example aliasing_example.c
```

The warnings were still shown, so nothing was hidden.

## 4. Additional clarifications (common misconceptions checked against evidence)

### 4.1 "Printing `b` after the free is harmless because it only prints the address"

**Clarification.** It is true that there is no memory **access**, which is why Valgrind
does not report line 40. However, the C standard says that once an object's lifetime
ends, the **value** of any pointer to it becomes **indeterminate**. Using that value at
all (passing it to `printf`) is technically undefined behaviour. GCC flags line 40 for
this reason. In practice it prints the old address on x86-64, but "it printed fine" does
not prove that the code is correct.

### 4.2 "The exit call of `dump_frame` re-enters the same frame"

The `[exit]` line shows the same `&local_int` as the matching `[enter]` line, which can
look as if the frame "was kept" between the two calls.

**Clarification.** These are **two different calls with two different frames**. The first
`dump_frame` frame is popped when it returns. The stack pointer then goes back to the
same value in `walk_stack#d`, so the next call is placed at the **same address**.
`local_int` is not "remembered": it is recomputed (`100 + depth`). The same address does
not mean the same object, and lifetime is defined by the call, not by the address.

---

## 5. Summary

| | `stack_example` | `aliasing_example` |
|---|---|---|
| Heap blocks | 0 | 1 (20 bytes, H) |
| Max stack frames | 6 | 2 (`main` + `make_numbers`) |
| Aliases | `p_local` ↔ `&local_int` (same frame, safe) | `a` ↔ `b` → H |
| Owner responsible for `free` | — | `a` (or `b`), exactly once |
| Errors | none | UAF read (42), UAF write (44), UAF read (45), indeterminate pointer use (40) |
| Leaks | none | none |
