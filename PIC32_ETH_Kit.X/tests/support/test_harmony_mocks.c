/*
 * Mock implementations for every Harmony / board API the firmware modules
 * under test call into. See test_harmony_mocks.h for the scripting API.
 */
#include "test_harmony_mocks.h"

#include <stdio.h>
#include <string.h>

#include "ethernet.h"
#include "console.h"
#include "main.h"

/* ================================================================== */
/* sysObj                                                             */
/* ================================================================== */

SYS_OBJ sysObj;

void Mock_SysObjSetValid(bool valid)
{
    if (valid)
    {
        sysObj.usbHostObject0   = (SYS_MODULE_OBJ)1;
        sysObj.drvUSBFSObject   = (SYS_MODULE_OBJ)2;
    }
    else
    {
        sysObj.usbHostObject0   = SYS_MODULE_OBJ_INVALID;
        sysObj.drvUSBFSObject   = SYS_MODULE_OBJ_INVALID;
    }
}

/* ================================================================== */
/* SYS_FS                                                             */
/* ================================================================== */

static SYS_FS_RESULT mock_mountResult = SYS_FS_RES_SUCCESS;
static SYS_FS_ERROR  mock_fsError     = SYS_FS_ERROR_OK;
static int           mock_mountCalls;
static int           mock_unmountCalls;
static char          mock_lastMountDev[32];
static char          mock_lastMountPath[32];
static int           mock_lastFsType;

void Mock_SysFsSetMountResult(SYS_FS_RESULT result) { mock_mountResult = result; }
void Mock_SysFsSetError(SYS_FS_ERROR error)         { mock_fsError = error; }
int  Mock_SysFsMountCalls(void)                     { return mock_mountCalls; }
int  Mock_SysFsUnmountCalls(void)                   { return mock_unmountCalls; }
const char *Mock_SysFsLastMountDev(void)            { return mock_lastMountDev; }
const char *Mock_SysFsLastMountPath(void)           { return mock_lastMountPath; }
int  Mock_SysFsLastFsType(void)                     { return mock_lastFsType; }

void SYS_FS_Tasks(void) { }

SYS_FS_RESULT SYS_FS_Mount(const char *devName,
                           const char *mountName,
                           SYS_FS_FILE_SYSTEM_TYPE filesystemtype,
                           unsigned long mountflags,
                           const void *data)
{
    (void)mountflags;
    (void)data;
    mock_mountCalls++;
    snprintf(mock_lastMountDev,  sizeof(mock_lastMountDev),  "%s",
             devName != NULL ? devName : "");
    snprintf(mock_lastMountPath, sizeof(mock_lastMountPath), "%s",
             mountName != NULL ? mountName : "");
    mock_lastFsType = (int)filesystemtype;
    return mock_mountResult;
}

SYS_FS_RESULT SYS_FS_Unmount(const char *mountName)
{
    (void)mountName;
    mock_unmountCalls++;
    return SYS_FS_RES_SUCCESS;
}

SYS_FS_ERROR SYS_FS_Error(void)
{
    return mock_fsError;
}

/* ================================================================== */
/* Media manager                                                      */
/* ================================================================== */

static bool                      mock_mediaPresent;
static bool                      mock_geoValid;
static SYS_MEDIA_REGION_GEOMETRY mock_geoTable[1];
static SYS_MEDIA_GEOMETRY        mock_geo;
static int                       mock_mediaStatusCalls;

void Mock_MediaSetPresent(bool present) { mock_mediaPresent = present; }

void Mock_MediaSetGeometry(uint32_t blockSize, uint32_t numBlocks, bool valid)
{
    mock_geoTable[0].blockSize = blockSize;
    mock_geoTable[0].numBlocks = numBlocks;
    mock_geo.mediaProperty     = SYS_MEDIA_PROPERTY_NONE;
    mock_geo.numReadRegions    = 1U;
    mock_geo.numWriteRegions   = 1U;
    mock_geo.numEraseRegions   = 1U;
    mock_geo.geometryTable     = mock_geoTable;
    mock_geoValid              = valid;
}

int Mock_MediaStatusCalls(void) { return mock_mediaStatusCalls; }

bool SYS_FS_MEDIA_MANAGER_MediaStatusGet(const char *volumeName)
{
    (void)volumeName;
    mock_mediaStatusCalls++;
    return mock_mediaPresent;
}

SYS_FS_MEDIA_GEOMETRY *SYS_FS_MEDIA_MANAGER_GetMediaGeometry(uint16_t diskNum)
{
    (void)diskNum;
    return mock_geoValid ? &mock_geo : NULL;
}

/* ================================================================== */
/* diskio                                                             */
/* ================================================================== */

static DRESULT   mock_diskReadResult = RES_OK;
static DRESULT   mock_ioctlResult   = RES_OK;
static uint32_t  mock_sectorCount;
static uint8_t   mock_diskImage[4096];
static int       mock_diskReadCalls;
static uint32_t  mock_diskLastSector;
static uint32_t  mock_diskLastCount;

void Mock_DiskSetReadResult(DRESULT result)  { mock_diskReadResult = result; }
void Mock_DiskSetIoctlResult(DRESULT result) { mock_ioctlResult = result; }
void Mock_DiskSetSectorCount(uint32_t sectors){ mock_sectorCount = sectors; }

void Mock_DiskFillPattern(uint8_t seed)
{
    for (uint32_t i = 0U; i < sizeof(mock_diskImage); i++)
    {
        mock_diskImage[i] = (uint8_t)(seed + (uint8_t)(i * 7U));
    }
}

int      Mock_DiskReadCalls(void)          { return mock_diskReadCalls; }
uint32_t Mock_DiskLastSector(void)         { return mock_diskLastSector; }
uint32_t Mock_DiskLastCount(void)          { return mock_diskLastCount; }

