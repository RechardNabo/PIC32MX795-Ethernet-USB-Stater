#include "usb_storage.h"

#include <stdio.h>
#include <string.h>

#include "definitions.h"
#include "main.h"
#include "system/fs/sys_fs.h"
#include "system/fs/sys_fs_media_manager.h"
#include "system/fs/fat_fs/file_system/ff.h"
#include "system/fs/fat_fs/hardware_access/diskio.h"
#include "usb/usb_host_scsi.h"

#define USB_STORAGE_MOUNT_RETRY_MS  1000U

static USB_STORAGE_STATUS g_storageStatus = USB_STORAGE_STATUS_STARTING;
static uint32_t g_lastMountAttemptMs = 0U;
static bool g_busEnabled = false;
static bool g_scsiReady = false;
static bool g_mounted = false;
static int g_lastDirError = 0;
static int g_lastFileError = 0;

/* Streaming write session (single active writer; FIL is static to keep
   the deep HTTP/TCPIP call chain off the stack). */
static FIL  g_upFile;
static bool g_upActive = false;
static int  g_upError  = 0;

static USB_HOST_EVENT_RESPONSE USBStorage_HostEventHandler(
    USB_HOST_EVENT event,
    void *eventData,
    uintptr_t context)
{
    (void)eventData;
    (void)context;

    if (event == USB_HOST_EVENT_DEVICE_DETACHED)
    {
        g_scsiReady = false;
        if (!g_mounted)
        {
            g_storageStatus = USB_STORAGE_STATUS_NO_MEDIA;
        }
    }
    else if (event == USB_HOST_EVENT_DEVICE_UNSUPPORTED)
    {
        g_storageStatus = USB_STORAGE_STATUS_UNSUPPORTED;
    }
    else if ((event == USB_HOST_EVENT_DEVICE_REJECTED_INSUFFICIENT_POWER) ||
             (event == USB_HOST_EVENT_PORT_OVERCURRENT_DETECTED))
    {
        g_storageStatus = USB_STORAGE_STATUS_ERROR;
    }

    return USB_HOST_EVENT_RESPONSE_NONE;
}

static void USBStorage_ScsiAttachHandler(USB_HOST_SCSI_OBJ scsiObject,
                                         uintptr_t context)
{
    (void)scsiObject;
    (void)context;
    g_scsiReady = true;
    g_storageStatus = USB_STORAGE_STATUS_MOUNTING;
}

bool USBStorage_Initialize(void)
{
    if ((sysObj.usbHostObject0 == SYS_MODULE_OBJ_INVALID) ||
        (sysObj.drvUSBFSObject == SYS_MODULE_OBJ_INVALID))
    {
        g_storageStatus = USB_STORAGE_STATUS_ERROR;
        return false;
    }

    if (USB_HOST_EventHandlerSet(USBStorage_HostEventHandler, 0U) !=
        USB_HOST_RESULT_SUCCESS)
    {
        g_storageStatus = USB_STORAGE_STATUS_ERROR;
        return false;
    }

    if (USB_HOST_SCSI_AttachEventHandlerSet(USBStorage_ScsiAttachHandler, 0U) !=
        USB_HOST_SCSI_RESULT_SUCCESS)
    {
        g_storageStatus = USB_STORAGE_STATUS_ERROR;
        return false;
    }

    if (USB_HOST_BusEnable(0U) != USB_HOST_RESULT_SUCCESS)
    {
        g_storageStatus = USB_STORAGE_STATUS_ERROR;
        return false;
    }

    g_busEnabled = true;
    g_storageStatus = USB_STORAGE_STATUS_NO_MEDIA;
    return true;
}

