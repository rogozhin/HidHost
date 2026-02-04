#ifndef LIB_HID_HOST_h
#define LIB_HID_HOST_h

#include <Arduino.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "esp_err.h"
#include "esp_log.h"
#include "usb/usb_host.h"
#include "errno.h"
#include "driver/gpio.h"

#include "usb/hid_host.h"

void HidKbdHostSetup(void (*onReportFunc)(uint8_t *data, size_t length));

/**
 * @brief APP event group
 *
 * Application logic can be different. There is a one among other ways to distinguish the
 * event by application event group.
 * In this example we have two event groups:
 * APP_EVENT            - General event, which is APP_QUIT_PIN press event (Generally, it is IO0).
 * APP_EVENT_HID_HOST   - HID Host Driver event, such as device connection/disconnection or input report.
 */
typedef enum {
    APP_EVENT = 0,
    APP_EVENT_HID_HOST
} AppEventGroup;

/**
 * @brief APP event queue
 *
 * This event is used for delivering the HID Host event from callback to a task.
 */
typedef struct {
    AppEventGroup eventGroup;
    /* HID Host - Device related info */
    struct {
        hid_host_device_handle_t handle;
        hid_host_driver_event_t event;
        void *arg;
    } hidHostDevice;
} AppEventQueue;

/**
 * @brief HID Protocol string names
 */
static const char *HidProtoName[] = {
    "NONE",
    "KEYBOARD",
    "MOUSE"
};


class HidHost {
private:
  struct UsbLibTaskArgs {
    HidHost *self;
    TaskHandle_t notifyTask;
  };

  const char* logTag = "HidHost";
  QueueHandle_t appEventQueue = NULL;
  UsbLibTaskArgs usbLibTaskArgs = { nullptr, nullptr };

  void (*onKeyboardReport)(uint8_t *data, size_t length);
  void (*onMouseReport)(uint8_t *data, size_t length);
  void (*onMediaReport)(uint8_t *data, size_t length);

  void hidHostInterfaceCallback(
    hid_host_device_handle_t hidDeviceHandle,
    const hid_host_interface_event_t event,
    void *arg
  );
  static void hidHostInterfaceCallbackThunk(
    hid_host_device_handle_t hidDeviceHandle,
    const hid_host_interface_event_t event,
    void *arg
  );
  void hidHostDeviceEvent(
    hid_host_device_handle_t hidDeviceHandle,
    const hid_host_driver_event_t event,
    void *arg
  );
  void hidHostDeviceCallback(
   hid_host_device_handle_t hidDeviceHandle,
    const hid_host_driver_event_t event,
    void *arg
  );
  static void hidHostDeviceCallbackThunk(
    hid_host_device_handle_t hidDeviceHandle,
    const hid_host_driver_event_t event,
    void *arg
  );
  static void usbLibTaskThunk(void *arg);
  void usbLibTask(void *arg);

public:
  HidHost();
  void setLogTag(const char* tag);
  void setOnKeyboardReportCallback(void (*onKeyboardReportFunc)(uint8_t *data, size_t length));
  void setOnMouseReportCallback(void (*onMouseReportFunc)(uint8_t *data, size_t length));
  void setOnMediaReportCallback(void (*onMediaReportFunc)(uint8_t *data, size_t length));

  void start();
};

#endif
