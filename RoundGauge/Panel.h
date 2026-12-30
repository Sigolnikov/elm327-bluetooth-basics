#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <driver/spi_master.h>
#include "Gauge.h"

// CO5300 / CST9217, 466 square, USB connector facing down.
namespace panel {
constexpr int side = 466, cs = 12, reset = 39, irq = 11, touchReset = 40;
constexpr int block = 8192;
spi_device_handle_t spi;
uint16_t *pixels;
uint8_t *dma;
volatile uint32_t edges = 0;
void ARDUINO_ISR_ATTR ready() { edges = edges + 1; }

bool reg(uint8_t index, uint32_t payload = 0, int length = 0) {
  spi_transaction_t t{};
  t.cmd = 2;
  t.addr = uint32_t(index) << 8;
  t.length = length * 8;
  if (length) {
    t.flags = SPI_TRANS_USE_TXDATA;
    for (int i = length; i > 0; --i) {
      t.tx_data[i-1] = payload & 255;
      payload >>= 8;
    }
  }
  digitalWrite(cs, LOW);
  esp_err_t result = spi_device_polling_transmit(spi, &t);
  digitalWrite(cs, HIGH);
  return result == ESP_OK;
}

bool window() {
  // Visible columns 6..471, rows 0..465.
  return reg(0x2a, (6u << 16) | 471, 4) && reg(0x2b, 465, 4);
}

bool begin() {
  if (!psramFound()) return false;
  pixels = static_cast<uint16_t *>(ps_malloc(side * side * 2));
  dma = static_cast<uint8_t *>(heap_caps_malloc(block, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
  if (!pixels || !dma) return false;
  pinMode(cs, OUTPUT);
  digitalWrite(cs, HIGH);
  pinMode(reset, OUTPUT);
  digitalWrite(reset, HIGH);
  delay(15);
  digitalWrite(reset, LOW);
  delay(25);
  digitalWrite(reset, HIGH);
  delay(130);

  spi_bus_config_t bus{};
  bus.sclk_io_num = 38;
  bus.data0_io_num = 4;
  bus.data1_io_num = 5;
  bus.data2_io_num = 6;
  bus.data3_io_num = 7;
  bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
  bus.max_transfer_sz = block;
  bus.flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_QUAD;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
  spi_device_interface_config_t config{};
  config.clock_speed_hz = 40000000;
  config.spics_io_num = -1;
  config.command_bits = 8;
  config.address_bits = 24;
  config.queue_size = 1;
  config.flags = SPI_DEVICE_HALFDUPLEX;
  if (spi_bus_add_device(SPI2_HOST, &config, &spi) != ESP_OK) return false;

  // Panel page selection, RGB565, TE and brightness control.
  constexpr uint8_t settings[][2] = {
    {0xfe,0x20}, {0x19,0x10}, {0x1c,0xa0}, {0xfe,0x00}, {0xc4,0x80},
    {0x3a,0x55}, {0x35,0x00}, {0x53,0x20}, {0x51,0x00}, {0x63,0xff}
  };
  for (auto &pair : settings)
    if (!reg(pair[0],pair[1],1)) return false;
  if (!window() || !reg(0x11)) return false;
  delay(125);
  if (!reg(0x29)) return false;

  pinMode(touchReset, OUTPUT);
  digitalWrite(touchReset, LOW);
  delay(12);
  digitalWrite(touchReset, HIGH);
  delay(70);
  pinMode(irq, INPUT_PULLUP);
  Wire.begin(15, 14, 400000);
  Wire.setTimeOut(15);
  attachInterrupt(digitalPinToInterrupt(irq), ready, FALLING);
  return true;
}

// The framebuffer already contains rotated, wire-order pixels. Keep CS asserted
// for one RAM write, with only the first chunk carrying a command and address.
bool show() {
  static bool lit = false;
  if (!window()) return false;
  digitalWrite(cs, LOW);
  constexpr int total = side * side * 2;
  for (int pos = 0; pos < total; pos += block) {
    int len = min(block, total-pos);
    memcpy(dma, reinterpret_cast<uint8_t *>(pixels)+pos, len);
    spi_transaction_ext_t packet{};
    packet.base.tx_buffer = dma;
    packet.base.length = len * 8;
    packet.base.flags = SPI_TRANS_MODE_QIO;
    if (pos == 0) {
      packet.base.cmd = 0x32;
      packet.base.addr = 0x2c00;
    } else {
      packet.base.flags |= SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
    }
    if (spi_device_polling_transmit(spi, &packet.base) != ESP_OK) {
      digitalWrite(cs, HIGH);
      return false;
    }
  }
  digitalWrite(cs, HIGH);
  if (!lit) lit = reg(0x51, 125, 1);
  return lit;
}

enum Contact { Idle, Down, Up, Lost };
Contact touch(int &x, int &y, bool active) {
  static uint32_t seen = 0;
  uint32_t count = edges;
  if (count == seen && digitalRead(irq) && !active) return Idle;
  seen = count;
  constexpr uint8_t addr = 0x5a;
  const uint8_t ack[] = {0xd0, 0, 0xab};
  Wire.beginTransmission(addr);
  Wire.write(ack, 2);
  uint8_t r[7];
  if (Wire.endTransmission(false) || Wire.requestFrom(addr, sizeof r) != sizeof r) return Lost;
  for (auto &b : r) b = Wire.read();
  Wire.beginTransmission(addr);
  Wire.write(ack, 3);
  if (Wire.endTransmission() || r[0]==0xff) return Lost;
  if (r[0]==0xab) return Idle;
  if (r[6]!=0xab) return Lost;
  if ((r[0]&15)==0) return Up;
  if ((r[0]&15)!=6 || (r[5]&127)!=1) return Lost;
  x = 465 - (16*r[2] + (r[3]&15));
  y = 16*r[1] + (r[3]>>4);
  return x<0 || x>=side || y>=side ? Lost : Down;
}
} // namespace panel
