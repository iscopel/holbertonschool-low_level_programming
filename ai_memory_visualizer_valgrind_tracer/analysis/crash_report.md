# Crash Report: `crash_example.c`

## 1. Description of the crash

| Item | Value |
|---|---|
| Program | `crash_example` (built with the provided Makefile, `-g`, no optimisation) |
| Signal | `SIGSEGV` (signal 11), exit status 139 (= 128 + 11) |
| Faulting instruction | `crash_example.c:32`: `nums[0] = 42;` |
| Faulting access | **write** of **4 bytes** (`sizeof(int)`) at address **`0x0`** |
| Reproducibility | **100% deterministic** (see section 5) |

Observed in a terminal:

```
crash_example: deterministic NULL dereference (segmentation fault)
  requesting n=0
Segmentation fault (core dumped)
```

Valgrind confirms the exact access:

```
Invalid write of size 4
   at main (crash_example.c:32)
 Address 0x0 is not stack'd, malloc'd or (recently) free'd
Process terminating with default action of signal 11 (SIGSEGV)
 Access not within mapped region at address 0x0
```

---

## 2. Root cause

**`main` dereferences the return value of `allocate_numbers` without checking it for
`NULL`, and with `n = 0` that return value is always `NULL`.**

Category of undefined behaviour: **NULL pointer dereference** (C standard: dereferencing
a null pointer is undefined behaviour; CERT C rule **EXP34-C**, *"Do not dereference
null pointers"*). It is **not** a use-after-free, a buffer overflow or a stack overflow.

---

## 3. Full causal chain (code → memory misuse → fault)

| Step | Line | What happens | Memory state |
|---|---|---|---|
| 1 | 24–25 | `main` frame created | stack: `nums = NULL`, `n = 0` |
| 2 | 27–28 | two `printf`s | libc allocates its 4,096-byte `stdout` buffer on the heap (not related to the bug) |
| 3 | 30 → 4 | `allocate_numbers(0)` is called | new frame: `n = 0`, `arr = NULL`, `i = 0` |
| 4 | 9–10 | `if (n <= 0) return NULL;` is **true** | the function returns **before line 12**. `malloc` is **never called**, and no heap block for the numbers exists |
| 5 | 30 | `nums = NULL` | frame of `allocate_numbers` popped; `nums` (stack, in `main`) holds `0x0` |
| 6 | 32 | `nums[0] = 42` | equivalent to `*(nums + 0) = 42` → a 4-byte store to address `0x0 + 0 × 4 = 0x0` |
| 7 | — | the CPU's MMU looks up the page containing `0x0` | page 0 is **not mapped** in the process (Linux never maps addresses below `vm.mmap_min_addr`, 4,096 on this system) |
| 8 | — | page fault → the kernel finds no valid mapping → sends **SIGSEGV** | the default action terminates the process |
| 9 | 34–37 | **never executed** | `printf`, `free(nums)` and `return 0` never run |

### Stack or heap?

- The **pointer** `nums` is on the **stack** (a local of `main`), and it is valid.
- The **pointee** does not exist. Address `0x0` belongs to **neither** the stack nor the
  heap. Valgrind says exactly this: *"not stack'd, malloc'd or (recently) free'd"*.
- So the bug is not "corrupted stack" or "bad heap block". It is **a valid stack variable
  holding an address that was never given an object**.

```
STACK (main)                    HEAP                     ADDRESS 0x0
┌──────────────┐                (no block for nums)      ┌───────────────────┐
│ nums = 0x0 ──┼───────────────────────────────────────▶│ unmapped page      │
│ n    = 0     │                                         │ any access → fault │
└──────────────┘                                         └───────────────────┘
```

---

## 4. Why this access is invalid

1. **At the language level:** `NULL` is a pointer that, by definition, points to **no
   object**. `nums[0]` requires an object of type `int` at `nums`, and there is none.
   The access is undefined behaviour as soon as it is attempted, whatever the hardware
   does afterwards.
2. **At the OS level:** Linux reserves the lowest page(s) of every process's address
   space as permanently unmapped precisely so that NULL dereferences trap instead of
   silently reading or writing memory. The write in step 6 hits that guard page.
3. **The segfault is the symptom, not the bug.** The bug is the missing `NULL` check
   after line 30. The segfault is the hardware/OS reaction to the invalid write it
   allows.

---

## 5. Why the crash is deterministic

- `n` is a compile-time constant `0`, so the `n <= 0` branch is taken on **every** run.
- So `nums` is **always** exactly `0x0`. It does not depend on ASLR, on the heap state,
  on the input or on timing.
- Address `0x0` is **always** unmapped.
- Therefore the same instruction faults at the same address on every execution. This
  conclusion follows from reading the code. Running the program again only confirms it.

### Evidence that `malloc` was never reached

Valgrind's HEAP SUMMARY reports `total heap usage: 1 allocs, 0 frees, 4,096 bytes`.
That single allocation is libc's `stdout` buffer (its stack trace goes through `puts`
and `_IO_file_doallocate`). If line 12 had run, there would be a second allocation.
This **proves** the early return at line 10, so `malloc` returning `NULL` cannot be the
cause.

