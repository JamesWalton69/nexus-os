#include "vfs.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "heap.h"

extern uint64_t timer_uptime_ms(void);

static vfs_node_t *root = NULL;

static char pathbuf[VFS_MAX_PATH];

void vfs_init(void) {
    root = kcalloc(1, sizeof(vfs_node_t));
    if (!root) PANIC("vfs: no memory for root");
    strcpy(root->name, "/");
    root->flags = VFS_DIR;
    root->mode = 1; /* tmpfs-capable root */
    root->parent = NULL;
    serial_printf("[vfs] root initialized\n");
}

/* ---------------- memory-backed (tmpfs) file backend ---------------- */

static int tmp_read(vfs_node_t *node, uint64_t offset, void *buf, uint64_t len) {
    if (!node->data || offset >= node->size) return 0;
    uint64_t avail = node->size - offset;
    if (len > avail) len = avail;
    memcpy(buf, (const char *)node->data + offset, len);
    return (int)len;
}

static int tmp_write(vfs_node_t *node, uint64_t offset, const void *buf, uint64_t len) {
    uint64_t need = offset + len;
    if (need > node->size) {
        char *nb = krealloc(node->data, need);
        if (!nb) return -1;
        node->data = nb;
        memset((char *)node->data + node->size, 0, need - node->size);
        node->size = need;
    }
    memcpy((char *)node->data + offset, buf, len);
    node->mtime = timer_uptime_ms();
    return (int)len;
}

static int tmp_resize(vfs_node_t *node, uint64_t new_size) {
    if (new_size == 0) {
        kfree(node->data);
        node->data = NULL;
        node->size = 0;
        return 0;
    }
    char *nb = krealloc(node->data, new_size);
    if (!nb) return -1;
    if (new_size > node->size) memset(nb + node->size, 0, new_size - node->size);
    node->data = nb;
    node->size = new_size;
    return 0;
}

int vfs_create_file(const char *path) {
    if (!path || path[0] != '/') return -1;
    char buf[VFS_MAX_PATH];
    strlcpy(buf, path, sizeof(buf));
    char *slash = strrchr(buf, '/');
    if (!slash || slash == buf) return -1;
    *slash = 0;
    vfs_node_t *dir = vfs_lookup(buf);
    if (!dir || !(dir->flags & VFS_DIR) || !dir->mode) return -1;
    const char *name = slash + 1;
    if (!*name) return -1;
    if (vfs_lookup_child(dir, name)) return -1;

    vfs_node_t *node = kcalloc(1, sizeof(vfs_node_t));
    if (!node) return -1;
    strlcpy(node->name, name, sizeof(node->name));
    node->flags = VFS_FILE;
    node->mode = 1;
    node->read = tmp_read;
    node->write = tmp_write;
    node->resize = tmp_resize;
    node->data = NULL;
    node->size = 0;
    node->mtime = timer_uptime_ms();
    vfs_add_child(dir, node);
    return 0;
}

vfs_node_t *vfs_get_root(void) { return root; }

void vfs_add_child(vfs_node_t *dir, vfs_node_t *child) {
    if (!dir || !child) return;
    child->parent = dir;
    child->next = dir->children;
    dir->children = child;
}

vfs_node_t *vfs_lookup_child(vfs_node_t *dir, const char *name) {
    if (!dir) return NULL;
    for (vfs_node_t *c = dir->children; c; c = c->next) {
        if (strcmp(c->name, name) == 0) return c;
    }
    /* absolute path fallthrough */
    if (name[0] == '/') return vfs_lookup(name);
    return NULL;
}

vfs_node_t *vfs_lookup(const char *path) {
    if (!path || !root) return NULL;
    if (strcmp(path, "/") == 0) return root;
    if (path[0] == '/') path++;
    vfs_node_t *cur = root;
    while (*path) {
        const char *slash = strchr(path, '/');
        size_t n = slash ? (size_t)(slash - path) : strlen(path);
        if (n >= VFS_MAX_NAME) return NULL;
        memcpy(pathbuf, path, n);
        pathbuf[n] = 0;
        cur = vfs_lookup_child(cur, pathbuf);
        if (!cur) return NULL;
        if (!slash) return cur;
        path = slash + 1;
    }
    return cur;
}

int vfs_read(vfs_node_t *node, uint64_t offset, void *buf, uint64_t len) {
    if (!node || !node->read) return -1;
    return node->read(node, offset, buf, len);
}

int vfs_write(vfs_node_t *node, uint64_t offset, const void *buf, uint64_t len) {
    if (!node || !node->write) return -1;
    return node->write(node, offset, buf, len);
}

int vfs_mkfile(vfs_node_t *dir, const char *name) {
    if (!dir || !(dir->flags & VFS_DIR)) return -1;
    if (vfs_lookup_child(dir, name)) return -1;
    if (!dir->resize) return -1; /* tmpfs-backed only */
    return dir->resize(dir, 0);   /* creates child via fs-specific hook */
}

int vfs_mkdir(vfs_node_t *dir, const char *name) {
    (void)dir; (void)name;
    return -1; /* dirs supported via tarfs only for now */
}

int vfs_unlink(vfs_node_t *dir, const char *name) {
    vfs_node_t *node = vfs_lookup_child(dir, name);
    if (!node || !node->write) return -1;
    /* remove from parent list */
    vfs_node_t **pp = &dir->children;
    while (*pp) {
        if (*pp == node) { *pp = node->next; break; }
        pp = &(*pp)->next;
    }
    /* free underlying storage: for tmpfs, resize to 0 frees buffer */
    if (node->resize) node->resize(node, 0);
    kfree(node);
    return 0;
}

bool vfs_is_dir(vfs_node_t *node) {
    return node && (node->flags & VFS_DIR);
}
