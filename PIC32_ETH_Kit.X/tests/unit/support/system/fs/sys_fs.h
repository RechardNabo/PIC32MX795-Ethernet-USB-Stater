/*
 * Host-test stub for system/fs/sys_fs.h — mirrors the real Harmony API
 * surface used by usb_storage.c / dashboard.c (names and semantics kept
 * identical so tests exercise the same comparisons the firmware does).
 */
#ifndef SYS_FS_H
#define SYS_FS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum
{
    SYS_FS_RES_SUCCESS    =  0,
    SYS_FS_RES_FAILURE    = -1
} SYS_FS_RESULT;

typedef enum
{
    SYS_FS_ERROR_OK = 0,
    SYS_FS_ERROR_DISK_ERR,
    SYS_FS_ERROR_INT_ERR,
    SYS_FS_ERROR_NOT_READY,
    SYS_FS_ERROR_NO_FILE,
    SYS_FS_ERROR_NO_PATH,
    SYS_FS_ERROR_INVALID_NAME,
    SYS_FS_ERROR_DENIED,
    SYS_FS_ERROR_EXIST,
    SYS_FS_ERROR_INVALID_OBJECT,
    SYS_FS_ERROR_WRITE_PROTECTED,
    SYS_FS_ERROR_INVALID_DRIVE,
    SYS_FS_ERROR_NOT_ENABLED,
    SYS_FS_ERROR_NO_FILESYSTEM,
    SYS_FS_ERROR_FORMAT_ABORTED,
    SYS_FS_ERROR_TIMEOUT,
    SYS_FS_ERROR_LOCKED,
    SYS_FS_ERROR_NOT_ENOUGH_CORE,
    SYS_FS_ERROR_TOO_MANY_OPEN_FILES,
    SYS_FS_ERROR_INVALID_PARAMETER,
    SYS_FS_ERROR_NOT_ENOUGH_FREE_VOLUME,
    SYS_FS_ERROR_FS_NOT_SUPPORTED,
    SYS_FS_ERROR_FS_NOT_MATCH_WITH_VOLUME,
    SYS_FS_ERROR_NOT_SUPPORTED_IN_NATIVE_FS
} SYS_FS_ERROR;

typedef enum
{
    UNSUPPORTED_FS = 0,
    FAT,
    MPFS2,
    LITTLEFS
} SYS_FS_FILE_SYSTEM_TYPE;

void          SYS_FS_Tasks(void);
SYS_FS_RESULT SYS_FS_Mount(const char *devName,
                           const char *mountName,
                           SYS_FS_FILE_SYSTEM_TYPE filesystemtype,
                           unsigned long mountflags,
                           const void *data);
SYS_FS_RESULT SYS_FS_Unmount(const char *mountName);
SYS_FS_ERROR  SYS_FS_Error(void);

#endif /* SYS_FS_H */
