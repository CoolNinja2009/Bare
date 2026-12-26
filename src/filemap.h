/* filemap.h: a file as read-only memory (BareConfig.map_file). Only the pages that are read take memory. */
#ifndef BARE_FILEMAP_H
#define BARE_FILEMAP_H
#include <stddef.h>

const void *bare__file_map(const char *path, size_t *size);   /* UTF-8; NULL on failure */
void        bare__file_unmap(const void *data, size_t size);

#endif
