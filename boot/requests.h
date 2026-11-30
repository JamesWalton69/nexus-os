#ifndef BOOT_REQUESTS_H
#define BOOT_REQUESTS_H

#include "limine.h"

extern struct limine_bootloader_info_request bootloader_info_request;
extern struct limine_hhdm_request hhdm_request;
extern struct limine_memmap_request memmap_request;
extern struct limine_module_request module_request;
extern struct limine_rsdp_request rsdp_request;
extern struct limine_executable_address_request executable_address_request;

#endif
