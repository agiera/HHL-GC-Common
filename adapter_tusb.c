/*
 * Copyright (c) [2023] [Mitch Cairns/Handheldlegend, LLC]
 * All rights reserved.
 *
 * This source code is licensed under the provisions of the license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "adapter_includes.h"
#include "tusb.h"
#include "adapter.h"

// Track USB suspend state and whether remote wakeup was enabled by host
static volatile bool _usb_suspended = false;
static volatile bool _usb_remote_wakeup = false;

bool adapter_usb_suspended(void) { return _usb_suspended; }
bool adapter_remote_wakeup_enabled(void) { return _usb_remote_wakeup; }

/********* TinyUSB HID callbacks ***************/

void tud_suspend_cb(bool remote_wakeup_en)
{
  // Record suspend state and whether the host enabled remote wakeup
  // Avoid rebooting here — rebooting during host suspend can keep USB active
  // which may prevent the host from completing suspend.
  _usb_suspended = true;
  _usb_remote_wakeup = remote_wakeup_en;
}

void tud_resume_cb(void)
{
  _usb_suspended = false;
  _usb_remote_wakeup = false;
}

// Invoked when received GET DEVICE DESCRIPTOR
// Application return pointer to descriptor
uint8_t const *tud_descriptor_device_cb(void)
{
  switch (adapter_get_current_mode())
  {
    default:
    case INPUT_MODE_SWPRO:
      return (uint8_t const *)&swpro_device_descriptor;
      break;

    case INPUT_MODE_SLIPPI:
    case INPUT_MODE_GCADAPTER:
      return (uint8_t const *)&ginput_device_descriptor;
      break;

    case INPUT_MODE_XINPUT:
      return (uint8_t const *)&xid_device_descriptor;
      break;
  }
}

// Invoked when received GET CONFIGURATION DESCRIPTOR
// Application return pointer to descriptor
// Descriptor contents must exist long enough for transfer to complete
uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
  (void)index; // for multiple configurations
  switch (adapter_get_current_mode())
  {
  default:

  case INPUT_MODE_SWPRO:
    return (uint8_t const *)&swpro_configuration_descriptor;
    break;

  case INPUT_MODE_SLIPPI:
    return (uint8_t const *)&ginputslippi_configuration_descriptor;
    break;

  case INPUT_MODE_GCADAPTER:
    return (uint8_t const *)&ginput_configuration_descriptor;
    break;

  case INPUT_MODE_XINPUT:
    return (uint8_t const *)&xid_configuration_descriptor;
    break;
  }
}

// Invoked when received GET_REPORT control request
// Application must fill buffer report's content and return its length.
// Return zero will cause the stack to STALL request
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen)
{
  (void)instance;
  (void)report_id;
  (void)reqlen;

  return 0;
}

// Invoked when report complete
void tud_hid_report_complete_cb(uint8_t instance, uint8_t const *report, uint16_t len)
{

  switch (adapter_get_current_mode())
  {

  case INPUT_MODE_GCADAPTER:
  case INPUT_MODE_SLIPPI:
    if (report[0] == 0x21)
    {
      adapter_usb_set_clear();
    }
    break;

  case INPUT_MODE_SWPRO:
    if ((report[0] == 0x30))
    {
      adapter_usb_set_clear();
    }
    break;

  default:

  case INPUT_MODE_XINPUT:
    if ((report[0] == 0x00))
    {
      adapter_usb_set_clear();
    }

    break;
  }
}