DRESULT disk_read(uint8_t pdrv, uint8_t *buff, uint32_t sector, uint32_t count)
{
    (void)pdrv;
    mock_diskReadCalls++;
    mock_diskLastSector = sector;
    mock_diskLastCount  = count;
    if (mock_diskReadResult != RES_OK)
    {
        return mock_diskReadResult;
    }
    /* Deterministic image: each 512-byte sector block is filled with a
       counter pattern so tests can verify offsets. */
    for (uint32_t s = 0U; s < count; s++)
    {
        for (uint32_t i = 0U; i < 512U; i++)
        {
            buff[s * 512U + i] = (uint8_t)((sector + s) ^ (uint8_t)i);
        }
    }
    return RES_OK;
}

DRESULT disk_ioctl(uint8_t pdrv, uint8_t cmd, void *buff)
{
    (void)pdrv;
    if (mock_ioctlResult != RES_OK)
    {
        return mock_ioctlResult;
    }
    if ((cmd == GET_SECTOR_COUNT) && (buff != NULL))
    {
        *(uint32_t *)buff = mock_sectorCount;
    }
    return RES_OK;
}

/* ================================================================== */
/* FatFs                                                              */
/* ================================================================== */

#define MOCK_MAX_DIR_ENTRIES 32

static MockDirEntry mock_dirEntries[MOCK_MAX_DIR_ENTRIES];
static int           mock_dirCount;
static int           mock_dirPos;
static FRESULT       mock_openResult    = FR_OK;
static FRESULT       mock_readResult    = FR_OK;
static FRESULT       mock_opendirResult = FR_OK;
static FRESULT       mock_readdirResult = FR_OK;
static uint8_t       mock_fileData[512];
static uint32_t      mock_fileSize;
static int           mock_openCalls;
static int           mock_readCalls;
static int           mock_closeCalls;
static int           mock_opendirCalls;
static int           mock_readdirCalls;
static int           mock_closedirCalls;
static char          mock_lastOpenPath[160];
static char          mock_lastOpendirPath[160];

/* Write/delete session model: f_open(FA_WRITE) starts a capture buffer,
   f_write appends, f_close seals it. f_unlink just records the path. */
#define MOCK_MAX_WRITE_BYTES 8192
static uint8_t  mock_writeBuf[MOCK_MAX_WRITE_BYTES];
static uint32_t mock_writeLen;
static bool     mock_writeActive;
static char     mock_writePath[160];
static FRESULT  mock_writeOpenResult = FR_OK;
static FRESULT  mock_writeResult      = FR_OK;
static FRESULT  mock_unlinkResult     = FR_OK;
static int      mock_writeCalls;
static int      mock_unlinkCalls;
static char     mock_lastUnlinkPath[160];

void Mock_FatFsSetWriteResults(FRESULT openR, FRESULT writeR, FRESULT unlinkR)
{
    mock_writeOpenResult = openR;
    mock_writeResult     = writeR;
    mock_unlinkResult    = unlinkR;
}

uint32_t     Mock_FatFsWrittenSize(void)          { return mock_writeLen; }
const uint8_t *Mock_FatFsWrittenData(void)        { return mock_writeBuf; }
const char   *Mock_FatFsWrittenPath(void)         { return mock_writePath; }
int           Mock_FatFsWriteCalls(void)          { return mock_writeCalls; }
int           Mock_FatFsUnlinkCalls(void)         { return mock_unlinkCalls; }
const char   *Mock_FatFsLastUnlinkPath(void)      { return mock_lastUnlinkPath; }

void Mock_FatFsResetDir(const MockDirEntry *entries, int count)
{
    mock_dirCount = (count > MOCK_MAX_DIR_ENTRIES) ? MOCK_MAX_DIR_ENTRIES : count;
    for (int i = 0; i < mock_dirCount; i++)
    {
        mock_dirEntries[i] = entries[i];
    }
    mock_dirPos = 0;
}

void     Mock_FatFsSetOpenResult(FRESULT r)    { mock_openResult = r; }
void     Mock_FatFsSetReadResult(FRESULT r)    { mock_readResult = r; }
void     Mock_FatFsSetOpendirResult(FRESULT r) { mock_opendirResult = r; }
void     Mock_FatFsSetReaddirResult(FRESULT r) { mock_readdirResult = r; }

void Mock_FatFsSetFileData(const uint8_t *data, uint32_t size)
{
    uint32_t n = (size > sizeof(mock_fileData)) ? (uint32_t)sizeof(mock_fileData) : size;
    if ((data != NULL) && (n > 0U))
    {
        memcpy(mock_fileData, data, n);
    }
    mock_fileSize = n;
}

int         Mock_FatFsOpenCalls(void)     { return mock_openCalls; }
int         Mock_FatFsReadCalls(void)     { return mock_readCalls; }
int         Mock_FatFsCloseCalls(void)    { return mock_closeCalls; }
int         Mock_FatFsOpendirCalls(void)  { return mock_opendirCalls; }
int         Mock_FatFsReaddirCalls(void)  { return mock_readdirCalls; }
int         Mock_FatFsClosedirCalls(void) { return mock_closedirCalls; }
const char *Mock_FatFsLastOpenPath(void)    { return mock_lastOpenPath; }
const char *Mock_FatFsLastOpendirPath(void) { return mock_lastOpendirPath; }

FRESULT f_open(FIL *fp, const TCHAR *path, BYTE mode)
{
    (void)fp;
    mock_openCalls++;
    snprintf(mock_lastOpenPath, sizeof(mock_lastOpenPath), "%s", path);
    if ((mode & FA_WRITE) != 0U)
    {
        mock_writeActive = false;
        mock_writeLen    = 0U;
        if (mock_writeOpenResult == FR_OK)
        {
            mock_writeActive = true;
            snprintf(mock_writePath, sizeof(mock_writePath), "%s", path);
        }
        return mock_writeOpenResult;
    }
    return mock_openResult;
}

