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
void test_usb_storage_freespace_reports_kb(void);
void test_usb_storage_freespace_requires_mount(void);
void test_usb_storage_freespace_getfree_error_fails(void);
void test_usb_storage_freespace_zero_cluster_size_fails(void);
void test_usb_storage_writebegin_rejects_unsafe_path(void);
void test_usb_storage_writebegin_requires_mount(void);
void test_usb_storage_writebegin_open_error_fails(void);
void test_usb_storage_write_streams_and_closes(void);
void test_usb_storage_writeappend_without_begin_fails(void);
void test_usb_storage_writeappend_disk_error_marks_end_failed(void);
void test_usb_storage_writeappend_short_write_fails(void);
void test_usb_storage_writeend_without_begin_fails(void);
void test_usb_storage_deletefile_unlinks_path(void);
void test_usb_storage_deletefile_rejects_unsafe_path(void);
void test_usb_storage_deletefile_unlink_error_fails(void);
void test_usb_storage_deletefile_requires_mount(void);

#elif defined(TEST_SUITE_CAN)

void test_can_send_valid_frame_counts_tx(void);
void test_can_send_rejects_bad_args(void);
void test_can_send_counts_failure(void);
void test_can_protocol_id_encodes_priority_src_dst_type(void);
void test_can_id_macros_roundtrip(void);
void test_can_rx_inject_lands_in_ring(void);
void test_can_rx_ring_overflow_drops(void);
void test_can_rx_flush_empties(void);
void test_can_state_ok_and_bus_off(void);
void test_can_stats_track_rx_total(void);

#elif defined(TEST_SUITE_MODBUS)

void test_modbus_reg0_magic(void);
void test_modbus_reg1_3_version_digits(void);
void test_modbus_reg6_8_ip_octets(void);
void test_modbus_reg9_ip_last_octet(void);
void test_modbus_reg10_nodeid_default_and_write(void);
void test_modbus_write_rejects_bad_nodeid(void);
void test_modbus_write_rejects_ro_register(void);
void test_modbus_read_reserved_returns_zero(void);
void test_modbus_read_above_max_faults(void);
void test_modbus_fc3_read_magic_version_ip(void);
void test_modbus_fc4_input_registers_alias(void);
void test_modbus_fc3_zero_quantity_exception(void);
void test_modbus_fc3_qty_over_125_exception(void);
void test_modbus_fc3_range_past_map_faults(void);
void test_modbus_unknown_function_exception(void);
void test_modbus_nonzero_protocol_id_dropped(void);
void test_modbus_fc6_write_nodeid_ok(void);
void test_modbus_fc6_readonly_register_exception(void);
void test_modbus_fc6_bad_value_exception(void);
void test_modbus_fc16_write_nodeid_ok(void);
void test_modbus_fc16_bad_bytecount_exception(void);
void test_modbus_tasks_listens_on_502(void);
void test_modbus_fc3_over_socket(void);
void test_modbus_short_frame_waits_for_more(void);

#elif defined(TEST_SUITE_TCPCON)

void test_tcpconsole_listener_opens_on_2323(void);
void test_tcpconsole_connect_sends_banner(void);
void test_tcpconsole_greeting_includes_mirror_tail(void);
void test_tcpconsole_output_streams_while_connected(void);
void test_tcpconsole_output_dropped_before_connect(void);
void test_tcpconsole_disconnect_resets_and_reconnects(void);
void test_tcpconsole_rx_feeds_console_input(void);
void test_tcpconsole_rx_echoes_input(void);
void test_tcpconsole_crlf_normalized(void);
void test_tcpconsole_telnet_iac_swallowed(void);
void test_tcpconsole_partial_rx_chunks(void);
void test_tcpconsole_input_ring_overflow_drops(void);
void test_tcpconsole_tx_fifo_overflow_does_not_crash(void);

#elif defined(TEST_SUITE_NTP)