// Invoked when received SET_REPORT control request or
// received data on OUT endpoint ( Report ID = 0, Type = 0 )
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize)
{
  switch (adapter_get_current_mode())
  {
  default:
    break;

  case INPUT_MODE_GCADAPTER:
  case INPUT_MODE_SLIPPI:
    if (!report_id && !report_type)
    {
      if ((buffer[0] == 0x11))
      {
        joybus_itf_enable_rumble(0, (buffer[1] > 0));
        joybus_itf_enable_rumble(1, (buffer[2] > 0));
        joybus_itf_enable_rumble(2, (buffer[3] > 0));
        joybus_itf_enable_rumble(3, (buffer[4] > 0));
      }
    }
    break;

  case INPUT_MODE_SWPRO:
    if (!report_id && !report_type)
    {
      if (buffer[0] == SW_OUT_ID_RUMBLE)
      {
        rumble_translate(instance, &buffer[2]);
      }
      else
      {
        switch_commands_future_handle(instance, buffer[0], buffer, bufsize);
      }
    }
    break;

  case INPUT_MODE_XINPUT:
    if (!report_id && !report_type)
    {
      if ((buffer[0] == 0x00) && (buffer[1] == 0x08))
      {
        if ((buffer[3] > 0) || (buffer[4] > 0))
        {
          joybus_itf_enable_rumble(instance, true);
        }
        else
        {
          joybus_itf_enable_rumble(instance, false);
        }
      }
    }
    break;
  }
}

// Invoked when received GET HID REPORT DESCRIPTOR request
// Application return pointer to descriptor, whose contents must exist long enough for transfer to complete
uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance)
{
  (void)instance;
  switch (adapter_get_current_mode())
  {
    default:
      return 0;
      break;

    case INPUT_MODE_SWPRO:
      return swpro_hid_report_descriptor;
      break;

    case INPUT_MODE_SLIPPI:
    case INPUT_MODE_GCADAPTER:
      return gc_hid_report_descriptor;
      break;
  }
  return NULL;
}

// Set up custom TinyUSB XInput Driver
// Sets up custom TinyUSB Device Driver
usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count)
{

  *driver_count += 1;

  if ((adapter_get_current_mode() == INPUT_MODE_XINPUT))
    return &tud_xinput_driver;
  else
    return &tud_ginput_driver;
}

/**
 * This section is for MS OS Descriptor for legacy type
 */

// Note: the 0xEE index string is a Microsoft OS 1.0 Descriptors.
// Define the MS OS 1.0 Descriptor
static const uint8_t MS_OS_Descriptor[] = {
    0x12,                                                                               // Descriptor length (18 bytes)
    0x03,                                                                               // Descriptor type (3 = String)
    0x4D, 0x00, 0x53, 0x00, 0x46, 0x00, 0x54, 0x00, 0x31, 0x00, 0x30, 0x00, 0x30, 0x00, // Signature: "MSFT100"
    VENDOR_REQUEST_GET_MS_OS_DESCRIPTOR,                                                // Vendor Code
    0x00                                                                                // Padding
};

// Size of the uint16_t array
#define SIZE_UINT16_ARRAY (sizeof(MS_OS_Descriptor) / 2)

static uint16_t MS_OS_Descriptor_LE_UINT16[SIZE_UINT16_ARRAY];

// String Descriptor Index
enum
{
  STRID_LANGID = 0,
  STRID_MANUFACTURER,
  STRID_PRODUCT,
  STRID_SERIAL,
};

static uint16_t _desc_str[64];

// Invoked when received GET STRING DESCRIPTOR request
// Application return pointer to descriptor, whose contents must exist long enough for transfer to complete
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
  (void)langid;

  uint8_t chr_count;

  if (index == 0xEE)
  {
    for (int i = 0, j = 0; i < sizeof(MS_OS_Descriptor); i += 2, j++)
    {
      MS_OS_Descriptor_LE_UINT16[j] = (MS_OS_Descriptor[i + 1] << 8) | MS_OS_Descriptor[i];
    }

    memcpy(&_desc_str[0], &MS_OS_Descriptor_LE_UINT16[0], sizeof(MS_OS_Descriptor_LE_UINT16));
    return _desc_str;
  }
  else if (index == 0)
  {
    memcpy(&_desc_str[1], global_string_descriptor[0], 2);
    chr_count = 1;
  }
  else
  {

    const char *str = global_string_descriptor[index];

    // Cap at max char... WHY?
    chr_count = strlen(str);
    if (chr_count > 31)
      chr_count = 31;

    // Convert ASCII string into UTF-16
    for (uint8_t i = 0; i < chr_count; i++)
    {
      _desc_str[1 + i] = str[i];
    }
  }

  // first byte is length (including header), second byte is string type
  _desc_str[0] = (TUSB_DESC_STRING << 8) | (2 * chr_count + 2);
  return _desc_str;
}

