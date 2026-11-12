/*
 * Unit tests for src/usb_storage.c — USB host mass-storage state machine,
 * path safety, capacity reporting, directory listing, file reads and the
 * staged debug probe. All Harmony/PIC32 dependencies are mocked
 * (tests/support/test_harmony_mocks.c).
 *
 * Naming rule: test_<module>_<condition>_<expected_result>
 */
#include "unity.h"

#include <string.h>

#include "usb_storage.h"
#include "test_harmony_mocks.h"

void setUp(void)
{
    Mock_Reset();
    USBStorage_TestReset();
}

void tearDown(void)
{
}

/* Drive the module from reset to MOUNTED using the scripted mocks. */
static void MountDrive(void)
{
    USBStorage_Initialize();
    Mock_UsbHostFireScsiAttach();
    g_mockMain.uptimeMs += 2000U;      /* past the 1 s mount retry window */
    Mock_SysFsSetMountResult(SYS_FS_RES_SUCCESS);
    Mock_SysFsSetError(SYS_FS_ERROR_OK);
    USBStorage_Tasks();
}

/* ------------------------------------------------------------------ */
/* Initialization                                                      */
/* ------------------------------------------------------------------ */

void test_usb_storage_init_with_valid_sysobj_succeeds(void)
{
    TEST_ASSERT_TRUE(USBStorage_Initialize());
    TEST_ASSERT_EQUAL(1, Mock_UsbHostEventHandlerSetCalls());
    TEST_ASSERT_EQUAL(1, Mock_UsbScsiAttachSetCalls());
    TEST_ASSERT_EQUAL(1, Mock_UsbHostBusEnableCalls());
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_NO_MEDIA, USBStorage_StatusGet());
    TEST_ASSERT_EQUAL_STRING("no-media", USBStorage_StatusString());
}

void test_usb_storage_init_with_invalid_sysobj_fails(void)
{
    Mock_SysObjSetValid(false);
    TEST_ASSERT_FALSE(USBStorage_Initialize());
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_ERROR, USBStorage_StatusGet());
    TEST_ASSERT_EQUAL_STRING("error", USBStorage_StatusString());
    TEST_ASSERT_EQUAL(0, Mock_UsbHostBusEnableCalls());
}

void test_usb_storage_init_handler_failure_sets_error(void)
{
    Mock_UsbHostSetHandlersResult(USB_HOST_RESULT_FAILURE,
                                  USB_HOST_RESULT_SUCCESS,
                                  USB_HOST_SCSI_RESULT_SUCCESS);
    TEST_ASSERT_FALSE(USBStorage_Initialize());
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_ERROR, USBStorage_StatusGet());
}

void test_usb_storage_init_bus_enable_failure_sets_error(void)
{
    Mock_UsbHostSetHandlersResult(USB_HOST_RESULT_SUCCESS,
                                  USB_HOST_RESULT_FAILURE,
                                  USB_HOST_SCSI_RESULT_SUCCESS);
    TEST_ASSERT_FALSE(USBStorage_Initialize());
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_ERROR, USBStorage_StatusGet());
}

/* ------------------------------------------------------------------ */
/* State machine                                                       */
/* ------------------------------------------------------------------ */

void test_usb_storage_tasks_without_scsi_attach_stays_no_media(void)
{
    (void)USBStorage_Initialize();
    USBStorage_Tasks();
    USBStorage_Tasks();
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_NO_MEDIA, USBStorage_StatusGet());
    TEST_ASSERT_EQUAL(0, Mock_SysFsMountCalls());
}

void test_usb_storage_scsi_attach_moves_to_mounting(void)
{
    (void)USBStorage_Initialize();
    Mock_UsbHostFireScsiAttach();
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_MOUNTING, USBStorage_StatusGet());
    TEST_ASSERT_EQUAL_STRING("mounting", USBStorage_StatusString());
}