FRESULT f_read(FIL *fp, void *buff, UINT btr, UINT *br)
{
    (void)fp;
    mock_readCalls++;
    if (mock_readResult != FR_OK)
    {
        return mock_readResult;
    }
    {
        UINT n = (UINT)((mock_fileSize < (uint32_t)btr) ? mock_fileSize : (uint32_t)btr);
        if ((buff != NULL) && (n > 0U))
        {
            memcpy(buff, mock_fileData, n);
        }
        if (br != NULL)
        {
            *br = n;
        }
    }
    return FR_OK;
}

FRESULT f_write(FIL *fp, const void *buff, UINT btw, UINT *bw)
{
    (void)fp;
    mock_writeCalls++;
    if (mock_writeResult != FR_OK)
    {
        if (bw != NULL) { *bw = 0U; }
        return mock_writeResult;
    }
    if (!mock_writeActive)
    {
        if (bw != NULL) { *bw = 0U; }
        return FR_NOT_READY;
    }
    {
        UINT room = (UINT)(MOCK_MAX_WRITE_BYTES - mock_writeLen);
        UINT n    = (btw < room) ? btw : room;
        if ((buff != NULL) && (n > 0U))
        {
            memcpy(mock_writeBuf + mock_writeLen, buff, n);
            mock_writeLen += n;
        }
        if (bw != NULL)
        {
            *bw = n;
        }
        /* Short write when the mock buffer fills — exercises the
           partial-write error path in USBStorage_WriteAppend. */
        return (n == btw) ? FR_OK : FR_DISK_ERR;
    }
}

FRESULT f_unlink(const TCHAR *path)
{
    mock_unlinkCalls++;
    snprintf(mock_lastUnlinkPath, sizeof(mock_lastUnlinkPath), "%s",
             (path != NULL) ? path : "");
    return mock_unlinkResult;
}

FRESULT f_close(FIL *fp)
{
    (void)fp;
    mock_closeCalls++;
    mock_writeActive = false;
    return FR_OK;
}

FRESULT f_opendir(DIR *dp, const TCHAR *path)
{
    (void)dp;
    mock_opendirCalls++;
    snprintf(mock_lastOpendirPath, sizeof(mock_lastOpendirPath), "%s", path);
    mock_dirPos = 0;
    return mock_opendirResult;
}

FRESULT f_readdir(DIR *dp, FILINFO *fno)
{
    (void)dp;
    mock_readdirCalls++;
    if (mock_readdirResult != FR_OK)
    {
        return mock_readdirResult;
    }
    if (fno == NULL)
    {
        return FR_INVALID_PARAMETER;
    }
    memset(fno, 0, sizeof(*fno));
    if (mock_dirPos >= mock_dirCount)
    {
        fno->fname[0] = '\0';   /* clean end of directory */
        return FR_OK;
    }
    {
        const MockDirEntry *e = &mock_dirEntries[mock_dirPos++];
        snprintf(fno->fname, sizeof(fno->fname), "%s", e->name);
        fno->fsize   = e->size;
        fno->fattrib = e->isDir ? AM_DIR : 0U;
    }
    return FR_OK;
}

FRESULT f_closedir(DIR *dp)
{
    (void)dp;
    mock_closedirCalls++;
    return FR_OK;
}

/* f_getfree: geometry scripted via Mock_FatFsSetFreeSpace(). */
static FATFS  mock_fs;
static DWORD  mock_freeClusters;
static FRESULT mock_getfreeResult = FR_OK;
static int    mock_getfreeCalls;

void Mock_FatFsSetFreeSpace(DWORD nclst, WORD csize, WORD ssize,
                            DWORD nfatent, FRESULT result)
{
    mock_freeClusters  = nclst;
    mock_fs.csize      = csize;
    mock_fs.ssize      = ssize;
    mock_fs.n_fatent   = nfatent;
    mock_getfreeResult = result;
}

int Mock_FatFsGetfreeCalls(void) { return mock_getfreeCalls; }

FRESULT f_getfree(const TCHAR *path, DWORD *nclst, FATFS **fatfs)
{
    (void)path;
    mock_getfreeCalls++;
    if (mock_getfreeResult != FR_OK)
    {
        return mock_getfreeResult;
    }
    if (nclst != NULL)
    {
        *nclst = mock_freeClusters;
    }
    if (fatfs != NULL)
    {
        *fatfs = &mock_fs;
    }
    return FR_OK;
}

/* ================================================================== */
/* USB host                                                           */
/* ================================================================== */

static USB_HOST_EVENT_CALLBACK       mock_hostEventHandler;
static USB_HOST_SCSI_ATTACH_CALLBACK mock_scsiAttachHandler;
static USB_HOST_RESULT mock_hostResult1 = USB_HOST_RESULT_SUCCESS;
static USB_HOST_RESULT mock_hostResult2 = USB_HOST_RESULT_SUCCESS;
static USB_HOST_SCSI_RESULT mock_scsiResult = USB_HOST_SCSI_RESULT_SUCCESS;
static int mock_busEnableCalls;
static int mock_eventHandlerSetCalls;
static int mock_scsiAttachSetCalls;

void Mock_UsbHostSetHandlersResult(USB_HOST_RESULT r1, USB_HOST_RESULT r2,
                                   USB_HOST_SCSI_RESULT r3)
{
    mock_hostResult1 = r1;
    mock_hostResult2 = r2;
    mock_scsiResult  = r3;
}

void Mock_UsbHostFireEvent(USB_HOST_EVENT event)
{
    if (mock_hostEventHandler != NULL)
    {
        (void)mock_hostEventHandler(event, NULL, 0U);
    }
}

void Mock_UsbHostFireScsiAttach(void)
{
    if (mock_scsiAttachHandler != NULL)
    {
        mock_scsiAttachHandler(NULL, 0U);
    }
}