// Vendor Device Class CB for receiving data
// TinyUSB weak declaration: void tud_vendor_rx_cb(uint8_t itf, uint8_t const* buffer, uint16_t bufsize)
void tud_vendor_rx_cb(uint8_t itf, uint8_t const *buffer, uint16_t bufsize)
{
  // USB Full Speed bulk max packet = 64 bytes.  Commands up to 132 bytes
  // (4-byte header + 128 cmd) arrive as multiple USB packets.  Accumulate
  // data until the full command is present before processing.
  static uint8_t cmd_buf[132];
  static uint16_t cmd_pos = 0;

  // Read available data from TinyUSB's FIFO into our accumulation buffer.
  uint16_t space = sizeof(cmd_buf) - cmd_pos;
  uint16_t n = tud_vendor_n_read(itf, cmd_buf + cmd_pos, space);
  cmd_pos += n;

  if (cmd_pos < 1) return;  // need at least the command byte

  uint16_t total_needed;
  if (cmd_buf[0] == WEBUSB_CMD_JOYBUS_CMD) {
    // Joybus command: [0x02, port, cmd_len, resp_len, cmd_bytes...]
    if (cmd_pos < 4) return;  // wait for full header
    total_needed = 4 + (uint16_t)cmd_buf[2];
    if (total_needed > sizeof(cmd_buf)) {
      // Invalid cmd_len — discard
      cmd_pos = 0;
      tud_vendor_n_read_flush(itf);
      return;
    }
  } else {
    // Non-joybus commands (FW_SET, FW_GET, SAVEALL) are ≤64 bytes — process immediately
    total_needed = cmd_pos;
  }

  if (cmd_pos < total_needed) return;  // wait for more USB packets

  printf("WebUSB Data Received (%u bytes).\n", cmd_pos);
  webusb_command_processor(cmd_buf);
  cmd_pos = 0;
}

const tusb_desc_webusb_url_t desc_url =
    {
        .bLength = 3 + sizeof(ADAPTER_WEBUSB_URL) - 1,
        .bDescriptorType = 3, // WEBUSB URL type
        .bScheme = 1,         // 0: http, 1: https
        .url = ADAPTER_WEBUSB_URL};

uint8_t MS_OS_10_CompatibleID_Descriptor[] = {
    0x28, 0x00, 0x00, 0x00,                         // DWORD (LE)	 Descriptor length (40 bytes)
    0x00, 0x01,                                     // BCD WORD (LE)	 Version ('1.0')
    0x04, 0x00,                                     // WORD (LE)	 Compatibility ID Descriptor index (0x0004)
    0x01,                                           // BYTE	 Number of sections (1)
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,       // 7 BYTES	 Reserved
    0x01,                                           //	 BYTE	 Interface Number (Interface #1)
    0x01,                                           //	 BYTE	 Reserved
    0x57, 0x49, 0x4E, 0x55, 0x53, 0x42, 0x00, 0x00, // 8 BYTES ASCII String Compatible ID ("WINUSB\0\0")
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // 8 BYTES ASCII String	 Sub-Compatible ID (unused)
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00              // 6 BYTES Reserved
};