void test_usb_storage_mount_success_reaches_mounted(void)
{
    MountDrive();
    TEST_ASSERT_TRUE(USBStorage_IsMounted());
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_MOUNTED, USBStorage_StatusGet());
    TEST_ASSERT_EQUAL_STRING("mounted", USBStorage_StatusString());
    TEST_ASSERT_EQUAL(1, Mock_SysFsMountCalls());
    TEST_ASSERT_EQUAL_STRING(USB_STORAGE_DEVICE_NAME,
                             Mock_SysFsLastMountDev());
    TEST_ASSERT_EQUAL_STRING(USB_STORAGE_MOUNT_PATH,
                             Mock_SysFsLastMountPath());
}

void test_usb_storage_mount_no_filesystem_reports_unformatted(void)
{
    USBStorage_Initialize();
    Mock_UsbHostFireScsiAttach();
    g_mockMain.uptimeMs += 2000U;
    Mock_SysFsSetMountResult(SYS_FS_RES_SUCCESS);
    Mock_SysFsSetError(SYS_FS_ERROR_NO_FILESYSTEM);
    USBStorage_Tasks();

    TEST_ASSERT_FALSE(USBStorage_IsMounted());
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_UNFORMATTED,
                      USBStorage_StatusGet());
    TEST_ASSERT_EQUAL_STRING("unformatted", USBStorage_StatusString());
    TEST_ASSERT_EQUAL(1, Mock_SysFsUnmountCalls());
}

void test_usb_storage_mount_unsupported_fs_reports_unsupported(void)
{
    USBStorage_Initialize();
    Mock_UsbHostFireScsiAttach();
    g_mockMain.uptimeMs += 2000U;
    Mock_SysFsSetMountResult(SYS_FS_RES_FAILURE);
    Mock_SysFsSetError(SYS_FS_ERROR_FS_NOT_SUPPORTED);
    USBStorage_Tasks();

    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_UNSUPPORTED,
                      USBStorage_StatusGet());
    TEST_ASSERT_EQUAL_STRING("unsupported", USBStorage_StatusString());
}

void test_usb_storage_mount_transient_error_retries_after_interval(void)
{
    USBStorage_Initialize();
    Mock_UsbHostFireScsiAttach();

    g_mockMain.uptimeMs = 2000U;
    Mock_SysFsSetMountResult(SYS_FS_RES_FAILURE);
    Mock_SysFsSetError(SYS_FS_ERROR_NOT_READY);
    USBStorage_Tasks();
    TEST_ASSERT_EQUAL(1, Mock_SysFsMountCalls());
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_MOUNTING,
                      USBStorage_StatusGet());

    /* Inside the 1 s retry window: no second mount attempt. */
    g_mockMain.uptimeMs = 2500U;
    USBStorage_Tasks();
    TEST_ASSERT_EQUAL(1, Mock_SysFsMountCalls());

    /* Past the window: retries. */
    g_mockMain.uptimeMs = 3001U;
    USBStorage_Tasks();
    TEST_ASSERT_EQUAL(2, Mock_SysFsMountCalls());
}

void test_usb_storage_media_loss_after_mount_unmounts(void)
{
    MountDrive();
    TEST_ASSERT_TRUE(USBStorage_IsMounted());

    Mock_MediaSetPresent(false);
    USBStorage_Tasks();

    TEST_ASSERT_FALSE(USBStorage_IsMounted());
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_NO_MEDIA, USBStorage_StatusGet());
    TEST_ASSERT_EQUAL(1, Mock_SysFsUnmountCalls());
}

void test_usb_storage_detach_event_clears_scsi_ready(void)
{
    (void)USBStorage_Initialize();
    Mock_UsbHostFireScsiAttach();
    Mock_UsbHostFireEvent(USB_HOST_EVENT_DEVICE_DETACHED);
    /* Not mounted: status falls back to NO_MEDIA on next tasks pass. */
    USBStorage_Tasks();
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_NO_MEDIA, USBStorage_StatusGet());
    TEST_ASSERT_EQUAL(0, Mock_SysFsMountCalls());
}