int Mock_UsbHostBusEnableCalls(void)      { return mock_busEnableCalls; }
int Mock_UsbHostEventHandlerSetCalls(void){ return mock_eventHandlerSetCalls; }
int Mock_UsbScsiAttachSetCalls(void)      { return mock_scsiAttachSetCalls; }

USB_HOST_RESULT USB_HOST_EventHandlerSet(USB_HOST_EVENT_CALLBACK handler,
                                         uintptr_t context)
{
    (void)context;
    mock_eventHandlerSetCalls++;
    mock_hostEventHandler = handler;
    return mock_hostResult1;
}

USB_HOST_RESULT USB_HOST_BusEnable(uint8_t busNumber)
{
    (void)busNumber;
    mock_busEnableCalls++;
    return mock_hostResult2;
}

USB_HOST_SCSI_RESULT USB_HOST_SCSI_AttachEventHandlerSet(
    USB_HOST_SCSI_ATTACH_CALLBACK handler,
    uintptr_t context)
{
    (void)context;
    mock_scsiAttachSetCalls++;
    mock_scsiAttachHandler = handler;
    return mock_scsiResult;
}

/* ================================================================== */
/* TCP/IP socket                                                      */
/* ================================================================== */

#define MOCK_TCP_RX_SIZE 512U
#define MOCK_TCP_TX_SIZE 60000U   /* must hold the full ~20 KB dashboard page */

static uint8_t  mock_tcpRx[MOCK_TCP_RX_SIZE];
static uint16_t mock_tcpRxLen;
static uint16_t mock_tcpRxPos;
static uint8_t  mock_tcpTx[MOCK_TCP_TX_SIZE];
static uint16_t mock_tcpTxLen;
static uint32_t mock_tcpTxRoom = 0xFFFFFFFFUL;
static bool     mock_tcpConnected = true;
static bool     mock_tcpOpen      = false;
static bool     mock_tcpWasReset  = false;
static int      mock_tcpServerOpenCalls;
static int      mock_tcpDisconnectCalls;
static int      mock_tcpClientOpenCalls;
static bool     mock_tcpClientOpenFails;
static bool     mock_tcpConnectFails;
static uint16_t mock_tcpLastPort;

void Mock_TcpReset(void)
{
    mock_tcpRxLen = mock_tcpRxPos = 0U;
    mock_tcpTxLen = 0U;
    mock_tcpTxRoom = 0xFFFFFFFFUL;
    mock_tcpConnected = true;
    mock_tcpOpen = false;
    mock_tcpWasReset = false;
    mock_tcpServerOpenCalls = 0;
    mock_tcpDisconnectCalls = 0;
    mock_tcpClientOpenCalls = 0;
    mock_tcpClientOpenFails = false;
    mock_tcpConnectFails   = false;
    mock_tcpLastPort = 0U;
}

void Mock_TcpSetConnected(bool connected) { mock_tcpConnected = connected; }
void Mock_TcpSetTxRoom(uint32_t room)     { mock_tcpTxRoom = room; }

void Mock_TcpPushRx(const void *data, uint16_t len)
{
    if ((data == NULL) || (len == 0U))
    {
        return;
    }
    /* Compact consumed bytes so repeated pushes don't fill the buffer. */
    if (mock_tcpRxPos == mock_tcpRxLen)
    {
        mock_tcpRxPos = mock_tcpRxLen = 0U;
    }
    else if ((mock_tcpRxPos > 0U) &&
             ((uint32_t)mock_tcpRxLen + len > MOCK_TCP_RX_SIZE))
    {
        uint16_t rem = (uint16_t)(mock_tcpRxLen - mock_tcpRxPos);
        memmove(mock_tcpRx, mock_tcpRx + mock_tcpRxPos, rem);
        mock_tcpRxLen = rem;
        mock_tcpRxPos = 0U;
    }
    if ((uint32_t)mock_tcpRxLen + len > MOCK_TCP_RX_SIZE)
    {
        len = (uint16_t)(MOCK_TCP_RX_SIZE - mock_tcpRxLen);
    }
    memcpy(mock_tcpRx + mock_tcpRxLen, data, len);
    mock_tcpRxLen = (uint16_t)(mock_tcpRxLen + len);
}

uint16_t Mock_TcpTxLen(void)                  { return mock_tcpTxLen; }
void Mock_TcpTxReset(void)
{
    mock_tcpTxLen = 0U;
    mock_tcpTx[0] = '\0';
}
const uint8_t *Mock_TcpTxData(void)           { return mock_tcpTx; }
int Mock_TcpDisconnectCalls(void)             { return mock_tcpDisconnectCalls; }
int Mock_TcpServerOpenCalls(void)             { return mock_tcpServerOpenCalls; }
uint16_t Mock_TcpLastPort(void)               { return mock_tcpLastPort; }
bool Mock_TcpWasResetSeen(void)               { return mock_tcpWasReset; }

TCP_SOCKET TCPIP_TCP_ServerOpen(int addrType, uint16_t port, const void *localIp)
{
    (void)addrType;
    (void)localIp;
    mock_tcpServerOpenCalls++;
    mock_tcpLastPort = port;
    mock_tcpOpen = true;
    return (TCP_SOCKET)1;
}

bool TCPIP_TCP_IsConnected(TCP_SOCKET sock)
{
    (void)sock;
    return mock_tcpOpen && mock_tcpConnected;
}

bool TCPIP_TCP_WasReset(TCP_SOCKET sock)
{
    (void)sock;
    bool r = mock_tcpWasReset;
    mock_tcpWasReset = false;   /* self-clearing, like the real API */
    return r;
}

void TCPIP_TCP_Disconnect(TCP_SOCKET sock)
{
    (void)sock;
    mock_tcpDisconnectCalls++;
    mock_tcpConnected = false;
}

uint16_t TCPIP_TCP_GetIsReady(TCP_SOCKET sock)
{
    (void)sock;
    return (uint16_t)(mock_tcpRxLen - mock_tcpRxPos);
}

