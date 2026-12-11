#pragma once

#include <RadioLib.h>

// Workaround for RadioLib bug #1913 (https://github.com/jgromes/RadioLib/issues/1913).
//
// Up to and including RadioLib 7.8.1, SX126x::getRSSI(true) returns the last byte of
// GetPacketStatus. In LoRa mode that byte is SignalRssiPkt (RSSI of the despread signal,
// floors at -127.5 dBm), not RssiPkt (average RSSI of the received packet). Weak packets
// therefore report RSSI values that are much too low.
//
// Fixed upstream in RadioLib commit 7149ec1 ("[SX126x] Do not use despreaded RSSI value"),
// targeted for RadioLib 8.0.0. Once MeshCore moves to a fixed RadioLib, this falls back to
// the library call automatically.
//
// GetPacketStatus reply (LoRa):  [0] RssiPkt  [1] SnrPkt  [2] SignalRssiPkt
// GetPacketStatus reply (GFSK):  [0] RxStatus [1] RssiSync [2] RssiAvg
// getPacketStatus() packs these as (b0 << 16) | (b1 << 8) | b2.
// Requires RADIOLIB_GODMODE (set in platformio.ini) for getPacketStatus()/getPacketType().

#if defined(RADIOLIB_VERSION_MAJOR) && (RADIOLIB_VERSION_MAJOR >= 8)
  #define SX126X_RSSI_FIX_NEEDED 0
#else
  #define SX126X_RSSI_FIX_NEEDED 1
#endif

inline float sx126xGetPacketRSSI(SX126x* radio) {
#if SX126X_RSSI_FIX_NEEDED
  uint32_t packetStatus = radio->getPacketStatus();
  uint8_t rssiPkt = (radio->getPacketType() == RADIOLIB_SX126X_PACKET_TYPE_LORA)
                      ? (uint8_t)((packetStatus >> 16) & 0xFF)   // RssiPkt
                      : (uint8_t)(packetStatus & 0xFF);          // RssiAvg (GFSK)
  return -0.5f * (float)rssiPkt;
#else
  return radio->getRSSI(true);
#endif
}