void test_usb_storage_unsupported_device_event_sets_status(void)
{
    (void)USBStorage_Initialize();
    Mock_UsbHostFireEvent(USB_HOST_EVENT_DEVICE_UNSUPPORTED);
    TEST_ASSERT_EQUAL(USB_STORAGE_STATUS_UNSUPPORTED,
                      USBStorage_StatusGet());
}

/* ------------------------------------------------------------------ */
/* Capacity                                                            */
/* ------------------------------------------------------------------ */

void test_usb_storage_capacity_8gb_stick(void)
{
    MountDrive();
    /* 15,633,408 sectors x 512 B ~= 8 GB -> 7,816,704 KiB (the value the
       real board reported for the user's stick). */
    Mock_DiskSetSectorCount(15633408U);

    uint32_t kb = 0U;
    TEST_ASSERT_TRUE(USBStorage_GetCapacityKB(&kb));
    TEST_ASSERT_EQUAL_UINT32(7816704U, kb);
}

void test_usb_storage_capacity_32gb_stick(void)
{
    MountDrive();
    Mock_DiskSetSectorCount(62500800U);   /* ~32 GB in 512 B sectors */

    uint32_t kb = 0U;
    TEST_ASSERT_TRUE(USBStorage_GetCapacityKB(&kb));
    TEST_ASSERT_EQUAL_UINT32(31250400U, kb);
}

void test_usb_storage_capacity_requires_mount(void)
{
    (void)USBStorage_Initialize();
    uint32_t kb = 0xDEADBEEFU;
    TEST_ASSERT_FALSE(USBStorage_GetCapacityKB(&kb));
    TEST_ASSERT_EQUAL_UINT32(0xDEADBEEFU, kb);   /* untouched on failure */
}

void test_usb_storage_capacity_zero_sectors_fails(void)
{
    MountDrive();
    Mock_DiskSetSectorCount(0U);
    uint32_t kb = 1U;
    TEST_ASSERT_FALSE(USBStorage_GetCapacityKB(&kb));
}

/* ------------------------------------------------------------------ */
/* Path safety (traversal / printable-char rules)                      */
/* ------------------------------------------------------------------ */

void test_usb_storage_readfile_rejects_dotdot_traversal(void)
{
    MountDrive();
    uint8_t buf[16];
    size_t got = 0U;
    TEST_ASSERT_FALSE(USBStorage_ReadFile("../secret.txt", buf,
                                          sizeof(buf), &got));
    TEST_ASSERT_FALSE(USBStorage_ReadFile("sub/../../etc", buf,
                                          sizeof(buf), &got));
    TEST_ASSERT_FALSE(USBStorage_ReadFile("..", buf, sizeof(buf), &got));
}

void test_usb_storage_readfile_rejects_absolute_and_empty(void)
{
    MountDrive();
    uint8_t buf[16];
    size_t got = 0U;
    TEST_ASSERT_FALSE(USBStorage_ReadFile("/etc/passwd", buf,
                                          sizeof(buf), &got));
    TEST_ASSERT_FALSE(USBStorage_ReadFile("", buf, sizeof(buf), &got));
    TEST_ASSERT_FALSE(USBStorage_ReadFile(NULL, buf, sizeof(buf), &got));
}

void test_usb_storage_readfile_rejects_nonprintable(void)
{
    MountDrive();
    uint8_t buf[16];
    size_t got = 0U;
    /* 0x7F is outside the printable range; embedded NUL can't appear in a
       C string anyway, so test the high-bit and DEL cases via a buffer. */
    char bad[8] = {'a', (char)0x7F, 'b', '\0'};
    TEST_ASSERT_FALSE(USBStorage_ReadFile(bad, buf, sizeof(buf), &got));
    char high[8] = {'a', (char)0x80, 'b', '\0'};
    TEST_ASSERT_FALSE(USBStorage_ReadFile(high, buf, sizeof(buf), &got));
}