void USBStorage_Tasks(void)
{
    bool mediaPresent;

    SYS_FS_Tasks();

    if (!g_busEnabled)
    {
        return;
    }

    /* MediaStatusGet is only valid after the media manager has opened the
       SCSI media, read the first sector and allocated a volume. Before that
       it returns false even though the drive is enumerating, so it must not
       clear g_scsiReady. */
    mediaPresent = SYS_FS_MEDIA_MANAGER_MediaStatusGet(USB_STORAGE_DEVICE_NAME);

    if (g_mounted)
    {
        if (!mediaPresent)
        {
            if (g_upActive)
            {
                (void)f_close(&g_upFile);
                g_upActive = false;
                g_upError  = (int)FR_NOT_READY;
            }
            (void)SYS_FS_Unmount(USB_STORAGE_MOUNT_PATH);
            g_mounted = false;
            g_scsiReady = false;
            g_storageStatus = USB_STORAGE_STATUS_NO_MEDIA;
        }
        return;
    }

    if (!g_scsiReady)
    {
        if ((g_storageStatus != USB_STORAGE_STATUS_ERROR) &&
            (g_storageStatus != USB_STORAGE_STATUS_UNSUPPORTED))
        {
            g_storageStatus = USB_STORAGE_STATUS_NO_MEDIA;
        }
        return;
    }

    if ((Main_GetUptimeMs() - g_lastMountAttemptMs) < USB_STORAGE_MOUNT_RETRY_MS)
    {
        return;
    }
    g_lastMountAttemptMs = Main_GetUptimeMs();
    g_storageStatus = USB_STORAGE_STATUS_MOUNTING;

    if (SYS_FS_Mount(USB_STORAGE_DEVICE_NAME,
                     USB_STORAGE_MOUNT_PATH,
                     FAT,
                     0U,
                     NULL) == SYS_FS_RES_SUCCESS)
    {
        SYS_FS_ERROR fsError = SYS_FS_Error();
        if (fsError == SYS_FS_ERROR_NO_FILESYSTEM)
        {
            (void)SYS_FS_Unmount(USB_STORAGE_MOUNT_PATH);
            g_storageStatus = USB_STORAGE_STATUS_UNFORMATTED;
        }
        else
        {
            g_mounted = true;
            g_storageStatus = USB_STORAGE_STATUS_MOUNTED;
        }
    }
    else
    {
        SYS_FS_ERROR fsError = SYS_FS_Error();
        if ((fsError == SYS_FS_ERROR_FS_NOT_SUPPORTED) ||
            (fsError == SYS_FS_ERROR_FS_NOT_MATCH_WITH_VOLUME))
        {
            g_storageStatus = USB_STORAGE_STATUS_UNSUPPORTED;
        }
        else if ((fsError == SYS_FS_ERROR_INVALID_PARAMETER) ||
                 (fsError == SYS_FS_ERROR_INVALID_NAME) ||
                 (fsError == SYS_FS_ERROR_NOT_ENOUGH_FREE_VOLUME))
        {
            g_storageStatus = USB_STORAGE_STATUS_ERROR;
        }
        /* SYS_FS_ERROR_NOT_READY and transient disk errors keep MOUNTING and
           are retried on the next interval. */
    }
}

bool USBStorage_IsMounted(void)
{
    return g_mounted;
}

USB_STORAGE_STATUS USBStorage_StatusGet(void)
{
    return g_storageStatus;
}

const char *USBStorage_StatusString(void)
{
    switch (g_storageStatus)
    {
        case USB_STORAGE_STATUS_NO_MEDIA:
            return "no-media";
        case USB_STORAGE_STATUS_MOUNTING:
            return "mounting";
        case USB_STORAGE_STATUS_MOUNTED:
            return "mounted";
        case USB_STORAGE_STATUS_UNFORMATTED:
            return "unformatted";
        case USB_STORAGE_STATUS_UNSUPPORTED:
            return "unsupported";
        case USB_STORAGE_STATUS_ERROR:
            return "error";
        case USB_STORAGE_STATUS_STARTING:
        default:
            return "starting";
    }
}

static bool USBStorage_PathIsSafe(const char *path)
{
    size_t segmentStart = 0U;
    size_t i;

    if ((path == NULL) || (path[0] == '\0') || (path[0] == '/'))
    {
        return false;
    }

    for (i = 0U; ; i++)
    {
        char ch = path[i];

        if ((ch == '/') || (ch == '\0'))
        {
            size_t segmentLength = i - segmentStart;
            if ((segmentLength == 0U) ||
                ((segmentLength == 1U) && (path[segmentStart] == '.')) ||
                ((segmentLength == 2U) &&
                 (path[segmentStart] == '.') &&
                 (path[segmentStart + 1U] == '.')))
            {
                return false;
            }
            if (ch == '\0')
            {
                break;
            }
            segmentStart = i + 1U;
            continue;
        }

        /* Accept any printable ASCII: with LFN enabled, real filenames can
           contain characters far outside the old 8.3 whitelist (parentheses,
           '#', '&', ...). '/' is the segment separator handled above; '.'/'..'
           segments are already rejected, which is what actually prevents
           traversal. Non-printable bytes are still refused. */
        if (((unsigned char)ch < 0x20U) || ((unsigned char)ch > 0x7EU))
        {
            return false;
        }

        if (i >= USB_STORAGE_PATH_MAX)
        {
            return false;
        }
    }

    return true;
}

