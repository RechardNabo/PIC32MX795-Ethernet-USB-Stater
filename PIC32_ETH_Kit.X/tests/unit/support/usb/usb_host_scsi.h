/*
 * Host-test stub for usb/usb_host_scsi.h — attach-event registration used
 * by usb_storage.c to learn when the MSD LUN is ready.
 */
#ifndef USB_HOST_SCSI_H
#define USB_HOST_SCSI_H

#include <stdint.h>
#include <stdbool.h>

#include "usb/usb_host.h"

typedef void *USB_HOST_SCSI_OBJ;

typedef enum
{
    USB_HOST_SCSI_RESULT_SUCCESS = 0,
    USB_HOST_SCSI_RESULT_FAILURE
} USB_HOST_SCSI_RESULT;

typedef void (*USB_HOST_SCSI_ATTACH_CALLBACK)(USB_HOST_SCSI_OBJ scsiObject,
                                              uintptr_t context);

USB_HOST_SCSI_RESULT USB_HOST_SCSI_AttachEventHandlerSet(
    USB_HOST_SCSI_ATTACH_CALLBACK handler,
    uintptr_t context);

#endif /* USB_HOST_SCSI_H */
