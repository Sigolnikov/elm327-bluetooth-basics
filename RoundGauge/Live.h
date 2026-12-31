#pragma once
#include <NimBLEDevice.h>
#include <atomic>
#include "Options.h"

namespace gauge {
namespace live {
Target target;
QueueHandle_t screen, bytes, actions, choices, searches;
std::atomic<bool> stopping{false};
Mode mode;
std::atomic<bool> boostEnabled{true};
uint32_t epoch = 0;
bool uncertain = false;
std::atomic<bool> overrun{false};
NimBLEClient *client;
std::atomic<int> linkError{0};
bool compatibility = false;
Screen state;

void publish(const char *status) {
  state.status = status;
  xQueueOverwrite(screen, &state);
}

void receive(NimBLERemoteCharacteristic *, uint8_t *data, size_t count, bool) {
  for (size_t i = 0; i < count; ++i)
    if (xQueueSend(bytes, data+i, 0) != pdTRUE) overrun = true;
}

bool ask(NimBLERemoteCharacteristic *tx, const char *cmd, Reply &reply, uint32_t limit) {
  if (stopping || mode != Vehicle || !client->isConnected() || overrun) return false;
  char line[12];
  int length = snprintf(line, sizeof line, "%s\r", cmd);
  if (!tx->writeValue(line, length, tx->canWrite())) return false;
  uint32_t sent = millis();
  while (client->isConnected() && millis() - sent < limit && !overrun) {
    char c;
    if (xQueueReceive(bytes, &c, pdMS_TO_TICKS(40)) == pdTRUE) {
      reply.push(c);
      if (reply.lost) break;
      if (reply.done) return !overrun && client->isConnected();
    }
  }
  Serial.printf("Incomplete reply to %s\n", cmd);
  return false;
}


bool requestSearch() {
  uint8_t token=1;
  return mode==Picker && !stopping && searches && xQueueSend(searches,&token,0)==pdTRUE;
}

void discover(NimBLEScan *scan) {
  auto results = scan->getResults(6000,false);
  Devices list;
  for (int i=0; i<results.getCount(); ++i) {
    auto name = results.getDevice(i)->getName();
    if (name.empty() || name.size()>24) continue;
    bool readable = name.front()!=' ' && name.back()!=' ';
    for (char c : name)
      if (!isalnum((unsigned char)c) && c!=' ' && c!='-' && c!='_' && c!='.') readable=false;
    if (!readable) continue;
    unsigned j=0;
    while (j<list.count && name!=list.names[j]) ++j;
    if (j<list.count) list.duplicate[j]=true;
    else if (list.count<16) strcpy(list.names[list.count++],name.c_str());
  }
  list.complete=true;
  scan->clearResults();
  xQueueOverwrite(choices,&list);
}

// The picker owns a single scanner. Only this worker waits on the radio.
void pickerLoop() {
  auto scan=NimBLEDevice::getScan();
  scan->setActiveScan(true);
  uint8_t token;
  do {
    discover(scan);
  } while (!stopping && xQueueReceive(searches,&token,portMAX_DELAY)==pdTRUE && !stopping);
}

bool readCodes(NimBLERemoteCharacteristic *tx, bool afterClear) {
  auto &d=state.diag;
  Reply type, codes;
  if (!ask(tx,"ATDPN",type,3500)) return false;
  Protocol format=protocol(type);
  if (format!=Unknown) {
    if (!ask(tx,"03",codes,8000)) return false;
    d.codes=stored(codes,format);
  } else d.codes=Codes{};
  d.scanned=millis();
  if (d.codes.valid) uncertain=false;
  d.message = !d.codes.valid ? (uncertain ? "UNKNOWN / SCAN CODES" : "UNAVAILABLE")
    : afterClear ? (d.codes.count ? "CODES REMAIN" : "NO CODES FOUND")
    : d.codes.count ? "STORED" : "NONE REPORTED";
  return true;
}

bool perform(NimBLERemoteCharacteristic *tx, Ticket ticket) {
  auto &d=state.diag;
  if (stopping) return true;
  if (!d.accepts(ticket,millis())) {
    if (ticket.session==d.session && ticket.revision==d.revision) {
      d.message="EXPIRED / SCAN CODES";
      d.codes={};
      ++d.revision;
      publish(state.status);
    }
    return true;
  }
  ++d.revision; // consume before any I/O
  d.busy=true;
  d.codes=Codes{};
  d.message=ticket.action==Scan ? "SCANNING CODES" : "CHECKING";
  publish(state.status);
  if (ticket.action==Scan) {
    if (!readCodes(tx,false)) return false;
  } else {
    Reply speed, rpm, ack;
    if (!ask(tx,"010D",speed,1800) || !ask(tx,"010C",rpm,1800)) return false;
    if (!authorize(mode,client->isConnected(),ticket,d.session,millis(),speed,rpm) ||
        stopping || uxQueueMessagesWaiting(bytes)) {
      d.message="BLOCKED / SCAN CODES";
    } else {
      uncertain=true;
      d.message="CLEAR SENT";
      publish(state.status);
      // One write only. Never repeat even if the ACK or connection is lost.
      if (!ask(tx,"04",ack,8000)) return false;
      if (!allLines(ack,"44")) d.message="UNKNOWN / SCAN CODES";
      else {
        d.message="SCANNING CODES";
        publish(state.status);
        delay(700);
        if (!readCodes(tx,true)) return false;
      }
    }
  }
  d.busy=false;
  publish(state.status);
  return true;
}

bool readPressure(NimBLERemoteCharacteristic *tx, bool first) {
  auto &b=state.boost;
  if (first) {
    Reply base, upper;
    if (!ask(tx,"0100",base,5000)) return false;
    if (!boostEnabled) return true;
    if (!ask(tx,"0120",upper,5000)) return false;
    b.mapFlag=bitmap(base,false);
    b.baroFlag=bitmap(upper,true);
  }
  if (!boostEnabled || b.mapFlag==Unsupported || b.baroFlag==Unsupported) return true;
  Reply a, c;
  if (!ask(tx,request[manifold],a,5000)) return false;
  if (!boostEnabled) return true;
  Sample map{a.decode(manifold),millis()};
  if (!ask(tx,request[barometer],c,5000)) return false;
  b.map=map;
  b.baro={c.decode(barometer),millis()};
  b.received=true;
  return true;
}
const char *session() {
  auto scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  publish("SEARCHING FOR ADAPTER");
  auto results = scan->getResults(5000);
  const NimBLEAdvertisedDevice *found = nullptr;
  for (int i = 0; i < results.getCount(); ++i) {
    auto device = results.getDevice(i);
    if (device->getName() != target.name) continue;
    if (found) return "DUPLICATE";
    found = device;
  }
  if (!found) return "NOT FOUND";
  publish("CONNECTING");
  // Keep the original first attempt. After a link failure try a shorter
  // interval, longer timeout and default ATT MTU on the next fresh scan.
  if (stopping) return "STOP";
  if (compatibility) client->setConnectionParams(12, 24, 0, 400);
  else client->setConnectionParams(24, 40, 0, 256);
  client->setConnectTimeout(compatibility ? 12000 : 6000);
  if (!client->connect(found, true, false, !compatibility)) {
    linkError = client->getLastError();
    compatibility = !compatibility;
    return "NO LINK";
  }
  linkError = 0;
  auto service = client->getService(NimBLEUUID(target.service));
  if (!service) return "SERVICE";
  auto tx = service->getCharacteristic(NimBLEUUID(target.write));
  auto rx = service->getCharacteristic(NimBLEUUID(target.notify));
  if (!tx || !(tx->canWrite() || tx->canWriteNoResponse())) return "WRITE";
  xQueueReset(bytes);
  overrun = false;
  if (!rx || !rx->canNotify() || !rx->subscribe(true,receive)) return "NOTIFY";
  Serial.println("BLE subscribed");
  publish("SETUP");
  for (auto cmd : init) {
    Reply reply;
    if (!ask(tx,cmd,reply,5000) || !reply.ok(cmd)) {
      Serial.printf("Setup failed at %s\n", cmd);
      return "AT ERROR";
    }
  }
  Serial.println("Adapter OK");
  publish("PROBE");

  bool first = true, checkSupport = true;
  state.diag.session=++epoch;
  while (!stopping) {
    for (unsigned i = 0; i < QUAD; ++i) {
      Ticket ticket{};
      if (xQueueReceive(actions,&ticket,0)==pdTRUE && !perform(tx,ticket)) return "RETRY";
      Reply reply;
      if (!ask(tx,request[i],reply,first ? 30000 : 6000)) return "RETRY";
      first = false;
      uint32_t now = millis();
      state.samples[i] = {reply.decode(i), now};
      bool any = false;
      for (auto &sample : state.samples)
        if (sample.read(now) != missing) any = true;
      publish(any ? "LIVE" : "NO DATA");
      delay(70);
    }
    if (boostEnabled) {
      if (!readPressure(tx,checkSupport)) return "RETRY";
      checkSupport=false;
      publish(state.status);
    } else {
      state.boost={};
      checkSupport=true;
    }
  }
  return "STOP";
}

// Only this worker accesses the client. Never block touch on a scan or ECU.
void worker(void *) {
  if (!NimBLEDevice::init("") || (mode==Vehicle && !(client = NimBLEDevice::createClient()))) {
    if (mode==Picker) {
      Devices failed;
      failed.failed=true;
      xQueueOverwrite(choices,&failed);
    } else publish("BLE FAIL");
    vTaskDelete(nullptr);
    return;
  }
  if (mode == Picker) {
    pickerLoop();
    vTaskDelete(nullptr);
    return;
  }
  for (;;) {
    const char *reason = session();
    state = Screen{};
    xQueueReset(actions);
    if (uncertain) state.diag.message = "UNKNOWN / SCAN CODES";
    publish(reason);
    Serial.printf("%s - retrying\n", reason);
    while (client->isConnected()) {
      client->disconnect();
      delay(300);
    }
    NimBLEDevice::getScan()->clearResults();
    delay(3000);
  }
}

bool start(Mode requested, bool boost) {
  mode = requested;
  boostEnabled = boost;
  if (mode==Picker) {
    choices = xQueueCreate(1, sizeof(Devices));
    searches = xQueueCreate(1, sizeof(uint8_t));
    if (!choices || !searches) return false;
  } else {
    actions = xQueueCreate(1, sizeof(Ticket));
    screen = xQueueCreate(1, sizeof(Screen));
    bytes = xQueueCreate(1024, 1);
    if (!actions || !screen || !bytes) return false;
  }
  return xTaskCreatePinnedToCore(worker, "obd", 14336, nullptr, 1, nullptr, 0) == pdPASS;
}
} // namespace live
} // namespace gauge
