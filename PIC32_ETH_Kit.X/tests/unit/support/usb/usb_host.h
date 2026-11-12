/*
 * Host-test stub for usb/usb_host.h — the event-handler and bus-control
 * API surface usb_storage.c registers against.
 */
#ifndef USB_HOST_H
#define USB_HOST_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum
{
    USB_HOST_RESULT_SUCCESS = 0,
    USB_HOST_RESULT_FAILURE
} USB_HOST_RESULT;

typedef enum
{
    USB_HOST_EVENT_NONE = 0,
    USB_HOST_EVENT_DEVICE_ATTACHED,
    USB_HOST_EVENT_DEVICE_DETACHED,
    USB_HOST_EVENT_DEVICE_UNSUPPORTED,
    USB_HOST_EVENT_DEVICE_REJECTED_INSUFFICIENT_POWER,
    USB_HOST_EVENT_PORT_OVERCURRENT_DETECTED
} USB_HOST_EVENT;

typedef enum
{
    USB_HOST_EVENT_RESPONSE_NONE = 0,
    USB_HOST_EVENT_RESPONSE_ACCEPT
} USB_HOST_EVENT_RESPONSE;

typedef USB_HOST_EVENT_RESPONSE (*USB_HOST_EVENT_CALLBACK)(USB_HOST_EVENT event,
                                                           void *eventData,
                                                           uintptr_t context);

USB_HOST_RESULT USB_HOST_EventHandlerSet(USB_HOST_EVENT_CALLBACK handler,
                                         uintptr_t context);
USB_HOST_RESULT USB_HOST_BusEnable(uint8_t busNumber);

#endif /* USB_HOST_H */
