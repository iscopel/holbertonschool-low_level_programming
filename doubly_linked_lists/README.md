# Doubly Linked Lists

Functions to work with a doubly linked list of integers in C.

## Data structure

`dlistint_t` (defined in `lists.h`): each node stores an integer `n`,
a pointer `prev` to the previous node and a pointer `next` to the next node.
The head has `prev == NULL` and the tail has `next == NULL`.

## Files

| File | Description |
|---|---|
| `lists.h` | Header: `dlistint_t` structure and function prototypes |
| `0-print_dlistint.c` | `print_dlistint`: prints every node, returns the number of nodes |

## Compilation

gcc -Wall -pedantic -Werror -Wextra -std=gnu89
