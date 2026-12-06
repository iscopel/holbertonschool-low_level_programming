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
| `0-hash_table_create.c` | `hash_table_create`: allocates a table with `size` empty buckets |

## Compilation

gcc -Wall -pedantic -Werror -Wextra -std=gnu89
