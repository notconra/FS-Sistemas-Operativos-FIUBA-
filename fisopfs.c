#define FUSE_USE_VERSION 31
#define _GNU_SOURCE
#define _XOPEN_SOURCE 700
#define _FILE_OFFSET_BITS 64

#include <fuse.h>
#include <stdio.h>
#include <string.h>
#include "fs.h"
#include <stdlib.h>
#include <errno.h>
#include <limits.h>

static fs_t fs;
static char *persist_path = NULL;

static int
fisopfs_utimens(const char *path, const struct timespec tv[2])
{
	node_t *n = fs_find_node(&fs, path);
	if (!n)
		return -ENOENT;

	n->atime = tv[0].tv_sec;
	n->mtime = tv[1].tv_sec;

	return 0;
}


static int
fisopfs_getattr(const char *path, struct stat *st)
{
	return fs_getattr(&fs, path, st);
}

static int
fisopfs_readdir(const char *path,
                void *buffer,
                fuse_fill_dir_t filler,
                off_t offset,
                struct fuse_file_info *fi)
{
	return fs_readdir(&fs, path, buffer, filler);
}

static void *
fisopfs_init(struct fuse_conn_info *conn)
{
	if (persist_path) {
		if (fs_load(&fs, persist_path) == 0) {
			printf("[INIT] Filesystem cargado desde: %s\n",
			       persist_path);
			return &fs;
		} else {
			printf("[INIT] No se pudo cargar %s (posible que no "
			       "exista). Se crea FS vacío.\n",
			       persist_path);
		}
	} else {
		printf("[INIT] persist_path NULL: se crea FS por defecto en "
		       "memoria.\n");
	}

	fs_init(&fs);

	if (fs.root && fs.root->child_count == 0) {
		node_t *file = malloc(sizeof(node_t));
		memset(file, 0, sizeof(node_t));
		strcpy(file->name, "fisop");
		file->type = NODE_FILE;
		file->mode = S_IFREG | 0644;
		file->size = 13;
		file->content = strdup("hola fisopfs!\n");
		file->parent = fs.root;

		fs.root->children = malloc(sizeof(node_t *));
		fs.root->children[0] = file;
		fs.root->child_count = 1;
	}

	return &fs;
}


static void
fisopfs_destroy(void *userdata)
{
	if (persist_path) {
		printf("[DESTROY] Guardando filesystem en: %s\n", persist_path);
		if (fs_save(&fs, persist_path) != 0) {
			fprintf(stderr,
			        "[DESTROY] Error guardando filesystem en %s\n",
			        persist_path);
		}
	} else {
		fprintf(stderr, "[DESTROY] persist_path es NULL, no se guarda\n");
	}
}


static int
fisopfs_read(const char *path,
             char *buf,
             size_t size,
             off_t offset,
             struct fuse_file_info *fi)
{
	return fs_read(&fs, path, buf, size, offset);
}

static int
fisopfs_create(const char *path, mode_t mode, struct fuse_file_info *fi)
{
	return fs_create(&fs, path, mode);
}

static int
fisopfs_write(const char *path,
              const char *buf,
              size_t size,
              off_t offset,
              struct fuse_file_info *fi)
{
	return fs_write(&fs, path, buf, size, offset);
}

static int
fisopfs_mkdir(const char *path, mode_t mode)
{
	return fs_mkdir(&fs, path, mode);
}

static int
fisopfs_rmdir(const char *path)
{
	return fs_rmdir(&fs, path);
}

static int
fisopfs_unlink(const char *path)
{
	return fs_unlink(&fs, path);
}

int
fisopfs_open(const char *path, struct fuse_file_info *fi)
{
	node_t *n = fs_find_node(&fs, path);
	if (!n)
		return -ENOENT;
	if (n->type != NODE_FILE)
		return -EISDIR;
	return 0;
}


int
fisopfs_truncate(const char *path, off_t size)
{
	node_t *n = fs_find_node(&fs, path);
	if (!n)
		return -ENOENT;

	if (n->type != NODE_FILE)
		return -EISDIR;

	if (size == 0) {
		free(n->content);
		n->content = NULL;
		n->size = 0;
	} else {
		char *newc = realloc(n->content, size);
		if (!newc)
			return -ENOMEM;

		if (size > n->size)
			memset(newc + n->size, 0, size - n->size);
		n->content = newc;
		n->size = size;
	}
	n->mtime = time(NULL);
	return 0;
}


static int
fisopfs_flush(const char *path, struct fuse_file_info *fi)
{
	if (persist_path) {
		printf("[FLUSH] Guardando filesystem en: %s\n", persist_path);
		if (fs_save(&fs, persist_path) != 0) {
			fprintf(stderr,
			        "[FLUSH] Error guardando filesystem en %s\n",
			        persist_path);
			return -EIO;
		}
	}
	return 0;
}

static struct fuse_operations operations = {
	.getattr = fisopfs_getattr,
	.readdir = fisopfs_readdir,
	.init = fisopfs_init,
	.destroy = fisopfs_destroy,
	.flush = fisopfs_flush,
	.read = fisopfs_read,
	.create = fisopfs_create,
	.write = fisopfs_write,
	.utimens = fisopfs_utimens,
	.mkdir = fisopfs_mkdir,
	.rmdir = fisopfs_rmdir,
	.unlink = fisopfs_unlink,
	.open = fisopfs_open,
	.truncate = fisopfs_truncate,
};

int
main(int argc, char *argv[])
{
	char *fuse_argv[argc];
	int fuse_argc = 0;

	for (int i = 0; i < argc; i++) {
		if (i == 0) {
			fuse_argv[fuse_argc++] = argv[i];
			continue;
		}
		if (strncmp(argv[i], "--filedisk", 10) == 0) {
			char *eq = strchr(argv[i], '=');
			if (eq) {
				persist_path = strdup(eq + 1);
			} else if (i + 1 < argc) {
				persist_path = strdup(argv[i + 1]);
				i++;
			}
			continue;
		}

		fuse_argv[fuse_argc++] = argv[i];
	}

	if (!persist_path) {
		persist_path = strdup("default.fisopfs");
		printf("[WARN] Usando archivo por defecto: %s\n", persist_path);
	}

	fuse_argv[fuse_argc] = NULL;

	return fuse_main(fuse_argc, fuse_argv, &operations, &fs);
}