uint8_t MS_Extended_Feature_Descriptor[] =
    {
        0x92, 0x00, 0x00, 0x00, // DWORD (LE)	 Descriptor length (146 bytes)
        0x00, 0x01,             // BCD WORD (LE) Version ('1.0')
        0x05, 0x00,             // WORD (LE)	 Extended Property Descriptor index (0x0005)
        0x01, 0x00,             // WORD          Number of sections (1)
        0x88, 0x00, 0x00, 0x00, // DWORD (LE)	 Size of the property section (136 bytes)
        0x07, 0x00, 0x00, 0x00, // DWORD (LE)	 Property data type (7 = Unicode REG_MULTI_SZ)
        0x2A, 0x00,             // WORD (LE)	 Property name length (42 bytes)
                                // NULL-terminated Unicode String (LE)	 Property Name (L"DeviceInterfaceGUIDs")
        'D', 0, 'e', 0, 'v', 0, 'i', 0, 'c', 0, 'e', 0,
        'I', 0, 'n', 0, 't', 0, 'e', 0, 'r', 0, 'f', 0, 'a', 0, 'c', 0, 'e', 0,
        'G', 0, 'U', 0, 'I', 0, 'D', 0, 's', 0, 0x00, 0x00,
        0x50, 0x00, 0x00, 0x00, // DWORD (LE)	 Property data length (80 bytes)

        // NULL-terminated Unicode String (LE), followed by another Unicode NULL
        // Property Name ("{6E45736A-2B1B-4078-B772-B3AF2B6FDE1C}")
        '{', 0, '6', 0, 'E', 0, '4', 0, '5', 0, '7', 0, '3', 0, '6', 0, 'A', 0, '-', 0,
        '2', 0, 'B', 0, '1', 0, 'B', 0, '-', 0, '4', 0, '0', 0, '7', 0, '8', 0, '-', 0,
        'B', 0, '7', 0, '7', 0, '2', 0, '-', 0, 'B', 0, '3', 0, 'A', 0, 'F', 0, '2', 0,
        'B', 0, '6', 0, 'F', 0, 'D', 0, 'E', 0, '1', 0, 'C', 0, '}', 0,
        0x00, 0x00, 0x00, 0x00};

//--------------------------------------------------------------------+
// WebUSB use vendor class
//--------------------------------------------------------------------+

