# Singly Linked Lists

Functions to create, traverse and free a singly linked list of strings in C.

## Data structure

`list_t` (defined in `lists.h`): each node stores a malloc'ed string `str`,
its length `len`, and a pointer `next` to the following node. The last node
(tail) has `next == NULL`.

## Files

| File | Description |
|---|---|
| `lists.h` | Header: `list_t` structure and function prototypes |
| `0-print_list.c` | `print_list`: prints every node, returns the number of nodes |
| `1-list_len.c` | `list_len`: returns the number of nodes |
| `2-add_node.c` | `add_node`: adds a new node at the beginning of the list |
| `3-add_node_end.c` | `add_node_end`: adds a new node at the end of the list |
| `4-free_list.c` | `free_list`: frees every node and its string |

## Compilation

gcc -Wall -pedantic -Werror -Wextra -std=gnu89
