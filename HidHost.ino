#include "HidHost.h"

HidHost::HidHost() {
  this->appEventQueue = NULL;
  this->onKeyboardReport = nullptr;
  this->onMouseReport = nullptr;
  this->onMediaReport = nullptr;
}

void HidHost::hidHostInterfaceCallback(
  hid_host_device_handle_t hidDeviceHandle,
  const hid_host_interface_event_t event,
  void *arg
) {
  uint8_t data[64] = { 0 };
  size_t dataLength = 0;
  hid_host_dev_params_t devParams;
  ESP_ERROR_CHECK(hid_host_device_get_params(hidDeviceHandle, &devParams));

  switch (event) {
  case HID_HOST_INTERFACE_EVENT_INPUT_REPORT:
    ESP_ERROR_CHECK(hid_host_device_get_raw_input_report_data(hidDeviceHandle, data, 64, &dataLength));

    if (HID_PROTOCOL_KEYBOARD == devParams.proto) {
      if (this->onKeyboardReport) {
        this->onKeyboardReport(data, dataLength);
      }
      // hid_on_report(data, dataLength);
    } else if (HID_PROTOCOL_MOUSE == devParams.proto) {
      if (this->onMouseReport) {
        this->onMouseReport(data, dataLength);
      }
    } else {
      const bool isMediaReport = (devParams.proto == HID_PROTOCOL_NONE) &&
        (devParams.sub_class == 0) && (devParams.iface_num != 0);
      if (isMediaReport && this->onMediaReport) {
        this->onMediaReport(data, dataLength);
      } else {
        // print raw report for unknown protocol
        // for (int i = 0; i < dataLength; i++) {
        //   if (data[i] < 0x10) {
        //       Serial.print('0');
        //   }
        //   Serial.print(data[i], HEX);
        // }
        // Serial.println();
      }
    }

    break;
  case HID_HOST_INTERFACE_EVENT_DISCONNECTED:
    ESP_LOGI(TAG, "HID Device, protocol '%s' DISCONNECTED", HidProtoName[devParams.proto]);
    ESP_ERROR_CHECK(hid_host_device_close(hidDeviceHandle));
    break;
  case HID_HOST_INTERFACE_EVENT_TRANSFER_ERROR:
    ESP_LOGI(TAG, "HID Device, protocol '%s' TRANSFER_ERROR", HidProtoName[devParams.proto]);
    break;
  default:
    ESP_LOGE(TAG, "HID Device, protocol '%s' Unhandled event", HidProtoName[devParams.proto]);
    break;
  }
}

void HidHost::hidHostInterfaceCallbackThunk(
  hid_host_device_handle_t hidDeviceHandle,
  const hid_host_interface_event_t event,
  void *arg
) {
  HidHost *self = static_cast<HidHost *>(arg);
  if (self) {
    self->hidHostInterfaceCallback(hidDeviceHandle, event, arg);
  }
}

void HidHost::hidHostDeviceEvent(
  hid_host_device_handle_t hidDeviceHandle,
  const hid_host_driver_event_t event,
  void *arg
) {
  hid_host_dev_params_t devParams;
  ESP_ERROR_CHECK(hid_host_device_get_params(hidDeviceHandle, &devParams));

  switch (event) {
    case HID_HOST_DRIVER_EVENT_CONNECTED:
      ESP_LOGI(TAG, "HID Device, protocol '%s' CONNECTED", HidProtoName[devParams.proto]);
      {
        const hid_host_device_config_t devConfig = {
          .callback = HidHost::hidHostInterfaceCallbackThunk,
          .callback_arg = this
        };

        ESP_ERROR_CHECK(hid_host_device_open(hidDeviceHandle, &devConfig));
        if (HID_SUBCLASS_BOOT_INTERFACE == devParams.sub_class) {
          ESP_ERROR_CHECK(hid_class_request_set_protocol(hidDeviceHandle, HID_REPORT_PROTOCOL_REPORT));
          // note: HID_REPORT_PROTOCOL_BOOT to decode reports instead of raw reports
          if (HID_PROTOCOL_KEYBOARD == devParams.proto) {
              ESP_ERROR_CHECK(hid_class_request_set_idle(hidDeviceHandle, 0, 0));
          }
        }
        ESP_ERROR_CHECK(hid_host_device_start(hidDeviceHandle));
        break;
    }
    default:
      break;
  }
}

void HidHost::hidHostDeviceCallback(
  hid_host_device_handle_t hidDeviceHandle,
  const hid_host_driver_event_t event,
  void *arg
) {
  AppEventQueue evtQueue = {};
  evtQueue.eventGroup = APP_EVENT_HID_HOST;
  // HID Host Device related info
  evtQueue.hidHostDevice.handle = hidDeviceHandle;
  evtQueue.hidHostDevice.event = event;
  evtQueue.hidHostDevice.arg = arg;

  if (this->appEventQueue) {
      xQueueSend(this->appEventQueue, &evtQueue, 0);
  }
}

