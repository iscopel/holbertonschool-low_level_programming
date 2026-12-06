#include <string.h>
#include "hash_tables.h"

/**
 * create_node - creates a new hash node
 * @key: the key (duplicated)
 * @value_copy: the already duplicated value
 *
 * Return: pointer to the new node, or NULL on failure
 */
static hash_node_t *create_node(const char *key, char *value_copy)
{
	hash_node_t *node;

	node = malloc(sizeof(hash_node_t));
	if (node == NULL)
		return (NULL);

	node->key = strdup(key);
	if (node->key == NULL)
	{
		free(node);
		return (NULL);
	}
	node->value = value_copy;
	node->next = NULL;

	return (node);
}

/**
 * hash_table_set - adds or updates an element in the hash table
 * @ht: the hash table
 * @key: the key (cannot be an empty string)
 * @value: the value associated with the key (duplicated)
 *
 * Return: 1 if it succeeded, 0 otherwise
 */
int hash_table_set(hash_table_t *ht, const char *key, const char *value)
{
	unsigned long int index;
	hash_node_t *node;
	char *value_copy;

	if (ht == NULL || ht->array == NULL || key == NULL || *key == '\0'
	    || value == NULL)
		return (0);

	value_copy = strdup(value);
	if (value_copy == NULL)
		return (0);

	index = key_index((const unsigned char *)key, ht->size);
	for (node = ht->array[index]; node != NULL; node = node->next)
	{
		if (strcmp(node->key, key) == 0)
		{
			free(node->value);
			node->value = value_copy;
			return (1);
		}
	}

	node = create_node(key, value_copy);
	if (node == NULL)
	{
		free(value_copy);
		return (0);
	}
	node->next = ht->array[index];
	ht->array[index] = node;

	return (1);
}