uint16_t TCPIP_TCP_PutIsReady(TCP_SOCKET sock)
{
    (void)sock;
    return (uint16_t)((mock_tcpTxRoom > 0xFFFFUL) ? 0xFFFFU : (uint16_t)mock_tcpTxRoom);
}

uint16_t TCPIP_TCP_ArrayGet(TCP_SOCKET sock, uint8_t *data, uint16_t len)
{
    (void)sock;
    uint16_t avail = (uint16_t)(mock_tcpRxLen - mock_tcpRxPos);
    if (len > avail)
    {
        len = avail;
    }
    if ((data != NULL) && (len > 0U))
    {
        memcpy(data, mock_tcpRx + mock_tcpRxPos, len);
        mock_tcpRxPos = (uint16_t)(mock_tcpRxPos + len);
    }
    return len;
}

uint16_t TCPIP_TCP_ArrayPut(TCP_SOCKET sock, const uint8_t *data, uint16_t len)
{
    (void)sock;
    if (mock_tcpTxRoom < len)
    {
        len = (uint16_t)mock_tcpTxRoom;
    }
    if ((data != NULL) && (len > 0U) &&
        ((uint32_t)mock_tcpTxLen + len <= MOCK_TCP_TX_SIZE))
    {
        memcpy(mock_tcpTx + mock_tcpTxLen, data, len);
        mock_tcpTxLen = (uint16_t)(mock_tcpTxLen + len);
        /* Keep the capture NUL-terminated so tests can strstr() it. */
        if (mock_tcpTxLen < MOCK_TCP_TX_SIZE)
        {
            mock_tcpTx[mock_tcpTxLen] = '\0';
        }
    }
    if (mock_tcpTxRoom >= len)
    {
        mock_tcpTxRoom -= len;
    }
    else
    {
        mock_tcpTxRoom = 0UL;
    }
    return len;
}

void TCPIP_TCP_Flush(TCP_SOCKET sock)
{
    (void)sock;
}

/* ---- outbound client sockets (webhook) ---- */
TCP_SOCKET TCPIP_TCP_ClientOpen(int addrType, uint16_t remotePort,
                                IP_MULTI_ADDRESS *remoteAddress)
{
    (void)addrType; (void)remotePort; (void)remoteAddress;
    mock_tcpClientOpenCalls++;
    if (mock_tcpClientOpenFails)
    {
        return INVALID_SOCKET;
    }
    mock_tcpOpen = true;
    return (TCP_SOCKET)2;
}

bool TCPIP_TCP_Connect(TCP_SOCKET sock)
{
    (void)sock;
    return !mock_tcpConnectFails;
}

bool TCPIP_TCP_Close(TCP_SOCKET sock)
{
    (void)sock;
    mock_tcpDisconnectCalls++;
    mock_tcpConnected = false;
    return true;
}

void Mock_TcpClientSetOpenFail(bool fail)  { mock_tcpClientOpenFails = fail; }
void Mock_TcpClientSetConnectFail(bool f)  { mock_tcpConnectFails = f; }
int  Mock_TcpClientOpenCalls(void)         { return mock_tcpClientOpenCalls; }

uint16_t TCPIP_TCP_OptionsSet(TCP_SOCKET sock, int option, void *optValue)
{
    (void)sock;
    (void)option;
    (void)optValue;
    return 0U;
}

/* ================================================================== */
/* TCP/IP net-handle helpers                                           */
/* ================================================================== */

static uint32_t mock_netIp = 0x9701A8C0U;   /* v[]={192,168,1,151} on LE */

TCPIP_NET_HANDLE TCPIP_STACK_NetHandleGet(const char *interface)
{
    (void)interface;
    return (TCPIP_NET_HANDLE)1;
}

uint32_t TCPIP_STACK_NetAddress(TCPIP_NET_HANDLE hNet)
{
    (void)hNet;
    return mock_netIp;
}

void Mock_NetSetIp(uint32_t ip) { mock_netIp = ip; }

/* ================================================================== */
/* Main_* accessors                                                   */
/* ================================================================== */

MockMainState g_mockMain;

void Mock_MainDefaults(void)
{
    memset(&g_mockMain, 0, sizeof(g_mockMain));
    g_mockMain.uptimeMs               = 1000U;
    g_mockMain.speedMs                = 100U;
    g_mockMain.loopRate               = 10000U;
    g_mockMain.cpuLoad                = 25U;
    g_mockMain.ramTotal               = 131072U;
    g_mockMain.ramUsed                = 20480U;
    g_mockMain.heapReserved           = 49152U;
    g_mockMain.stackUsed              = 1024U;
    g_mockMain.ledMode                = "Running";
    g_mockMain.allLedsOn              = false;
    g_mockMain.resetHoldThresholdMs   = MAIN_RESET_HOLD_THRESHOLD_MS;
}

static int mock_mainRequestResetCalls;
static int mock_mainToggleCalls;
static int mock_mainCycleModeCalls;
static int mock_mainCycleSpeedCalls;

int Mock_MainRequestResetCalls(void)  { return mock_mainRequestResetCalls; }
int Mock_MainToggleAllLedsCalls(void) { return mock_mainToggleCalls; }
int Mock_MainCycleLedModeCalls(void)  { return mock_mainCycleModeCalls; }
int Mock_MainCycleSpeedCalls(void)    { return mock_mainCycleSpeedCalls; }