void HidHost::hidHostDeviceCallbackThunk(
  hid_host_device_handle_t hidDeviceHandle,
  const hid_host_driver_event_t event,
  void *arg
) {
  HidHost *self = static_cast<HidHost *>(arg);
  if (self) {
    self->hidHostDeviceCallback(hidDeviceHandle, event, arg);
  }
}

void HidHost::usbLibTaskThunk(void *arg) {
  UsbLibTaskArgs *args = static_cast<UsbLibTaskArgs *>(arg);
  if (!args || !args->self) {
    vTaskDelete(NULL);
    return;
  }
  args->self->usbLibTask(static_cast<void *>(args->notifyTask));
}

void HidHost::usbLibTask(void *arg) {
  const usb_host_config_t hostConfig = {
      .skip_phy_setup = false,
      .intr_flags = ESP_INTR_FLAG_LEVEL1,
  };

  ESP_ERROR_CHECK(usb_host_install(&hostConfig));
  xTaskNotifyGive(static_cast<TaskHandle_t>(arg));

  // TODO is "while (true)" captures the whole process?
  while (true) {
      uint32_t eventFlags;
      usb_host_lib_handle_events(portMAX_DELAY, &eventFlags);
      // In this example, there is only one client registered
      // So, once we deregister the client, this call must succeed with ESP_OK
      if (eventFlags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
          ESP_ERROR_CHECK(usb_host_device_free_all());
          break;
      }
      // Allow IDLE0 to run to avoid task WDT on CPU0.
      vTaskDelay(1);
  }

  ESP_LOGI(TAG, "USB shutdown");
  // Clean up USB Host
  vTaskDelay(10); // Short delay to allow clients clean-up
  ESP_ERROR_CHECK(usb_host_uninstall());
  vTaskDelete(NULL);
}

void HidHost::setLogTag(const char* tag) {
  this->logTag = tag;
}

void HidHost::setOnKeyboardReportCallback(void (*onKeyboardReportFunc)(uint8_t *data, size_t length)) {
  this->onKeyboardReport = onKeyboardReportFunc;
}

void HidHost::setOnMouseReportCallback(void (*onMouseReportFunc)(uint8_t *data, size_t length)) {
  this->onMouseReport = onMouseReportFunc;
}

void HidHost::setOnMediaReportCallback(void (*onMediaReportFunc)(uint8_t *data, size_t length)) {
  this->onMediaReport = onMediaReportFunc;
}

void HidHost::start() {
  BaseType_t taskCreated;
  AppEventQueue evtQueue;
  ESP_LOGI(TAG, "HID Host example");

  /*
  * Create usb_lib_task to:
  * - initialize USB Host library
  * - Handle USB Host events while APP pin in in HIGH state
  */
  this->usbLibTaskArgs.self = this;
  this->usbLibTaskArgs.notifyTask = xTaskGetCurrentTaskHandle();
  taskCreated = xTaskCreatePinnedToCore(
    HidHost::usbLibTaskThunk,
    "usb_events",
    4096,
    &this->usbLibTaskArgs,
    2,
    NULL,
    0
  );
  assert(taskCreated == pdTRUE);

  // Wait for notification from usb_lib_task to proceed
  ulTaskNotifyTake(false, 1000);

  /*
  * HID host driver configuration
  * - create background task for handling low level event inside the HID driver
  * - provide the device callback to get new HID Device connection event
  */
  const hid_host_driver_config_t hidHostDriverConfig = {
    .create_background_task = true,
    .task_priority = 5,
    .stack_size = 4096,
    .core_id = 0,
    .callback = HidHost::hidHostDeviceCallbackThunk,
    .callback_arg = this
  };

  ESP_ERROR_CHECK(hid_host_install(&hidHostDriverConfig));

  // Create queue
  this->appEventQueue = xQueueCreate(10, sizeof(AppEventQueue));

  ESP_LOGI(TAG, "Waiting for HID Device to be connected");

  // TODO will it capture the whole process?
  while (1) {
    // Wait queue
    if (xQueueReceive(this->appEventQueue, &evtQueue, portMAX_DELAY)) {
      if (APP_EVENT == evtQueue.eventGroup) {
        // User pressed button
        usb_host_lib_info_t libInfo;
        ESP_ERROR_CHECK(usb_host_lib_info(&libInfo));
        if (libInfo.num_devices == 0) {
          // End while cycle
          break;
        } else {
          ESP_LOGW(TAG, "To shutdown example, remove all USB devices and press button again.");
          // Keep polling
        }
      }

      if (APP_EVENT_HID_HOST ==  evtQueue.eventGroup) {
        this->hidHostDeviceEvent(
          evtQueue.hidHostDevice.handle,
          evtQueue.hidHostDevice.event,
          evtQueue.hidHostDevice.arg
        );
      }
    }
  }

  ESP_LOGI(TAG, "HID Driver uninstall");
  ESP_ERROR_CHECK(hid_host_uninstall());
  xQueueReset(this->appEventQueue);
  vQueueDelete(appEventQueue);
}
