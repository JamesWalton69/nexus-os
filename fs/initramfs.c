#include "initramfs.h"
#include "vfs.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "heap.h"
#include "limine.h"
#include "vmm.h"

extern struct limine_module_response *module_response;

/* ---------------- TAR (ustar) reader ---------------- */

typedef struct {
    char name[100];
    char mode[8];
    char uid[8];
    char gid[8];
    char size[12];
    char mtime[12];
    char chksum[8];
    char typeflag;
    char linkname[100];
    char magic[6];
    char version[2];
    char uname[32];
    char gname[32];
    char devmajor[8];
    char devminor[8];
    char prefix[155];
    char pad[12];
} __attribute__((packed)) tar_header_t;

static uint64_t tar_octal(const char *s, size_t n) {
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] >= '0' && s[i] <= '7') v = (v << 3) | (s[i] - '0');
    }
    return v;
}

static int tar_node_read(vfs_node_t *node, uint64_t offset, void *buf, uint64_t len) {
    if (offset >= node->size) return 0;
    uint64_t avail = node->size - offset;
    if (len > avail) len = avail;
    memcpy(buf, (const char *)node->data + offset, len);
    return (int)len;
}

static void tar_parse(const uint8_t *base, uint64_t total) {
    uint64_t off = 0;
    vfs_node_t *rootdir = vfs_get_root();

    while (off + 512 <= total) {
        const tar_header_t *hdr = (const tar_header_t *)(base + off);
        if (hdr->name[0] == 0) break;

        if (memcmp(hdr->magic, "ustar", 5) != 0) {
            serial_printf("[initrd] not a tar archive (magic=%c%c%c%c%c)\n",
                          hdr->magic[0], hdr->magic[1], hdr->magic[2],
                          hdr->magic[3], hdr->magic[4]);
            return;
        }

        uint64_t size = tar_octal(hdr->size, 12);
        char type = hdr->typeflag;
        uint64_t data_off = off + 512;

        /* strip leading ./ */
        const char *name = hdr->name;
        if (name[0] == '.' && name[1] == '/') name += 2;

        if (type == '0' || type == '\0' || type == ' ') {
            vfs_node_t *node = kcalloc(1, sizeof(vfs_node_t));
            if (!node) return;
            strlcpy(node->name, name, sizeof(node->name));
            node->flags = VFS_FILE;
            node->size = size;
            node->data = (void *)(base + data_off);
            node->read = tar_node_read;
            node->mtime = tar_octal(hdr->mtime, 12);
            vfs_add_child(rootdir, node);
            serial_printf("[initrd] file /%s (%llu bytes)\n", name, size);
        } else if (type == '5') {
            vfs_node_t *node = kcalloc(1, sizeof(vfs_node_t));
            if (!node) return;
            strlcpy(node->name, name, sizeof(node->name));
            node->flags = VFS_DIR;
            node->mtime = tar_octal(hdr->mtime, 12);
            vfs_add_child(rootdir, node);
            serial_printf("[initrd] dir /%s\n", name);
        }

        off = data_off + ALIGN_UP(size, 512);
    }
}

void fs_initramfs_init(void) {
    if (!module_response || module_response->module_count == 0) return;
    struct limine_file *mod = module_response->modules[0];
    uint8_t *base = (uint8_t *)(uint64_t)mod->address;
    /* Limine may return the module address in the higher half */
    if ((uint64_t)base < hhdm_offset) base = (uint8_t *)((uint64_t)base + hhdm_offset);
    serial_printf("[initrd] parsing module %s (%llu bytes @ %p)\n",
                  mod->path, mod->size, (void *)base);
    tar_parse(base, mod->size);
}