### Side note: output can disappear

When the output is redirected (`./crash_example > out.txt` or `| head`), `stdout` is
**fully buffered**, so the two `printf` messages are still in the 4,096-byte buffer when
the process is killed, and they are **lost**. On a terminal, `stdout` is line-buffered,
so they appear. This is why "the last message printed" is not a reliable way to locate
a crash. The Valgrind/gdb line number is.

---

## 6. Critical evaluation of AI suggestions

**AI tool used:** Claude (Anthropic). It was asked: *"Given `crash_example.c` and a
segfault, list possible causes and possible fixes."* Each suggestion was then checked
against the code and the Valgrind output.

### 6.1 Proposed causes

| # | AI-proposed cause | Verdict | Reasoning |
|---|---|---|---|
| C1 | `allocate_numbers` returns `NULL` because `n <= 0`, and `main` dereferences it without a check | **Correct (root cause)** | lines 9–10 and 32; address `0x0` in Valgrind |
| C2 | `malloc(0)` returned `NULL` | **Incorrect** | `malloc` is **never called**: the guard at line 9 returns first. Valgrind shows only 1 allocation (libc's). This explanation sounds plausible because `malloc(0)` *may* return `NULL`, but it is not what happens here |
| C3 | `malloc` failed because the system ran out of memory | **Incorrect / speculative** | same reason as C2. It would also not be deterministic |
| C4 | Stack overflow | **Incorrect** | there is no recursion and no large local array. Valgrind prints a generic hint about stack overflow with *every* SIGSEGV, and that hint is boilerplate, not a diagnosis. The faulting address is `0x0`, nowhere near the stack (`0x1ffe…` / `0x7ffd…`) |
| C5 | Writing past the end of the array (`nums[0]` out of bounds) | **Incorrect** | there is no array. Out-of-bounds means accessing outside an existing object; here there is no object at all |
| C6 | "The segfault happens because `nums` is uninitialised" | **Incorrect** | `nums` **is** initialised: first to `NULL` (line 24), then to the return value (`NULL`, line 30). Its value is perfectly defined, and it is `0x0`. An uninitialised pointer would produce a random address and a *non*-deterministic crash |

C2 is the most important AI mistake. It names the right **symptom** (a NULL
pointer) with the wrong **mechanism**. A fix based on it (for example "allocate at least
1 byte when `n` is 0") would change code that never executes.

### 6.2 Proposed fixes (optional, clearly labelled)

> **Suggested fix (not applied, since the task says not to modify the code):** check the
> return value before using it.
>
> ```c
> nums = allocate_numbers(n);
> if (nums == NULL)
> {
>     fprintf(stderr, "allocate_numbers(%d) failed\n", n);
>     return 1;
> }
> ```

| # | AI-proposed fix | Verdict |
|---|---|---|
| F1 | Check `nums` for `NULL` after line 30 (above) | **Correct.** It fixes the root cause and also covers the real `malloc` failure path (line 13–14) |
| F2 | Change `n = 0` to `n = 1` | **Masks the bug.** The crash disappears, but the missing check is still there for any `n <= 0` or any `malloc` failure |
| F3 | Remove the `if (n <= 0) return NULL;` guard | **Incorrect.** It would call `malloc(0)`, whose result is implementation-defined (`NULL` or a unique pointer to 0 usable bytes), and writing `nums[0]` into a 0-byte block is a heap buffer overflow, which is *worse* because it may not crash |
| F4 | Use `calloc` instead of `malloc` | **Irrelevant.** The allocation is never reached |
| F5 | Wrap the code in a signal handler for SIGSEGV | **Incorrect.** It hides the symptom; the undefined behaviour still happened |

---

## 7. One-sentence summary

With `n = 0`, `allocate_numbers` returns `NULL` from its input guard **without ever
calling `malloc`**, `main` stores that `NULL` in the stack variable `nums` and then
writes 4 bytes to `nums[0]`, which is address `0x0`; that page is never mapped, so the
MMU faults and the kernel deterministically terminates the process with SIGSEGV. This is
a **NULL pointer dereference** caused by an **unchecked return value**.