void test_ntp_init_not_synced_default_server(void);
void test_ntp_setserver_valid(void);
void test_ntp_setserver_rejects_bad(void);
void test_ntp_waits_for_first_delay(void);
void test_ntp_waits_for_link(void);
void test_ntp_sends_request_after_delay(void);
void test_ntp_syncs_on_valid_reply(void);
void test_ntp_rejects_bad_mode_reply(void);
void test_ntp_rejects_stratum_zero(void);
void test_ntp_rejects_short_reply(void);
void test_ntp_times_out_without_reply(void);
void test_ntp_requestsync_forces_poll(void);
void test_ntp_next_sync_after_success_is_hourly(void);

#elif defined(TEST_SUITE_SETTINGS)

void test_settings_blank_flash_load_fails_defaults(void);
void test_settings_save_load_roundtrip(void);
void test_settings_corrupt_record_rejected(void);
void test_settings_bad_magic_rejected(void);
void test_settings_nodeid_bounds(void);
void test_settings_ntp_clear_flag(void);
void test_settings_auth_flag_persists(void);

#elif defined(TEST_SUITE_WEBHOOK)

void test_webhook_rejects_bad_ip(void);
void test_webhook_rejects_bad_path(void);
void test_webhook_rejects_zero_port(void);
void test_webhook_send_streams_request_and_completes(void);
void test_webhook_busy_rejects_second_send(void);
void test_webhook_connect_failure_latches_error(void);
void test_webhook_times_out_when_peer_stalls(void);
void test_webhook_clientopen_failure_latches_error(void);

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
void test_dashboard_ota_upload_stages_image_and_acks(void);
void test_dashboard_api_canstatus_returns_valid_json(void);
void test_dashboard_api_canrx_drains_frames(void);
void test_dashboard_api_cantx_sends_frame(void);
void test_dashboard_api_cantx_rejects_short_id_for_extended(void);
void test_dashboard_api_canflush_empties_ring(void);
void test_dashboard_api_version_returns_fw_and_reset(void);
void test_dashboard_api_dns_bad_name_rejected(void);
void test_dashboard_api_dns_reports_unavailable(void);
void test_dashboard_api_usbstatus_includes_free_space(void);
void test_dashboard_usbupload_streams_body_to_fatfs(void);
void test_dashboard_usbupload_split_across_rx_bursts(void);
void test_dashboard_usbupload_unmounted_fails_fast(void);
void test_dashboard_usbupload_rejects_traversal_path(void);
void test_dashboard_usbdelete_removes_file(void);
void test_dashboard_usbdelete_unmounted_fails(void);
void test_dashboard_api_ntp_status_json(void);
void test_dashboard_api_ntp_sets_server(void);
void test_dashboard_api_ntp_rejects_bad_server(void);
void test_dashboard_api_ntp_sync_flag(void);
void test_dashboard_api_settings_status_json(void);
void test_dashboard_api_settings_sets_node(void);
void test_dashboard_api_settings_rejects_bad_node(void);
void test_dashboard_auth_gate_blocks_api_when_enabled(void);
void test_dashboard_auth_gate_allows_key_and_settings(void);
void test_dashboard_api_webhook_status_json(void);
void test_dashboard_api_webhook_send_queues(void);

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
    RUN_TEST_F(test_usb_storage_freespace_reports_kb);
    RUN_TEST_F(test_usb_storage_freespace_requires_mount);
    RUN_TEST_F(test_usb_storage_freespace_getfree_error_fails);
    RUN_TEST_F(test_usb_storage_freespace_zero_cluster_size_fails);
    RUN_TEST_F(test_usb_storage_writebegin_rejects_unsafe_path);
    RUN_TEST_F(test_usb_storage_writebegin_requires_mount);
    RUN_TEST_F(test_usb_storage_writebegin_open_error_fails);
    RUN_TEST_F(test_usb_storage_write_streams_and_closes);
    RUN_TEST_F(test_usb_storage_writeappend_without_begin_fails);
    RUN_TEST_F(test_usb_storage_writeappend_disk_error_marks_end_failed);
    RUN_TEST_F(test_usb_storage_writeappend_short_write_fails);
    RUN_TEST_F(test_usb_storage_writeend_without_begin_fails);
    RUN_TEST_F(test_usb_storage_deletefile_unlinks_path);
    RUN_TEST_F(test_usb_storage_deletefile_rejects_unsafe_path);
    RUN_TEST_F(test_usb_storage_deletefile_unlink_error_fails);
    RUN_TEST_F(test_usb_storage_deletefile_requires_mount);

