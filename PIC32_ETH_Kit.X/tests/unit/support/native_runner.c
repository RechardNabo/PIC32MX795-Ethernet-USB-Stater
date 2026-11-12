/*
 * Native test runner (no Ruby required).
 *
 * Ceedling generates its own per-file runners; this file exists so the
 * suite also runs with plain GCC + make. It is compiled three times with
 * -DTEST_SUITE_NVM / -DTEST_SUITE_USB / -DTEST_SUITE_DASH, producing one
 * runner executable per test module — each links exactly one test_*.c,
 * so that file's setUp()/tearDown() is the single definition Unity calls.
 *
 * Not picked up by Ceedling's test_*.c discovery (name doesn't match).
 */
#include "unity.h"
#include <string.h>  /* strstr — runtime test filter */

#if defined(TEST_SUITE_NVM)

void test_crc32_empty_is_zero(void);
void test_crc32_check_value_123456789(void);
void test_crc32_single_byte_A(void);
void test_crc32_differs_on_length(void);
void test_staging_roundtrip_word_aligned(void);
void test_staging_crosses_page_boundary(void);
void test_staging_partial_word_zero_padded(void);
void test_staging_append_after_failure_stays_failed(void);
void test_word_program_requires_erased_page(void);
void test_flag_write_then_read(void);
void test_flag_clear_erases_page(void);

#elif defined(TEST_SUITE_USB)

void test_usb_storage_init_with_valid_sysobj_succeeds(void);
void test_usb_storage_init_with_invalid_sysobj_fails(void);
void test_usb_storage_init_handler_failure_sets_error(void);
void test_usb_storage_init_bus_enable_failure_sets_error(void);
void test_usb_storage_tasks_without_scsi_attach_stays_no_media(void);
void test_usb_storage_scsi_attach_moves_to_mounting(void);
void test_usb_storage_mount_success_reaches_mounted(void);
void test_usb_storage_mount_no_filesystem_reports_unformatted(void);
void test_usb_storage_mount_unsupported_fs_reports_unsupported(void);
void test_usb_storage_mount_transient_error_retries_after_interval(void);
void test_usb_storage_media_loss_after_mount_unmounts(void);
void test_usb_storage_detach_event_clears_scsi_ready(void);
void test_usb_storage_unsupported_device_event_sets_status(void);
void test_usb_storage_capacity_8gb_stick(void);
void test_usb_storage_capacity_32gb_stick(void);
void test_usb_storage_capacity_requires_mount(void);
void test_usb_storage_capacity_zero_sectors_fails(void);
void test_usb_storage_readfile_rejects_dotdot_traversal(void);
void test_usb_storage_readfile_rejects_absolute_and_empty(void);
void test_usb_storage_readfile_rejects_nonprintable(void);
void test_usb_storage_readfile_accepts_printable_lfn_names(void);
void test_usb_storage_listdir_rejects_traversal(void);
void test_usb_storage_listdir_requires_mount(void);
void test_usb_storage_listdir_root_lists_files_and_dirs(void);
void test_usb_storage_listdir_subdir_builds_fatfs_path(void);
void test_usb_storage_listdir_respects_max_entries(void);
void test_usb_storage_listdir_opendir_failure_returns_error(void);
void test_usb_storage_listdir_readdir_error_recorded(void);
void test_usb_storage_readfile_returns_content(void);
void test_usb_storage_readfile_open_failure_records_fresult(void);
void test_usb_storage_readfile_requires_mount(void);
void test_usb_storage_readfile_truncates_at_buffer_size(void);
void test_usb_storage_debugprobe_requires_mount(void);
void test_usb_storage_debugprobe_stage0_reports_geometry(void);
void test_usb_storage_debugprobe_stage1_opendir_only(void);
void test_usb_storage_debugprobe_stage2_reads_entries(void);
void test_usb_storage_debugprobe_stage3_reads_sector0(void);
void test_usb_storage_debugprobe_stage4_reads_high_lba(void);
void test_usb_storage_debugprobe_stage5_opens_system_volume_info(void);
void test_usb_storage_debugprobe_stage6_opens_svg(void);
void test_usb_storage_debugprobe_stage7_reads_svg(void);
void test_usb_storage_debugprobe_stage8_reads_8_sectors(void);
void test_usb_storage_debugprobe_bad_stage_returns_error(void);