uint32_t Main_GetUptimeMs(void)                    { return g_mockMain.uptimeMs; }
const char *Main_GetLedModeName(void)              { return g_mockMain.ledMode; }
uint32_t Main_GetSpeedMs(void)                     { return g_mockMain.speedMs; }
bool     Main_GetAllLedsOn(void)                   { return g_mockMain.allLedsOn; }
void     Main_ToggleAllLeds(void)                  { mock_mainToggleCalls++; g_mockMain.allLedsOn = !g_mockMain.allLedsOn; }
void     Main_CycleLedMode(void)                   { mock_mainCycleModeCalls++; }
void     Main_CycleSpeed(void)                     { mock_mainCycleSpeedCalls++; }
uint32_t Main_GetStaticRamUsedBytes(void)          { return g_mockMain.ramUsed; }
uint32_t Main_GetRamTotalBytes(void)               { return g_mockMain.ramTotal; }
uint32_t Main_GetHeapReservedBytes(void)           { return g_mockMain.heapReserved; }
uint32_t Main_GetApproxStackUsedBytes(void)        { return g_mockMain.stackUsed; }
uint32_t Main_GetLoopRate(void)                    { return g_mockMain.loopRate; }
uint32_t Main_GetCpuLoadPercent(void)              { return g_mockMain.cpuLoad; }
uint32_t Main_GetResetSwitchHoldMs(void)           { return g_mockMain.resetHoldMs; }
uint32_t Main_GetResetHoldThresholdMs(void)        { return g_mockMain.resetHoldThresholdMs; }
void     Main_RequestReset(void)                   { mock_mainRequestResetCalls++; }
void     Main_TriggerReset(void)                   { }

/* main.c globals referenced by dashboard.c */
volatile uint32_t g_loopStage;

/* PORTD switch inputs (bsp.h stub) — active-low: 0 = pressed */
volatile uint32_t MOCK_PORTD = 0xFFFFFFFFUL;   /* all released */

/* ETH frame counters (dashboard JSON) */
volatile uint32_t MOCK_ETH_FRMRXOK;
volatile uint32_t MOCK_ETH_FRMTXOK;

/* ================================================================== */
/* Ethernet                                                           */
/* ================================================================== */

static bool mock_ethLink = true;
static char mock_ethIp[16] = "192.168.1.151";

void Mock_EthernetSetLink(bool up)      { mock_ethLink = up; }
void Mock_EthernetSetIp(const char *ip)
{
    snprintf(mock_ethIp, sizeof(mock_ethIp), "%s", ip);
}

bool Ethernet_IsLinkUp(void) { return mock_ethLink; }
const char *Ethernet_GetIpString(char *buf, uint32_t bufSize)
{
    if ((buf == NULL) || (bufSize == 0U))
    {
        return "";
    }
    snprintf(buf, bufSize, "%s", mock_ethIp);
    return buf;
}

/* ================================================================== */
/* Console                                                            */
/* ================================================================== */

static char mock_consoleMirror[CONSOLE_MIRROR_SIZE + 1];
static size_t mock_consoleMirrorLen;

void Mock_ConsoleSetMirror(const char *text, size_t len)
{
    if (len > CONSOLE_MIRROR_SIZE)
    {
        len = CONSOLE_MIRROR_SIZE;
    }
    if ((text != NULL) && (len > 0U))
    {
        memcpy(mock_consoleMirror, text, len);
    }
    mock_consoleMirrorLen = len;
}

/* Weak: suites that link the real console.c (tcp_console tests) override
   this stub with the production implementation. */
__attribute__((weak)) uint32_t Console_MirrorCopy(char *dest, uint32_t destSize)
{
    uint32_t n = (uint32_t)mock_consoleMirrorLen;
    if (n > destSize)
    {
        n = destSize;
    }
    if ((dest != NULL) && (n > 0U))
    {
        memcpy(dest, mock_consoleMirror, n);
    }
    return n;
}

/* ================================================================== */
/* Reset                                                              */
/* ================================================================== */

/* ================= DNS client + RCON mocks ================= */

static int      mock_dnsResolveCalls;
static int      mock_dnsIsNameCalls;
static int      mock_dnsState = -5;      /* TCPIP_DNS_RES_SERVER_TMO */
static uint8_t  mock_dnsIp[4] = {0,0,0,0};
static char     mock_dnsLastName[65];
static uint32_t mock_rconCause = 0x00000002u; /* POR */

int TCPIP_DNS_Resolve(const char *hostName, int type)
{
    (void)type;
    mock_dnsResolveCalls++;
    snprintf(mock_dnsLastName, sizeof(mock_dnsLastName), "%s",
             (hostName != NULL) ? hostName : "");
    return 0;
}

int TCPIP_DNS_IsNameResolved(const char *hostName, IPV4_ADDR *ipv4,
                             IPV6_ADDR *ipv6)
{
    (void)hostName;
    (void)ipv6;
    mock_dnsIsNameCalls++;
    if ((mock_dnsState == 0) && (ipv4 != NULL))
    {
        memcpy(ipv4->v, mock_dnsIp, 4U);
    }
    return mock_dnsState;
}

void Mock_DnsSetResult(int state, uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    mock_dnsState = state;
    mock_dnsIp[0] = a; mock_dnsIp[1] = b; mock_dnsIp[2] = c; mock_dnsIp[3] = d;
}

int         Mock_DnsResolveCalls(void)    { return mock_dnsResolveCalls; }
int         Mock_DnsIsNameCalls(void)     { return mock_dnsIsNameCalls; }
const char *Mock_DnsLastResolveName(void) { return mock_dnsLastName; }

uint32_t RCON_ResetCauseGet(void) { return mock_rconCause; }
void     Mock_RconSet(uint32_t cause) { mock_rconCause = cause; }

/* ================= UDP socket mocks (SNTP/NTP client) ============= */

#define MOCK_UDP_RX_SIZE 128U
#define MOCK_UDP_TX_SIZE 128U

static bool     mock_udpOpen       = false;
static uint16_t mock_udpRemotePort = 0U;
static uint8_t  mock_udpRemoteIp[4] = {0,0,0,0};
static int      mock_udpOpenCalls  = 0;
static int      mock_udpCloseCalls = 0;
static int      mock_udpPutCalls   = 0;

static uint8_t  mock_udpRx[MOCK_UDP_RX_SIZE];
static uint16_t mock_udpRxLen = 0U;
static uint16_t mock_udpRxPos = 0U;

