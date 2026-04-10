#define _GNU_SOURCE
#define FUSE_USE_VERSION 31
#define _XOPEN_SOURCE 700
#define _FILE_OFFSET_BITS 64

#include <fuse.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>
#include "fs.h"
#include <unistd.h>
#include <stdint.h>


static node_t *
node_new(const char *name, node_type_t type, mode_t mode, node_t *parent)
{
	node_t *n = malloc(sizeof(node_t));
	if (!n)
		return NULL;

	memset(n, 0, sizeof(node_t));
	strncpy(n->name, name, sizeof(n->name) - 1);
	n->type = type;
	n->mode = mode;
	n->parent = parent;
	n->atime = n->mtime = time(NULL);

	if (parent && parent->type == NODE_DIR) {
		parent->children =
		        realloc(parent->children,
		                sizeof(node_t *) * (parent->child_count + 1));
		parent->children[parent->child_count++] = n;
	}

	return n;
}

void
node_remove(node_t *n)
{
	if (!n || !n->parent)
		return;

	node_t *parent = n->parent;

	size_t i;
	for (i = 0; i < parent->child_count; i++) {
		if (parent->children[i] == n)
			break;
	}

	if (i < parent->child_count) {
		for (size_t j = i; j < parent->child_count - 1; j++) {
			parent->children[j] = parent->children[j + 1];
		}
		parent->child_count--;

		if (parent->child_count == 0) {
			free(parent->children);
			parent->children = NULL;
		} else {
			parent->children =
			        realloc(parent->children,
			                sizeof(node_t *) * parent->child_count);
		}
	}

	if (n->type == NODE_FILE && n->content)
		free(n->content);

	free(n);
}


void
fs_init(fs_t *fs)
{
	fs->root = node_new("/", NODE_DIR, S_IFDIR | 0755, NULL);
}

static node_t *
find_in_dir(node_t *dir, const char *name)
{
	for (size_t i = 0; i < dir->child_count; i++) {
		if (strcmp(dir->children[i]->name, name) == 0)
			return dir->children[i];
	}
	return NULL;
}

node_t *
fs_find_node(fs_t *fs, const char *path)
{
	if (strcmp(path, "/") == 0)
		return fs->root;

	char tmp[512];
	strncpy(tmp, path, sizeof(tmp) - 1);
	tmp[sizeof(tmp) - 1] = '\0';

	node_t *current = fs->root;
	char *token = strtok(tmp, "/");

	while (token && current) {
		current = find_in_dir(current, token);
		token = strtok(NULL, "/");
	}

	return current;
}

int
fs_getattr(fs_t *fs, const char *path, struct stat *st)
{
	node_t *n = fs_find_node(fs, path);
	if (!n)
		return -ENOENT;

	memset(st, 0, sizeof(struct stat));

	st->st_mode = n->mode;
	if (n->type == NODE_DIR) {
		int subdirs = 0;
		for (size_t i = 0; i < n->child_count; i++) {
			if (n->children[i]->type == NODE_DIR)
				subdirs++;
		}
		st->st_nlink = 2 + subdirs;
	} else {
		st->st_nlink = 1;
	}

	st->st_size = n->size;
	st->st_uid = getuid();
	st->st_gid = getgid();

	st->st_atime = n->atime;
	st->st_mtime = n->mtime;
	st->st_ctime = n->mtime;
	return 0;
}

int
fs_readdir(fs_t *fs, const char *path, void *buffer, fuse_fill_dir_t filler)
{
	node_t *dir = fs_find_node(fs, path);
	if (!dir || dir->type != NODE_DIR)
		return -ENOENT;

	dir->atime = time(NULL);

	filler(buffer, ".", NULL, 0);
	filler(buffer, "..", NULL, 0);

	for (size_t i = 0; i < dir->child_count; i++)
		filler(buffer, dir->children[i]->name, NULL, 0);

	return 0;
}

int
fs_read(fs_t *fs, const char *path, char *buf, size_t size, off_t offset)
{
	node_t *n = fs_find_node(fs, path);
	if (!n || n->type != NODE_FILE)
		return -ENOENT;

	if (offset >= n->size)
		return 0;

	if (offset + size > n->size)
		size = n->size - offset;

	n->atime = time(NULL);
	memcpy(buf, n->content + offset, size);
	return size;
}

