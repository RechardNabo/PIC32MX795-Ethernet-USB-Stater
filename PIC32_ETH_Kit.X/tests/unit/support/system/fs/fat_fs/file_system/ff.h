/*
 * Host-test stub for FatFs ff.h — minimal surface used by usb_storage.c.
 * LFN is enabled in the firmware build (FF_USE_LFN=1, FF_MAX_LFN=255),
 * so FILINFO.fname is sized [256] here to match the real layout.
 * All f_* functions are implemented by the mock layer in
 * tests/support/test_harmony_mocks.c.
 */
#ifndef FF_H
#define FF_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef char TCHAR;
typedef uint32_t UINT;
typedef uint16_t WORD;
typedef uint32_t DWORD;
typedef uint32_t FSIZE_t;   /* LFN on, exFAT off -> 32-bit in firmware too */
typedef uint8_t BYTE;

typedef enum
{
    FR_OK = 0,
    FR_DISK_ERR,
    FR_INT_ERR,
    FR_NOT_READY,
    FR_NO_FILE,
    FR_NO_PATH,
    FR_INVALID_NAME,
    FR_DENIED,
    FR_EXIST,
    FR_INVALID_OBJECT,
    FR_WRITE_PROTECTED,
    FR_INVALID_DRIVE,
    FR_NOT_ENABLED,
    FR_NO_FILESYSTEM,
    FR_MKFS_ABORTED,
    FR_TIMEOUT,
    FR_LOCKED,
    FR_NOT_ENOUGH_CORE,
    FR_TOO_MANY_OPEN_FILES,
    FR_INVALID_PARAMETER
} FRESULT;

#define FA_READ          0x01U
#define FA_WRITE         0x02U
#define FA_CREATE_ALWAYS 0x08U
#define AM_DIR           0x10U

/* Opaque-but-complete objects: sizes are arbitrary on host; the mock
   layer treats them as tokens. */
typedef struct { uint32_t tag; uint8_t pad[64]; } FIL;
typedef struct { uint32_t tag; uint8_t pad[64]; } DIR;

/* FATFS: only the fields usb_storage.c's free-space query reads are
   modelled; the rest is padding (the mock fills what it needs). */
typedef struct
{
    DWORD  n_fatent;   /* clusters + 2 */
    WORD   csize;      /* cluster size [sectors] */
    WORD   ssize;      /* sector size [bytes] */
    BYTE   pad[116];
} FATFS;

typedef struct
{
    FSIZE_t fsize;
    BYTE    fattrib;
    TCHAR   fname[256];
} FILINFO;

FRESULT f_open (FIL *fp, const TCHAR *path, BYTE mode);
FRESULT f_read (FIL *fp, void *buff, UINT btr, UINT *br);
FRESULT f_write(FIL *fp, const void *buff, UINT btw, UINT *bw);
FRESULT f_close(FIL *fp);
FRESULT f_unlink(const TCHAR *path);
FRESULT f_opendir (DIR *dp, const TCHAR *path);
FRESULT f_readdir(DIR *dp, FILINFO *fno);
FRESULT f_closedir(DIR *dp);
FRESULT f_getfree (const TCHAR *path, DWORD *nclst, FATFS **fatfs);

#ifdef __cplusplus
}
#endif

#endif /* FF_H */