#else /* TEST_SUITE_DASH */

void test_dashboard_root_serves_html_shell(void);
void test_dashboard_unknown_route_serves_shell(void);
void test_dashboard_api_leds_returns_valid_json(void);
void test_dashboard_api_switches_reports_portd_state(void);
void test_dashboard_api_resources_reports_metrics(void);
void test_dashboard_api_network_reports_link_and_ip(void);
void test_dashboard_api_network_link_down(void);
void test_dashboard_api_status_streams_escaped_console(void);
void test_dashboard_api_reset_requests_board_reset(void);
void test_dashboard_cmd_toggle_acks_and_toggles(void);
void test_dashboard_cmd_mode_and_speed_cycle(void);
void test_dashboard_api_usbstatus_unmounted(void);
void test_dashboard_api_usbstatus_mounted_reports_capacity(void);
void test_dashboard_api_usbfiles_lists_directory(void);
void test_dashboard_api_usbfiles_percent_decodes_path(void);
void test_dashboard_api_usbfiles_rejects_traversal(void);
void test_dashboard_api_usbfile_returns_hex_preview(void);
void test_dashboard_api_usbdebug_returns_probe_json(void);
void test_dashboard_ota_upload_stages_image_and_acks(void);

#endif

int main(int argc, char **argv)
{
    /* Optional runtime filter: `test_runner_nvm.exe staging` runs only
       tests whose names contain the argument. */
    const char *test_filter = (argc > 1) ? argv[1] : NULL;
#define RUN_TEST_F(fn)                                                       \
    do {                                                                     \
        if (test_filter == NULL || strstr(#fn, test_filter) != NULL) {        \
            RUN_TEST(fn);                                                    \
        }                                                                    \
    } while (0)

    UNITY_BEGIN();

#if defined(TEST_SUITE_NVM)
    RUN_TEST_F(test_crc32_empty_is_zero);
    RUN_TEST_F(test_crc32_check_value_123456789);
    RUN_TEST_F(test_crc32_single_byte_A);
    RUN_TEST_F(test_crc32_differs_on_length);
    RUN_TEST_F(test_staging_roundtrip_word_aligned);
    RUN_TEST_F(test_staging_crosses_page_boundary);
    RUN_TEST_F(test_staging_partial_word_zero_padded);
    RUN_TEST_F(test_staging_append_after_failure_stays_failed);
    RUN_TEST_F(test_word_program_requires_erased_page);
    RUN_TEST_F(test_flag_write_then_read);
    RUN_TEST_F(test_flag_clear_erases_page);

#elif defined(TEST_SUITE_USB)
    RUN_TEST_F(test_usb_storage_init_with_valid_sysobj_succeeds);
    RUN_TEST_F(test_usb_storage_init_with_invalid_sysobj_fails);
    RUN_TEST_F(test_usb_storage_init_handler_failure_sets_error);
    RUN_TEST_F(test_usb_storage_init_bus_enable_failure_sets_error);
    RUN_TEST_F(test_usb_storage_tasks_without_scsi_attach_stays_no_media);
    RUN_TEST_F(test_usb_storage_scsi_attach_moves_to_mounting);
    RUN_TEST_F(test_usb_storage_mount_success_reaches_mounted);
    RUN_TEST_F(test_usb_storage_mount_no_filesystem_reports_unformatted);
    RUN_TEST_F(test_usb_storage_mount_unsupported_fs_reports_unsupported);
    RUN_TEST_F(test_usb_storage_mount_transient_error_retries_after_interval);
    RUN_TEST_F(test_usb_storage_media_loss_after_mount_unmounts);
    RUN_TEST_F(test_usb_storage_detach_event_clears_scsi_ready);
    RUN_TEST_F(test_usb_storage_unsupported_device_event_sets_status);
    RUN_TEST_F(test_usb_storage_capacity_8gb_stick);
    RUN_TEST_F(test_usb_storage_capacity_32gb_stick);
    RUN_TEST_F(test_usb_storage_capacity_requires_mount);
    RUN_TEST_F(test_usb_storage_capacity_zero_sectors_fails);
    RUN_TEST_F(test_usb_storage_readfile_rejects_dotdot_traversal);
    RUN_TEST_F(test_usb_storage_readfile_rejects_absolute_and_empty);
    RUN_TEST_F(test_usb_storage_readfile_rejects_nonprintable);
    RUN_TEST_F(test_usb_storage_readfile_accepts_printable_lfn_names);
    RUN_TEST_F(test_usb_storage_listdir_rejects_traversal);
    RUN_TEST_F(test_usb_storage_listdir_requires_mount);
    RUN_TEST_F(test_usb_storage_listdir_root_lists_files_and_dirs);
    RUN_TEST_F(test_usb_storage_listdir_subdir_builds_fatfs_path);
    RUN_TEST_F(test_usb_storage_listdir_respects_max_entries);
    RUN_TEST_F(test_usb_storage_listdir_opendir_failure_returns_error);
    RUN_TEST_F(test_usb_storage_listdir_readdir_error_recorded);
    RUN_TEST_F(test_usb_storage_readfile_returns_content);
    RUN_TEST_F(test_usb_storage_readfile_open_failure_records_fresult);
    RUN_TEST_F(test_usb_storage_readfile_requires_mount);
    RUN_TEST_F(test_usb_storage_readfile_truncates_at_buffer_size);
    RUN_TEST_F(test_usb_storage_debugprobe_requires_mount);
    RUN_TEST_F(test_usb_storage_debugprobe_stage0_reports_geometry);
    RUN_TEST_F(test_usb_storage_debugprobe_stage1_opendir_only);
    RUN_TEST_F(test_usb_storage_debugprobe_stage2_reads_entries);
    RUN_TEST_F(test_usb_storage_debugprobe_stage3_reads_sector0);
    RUN_TEST_F(test_usb_storage_debugprobe_stage4_reads_high_lba);
    RUN_TEST_F(test_usb_storage_debugprobe_stage5_opens_system_volume_info);
    RUN_TEST_F(test_usb_storage_debugprobe_stage6_opens_svg);
    RUN_TEST_F(test_usb_storage_debugprobe_stage7_reads_svg);
    RUN_TEST_F(test_usb_storage_debugprobe_stage8_reads_8_sectors);
    RUN_TEST_F(test_usb_storage_debugprobe_bad_stage_returns_error);

#else /* TEST_SUITE_DASH */
    RUN_TEST_F(test_dashboard_root_serves_html_shell);
    RUN_TEST_F(test_dashboard_unknown_route_serves_shell);
    RUN_TEST_F(test_dashboard_api_leds_returns_valid_json);
    RUN_TEST_F(test_dashboard_api_switches_reports_portd_state);
    RUN_TEST_F(test_dashboard_api_resources_reports_metrics);
    RUN_TEST_F(test_dashboard_api_network_reports_link_and_ip);
    RUN_TEST_F(test_dashboard_api_network_link_down);
    RUN_TEST_F(test_dashboard_api_status_streams_escaped_console);
    RUN_TEST_F(test_dashboard_api_reset_requests_board_reset);
    RUN_TEST_F(test_dashboard_cmd_toggle_acks_and_toggles);
    RUN_TEST_F(test_dashboard_cmd_mode_and_speed_cycle);
    RUN_TEST_F(test_dashboard_api_usbstatus_unmounted);
    RUN_TEST_F(test_dashboard_api_usbstatus_mounted_reports_capacity);
    RUN_TEST_F(test_dashboard_api_usbfiles_lists_directory);
    RUN_TEST_F(test_dashboard_api_usbfiles_percent_decodes_path);
    RUN_TEST_F(test_dashboard_api_usbfiles_rejects_traversal);
    RUN_TEST_F(test_dashboard_api_usbfile_returns_hex_preview);
    RUN_TEST_F(test_dashboard_api_usbdebug_returns_probe_json);
    RUN_TEST_F(test_dashboard_ota_upload_stages_image_and_acks);
#endif

    return UNITY_END();
}
