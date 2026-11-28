#include <stdio.h>
#include "main.h"

#define BUF_SIZE 1024

/**
 * close_fd - closes a file descriptor, exits with 100 on failure
 * @fd: the file descriptor to close
 *
 * Return: Nothing.
 */
void close_fd(int fd)
{
	if (close(fd) == -1)
	{
		dprintf(STDERR_FILENO, "Error: Can't close fd %d\n", fd);
		exit(100);
	}
}

/**
 * error_exit - prints a read/write error, closes fds and exits
 * @code: exit code (98 for read errors, 99 for write errors)
 * @name: name of the file that caused the error
 * @fd_from: source file descriptor, or -1 if not open
 * @fd_to: destination file descriptor, or -1 if not open
 *
 * Return: Nothing.
 */
void error_exit(int code, char *name, int fd_from, int fd_to)
{
	if (code == 98)
		dprintf(STDERR_FILENO, "Error: Can't read from file %s\n", name);
	else
		dprintf(STDERR_FILENO, "Error: Can't write to %s\n", name);
	if (fd_from != -1)
		close(fd_from);
	if (fd_to != -1)
		close(fd_to);
	exit(code);
}

/**
 * main - copies the content of a file to another file
 * @argc: number of arguments
 * @argv: array of arguments
 *
 * Return: 0 on success, exits with 97-100 on error
 */
int main(int argc, char *argv[])
{
	int fd_from, fd_to;
	ssize_t r, w;
	char buf[BUF_SIZE];

	if (argc != 3)
	{
		dprintf(STDERR_FILENO, "Usage: cp file_from file_to\n");
		exit(97);
	}

	fd_from = open(argv[1], O_RDONLY);
	if (fd_from == -1)
		error_exit(98, argv[1], -1, -1);

	fd_to = open(argv[2], O_CREAT | O_WRONLY | O_TRUNC, 0664);
	if (fd_to == -1)
		error_exit(99, argv[2], fd_from, -1);

	r = read(fd_from, buf, BUF_SIZE);
	while (r > 0)
	{
		w = write(fd_to, buf, r);
		if (w == -1 || w != r)
			error_exit(99, argv[2], fd_from, fd_to);
		r = read(fd_from, buf, BUF_SIZE);
	}
	if (r == -1)
		error_exit(98, argv[1], fd_from, fd_to);

	close_fd(fd_from);
	close_fd(fd_to);
	return (0);
}
