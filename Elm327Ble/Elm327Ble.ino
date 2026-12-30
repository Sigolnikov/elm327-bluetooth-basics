// ESP32-S3 + a BLE adapter that accepts ASCII ELM327 commands.
#include <NimBLEDevice.h>
#include <atomic>
#include "ElmStartup.h"
#if __has_include("Adapter.local.h")
#include "Adapter.local.h"
#else
#include "AdapterDefaults.h"
#endif
NimBLEClient *client = nullptr;
NimBLERemoteCharacteristic *commands = nullptr;
QueueHandle_t incoming;
std::atomic<bool> dropped{false};

// NimBLE calls this on another task. Only pass bytes to the sketch here.
void onBytes(NimBLERemoteCharacteristic *, uint8_t *data, size_t count, bool) {
  for (size_t i = 0; i < count; ++i) {
    if (xQueueSend(incoming, &data[i], 0) != pdTRUE) dropped = true;
  }
}

void stopDemo(const char *reason) {
  Serial.println(reason);
  if (client && client->isConnected()) client->disconnect();
  Serial.println("Stopped. Check setup and reset the board to retry.");
  for (;;) delay(1000);
}

void connectAdapter() {
  if (!ADAPTER_NAME[0]) stopDemo("Set ADAPTER_NAME in Adapter.local.h first.");
  incoming = xQueueCreate(512, sizeof(char));
  if (!incoming) stopDemo("No memory for BLE queue.");
  NimBLEDevice::init("");
  Serial.println("Scanning for 6 seconds...");
  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  auto results = scan->getResults(6000);
  const NimBLEAdvertisedDevice *match = nullptr;
  for (int i = 0; i < results.getCount(); ++i) {
    auto device = results.getDevice(i);
    if (device->getName() != ADAPTER_NAME) continue;
    if (match) stopDemo("Multiple adapters with that name.");
    match = device;
  }
  if (!match) stopDemo("Adapter not found.");
  client = NimBLEDevice::createClient();
  if (!client || !client->connect(match)) stopDemo("BLE connection failed.");
  scan->clearResults();

  auto service = client->getService(NimBLEUUID(SERVICE_UUID));
  if (!service) stopDemo("Service UUID not found.");
  commands = service->getCharacteristic(NimBLEUUID(WRITE_UUID));
  auto replies = service->getCharacteristic(NimBLEUUID(NOTIFY_UUID));
  if (!commands || !(commands->canWrite() || commands->canWriteNoResponse()))
    stopDemo("Check write UUID and properties.");
  if (!replies || !replies->canNotify() || !replies->subscribe(true, onBytes))
    stopDemo("Check notify UUID and subscription.");
  Serial.println("BLE connected and subscribed.");
}

// Send one command at a time. Stop on a lost prompt to avoid stale readings.
void ask(const char *command, elm::Reply &reply) {
  if (!client->isConnected()) stopDemo("BLE disconnected.");
  String line = String(command) + "\r";
  if (!commands->writeValue(line.c_str(), line.length(), commands->canWrite()))
    stopDemo("BLE write failed.");
  uint32_t start = millis();
  while (!reply.ready) {
    if (!client->isConnected()) stopDemo("BLE disconnected.");
    if (millis() - start >= 30000) stopDemo("Timeout waiting for >.");
    char c;
    if (xQueueReceive(incoming, &c, pdMS_TO_TICKS(50)) == pdTRUE) reply.add(c);
    if (dropped || reply.overflow) stopDemo("Reply too long or bytes lost.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  connectAdapter();
  elm::Startup startup;
  while (const char *command = startup.next()) {
    elm::Reply reply;
    ask(command, reply);
    startup.accept(reply);
    if (startup.failed) {
      Serial.println(command);
      Serial.println(reply.text);
      stopDemo("Adapter setup failed.");
    }
  }
  Serial.println("Adapter setup OK. Requesting RPM and coolant...");
}
void readPid(const char *command, int pid) {
  elm::Reply reply;
  ask(command, reply);
  int raw = reply.raw(pid);
  if (raw < 0) {
    Serial.print(command);
    Serial.print(" unavailable: ");
    Serial.println(reply.text);
  } else if (pid == 0x0C) {
    Serial.print("RPM: ");
    Serial.println(elm::rpm(raw), 2);
  } else {
    Serial.print("Coolant: ");
    Serial.print(elm::coolantC(raw));
    Serial.println(" C");
  }
}

void loop() {
  readPid("010C", 0x0C);
  delay(500);
  readPid("0105", 0x05);
  delay(500);
}

