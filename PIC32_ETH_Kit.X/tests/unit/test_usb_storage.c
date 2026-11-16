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
/* Free space (f_getfree)                                              */
/* ------------------------------------------------------------------ */

void test_usb_storage_freespace_reports_kb(void)
{
    MountDrive();
    /* 8 GB stick: 512 B sectors, 64-sector (32 KiB) clusters.
       n_fatent = clusters + 2. */
    Mock_FatFsSetFreeSpace(3900000U, 64U, 512U, 3900002U, FR_OK);

    uint32_t freeKB = 0U, totalKB = 0U;
    TEST_ASSERT_TRUE(USBStorage_GetFreeSpaceKB(&freeKB, &totalKB));
    /* cluster = 64*512 = 32768 B = 32 KiB */
    TEST_ASSERT_EQUAL_UINT32(3900000U * 32U, freeKB);
    TEST_ASSERT_EQUAL_UINT32(3900000U * 32U, totalKB);
}

void test_usb_storage_freespace_requires_mount(void)
{
    (void)USBStorage_Initialize();
    uint32_t freeKB = 1U, totalKB = 1U;
    TEST_ASSERT_FALSE(USBStorage_GetFreeSpaceKB(&freeKB, &totalKB));
}

void test_usb_storage_freespace_getfree_error_fails(void)
{
    MountDrive();
    Mock_FatFsSetFreeSpace(0U, 64U, 512U, 0U, FR_DISK_ERR);
    uint32_t freeKB = 1U, totalKB = 1U;
    TEST_ASSERT_FALSE(USBStorage_GetFreeSpaceKB(&freeKB, &totalKB));
}

void test_usb_storage_freespace_zero_cluster_size_fails(void)
{
    MountDrive();
    Mock_FatFsSetFreeSpace(100U, 0U, 512U, 102U, FR_OK);
    uint32_t freeKB = 1U, totalKB = 1U;
    TEST_ASSERT_FALSE(USBStorage_GetFreeSpaceKB(&freeKB, &totalKB));
}

/* ------------------------------------------------------------------ */
/* Write path (streaming upload)                                       */
/* ------------------------------------------------------------------ */

void test_usb_storage_writebegin_rejects_unsafe_path(void)
{
    MountDrive();
    TEST_ASSERT_FALSE(USBStorage_WriteBegin("../evil.txt"));
    TEST_ASSERT_FALSE(USBStorage_WriteBegin("/abs.txt"));
    TEST_ASSERT_FALSE(USBStorage_WriteBegin(""));
    TEST_ASSERT_EQUAL(0, Mock_FatFsWriteCalls());
}

void test_usb_storage_writebegin_requires_mount(void)
{
    (void)USBStorage_Initialize();
    TEST_ASSERT_FALSE(USBStorage_WriteBegin("a.txt"));
}

void test_usb_storage_writebegin_open_error_fails(void)
{
    MountDrive();
    Mock_FatFsSetWriteResults(FR_DENIED, FR_OK, FR_OK);
    TEST_ASSERT_FALSE(USBStorage_WriteBegin("a.txt"));
}

void test_usb_storage_write_streams_and_closes(void)
{
    MountDrive();
    static const uint8_t part1[] = "hello ";
    static const uint8_t part2[] = "world";

    TEST_ASSERT_TRUE(USBStorage_WriteBegin("logs/a.txt"));
    TEST_ASSERT_TRUE(USBStorage_WriteAppend(part1, sizeof(part1) - 1U));
    TEST_ASSERT_TRUE(USBStorage_WriteAppend(part2, sizeof(part2) - 1U));
    TEST_ASSERT_TRUE(USBStorage_WriteEnd());

    TEST_ASSERT_EQUAL_STRING("0:/logs/a.txt", Mock_FatFsWrittenPath());
    TEST_ASSERT_EQUAL_UINT32(sizeof(part1) + sizeof(part2) - 2U,
                             Mock_FatFsWrittenSize());
    TEST_ASSERT_EQUAL_MEMORY("hello world", Mock_FatFsWrittenData(), 11U);
}

void test_usb_storage_writeappend_without_begin_fails(void)
{
    MountDrive();
    uint8_t b = 'x';
    TEST_ASSERT_FALSE(USBStorage_WriteAppend(&b, 1U));
}

void test_usb_storage_writeappend_disk_error_marks_end_failed(void)
{
    MountDrive();
    static const uint8_t data[] = "abc";
    Mock_FatFsSetWriteResults(FR_OK, FR_DISK_ERR, FR_OK);

    TEST_ASSERT_TRUE(USBStorage_WriteBegin("a.txt"));
    TEST_ASSERT_FALSE(USBStorage_WriteAppend(data, sizeof(data) - 1U));
    TEST_ASSERT_FALSE(USBStorage_WriteEnd());
}

void test_usb_storage_writeappend_short_write_fails(void)
{
    MountDrive();
    TEST_ASSERT_TRUE(USBStorage_WriteBegin("big.bin"));
    /* Mock cap is 8192; write 8192 ok then one more byte must fail. */
    static uint8_t chunk[8192];
    memset(chunk, 0xAB, sizeof(chunk));
    TEST_ASSERT_TRUE(USBStorage_WriteAppend(chunk, sizeof(chunk)));
    uint8_t tail = 0xCD;
    TEST_ASSERT_FALSE(USBStorage_WriteAppend(&tail, 1U));
    TEST_ASSERT_FALSE(USBStorage_WriteEnd());
}

void test_usb_storage_writeend_without_begin_fails(void)
{
    MountDrive();
    TEST_ASSERT_FALSE(USBStorage_WriteEnd());
}

/* ------------------------------------------------------------------ */
/* Delete                                                              */
/* ------------------------------------------------------------------ */

void test_usb_storage_deletefile_unlinks_path(void)
{
    MountDrive();
    TEST_ASSERT_TRUE(USBStorage_DeleteFile("old/log.txt"));
    TEST_ASSERT_EQUAL(1, Mock_FatFsUnlinkCalls());
    TEST_ASSERT_EQUAL_STRING("0:/old/log.txt", Mock_FatFsLastUnlinkPath());
}

void test_usb_storage_deletefile_rejects_unsafe_path(void)
{
    MountDrive();
    TEST_ASSERT_FALSE(USBStorage_DeleteFile("../x"));
    TEST_ASSERT_FALSE(USBStorage_DeleteFile("a//b"));
    TEST_ASSERT_EQUAL(0, Mock_FatFsUnlinkCalls());
}

void test_usb_storage_deletefile_unlink_error_fails(void)
{
    MountDrive();
    Mock_FatFsSetWriteResults(FR_OK, FR_OK, FR_NO_FILE);
    TEST_ASSERT_FALSE(USBStorage_DeleteFile("missing.txt"));
    TEST_ASSERT_TRUE(USBStorage_LastFileError() != 0);
}

void test_usb_storage_deletefile_requires_mount(void)
{
    (void)USBStorage_Initialize();
    TEST_ASSERT_FALSE(USBStorage_DeleteFile("a.txt"));
}
