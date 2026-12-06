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
| `0-print_dlistint.c` | prints every node, returns the number of nodes |
| `1-dlistint_len.c` | returns the number of nodes |
| `2-add_dnodeint.c` | adds a new node at the beginning |
| `3-add_dnodeint_end.c` | adds a new node at the end |
| `4-free_dlistint.c` | frees the whole list |
| `5-get_dnodeint.c` | returns the node at a given index |
| `6-sum_dlistint.c` | returns the sum of all values |
| `7-insert_dnodeint.c` | inserts a new node at a given index |
| `8-delete_dnodeint.c` | deletes the node at a given index |

## Compilation

gcc -Wall -pedantic -Werror -Wextra -std=gnu89