// Invoked when a control transfer occurred on an interface of this class
// Driver response accordingly to the request and the transfer stage (setup/data/ack)
// return false to stall control endpoint (e.g unsupported request)
bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request)
{
  uint8_t const desc_type = tu_u16_high(request->wValue);
  uint8_t const itf = 0;

  // The only data stage we support is for SET_MODE and SET_BRIGHTNESS
  // SET_MODE is used to changed the adapter mode and reboot
  // SET_BRIGHTNESS is used to change the LED brightness
  static uint8_t out_buffer[64];
  static uint8_t webusb_ctrl_buf[132];
  if (stage == CONTROL_STAGE_DATA) {
    if (request->bRequest == VENDOR_REQUEST_SET_MODE && request->wLength == 1) {
      if (tud_control_xfer(rhport, request, out_buffer, sizeof(out_buffer))) {
        uint8_t mode = out_buffer[0];
        if (mode < INPUT_MODE_MAX && mode != adapter_get_current_mode())
        {
          // Save new mode as default
          settings_set_mode(mode);
          settings_save();
          adapter_ll_save_check();
          adapter_reboot_memory_u msg = {
            .adapter_mode = (input_mode_t)mode,
            .reboot_reason = ADAPTER_REBOOT_REASON_MODECHANGE,
          };
          adapter_ll_reboot_with_memory(&msg);
        }
        return true;
      } else {
        return false;
      }
    }
    if (request->bRequest == VENDOR_REQUEST_SET_BRIGHTNESS && request->wLength == 1) {
      if (tud_control_xfer(rhport, request, out_buffer, sizeof(out_buffer))) {
        uint8_t brightness = out_buffer[0];
        settings_set_brightness(brightness);
        settings_save();
        adapter_ll_save_check();
        uint8_t mode = adapter_get_current_mode();
        adapter_reboot_memory_u msg = {
          .adapter_mode = (input_mode_t)mode,
          .reboot_reason = ADAPTER_REBOOT_REASON_MODECHANGE,
        };
        adapter_ll_reboot_with_memory(&msg);
        return true;
      } else {
        return false;
      }
    }
    if (request->bRequest == VENDOR_REQUEST_WEBUSB_CMD) {
      // Data has been received into webusb_ctrl_buf — process the command
      webusb_command_processor(webusb_ctrl_buf);
      return true;
    }
  }

  // nothing to with DATA & ACK stage
  if (stage != CONTROL_STAGE_SETUP)
    return true;

  switch (request->bmRequestType_bit.type)
  {
  case TUSB_REQ_TYPE_STANDARD:
    // Unused for vendor control transfer
    // TinyUSB hooks in and forces this for Vendor requests only

  case TUSB_REQ_TYPE_VENDOR:
    switch (request->bRequest)
    {

    // MS OS 1.0 Descriptor
    case VENDOR_REQUEST_GET_MS_OS_DESCRIPTOR:
    {
      if (request->wIndex == 4)
      {
        if (tud_control_xfer(rhport, request, MS_OS_10_CompatibleID_Descriptor, sizeof(MS_OS_10_CompatibleID_Descriptor)))
        {
          return true;
        }

        return false;
      }
      else if (request->wIndex == 5)
      {
        // MS descriptor 1.0 stuff

        if (tud_control_xfer(rhport, request, MS_Extended_Feature_Descriptor, sizeof(MS_Extended_Feature_Descriptor)))
        {
          return true;
        }
      }
    }
    break;

    // Web USB Descriptor
    case VENDOR_REQUEST_WEBUSB:
    {
      // match vendor request in BOS descriptor
      // Get landing page url
      return tud_control_xfer(rhport, request, (void *)(uintptr_t)&desc_url, desc_url.bLength);
    }

    // MS OS 2.0 Descriptor
    case VENDOR_REQUEST_MICROSOFT:
    {
      if (request->wIndex == 7)
      {
        // Get Microsoft OS 2.0 compatible descriptor
        uint16_t total_len;

        memcpy(&total_len, desc_ms_os_20 + 8, 2);
        return tud_control_xfer(rhport, request, (void *)(uintptr_t)desc_ms_os_20, total_len);
      }
      else
      {
        return false;
      }
    }

    case VENDOR_REQUEST_GET_MODE:
    {
      uint8_t mode = adapter_get_current_mode();
      return tud_control_xfer(rhport, request, &mode, 1);
    }

    case VENDOR_REQUEST_SET_MODE:
      return tud_control_xfer(rhport, request, &out_buffer, 1);

    case VENDOR_REQUEST_REBOOT_BOOTLOADER:
    {
      // Send response first before rebooting
      tud_control_status(rhport, request);
      // Give time for the USB transfer to complete
      tud_task();
      // Reboot into bootloader mode
      adapter_ll_reboot_bootloader();
      return true;
    }

    case VENDOR_REQUEST_GET_BRIGHTNESS:
    {
      uint8_t brightness = settings_get_brightness();
      return tud_control_xfer(rhport, request, &brightness, 1);
    }

    case VENDOR_REQUEST_SET_BRIGHTNESS:
      return tud_control_xfer(rhport, request, &out_buffer, 1);

    // WebUSB command via control transfer (replaces bulk endpoint)
    // Host sends: controlTransferOut(request=10, value=0, index=0, data=cmd_bytes)
    case VENDOR_REQUEST_WEBUSB_CMD:
    {
      uint16_t len = tu_min16(request->wLength, sizeof(webusb_ctrl_buf));
      return tud_control_xfer(rhport, request, webusb_ctrl_buf, len);
    }

    // WebUSB response via control transfer
    // Host sends: controlTransferIn(request=11, value=0, index=0, length=N)
    case VENDOR_REQUEST_WEBUSB_RESP:
    {
      extern uint8_t _webusb_out_buffer[];
      extern volatile uint8_t _webusb_response_len;
      uint8_t rlen = _webusb_response_len;
      if (rlen == 0) {
        // No response ready — return 0 bytes
        return tud_control_xfer(rhport, request, NULL, 0);
      }
      _webusb_response_len = 0;  // consumed
      uint16_t len = tu_min16(request->wLength, rlen);
      return tud_control_xfer(rhport, request, _webusb_out_buffer, len);
    }

    default:
      break;
    }
    break;

  case TUSB_REQ_TYPE_CLASS:
    printf("Vendor Request: %x", request->bRequest);

    // response with status OK
    return tud_control_status(rhport, request);
    break;

  default:
    break;
  }

  // stall unknown request
  return false;
}