bool USBStorage_ReadFile(const char *relativePath,
                         void *buffer,
                         size_t bufferSize,
                         size_t *bytesRead)
{
    /* Same bypass as ListDir: SYS_FS paths are capped at ~13 chars
       (SYS_FS_FILE_NAME_LEN), which rejects any real subfolder path. Use
       FatFs directly on "0:/<path>"; FIL is static to keep the deep
       HTTP/TCPIP call chain off the stack. */
    static char fatPath[USB_STORAGE_PATH_MAX + 8U];
    static FIL fileObj;
    static UINT bytesGot;
    FRESULT fr;
    int pathLength;
    bool result;

    if (bytesRead != NULL)
    {
        *bytesRead = 0U;
    }

    if (!g_mounted || (buffer == NULL) || (bufferSize == 0U) ||
        (bytesRead == NULL) || !USBStorage_PathIsSafe(relativePath))
    {
        return false;
    }

    pathLength = snprintf(fatPath, sizeof(fatPath), "0:/%s", relativePath);
    if ((pathLength < 0) || ((size_t)pathLength >= sizeof(fatPath)))
    {
        return false;
    }

    fr = f_open(&fileObj, (const TCHAR *)fatPath, FA_READ);
    if (fr != FR_OK)
    {
        g_lastFileError = (int)fr;
        return false;
    }

    bytesGot = 0U;
    fr = f_read(&fileObj, buffer, (UINT)bufferSize, &bytesGot);
    result = (fr == FR_OK);
    if (result)
    {
        *bytesRead = (size_t)bytesGot;
    }

    (void)f_close(&fileObj);
    return result;
}

bool USBStorage_GetCapacityKB(uint32_t *totalKB)
{
    uint32_t sectors = 0U;

    if (!g_mounted || (totalKB == NULL))
    {
        return false;
    }

    /* Geometry query through the disk layer (media manager, non-blocking). */
    if (disk_ioctl(0U, GET_SECTOR_COUNT, &sectors) != RES_OK)
    {
        return false;
    }
    if (sectors == 0U)
    {
        return false;
    }

    /* Sectors are 512 B: KB = sectors / 2. Divide first to avoid uint32
       overflow on drives larger than ~4 GB. */
    *totalKB = sectors / 2U;
    return true;
}

bool USBStorage_GetFreeSpaceKB(uint32_t *freeKB, uint32_t *totalKB)
{
    FATFS *fs    = NULL;
    DWORD  nclst = 0U;

    if (!g_mounted || (freeKB == NULL) || (totalKB == NULL))
    {
        return false;
    }
    if ((f_getfree((const TCHAR *)"0:/", &nclst, &fs) != FR_OK) || (fs == NULL))
    {
        return false;
    }

    /* bytes/cluster = csize sectors * sector size. ffconf fixes
       FF_MAX_SS == FF_MIN_SS == 512 so FATFS has no ssize member and the
       sector size is the compile-time constant (same assumption
       USBStorage_GetCapacityKB makes for the disk geometry). */
    {
        uint32_t clusBytes = (uint32_t)fs->csize * 512U;
        uint32_t clusKB    = clusBytes / 1024U;
        uint32_t totalClus = (fs->n_fatent > 2U) ? (fs->n_fatent - 2U) : 0U;

        if (clusKB == 0U)
        {
            return false;
        }
        *freeKB  = nclst * clusKB;
        *totalKB = totalClus * clusKB;
    }
    return true;
}

size_t USBStorage_ListDir(const char *relativePath,
                          USB_STORAGE_DIR_ENTRY *entries,
                          size_t maxEntries)
{
    /* FatFs path: "0:/" + validated relative path. Bypass SYS_FS_DirRead:
       SYS_FS_FSTAT.fname is only 14 bytes but f_readdir writes up to
       FF_LFN_BUF+1 (256) bytes with LFN enabled -- a stack smash. Using
       FatFs directly gives us a correctly-sized FILINFO and true LFN names.
       Buffers are static: the HTTP handler runs deep in the TCP/IP call
       chain and FILINFO+DIR+path is ~450 bytes of stack we cannot spare. */
    static char fatPath[USB_STORAGE_PATH_MAX + 8U];
    static DIR dirObj;
    static FILINFO finfo;
    FRESULT fr;
    size_t count = 0U;
    size_t nameIndex;
    int pathLength;

    if (!g_mounted || (entries == NULL) || (maxEntries == 0U))
    {
        return (size_t)-1;
    }

    if ((relativePath != NULL) && (relativePath[0] != '\0'))
    {
        if (!USBStorage_PathIsSafe(relativePath))
        {
            return (size_t)-1;
        }
        pathLength = snprintf(fatPath, sizeof(fatPath), "0:/%s", relativePath);
    }
    else
    {
        pathLength = snprintf(fatPath, sizeof(fatPath), "0:/");
    }
    if ((pathLength < 0) || ((size_t)pathLength >= sizeof(fatPath)))
    {
        return (size_t)-1;
    }

    fr = f_opendir(&dirObj, (const TCHAR *)fatPath);
    if (fr != FR_OK)
    {
        g_lastDirError = (int)fr;
        return (size_t)-1;
    }

    for (;;)
    {
        if (count >= maxEntries)
        {
            break;
        }
        (void)memset(&finfo, 0, sizeof(finfo));

        fr = f_readdir(&dirObj, &finfo);
        if (fr != FR_OK)
        {
            /* Distinguish a hard read error from a clean end-of-directory:
               a failure here is reported via the last entry slot so the
               dashboard can show why the listing is short. */
            g_lastDirError = (int)fr;
            break;
        }
        if (finfo.fname[0] == '\0')
        {
            g_lastDirError = 0;  /* clean end of directory */
            break;  /* end of directory */
        }
        if (finfo.fname[0] == '.')
        {
            continue;  /* skip "." / ".." / dot entries */
        }

        for (nameIndex = 0U;
             (nameIndex < (sizeof(entries[count].name) - 1U)) &&
             (finfo.fname[nameIndex] != '\0');
             nameIndex++)
        {
            entries[count].name[nameIndex] = finfo.fname[nameIndex];
        }
        entries[count].name[nameIndex] = '\0';
        entries[count].size    = (uint32_t)finfo.fsize;
        entries[count].isDir   = ((finfo.fattrib & AM_DIR) != 0);
        count++;
    }

    (void)f_closedir(&dirObj);
    return count;
}