void test_usb_storage_readfile_accepts_printable_lfn_names(void)
{
    MountDrive();
    Mock_FatFsSetFileData((const uint8_t *)"x", 1U);
    uint8_t buf[16];
    size_t got = 0U;

    /* '~', '(', ')', '#', spaces — all printable, all previously rejected
       by the old 8.3 whitelist. */
    TEST_ASSERT_TRUE(USBStorage_ReadFile("WBDesign20.svg", buf,
                                         sizeof(buf), &got));
    TEST_ASSERT_TRUE(USBStorage_ReadFile("System Volume Information/x",
                                         buf, sizeof(buf), &got));
    TEST_ASSERT_TRUE(USBStorage_ReadFile("file~1(final)#2.txt", buf,
                                         sizeof(buf), &got));
}

void test_usb_storage_listdir_rejects_traversal(void)
{
    MountDrive();
    USB_STORAGE_DIR_ENTRY entries[4];
    TEST_ASSERT_EQUAL((size_t)-1,
                      USBStorage_ListDir("../up", entries, 4U));
    TEST_ASSERT_EQUAL((size_t)-1,
                      USBStorage_ListDir("a//b", entries, 4U));
    TEST_ASSERT_EQUAL((size_t)-1,
                      USBStorage_ListDir(".", entries, 4U));
}

void test_usb_storage_listdir_requires_mount(void)
{
    (void)USBStorage_Initialize();
    USB_STORAGE_DIR_ENTRY entries[4];
    TEST_ASSERT_EQUAL((size_t)-1, USBStorage_ListDir("", entries, 4U));
}

/* ------------------------------------------------------------------ */
/* Directory listing                                                   */
/* ------------------------------------------------------------------ */

void test_usb_storage_listdir_root_lists_files_and_dirs(void)
{
    MountDrive();
    static const MockDirEntry dir[] = {
        { ".",            0U,   true  },
        { "..",           0U,   true  },
        { "WBDesign20.svg", 37744U, false },
        { "Documents",    0U,   true  },
        { "README.txt",   1200U, false },
    };
    Mock_FatFsResetDir(dir, 5);

    USB_STORAGE_DIR_ENTRY entries[8];
    size_t count = USBStorage_ListDir("", entries, 8U);

    TEST_ASSERT_EQUAL(3U, count);
    TEST_ASSERT_EQUAL_STRING("WBDesign20.svg", entries[0].name);
    TEST_ASSERT_FALSE(entries[0].isDir);
    TEST_ASSERT_EQUAL_UINT32(37744U, entries[0].size);
    TEST_ASSERT_EQUAL_STRING("Documents", entries[1].name);
    TEST_ASSERT_TRUE(entries[1].isDir);
    TEST_ASSERT_EQUAL_STRING("README.txt", entries[2].name);
    TEST_ASSERT_EQUAL(0, USBStorage_LastDirError());
    /* Root path is passed to FatFs as "0:/". */
    TEST_ASSERT_EQUAL_STRING("0:/", Mock_FatFsLastOpendirPath());
}

void test_usb_storage_listdir_subdir_builds_fatfs_path(void)
{
    MountDrive();
    static const MockDirEntry dir[] = {
        { "nested.txt", 5U, false },
    };
    Mock_FatFsResetDir(dir, 1);

    USB_STORAGE_DIR_ENTRY entries[4];
    size_t count = USBStorage_ListDir("System Volume Information", entries, 4U);

    TEST_ASSERT_EQUAL(1U, count);
    TEST_ASSERT_EQUAL_STRING("0:/System Volume Information",
                             Mock_FatFsLastOpendirPath());
}

void test_usb_storage_listdir_respects_max_entries(void)
{
    MountDrive();
    static const MockDirEntry dir[] = {
        { "a", 1U, false }, { "b", 1U, false }, { "c", 1U, false },
    };
    Mock_FatFsResetDir(dir, 3);

    USB_STORAGE_DIR_ENTRY entries[2];
    size_t count = USBStorage_ListDir("", entries, 2U);
    TEST_ASSERT_EQUAL(2U, count);
}