#elif defined(TEST_SUITE_CAN)
    RUN_TEST_F(test_can_send_valid_frame_counts_tx);
    RUN_TEST_F(test_can_send_rejects_bad_args);
    RUN_TEST_F(test_can_send_counts_failure);
    RUN_TEST_F(test_can_protocol_id_encodes_priority_src_dst_type);
    RUN_TEST_F(test_can_id_macros_roundtrip);
    RUN_TEST_F(test_can_rx_inject_lands_in_ring);
    RUN_TEST_F(test_can_rx_ring_overflow_drops);
    RUN_TEST_F(test_can_rx_flush_empties);
    RUN_TEST_F(test_can_state_ok_and_bus_off);
    RUN_TEST_F(test_can_stats_track_rx_total);

#elif defined(TEST_SUITE_MODBUS)
    RUN_TEST_F(test_modbus_reg0_magic);
    RUN_TEST_F(test_modbus_reg1_3_version_digits);
    RUN_TEST_F(test_modbus_reg6_8_ip_octets);
    RUN_TEST_F(test_modbus_reg9_ip_last_octet);
    RUN_TEST_F(test_modbus_reg10_nodeid_default_and_write);
    RUN_TEST_F(test_modbus_write_rejects_bad_nodeid);
    RUN_TEST_F(test_modbus_write_rejects_ro_register);
    RUN_TEST_F(test_modbus_read_reserved_returns_zero);
    RUN_TEST_F(test_modbus_read_above_max_faults);
    RUN_TEST_F(test_modbus_fc3_read_magic_version_ip);
    RUN_TEST_F(test_modbus_fc4_input_registers_alias);
    RUN_TEST_F(test_modbus_fc3_zero_quantity_exception);
    RUN_TEST_F(test_modbus_fc3_qty_over_125_exception);
    RUN_TEST_F(test_modbus_fc3_range_past_map_faults);
    RUN_TEST_F(test_modbus_unknown_function_exception);
    RUN_TEST_F(test_modbus_nonzero_protocol_id_dropped);
    RUN_TEST_F(test_modbus_fc6_write_nodeid_ok);
    RUN_TEST_F(test_modbus_fc6_readonly_register_exception);
    RUN_TEST_F(test_modbus_fc6_bad_value_exception);
    RUN_TEST_F(test_modbus_fc16_write_nodeid_ok);
    RUN_TEST_F(test_modbus_fc16_bad_bytecount_exception);
    RUN_TEST_F(test_modbus_tasks_listens_on_502);
    RUN_TEST_F(test_modbus_fc3_over_socket);
    RUN_TEST_F(test_modbus_short_frame_waits_for_more);

#elif defined(TEST_SUITE_TCPCON)
    RUN_TEST_F(test_tcpconsole_listener_opens_on_2323);
    RUN_TEST_F(test_tcpconsole_connect_sends_banner);
    RUN_TEST_F(test_tcpconsole_greeting_includes_mirror_tail);
    RUN_TEST_F(test_tcpconsole_output_streams_while_connected);
    RUN_TEST_F(test_tcpconsole_output_dropped_before_connect);
    RUN_TEST_F(test_tcpconsole_disconnect_resets_and_reconnects);
    RUN_TEST_F(test_tcpconsole_rx_feeds_console_input);
    RUN_TEST_F(test_tcpconsole_rx_echoes_input);
    RUN_TEST_F(test_tcpconsole_crlf_normalized);
    RUN_TEST_F(test_tcpconsole_telnet_iac_swallowed);
    RUN_TEST_F(test_tcpconsole_partial_rx_chunks);
    RUN_TEST_F(test_tcpconsole_input_ring_overflow_drops);
    RUN_TEST_F(test_tcpconsole_tx_fifo_overflow_does_not_crash);

