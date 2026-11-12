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
    (void)mode;
    mock_openCalls++;
    snprintf(mock_lastOpenPath, sizeof(mock_lastOpenPath), "%s", path);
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

FRESULT f_close(FIL *fp)
{
    (void)fp;
    mock_closeCalls++;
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

uint16_t TCPIP_TCP_OptionsSet(TCP_SOCKET sock, int option, void *optValue)
{
    (void)sock;
    (void)option;
    (void)optValue;
    return 0U;
}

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

uint32_t Console_MirrorCopy(char *dest, uint32_t destSize)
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
}