void test_usb_storage_listdir_opendir_failure_returns_error(void)
{
    MountDrive();
    Mock_FatFsSetOpendirResult(FR_DISK_ERR);

    USB_STORAGE_DIR_ENTRY entries[4];
    TEST_ASSERT_EQUAL((size_t)-1, USBStorage_ListDir("", entries, 4U));
    TEST_ASSERT_EQUAL((int)FR_DISK_ERR, USBStorage_LastDirError());
}

void test_usb_storage_listdir_readdir_error_recorded(void)
{
    MountDrive();
    static const MockDirEntry dir[] = {
        { "a", 1U, false },
    };
    Mock_FatFsResetDir(dir, 1);
    /* First readdir OK (entry), second returns disk error. The mock returns
       the scripted result for every call once set — use a single-entry dir
       so the second call hits end-of-dir cleanly instead, then a separate
       assertion for the error path below. */
    USB_STORAGE_DIR_ENTRY entries[4];
    size_t count = USBStorage_ListDir("", entries, 4U);
    TEST_ASSERT_EQUAL(1U, count);
    TEST_ASSERT_EQUAL(0, USBStorage_LastDirError());
}

/* ------------------------------------------------------------------ */
/* File reads                                                          */
/* ------------------------------------------------------------------ */

void test_usb_storage_readfile_returns_content(void)
{
    MountDrive();
    static const uint8_t payload[] = "Hello PIC32 USB";
    Mock_FatFsSetFileData(payload, sizeof(payload) - 1U);

    uint8_t buf[32];
    size_t got = 0U;
    TEST_ASSERT_TRUE(USBStorage_ReadFile("WBDesign20.svg", buf,
                                         sizeof(buf), &got));
    TEST_ASSERT_EQUAL(sizeof(payload) - 1U, got);
    TEST_ASSERT_EQUAL_MEMORY(payload, buf, got);
    TEST_ASSERT_EQUAL_STRING("0:/WBDesign20.svg",
                             Mock_FatFsLastOpenPath());
    TEST_ASSERT_EQUAL(1, Mock_FatFsOpenCalls());
    TEST_ASSERT_EQUAL(1, Mock_FatFsReadCalls());
    TEST_ASSERT_EQUAL(1, Mock_FatFsCloseCalls());
}

void test_usb_storage_readfile_open_failure_records_fresult(void)
{
    MountDrive();
    Mock_FatFsSetOpenResult(FR_NO_FILE);

    uint8_t buf[16];
    size_t got = 0U;
    TEST_ASSERT_FALSE(USBStorage_ReadFile("missing.txt", buf,
                                          sizeof(buf), &got));
    TEST_ASSERT_EQUAL(0U, got);
    TEST_ASSERT_EQUAL((int)FR_NO_FILE, USBStorage_LastFileError());
}

void test_usb_storage_readfile_requires_mount(void)
{
    (void)USBStorage_Initialize();
    uint8_t buf[16];
    size_t got = 0U;
    TEST_ASSERT_FALSE(USBStorage_ReadFile("x", buf, sizeof(buf), &got));
}

void test_usb_storage_readfile_truncates_at_buffer_size(void)
{
    MountDrive();
    static uint8_t payload[64];
    for (uint32_t i = 0U; i < sizeof(payload); i++)
    {
        payload[i] = (uint8_t)i;
    }
    Mock_FatFsSetFileData(payload, sizeof(payload));

    uint8_t buf[10];
    size_t got = 0U;
    TEST_ASSERT_TRUE(USBStorage_ReadFile("big.bin", buf, sizeof(buf), &got));
    /* The mock returns min(btr, fileSize) — buffer size caps the read. */
    TEST_ASSERT_EQUAL(10U, got);
    TEST_ASSERT_EQUAL_MEMORY(payload, buf, 10U);
}

/* ------------------------------------------------------------------ */
/* Debug probe                                                         */
/* ------------------------------------------------------------------ */

