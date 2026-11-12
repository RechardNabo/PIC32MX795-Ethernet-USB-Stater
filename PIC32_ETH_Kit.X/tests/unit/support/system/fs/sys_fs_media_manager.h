/*
 * Host-test stub for system/fs/sys_fs_media_manager.h — the two APIs
 * usb_storage.c uses, with geometry structs matching system_media.h.
 */
#ifndef SYS_FS_MEDIA_MANAGER_H
#define SYS_FS_MEDIA_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
    uint32_t blockSize;
    uint32_t numBlocks;
} SYS_MEDIA_REGION_GEOMETRY;

typedef enum
{
    SYS_MEDIA_PROPERTY_NONE = 0
} SYS_MEDIA_PROPERTY;

typedef struct
{
    SYS_MEDIA_PROPERTY mediaProperty;
    uint32_t numReadRegions;
    uint32_t numWriteRegions;
    uint32_t numEraseRegions;
    SYS_MEDIA_REGION_GEOMETRY *geometryTable;
} SYS_MEDIA_GEOMETRY;

typedef SYS_MEDIA_GEOMETRY SYS_FS_MEDIA_GEOMETRY;

bool                  SYS_FS_MEDIA_MANAGER_MediaStatusGet(const char *volumeName);
SYS_FS_MEDIA_GEOMETRY *SYS_FS_MEDIA_MANAGER_GetMediaGeometry(uint16_t diskNum);

#endif /* SYS_FS_MEDIA_MANAGER_H */
