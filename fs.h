#ifndef FS_H
#define FS_H
#define FUSE_USE_VERSION 31

#include <sys/types.h>
#include <sys/stat.h>
#include <time.h>
#include <stddef.h>
#include <stdlib.h>

typedef enum { NODE_FILE, NODE_DIR } node_type_t;

typedef struct node {
	char name[256];
	node_type_t type;
	mode_t mode;
	size_t size;
	char *content;
	struct node *parent;
	struct node **children;
	size_t child_count;

	time_t atime;
	time_t mtime;
} node_t;

typedef struct {
	node_t *root;
} fs_t;


void fs_init(fs_t *fs);
void node_remove(node_t *n);
node_t *fs_find_node(fs_t *fs, const char *path);
int fs_getattr(fs_t *fs, const char *path, struct stat *st);
int fs_readdir(fs_t *fs, const char *path, void *buffer, fuse_fill_dir_t filler);
int fs_read(fs_t *fs, const char *path, char *buf, size_t size, off_t offset);
int fs_write(fs_t *fs, const char *path, const char *buf, size_t size, off_t offset);
int fs_create(fs_t *fs, const char *path, mode_t mode);
int fs_unlink(fs_t *fs, const char *path);
int fs_mkdir(fs_t *fs, const char *path, mode_t mode);
int fs_rmdir(fs_t *fs, const char *path);
void fs_destroy(fs_t *fs);

int fs_save(fs_t *fs, const char *path);
int fs_load(fs_t *fs, const char *path);
void serialize_node(FILE *f, node_t *n);
node_t *deserialize_node(FILE *f, node_t *parent);
#endif