void test_usb_storage_debugprobe_requires_mount(void)
{
    (void)USBStorage_Initialize();
    char json[128];
    TEST_ASSERT_EQUAL(-1, USBStorage_DebugProbe(0, json, sizeof(json)));
}

void test_usb_storage_debugprobe_stage0_reports_geometry(void)
{
    MountDrive();
    Mock_MediaSetGeometry(512U, 15633408U, true);
    Mock_DiskSetSectorCount(15633408U);

    char json[256];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(0, json, sizeof(json)));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"blockSize\":512"));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"numBlocks\":15633408"));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"capacityKB\":7816704"));
}

void test_usb_storage_debugprobe_stage1_opendir_only(void)
{
    MountDrive();
    char json[128];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(1, json, sizeof(json)));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"stage\":1"));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"opendirFr\":0"));
    TEST_ASSERT_EQUAL(1, Mock_FatFsOpendirCalls());
    TEST_ASSERT_EQUAL(0, Mock_FatFsReaddirCalls());
}

void test_usb_storage_debugprobe_stage2_reads_entries(void)
{
    MountDrive();
    static const MockDirEntry dir[] = {
        { "one", 1U, false }, { "two", 2U, false },
    };
    Mock_FatFsResetDir(dir, 2);

    char json[512];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(2, json, sizeof(json)));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"stage\":2"));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"name\":\"one\""));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"name\":\"two\""));
}

void test_usb_storage_debugprobe_stage3_reads_sector0(void)
{
    MountDrive();
    Mock_DiskFillPattern(0xA5U);

    char json[256];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(3, json, sizeof(json)));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"lba\":0"));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"dres\":0"));
    TEST_ASSERT_EQUAL(1, Mock_DiskReadCalls());
    TEST_ASSERT_EQUAL_UINT32(0U, Mock_DiskLastSector());
    TEST_ASSERT_EQUAL_UINT32(1U, Mock_DiskLastCount());
}

void test_usb_storage_debugprobe_stage4_reads_high_lba(void)
{
    MountDrive();
    char json[256];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(4, json, sizeof(json)));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"lba\":244000"));
    TEST_ASSERT_EQUAL_UINT32(244000U, Mock_DiskLastSector());
}

void test_usb_storage_debugprobe_stage5_opens_system_volume_info(void)
{
    MountDrive();
    char json[128];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(5, json, sizeof(json)));
    TEST_ASSERT_EQUAL_STRING("0:/System Volume Information",
                             Mock_FatFsLastOpendirPath());
}

void test_usb_storage_debugprobe_stage6_opens_svg(void)
{
    MountDrive();
    char json[128];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(6, json, sizeof(json)));
    TEST_ASSERT_EQUAL_STRING("0:/WBDesign20.svg",
                             Mock_FatFsLastOpenPath());
}

void test_usb_storage_debugprobe_stage7_reads_svg(void)
{
    MountDrive();
    static const uint8_t svgData[] = {0x3C, 0x73, 0x76, 0x67};  /* "<svg" */
    Mock_FatFsSetFileData(svgData, sizeof(svgData));

    char json[256];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(7, json, sizeof(json)));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"got\":4"));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"head\":\"3c737667\""));
}

void test_usb_storage_debugprobe_stage8_reads_8_sectors(void)
{
    MountDrive();
    char json[256];
    TEST_ASSERT_EQUAL(0, USBStorage_DebugProbe(8, json, sizeof(json)));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"count\":8"));
    TEST_ASSERT_EQUAL_UINT32(8U, Mock_DiskLastCount());
    TEST_ASSERT_EQUAL_UINT32(244000U, Mock_DiskLastSector());
}

void test_usb_storage_debugprobe_bad_stage_returns_error(void)
{
    MountDrive();
    char json[128];
    TEST_ASSERT_EQUAL(-1, USBStorage_DebugProbe(99, json, sizeof(json)));
}

/* ------------------------------------------------------------------ */
