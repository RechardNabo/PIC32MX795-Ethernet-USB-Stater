/*
 * Mock layer for Harmony / board APIs used by the firmware modules under
 * test. Every mock is hand-rolled (no CMock): tests script behaviour via
 * the Mock_* setters and inspect captured state via the Mock_* getters.
 *
 * Mock_Reset() returns every subsystem to a known-good default; call it
 * from setUp() in each test file.
 */
#ifndef TEST_HARMONY_MOCKS_H
#define TEST_HARMONY_MOCKS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "definitions.h"
#include "system/fs/sys_fs.h"
#include "system/fs/sys_fs_media_manager.h"
#include "system/fs/fat_fs/file_system/ff.h"
#include "system/fs/fat_fs/hardware_access/diskio.h"
#include "usb/usb_host.h"
#include "usb/usb_host_scsi.h"
#include "nvm_flash.h"

void Mock_Reset(void);

/* ---------------- sysObj (SYS module handles) ---------------- */
void Mock_SysObjSetValid(bool valid);

/* ---------------- SYS_FS ---------------- */
void Mock_SysFsSetMountResult(SYS_FS_RESULT result);
void Mock_SysFsSetError(SYS_FS_ERROR error);
int  Mock_SysFsMountCalls(void);
int  Mock_SysFsUnmountCalls(void);
const char *Mock_SysFsLastMountDev(void);
const char *Mock_SysFsLastMountPath(void);
int  Mock_SysFsLastFsType(void);

/* ---------------- media manager ---------------- */
void Mock_MediaSetPresent(bool present);
void Mock_MediaSetGeometry(uint32_t blockSize, uint32_t numBlocks, bool valid);
int  Mock_MediaStatusCalls(void);

/* ---------------- diskio ---------------- */
void Mock_DiskSetReadResult(DRESULT result);
void Mock_DiskSetIoctlResult(DRESULT result);
void Mock_DiskSetSectorCount(uint32_t sectors);
void Mock_DiskFillPattern(uint8_t seed);   /* deterministic sector image */
int  Mock_DiskReadCalls(void);
uint32_t Mock_DiskLastSector(void);
uint32_t Mock_DiskLastCount(void);

/* ---------------- FatFs ---------------- */
typedef struct
{
    const char *name;
    uint32_t    size;
    bool        isDir;
} MockDirEntry;

void     Mock_FatFsResetDir(const MockDirEntry *entries, int count);
void     Mock_FatFsSetOpenResult(FRESULT result);
void     Mock_FatFsSetReadResult(FRESULT result);
void     Mock_FatFsSetOpendirResult(FRESULT result);
void     Mock_FatFsSetReaddirResult(FRESULT result);
void     Mock_FatFsSetFileData(const uint8_t *data, uint32_t size);
int      Mock_FatFsOpenCalls(void);
int      Mock_FatFsReadCalls(void);
int      Mock_FatFsCloseCalls(void);
int      Mock_FatFsOpendirCalls(void);
int      Mock_FatFsReaddirCalls(void);
int      Mock_FatFsClosedirCalls(void);
const char *Mock_FatFsLastOpenPath(void);
const char *Mock_FatFsLastOpendirPath(void);

/* ---------------- USB host ---------------- */
void Mock_UsbHostSetHandlersResult(USB_HOST_RESULT r1, USB_HOST_RESULT r2,
                                   USB_HOST_SCSI_RESULT r3);
void Mock_UsbHostFireEvent(USB_HOST_EVENT event);
void Mock_UsbHostFireScsiAttach(void);
int  Mock_UsbHostBusEnableCalls(void);
int  Mock_UsbHostEventHandlerSetCalls(void);
int  Mock_UsbScsiAttachSetCalls(void);

/* ---------------- TCP/IP socket (dashboard) ---------------- */
void     Mock_TcpReset(void);
void     Mock_TcpSetConnected(bool connected);
void     Mock_TcpSetTxRoom(uint32_t room);   /* PutIsReady bytes */
void     Mock_TcpPushRx(const void *data, uint16_t len);
uint16_t Mock_TcpTxLen(void);
const uint8_t *Mock_TcpTxData(void);
int      Mock_TcpDisconnectCalls(void);
int      Mock_TcpServerOpenCalls(void);
uint16_t Mock_TcpLastPort(void);
bool     Mock_TcpWasResetSeen(void);

/* ---------------- Main_* accessors ---------------- */
typedef struct
{
    uint32_t uptimeMs;
    uint32_t speedMs;
    uint32_t loopRate;
    uint32_t cpuLoad;
    uint32_t ramTotal;
    uint32_t ramUsed;
    uint32_t heapReserved;
    uint32_t stackUsed;
    const char *ledMode;
    bool     allLedsOn;
    uint32_t resetHoldMs;
    uint32_t resetHoldThresholdMs;
} MockMainState;

extern MockMainState g_mockMain;

void Mock_MainDefaults(void);
int  Mock_MainRequestResetCalls(void);
int  Mock_MainToggleAllLedsCalls(void);
int  Mock_MainCycleLedModeCalls(void);
int  Mock_MainCycleSpeedCalls(void);

/* ---------------- Ethernet ---------------- */
void Mock_EthernetSetLink(bool up);
void Mock_EthernetSetIp(const char *ip);

/* ---------------- Console ---------------- */
void Mock_ConsoleSetMirror(const char *text, size_t len);

#endif /* TEST_HARMONY_MOCKS_H */
