# Hash Tables

Implementation of a hash table in C, using chaining (a linked list in each
bucket) to handle collisions.

## Data structures

- `hash_node_t`: a key/value pair (both strings) and a `next` pointer.
- `hash_table_t`: the `size` of the array and `array`, an array of pointers
  where each cell is the head of a linked list of nodes.

## Files

| File | Description |
|---|---|
| `hash_tables.h` | Header: data structures and prototypes |
| `0-hash_table_create.c` | creates a table with `size` empty buckets |
| `1-djb2.c` | `hash_djb2`: djb2 hash function |
| `2-key_index.c` | `key_index`: index of a key (`hash % size`) |
| `3-hash_table_set.c` | adds or updates a key/value pair (new nodes at the head of the list) |
| `4-hash_table_get.c` | returns the value of a key, or NULL |
| `5-hash_table_print.c` | prints the table in Python dict format |
| `6-hash_table_delete.c` | frees every node, the array and the table |

## Compilation

gcc -Wall -pedantic -Werror -Wextra -std=gnu89