static uint8_t  mock_udpTx[MOCK_UDP_TX_SIZE];
static uint16_t mock_udpTxLen = 0U;

void Mock_UdpReset(void)
{
    mock_udpOpen = false;
    mock_udpRemotePort = 0U;
    memset(mock_udpRemoteIp, 0, sizeof(mock_udpRemoteIp));
    mock_udpOpenCalls = mock_udpCloseCalls = mock_udpPutCalls = 0;
    mock_udpRxLen = mock_udpRxPos = 0U;
    mock_udpTxLen = 0U;
}

void Mock_UdpPushRx(const void *data, uint16_t len)
{
    if ((data == NULL) || (len == 0U))
    {
        return;
    }
    if (len > MOCK_UDP_RX_SIZE)
    {
        len = MOCK_UDP_RX_SIZE;
    }
    memcpy(mock_udpRx, data, len);
    mock_udpRxLen = len;
    mock_udpRxPos = 0U;
}

uint16_t       Mock_UdpTxLen(void)        { return mock_udpTxLen; }
const uint8_t *Mock_UdpTxData(void)       { return mock_udpTx; }
int            Mock_UdpOpenCalls(void)    { return mock_udpOpenCalls; }
int            Mock_UdpCloseCalls(void)   { return mock_udpCloseCalls; }
uint16_t       Mock_UdpLastRemotePort(void){ return mock_udpRemotePort; }
void           Mock_UdpLastRemoteIp(uint8_t ip[4])
{
    memcpy(ip, mock_udpRemoteIp, 4U);
}

UDP_SOCKET TCPIP_UDP_ClientOpen(int addrType, UDP_PORT remotePort,
                               IP_MULTI_ADDRESS *remoteAddress)
{
    (void)addrType;
    mock_udpOpenCalls++;
    mock_udpRemotePort = (uint16_t)remotePort;
    if (remoteAddress != NULL)
    {
        memcpy(mock_udpRemoteIp, remoteAddress->v4Add.v, 4U);
    }
    mock_udpOpen = true;
    mock_udpRxLen = mock_udpRxPos = 0U;
    return (UDP_SOCKET)7;
}

bool TCPIP_UDP_Close(UDP_SOCKET hUDP)
{
    (void)hUDP;
    mock_udpCloseCalls++;
    mock_udpOpen = false;
    return true;
}

uint16_t TCPIP_UDP_GetIsReady(UDP_SOCKET hUDP)
{
    (void)hUDP;
    if (!mock_udpOpen)
    {
        return 0U;
    }
    return (uint16_t)(mock_udpRxLen - mock_udpRxPos);
}

uint16_t TCPIP_UDP_ArrayGet(UDP_SOCKET hUDP, uint8_t *data, uint16_t len)
{
    (void)hUDP;
    uint16_t avail = (uint16_t)(mock_udpRxLen - mock_udpRxPos);
    if (len > avail)
    {
        len = avail;
    }
    if ((data != NULL) && (len > 0U))
    {
        memcpy(data, mock_udpRx + mock_udpRxPos, len);
        mock_udpRxPos = (uint16_t)(mock_udpRxPos + len);
    }
    if (mock_udpRxPos >= mock_udpRxLen)
    {
        mock_udpRxLen = mock_udpRxPos = 0U;
    }
    return len;
}

uint16_t TCPIP_UDP_ArrayPut(UDP_SOCKET hUDP, const uint8_t *data,
                            uint16_t len)
{
    (void)hUDP;
    mock_udpPutCalls++;
    if ((data != NULL) && (len > 0U) &&
        (len <= MOCK_UDP_TX_SIZE))
    {
        memcpy(mock_udpTx, data, len);
        mock_udpTxLen = len;
    }
    return len;
}

void Mock_Reset(void)
{
    Mock_SysObjSetValid(true);
    Mock_MainDefaults();
    Mock_TcpReset();
    Mock_EthernetSetLink(true);
    Mock_EthernetSetIp("192.168.1.151");
    Mock_ConsoleSetMirror("", 0U);
    Mock_DiskFillPattern(0xA5U);

    memset(&sysObj, 0, sizeof(sysObj));
    Mock_SysObjSetValid(true);

    mock_mountResult = SYS_FS_RES_SUCCESS;
    mock_fsError     = SYS_FS_ERROR_OK;
    mock_mountCalls = mock_unmountCalls = 0;
    mock_lastMountDev[0] = mock_lastMountPath[0] = '\0';
    mock_lastFsType = 0;

    mock_mediaPresent = false;
    mock_geoValid = false;
    memset(mock_geoTable, 0, sizeof(mock_geoTable));
    memset(&mock_geo, 0, sizeof(mock_geo));
    mock_mediaStatusCalls = 0;

    mock_diskReadResult = RES_OK;
    mock_ioctlResult    = RES_OK;
    mock_sectorCount    = 0U;
    mock_diskReadCalls = 0;
    mock_diskLastSector = mock_diskLastCount = 0U;

    mock_dirCount = 0;
    mock_dirPos = 0;
    mock_openResult = mock_readResult = FR_OK;
    mock_opendirResult = mock_readdirResult = FR_OK;
    mock_fileSize = 0U;
    mock_openCalls = mock_readCalls = mock_closeCalls = 0;
    mock_opendirCalls = mock_readdirCalls = mock_closedirCalls = 0;
    mock_lastOpenPath[0] = mock_lastOpendirPath[0] = '\0';

    mock_hostResult1 = USB_HOST_RESULT_SUCCESS;
    mock_hostResult2 = USB_HOST_RESULT_SUCCESS;
    mock_scsiResult  = USB_HOST_SCSI_RESULT_SUCCESS;
    mock_hostEventHandler = NULL;
    mock_scsiAttachHandler = NULL;
    mock_busEnableCalls = mock_eventHandlerSetCalls = mock_scsiAttachSetCalls = 0;

    mock_mainRequestResetCalls = mock_mainToggleCalls = 0;
    mock_mainCycleModeCalls = mock_mainCycleSpeedCalls = 0;

    mock_ethLink = true;
    g_loopStage = 0U;
    MOCK_PORTD = 0xFFFFFFFFUL;
    MOCK_ETH_FRMRXOK = 0U;
    MOCK_ETH_FRMTXOK = 0U;
    snprintf(mock_ethIp, sizeof(mock_ethIp), "192.168.1.151");
    mock_consoleMirrorLen = 0U;
    mock_consoleMirror[0] = '\0';

    mock_getfreeResult = FR_OK;
    mock_freeClusters = 0U;
    mock_fs.n_fatent = mock_fs.csize = mock_fs.ssize = 0;
    mock_getfreeCalls = 0;

    mock_writeOpenResult = FR_OK;
    mock_writeResult     = FR_OK;
    mock_unlinkResult    = FR_OK;
    mock_writeActive     = false;
    mock_writeLen        = 0U;
    mock_writePath[0]    = mock_writeBuf[0] = '\0';
    mock_writeCalls = mock_unlinkCalls = 0;
    mock_lastUnlinkPath[0] = '\0';

    mock_dnsResolveCalls = mock_dnsIsNameCalls = 0;
    mock_dnsState = -5;
    memset(mock_dnsIp, 0, sizeof(mock_dnsIp));
    mock_dnsLastName[0] = '\0';
    mock_rconCause = 0x00000002u;

    Mock_UdpReset();
}