#elif defined(TEST_SUITE_NTP)
    RUN_TEST_F(test_ntp_init_not_synced_default_server);
    RUN_TEST_F(test_ntp_setserver_valid);
    RUN_TEST_F(test_ntp_setserver_rejects_bad);
    RUN_TEST_F(test_ntp_waits_for_first_delay);
    RUN_TEST_F(test_ntp_waits_for_link);
    RUN_TEST_F(test_ntp_sends_request_after_delay);
    RUN_TEST_F(test_ntp_syncs_on_valid_reply);
    RUN_TEST_F(test_ntp_rejects_bad_mode_reply);
    RUN_TEST_F(test_ntp_rejects_stratum_zero);
    RUN_TEST_F(test_ntp_rejects_short_reply);
    RUN_TEST_F(test_ntp_times_out_without_reply);
    RUN_TEST_F(test_ntp_requestsync_forces_poll);
    RUN_TEST_F(test_ntp_next_sync_after_success_is_hourly);

#elif defined(TEST_SUITE_SETTINGS)
    RUN_TEST_F(test_settings_blank_flash_load_fails_defaults);
    RUN_TEST_F(test_settings_save_load_roundtrip);
    RUN_TEST_F(test_settings_corrupt_record_rejected);
    RUN_TEST_F(test_settings_bad_magic_rejected);
    RUN_TEST_F(test_settings_nodeid_bounds);
    RUN_TEST_F(test_settings_ntp_clear_flag);
    RUN_TEST_F(test_settings_auth_flag_persists);

#elif defined(TEST_SUITE_WEBHOOK)
    RUN_TEST_F(test_webhook_rejects_bad_ip);
    RUN_TEST_F(test_webhook_rejects_bad_path);
    RUN_TEST_F(test_webhook_rejects_zero_port);
    RUN_TEST_F(test_webhook_send_streams_request_and_completes);
    RUN_TEST_F(test_webhook_busy_rejects_second_send);
    RUN_TEST_F(test_webhook_connect_failure_latches_error);
    RUN_TEST_F(test_webhook_times_out_when_peer_stalls);
    RUN_TEST_F(test_webhook_clientopen_failure_latches_error);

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
    RUN_TEST_F(test_dashboard_ota_upload_stages_image_and_acks);
    RUN_TEST_F(test_dashboard_api_canstatus_returns_valid_json);
    RUN_TEST_F(test_dashboard_api_canrx_drains_frames);
    RUN_TEST_F(test_dashboard_api_cantx_sends_frame);
    RUN_TEST_F(test_dashboard_api_cantx_rejects_short_id_for_extended);
    RUN_TEST_F(test_dashboard_api_canflush_empties_ring);
    RUN_TEST_F(test_dashboard_api_version_returns_fw_and_reset);
    RUN_TEST_F(test_dashboard_api_dns_bad_name_rejected);
    RUN_TEST_F(test_dashboard_api_dns_reports_unavailable);
    RUN_TEST_F(test_dashboard_api_usbstatus_includes_free_space);
    RUN_TEST_F(test_dashboard_usbupload_streams_body_to_fatfs);
    RUN_TEST_F(test_dashboard_usbupload_split_across_rx_bursts);
    RUN_TEST_F(test_dashboard_usbupload_unmounted_fails_fast);
    RUN_TEST_F(test_dashboard_usbupload_rejects_traversal_path);
    RUN_TEST_F(test_dashboard_usbdelete_removes_file);
    RUN_TEST_F(test_dashboard_usbdelete_unmounted_fails);
    RUN_TEST_F(test_dashboard_api_ntp_status_json);
    RUN_TEST_F(test_dashboard_api_ntp_sets_server);
    RUN_TEST_F(test_dashboard_api_ntp_rejects_bad_server);
    RUN_TEST_F(test_dashboard_api_ntp_sync_flag);
    RUN_TEST_F(test_dashboard_api_settings_status_json);
    RUN_TEST_F(test_dashboard_api_settings_sets_node);
    RUN_TEST_F(test_dashboard_api_settings_rejects_bad_node);
    RUN_TEST_F(test_dashboard_auth_gate_blocks_api_when_enabled);
    RUN_TEST_F(test_dashboard_auth_gate_allows_key_and_settings);
    RUN_TEST_F(test_dashboard_api_webhook_status_json);
    RUN_TEST_F(test_dashboard_api_webhook_send_queues);
#endif

    return UNITY_END();
}
