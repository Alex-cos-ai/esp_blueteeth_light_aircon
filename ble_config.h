#pragma once

// Replace these sample values with the exact UUIDs configured in your App.
#define BLE_DEVICE_NAME   "ESP32-C3-JSON"
#define BLE_SERVICE_UUID  "7b3a0001-7b9e-4f2a-9d3c-1a2b3c4d5e6f"
#define BLE_COMMAND_UUID  "7b3a0002-7b9e-4f2a-9d3c-1a2b3c4d5e6f"
// Optional reply/notification characteristic. If the App has no response UUID,
// you can leave it as a separate characteristic or remove the reply code.
#define BLE_RESPONSE_UUID "7b3a0003-7b9e-4f2a-9d3c-1a2b3c4d5e6f"