int
fs_create(fs_t *fs, const char *path, mode_t mode)
{
	if (!path || strlen(path) == 0)
		return -EINVAL;


	const char *fullpath = path[0] == '/' ? path : "/";
	char combined[512];
	if (path[0] != '/') {
		snprintf(combined, sizeof(combined), "/%s", path);
		fullpath = combined;
	}

	char *slash = strrchr(fullpath, '/');
	if (!slash)
		return -EINVAL;


	char dirpath[512];
	strncpy(dirpath, fullpath, slash - fullpath);
	dirpath[slash - fullpath] = '\0';

	const char *name = slash + 1;
	if (strlen(name) == 0)
		return -EINVAL;
	node_t *parent = fs_find_node(fs, dirpath[0] ? dirpath : "/");
	if (!parent || parent->type != NODE_DIR)
		return -ENOENT;

	if (find_in_dir(parent, name))
		return -EEXIST;

	node_t *file = node_new(name, NODE_FILE, S_IFREG | mode, parent);
	if (!file)
		return -ENOMEM;

	file->content = NULL;
	file->size = 0;
	return 0;
}


int
fs_write(fs_t *fs, const char *path, const char *buf, size_t size, off_t offset)
{
	node_t *n = fs_find_node(fs, path);
	if (!n || n->type != NODE_FILE)
		return -ENOENT;

	size_t new_size = offset + size;
	if (new_size > n->size) {
		n->content = realloc(n->content, new_size);
		n->size = new_size;
	}

	memcpy(n->content + offset, buf, size);
	n->mtime = time(NULL);
	return size;
}


int
fs_mkdir(fs_t *fs, const char *path, mode_t mode)
{
	if (!path || strlen(path) == 0)
		return -EINVAL;

	const char *slash = strrchr(path, '/');
	if (!slash)
		return -EINVAL;

	const char *name = slash + 1;
	if (strlen(name) == 0)
		return -EINVAL;


	char dirpath[512];
	if (slash == path) {
		dirpath[0] = '\0';
	} else {
		size_t len = slash - path;
		if (len >= sizeof(dirpath))
			return -ENAMETOOLONG;
		memcpy(dirpath, path, len);
		dirpath[len] = '\0';
	}

	node_t *parent = fs_find_node(fs, dirpath[0] ? dirpath : "/");
	if (!parent || parent->type != NODE_DIR)
		return -ENOENT;


	if (find_in_dir(parent, name))
		return -EEXIST;

	node_t *dir = node_new(name, NODE_DIR, S_IFDIR | mode, parent);
	if (!dir)
		return -ENOMEM;

	dir->children = NULL;
	dir->child_count = 0;
	dir->atime = dir->mtime = time(NULL);

	return 0;
}


int
fs_rmdir(fs_t *fs, const char *path)
{
	node_t *dir = fs_find_node(fs, path);
	if (!dir || dir->type != NODE_DIR)
		return -ENOTDIR;

	if (dir->children != NULL)
		return -ENOTEMPTY;

	node_remove(dir);
	return 0;
}


int
fs_unlink(fs_t *fs, const char *path)
{
	node_t *n = fs_find_node(fs, path);
	if (!n)
		return -ENOENT;
	if (n->type == NODE_DIR)
		return -EISDIR;


	node_remove(n);

	return 0;
}


static void
free_node_recursive(node_t *n)
{
	if (!n)
		return;
	for (size_t i = 0; i < n->child_count; i++)
		free_node_recursive(n->children[i]);
	if (n->children)
		free(n->children);
	if (n->type == NODE_FILE && n->content)
		free(n->content);
	free(n);
}

static int
serialize_node_text(FILE *f, node_t *n)
{
	if (!f || !n)
		return -1;

	if (fprintf(f, "NODE\n") < 0)
		return -1;
	if (fprintf(f, "NAME:%s\n", n->name) < 0)
		return -1;
	if (fprintf(f, "TYPE:%u\n", (unsigned) n->type) < 0)
		return -1;
	if (fprintf(f, "MODE:%o\n", (unsigned) n->mode) < 0)
		return -1;
	if (fprintf(f, "SIZE:%zu\n", n->size) < 0)
		return -1;
	if (fprintf(f, "ATIME:%lld\n", (long long) n->atime) < 0)
		return -1;
	if (fprintf(f, "MTIME:%lld\n", (long long) n->mtime) < 0)
		return -1;


	if (fprintf(f, "CONTENT_LEN:%zu\n", n->size) < 0)
		return -1;
	if (n->size > 0) {
		size_t written = fwrite(n->content, 1, n->size, f);
		if (written != n->size)
			return -1;
	}

	if (fprintf(f, "\n") < 0)
		return -1;


	if (fprintf(f, "CHILDCOUNT:%u\n", (unsigned) n->child_count) < 0)
		return -1;
	for (size_t i = 0; i < n->child_count; i++) {
		if (serialize_node_text(f, n->children[i]) != 0)
			return -1;
	}

	return 0;
}

static int
read_line(FILE *f, char *buf, size_t bufsz)
{
	if (!fgets(buf, (int) bufsz, f))
		return -1;
	size_t len = strlen(buf);
	if (len > 0 && buf[len - 1] == '\n')
		buf[len - 1] = '\0';
	return 0;
}

