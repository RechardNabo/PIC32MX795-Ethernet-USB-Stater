#ifndef USB_STORAGE_H
#define USB_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define USB_STORAGE_DEVICE_NAME "/dev/sda1"
#define USB_STORAGE_MOUNT_PATH  "/mnt/usb"
#define USB_STORAGE_PATH_MAX    96U

typedef enum
{
    USB_STORAGE_STATUS_STARTING = 0,
    USB_STORAGE_STATUS_NO_MEDIA,
    USB_STORAGE_STATUS_MOUNTING,
    USB_STORAGE_STATUS_MOUNTED,
    USB_STORAGE_STATUS_UNFORMATTED,
    USB_STORAGE_STATUS_UNSUPPORTED,
    USB_STORAGE_STATUS_ERROR
} USB_STORAGE_STATUS;

/* One entry of a directory listing (LFN names, up to 63 chars + NUL). */
typedef struct
{
    char     name[64];
    uint32_t size;
    bool     isDir;
} USB_STORAGE_DIR_ENTRY;

bool USBStorage_Initialize(void);
void USBStorage_Tasks(void);
bool USBStorage_IsMounted(void);
USB_STORAGE_STATUS USBStorage_StatusGet(void);
const char *USBStorage_StatusString(void);

/* Reads a bounded file path relative to the USB volume root. */
bool USBStorage_ReadFile(const char *relativePath,
                         void *buffer,
                         size_t bufferSize,
                         size_t *bytesRead);

/* Total volume capacity in KiB (from the media geometry). false if not mounted. */
bool USBStorage_GetCapacityKB(uint32_t *totalKB);

/* Lists a directory relative to the USB volume root ("" = root). Returns the
   number of entries written, or (size_t)-1 on error. Bounded by maxEntries. */
size_t USBStorage_ListDir(const char *relativePath,
                          USB_STORAGE_DIR_ENTRY *entries,
                          size_t maxEntries);

/* SYS_FS_ERROR code from the last directory read (0 = clean end-of-dir). */
int USBStorage_LastDirError(void);

/* FRESULT code from the last file open/read (-1 = none recorded). */
int USBStorage_LastFileError(void);

/* Debug probe: exercises one FatFs step per stage (0=geometry, 1=opendir,
   2=readdir) and returns a JSON fragment in jsonOut. 0 ok, -1 not mounted. */
int USBStorage_DebugProbe(int stage, char *jsonOut, size_t jsonSize);

#ifdef UNIT_TEST_HOST
/* Host-test builds only: reset module state between unit tests. */
void USBStorage_TestReset(void);
#endif

#endif