/* ================= CAN1 + SYS_TIME mocks ================= */
#include "peripheral/can/plib_can1.h"
#include "system/time/sys_time.h"

static CAN_ERROR     mock_canErr = CAN_ERROR_NONE;
static bool           mock_canTxFail = false;
static uint32_t       mock_canTxCount = 0U;
static uint32_t       mock_sysTimeMs = 0U;

/* RX injection queue: frames pushed by Mock_Can1InjectRx are returned by
   CAN1_MessageReceive until drained. */
#define MOCK_CAN_RXQ 8U
typedef struct { uint32_t id; uint8_t len; uint8_t data[8]; } MockCanRx;
static MockCanRx      mock_canRxQ[MOCK_CAN_RXQ];
static uint8_t        mock_canRxHead, mock_canRxTail;

static CAN_CALLBACK   mock_canRxCb = NULL;
static CAN_CALLBACK   mock_canErrCb = NULL;
static uintptr_t      mock_canRxCbCtx = 0, mock_canErrCbCtx = 0;

void CAN1_Initialize(void) { }

bool CAN1_MessageTransmit(uint32_t id, uint8_t length, uint8_t *data,
                          uint8_t fifoNum, CAN_MSG_TX_ATTRIBUTE msgAttr)
{
    (void)id; (void)length; (void)data; (void)fifoNum; (void)msgAttr;
    mock_canTxCount++;
    return !mock_canTxFail;
}

bool CAN1_MessageReceive(uint32_t *id, uint8_t *length, uint8_t *data,
                         uint16_t *timestamp, uint8_t fifoNum,
                         CAN_MSG_RX_ATTRIBUTE *msgAttr)
{
    (void)fifoNum; (void)msgAttr;
    if (mock_canRxHead == mock_canRxTail) { return false; }
    MockCanRx *f = &mock_canRxQ[mock_canRxTail];
    mock_canRxTail = (uint8_t)((mock_canRxTail + 1U) % MOCK_CAN_RXQ);
    *id = f->id; *length = f->len;
    memcpy(data, f->data, f->len);
    *timestamp = (uint16_t)(mock_sysTimeMs & 0xFFFFU);
    if (msgAttr != NULL) { *msgAttr = CAN_MSG_RX_DATA_FRAME; }
    return true;
}

CAN_ERROR CAN1_ErrorGet(void) { return mock_canErr; }
void CAN1_ErrorCountGet(uint8_t *tx, uint8_t *rx) { if (tx) *tx = 0; if (rx) *rx = 0; }
void CAN1_CallbackRegister(CAN_CALLBACK cb, uintptr_t ctx, uint8_t fifo)
{ (void)fifo; mock_canRxCb = cb; mock_canRxCbCtx = ctx; }
void CAN1_ErrorCallbackRegister(CAN_CALLBACK cb, uintptr_t ctx)
{ mock_canErrCb = cb; mock_canErrCbCtx = ctx; }

void Mock_Can1Reset(void)
{
    mock_canErr = CAN_ERROR_NONE;
    mock_canTxFail = false;
    mock_canTxCount = 0U;
    mock_canRxHead = mock_canRxTail = 0U;
    mock_canRxCb = mock_canErrCb = NULL;
    mock_canRxCbCtx = mock_canErrCbCtx = 0;
}
void Mock_Can1SetError(CAN_ERROR err)      { mock_canErr = err; }
void Mock_Can1SetTxFail(bool fail)        { mock_canTxFail = fail; }
uint32_t Mock_Can1TxCount(void)           { return mock_canTxCount; }
void Mock_Can1InjectRx(uint32_t id, uint8_t len, const uint8_t *data)
{
    uint8_t next = (uint8_t)((mock_canRxHead + 1U) % MOCK_CAN_RXQ);
    if (next == mock_canRxTail) { return; }
    MockCanRx *f = &mock_canRxQ[mock_canRxHead];
    f->id = id; f->len = len;
    memcpy(f->data, data, (len > 8U) ? 8U : len);
    mock_canRxHead = next;
    if (mock_canRxCb != NULL) { mock_canRxCb(mock_canRxCbCtx); }
}

uint32_t SYS_TIME_GetMilliseconds(void) { return mock_sysTimeMs; }
void Mock_SysTimeSetMs(uint32_t ms)     { mock_sysTimeMs = ms; }