static char *
get_value_after_colon(char *buf)
{
	char *p = strchr(buf, ':');
	if (!p)
		return NULL;
	return p + 1;
}

static node_t *
deserialize_node_text(FILE *f, node_t *parent)
{
	char line[512];


	if (read_line(f, line, sizeof(line)) != 0)
		return NULL;
	if (strcmp(line, "NODE") != 0)
		return NULL;

	node_t *n = calloc(1, sizeof(node_t));
	if (!n)
		return NULL;


	if (read_line(f, line, sizeof(line)) != 0)
		goto fail;
	char *val = get_value_after_colon(line);
	if (!val)
		goto fail;
	strncpy(n->name, val, sizeof(n->name) - 1);

	fprintf(stderr, "[DES] read node name='%s'\n", n->name);

	if (read_line(f, line, sizeof(line)) != 0)
		goto fail;
	val = get_value_after_colon(line);
	if (!val)
		goto fail;
	n->type = (node_type_t) atoi(val);


	if (read_line(f, line, sizeof(line)) != 0)
		goto fail;
	val = get_value_after_colon(line);
	if (!val)
		goto fail;
	n->mode = (mode_t) strtol(val, NULL, 8);


	if (read_line(f, line, sizeof(line)) != 0)
		goto fail;
	val = get_value_after_colon(line);
	if (!val)
		goto fail;
	n->size = (size_t) strtoull(val, NULL, 10);


	if (read_line(f, line, sizeof(line)) != 0)
		goto fail;
	val = get_value_after_colon(line);
	if (!val)
		goto fail;
	n->atime = (time_t) strtoll(val, NULL, 10);


	if (read_line(f, line, sizeof(line)) != 0)
		goto fail;
	val = get_value_after_colon(line);
	if (!val)
		goto fail;
	n->mtime = (time_t) strtoll(val, NULL, 10);


	if (read_line(f, line, sizeof(line)) != 0)
		goto fail;
	val = get_value_after_colon(line);
	if (!val)
		goto fail;
	size_t content_len = (size_t) strtoull(val, NULL, 10);

	if (content_len > 0) {
		n->content = malloc(content_len);
		if (!n->content)
			goto fail;
		size_t r = fread(n->content, 1, content_len, f);
		if (r != content_len)
			goto fail;
		n->size = content_len;
	} else {
		n->content = NULL;
		n->size = 0;
	}

	int c = fgetc(f);
	if (c == EOF)
		goto fail;
	if (c != '\n') {
		ungetc(c, f);
	}

	if (read_line(f, line, sizeof(line)) != 0)
		goto fail;
	val = get_value_after_colon(line);
	if (!val)
		goto fail;
	unsigned childcount = (unsigned) atoi(val);
	n->child_count = childcount;
	if (childcount > 0) {
		n->children = malloc(sizeof(node_t *) * childcount);
		if (!n->children)
			goto fail;
		for (unsigned i = 0; i < childcount; i++) {
			node_t *child = deserialize_node_text(f, n);
			if (!child)
				goto fail;
			n->children[i] = child;
		}
	} else {
		n->children = NULL;
	}

	n->parent = parent;
	return n;

fail:
	if (n) {
		if (n->content)
			free(n->content);
		if (n->children)
			free(n->children);
		free(n);
	}
	return NULL;
}

int
fs_save(fs_t *fs, const char *path)
{
	if (!fs || !path) {
		errno = EINVAL;
		return -1;
	}
	FILE *f = fopen(path, "wb");
	if (!f) {
		perror("fs_save fopen");
		return -1;
	}

	if (fprintf(f, "FISOPFS-TXT\n") < 0) {
		fclose(f);
		return -1;
	}
	if (fprintf(f, "VERSION:1\n") < 0) {
		fclose(f);
		return -1;
	}

	if (serialize_node_text(f, fs->root) != 0) {
		fclose(f);
		fprintf(stderr, "[fs_save] error serializing nodes\n");
		return -1;
	}

	fflush(f);
	fclose(f);
	return 0;
}

int
fs_load(fs_t *fs, const char *path)
{
	if (!fs || !path) {
		errno = EINVAL;
		return -1;
	}

	FILE *f = fopen(path, "rb");
	if (!f) {
		return -1;
	}

	char line[128];
	if (read_line(f, line, sizeof(line)) != 0) {
		fclose(f);
		return -1;
	}
	if (strcmp(line, "FISOPFS-TXT") != 0) {
		fclose(f);
		return -1;
	}
	if (read_line(f, line, sizeof(line)) != 0) {
		fclose(f);
		return -1;
	}

	if (fs->root) {
		free_node_recursive(fs->root);
		fs->root = NULL;
	}

	node_t *root = deserialize_node_text(f, NULL);
	if (!root) {
		fclose(f);
		return -1;
	}

	fs->root = root;
	fclose(f);
	return 0;
}