int USBStorage_LastDirError(void)
{
    return g_lastDirError;
}

int USBStorage_LastFileError(void)
{
    return g_lastFileError;
}

/* --------------------------------------------------------------------------
   Write path — streamed FAT writes for the dashboard upload endpoint.
   Single active writer (FIL is static to keep the deep HTTP/TCPIP call
   chain off the stack); WriteEnd must always run, even after an error,
   so the file object is never left open.
   -------------------------------------------------------------------------- */
bool USBStorage_WriteBegin(const char *relativePath)
{
    static char fatPath[USB_STORAGE_PATH_MAX + 8U];
    int pathLength;
    FRESULT fr;

    g_upActive = false;
    g_upError  = 0;

    if (!g_mounted || !USBStorage_PathIsSafe(relativePath))
    {
        g_upError = (int)FR_INVALID_NAME;
        return false;
    }

    pathLength = snprintf(fatPath, sizeof(fatPath), "0:/%s", relativePath);
    if ((pathLength < 0) || ((size_t)pathLength >= sizeof(fatPath)))
    {
        g_upError = (int)FR_INVALID_NAME;
        return false;
    }

    fr = f_open(&g_upFile, (const TCHAR *)fatPath,
                (BYTE)(FA_WRITE | FA_CREATE_ALWAYS));
    if (fr != FR_OK)
    {
        g_upError = (int)fr;
        return false;
    }

    g_upActive = true;
    return true;
}

bool USBStorage_WriteAppend(const void *data, size_t size)
{
    UINT written = 0U;
    FRESULT fr;

    if (!g_upActive || (data == NULL) || (size == 0U))
    {
        return false;
    }

    fr = f_write(&g_upFile, data, (UINT)size, &written);
    if ((fr != FR_OK) || (written != (UINT)size))
    {
        g_upError = (fr != FR_OK) ? (int)fr : (int)FR_INT_ERR;
        return false;
    }
    return true;
}

bool USBStorage_WriteEnd(void)
{
    FRESULT fr;

    if (!g_upActive)
    {
        return false;
    }
    g_upActive = false;

    fr = f_close(&g_upFile);
    if ((fr != FR_OK) || (g_upError != 0))
    {
        g_lastFileError = (g_upError != 0) ? g_upError : (int)fr;
        return false;
    }
    return true;
}

bool USBStorage_DeleteFile(const char *relativePath)
{
    static char fatPath[USB_STORAGE_PATH_MAX + 8U];
    int pathLength;
    FRESULT fr;

    if (!g_mounted || !USBStorage_PathIsSafe(relativePath))
    {
        g_lastFileError = (int)FR_INVALID_NAME;
        return false;
    }

    pathLength = snprintf(fatPath, sizeof(fatPath), "0:/%s", relativePath);
    if ((pathLength < 0) || ((size_t)pathLength >= sizeof(fatPath)))
    {
        g_lastFileError = (int)FR_INVALID_NAME;
        return false;
    }

    fr = f_unlink((const TCHAR *)fatPath);
    if (fr != FR_OK)
    {
        g_lastFileError = (int)fr;
        return false;
    }
    return true;
}

#ifdef UNIT_TEST_HOST
/* Host-test builds only: reset the module's static state between tests.
   Never compiled into firmware. */
void USBStorage_TestReset(void)
{
    g_storageStatus     = USB_STORAGE_STATUS_STARTING;
    g_lastMountAttemptMs = 0U;
    g_busEnabled        = false;
    g_scsiReady         = false;
    g_mounted           = false;
    g_lastDirError      = 0;
    g_lastFileError     = 0;
    g_upActive          = false;
    g_upError           = 0;
}
#endif /* UNIT_TEST_HOST */
