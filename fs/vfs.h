#ifndef FS_VFS_H
#define FS_VFS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define VFS_FILE     1
#define VFS_DIR      2
#define VFS_MAX_NAME 64
#define VFS_MAX_PATH  256

typedef struct vfs_node vfs_node_t;

typedef int (*vfs_read_fn)(vfs_node_t *node, uint64_t offset, void *buf, uint64_t len);
typedef int (*vfs_write_fn)(vfs_node_t *node, uint64_t offset, const void *buf, uint64_t len);
typedef int (*vfs_resize_fn)(vfs_node_t *node, uint64_t new_size);

struct vfs_node {
    char name[VFS_MAX_NAME];
    uint32_t flags;
    uint32_t mode;
    uint64_t size;
    uint64_t mtime;
    void *data;               /* driver private */

    vfs_read_fn read;
    vfs_write_fn write;
    vfs_resize_fn resize;

    vfs_node_t *parent;
    vfs_node_t *children;     /* first child (dirs) */
    vfs_node_t *next;         /* sibling */
};

void vfs_init(void);
vfs_node_t *vfs_get_root(void);
vfs_node_t *vfs_lookup(const char *path);
vfs_node_t *vfs_lookup_child(vfs_node_t *dir, const char *name);
int vfs_read(vfs_node_t *node, uint64_t offset, void *buf, uint64_t len);
int vfs_write(vfs_node_t *node, uint64_t offset, const void *buf, uint64_t len);
int vfs_mkfile(vfs_node_t *dir, const char *name);
int vfs_create_file(const char *path);
int vfs_mkdir(vfs_node_t *dir, const char *name);
int vfs_unlink(vfs_node_t *dir, const char *name);
void vfs_add_child(vfs_node_t *dir, vfs_node_t *child);
bool vfs_is_dir(vfs_node_t *node);
void vfs_fill_uptime(char *buf, size_t n);

#endif
