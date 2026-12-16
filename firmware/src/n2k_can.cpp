// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "n2k_can.h"

#include <Arduino.h>
#include <N2kAis.h>
#include <NMEA2000.h>

#include "esp_twai.h"
#include "esp_twai_onchip.h"
#include "freertos/queue.h"
#include "capture.h"
#include "diag.h"
#include "hub.h"
#include "log.h"
#include "notify.h"
#include "ownship.h"
#include "pgn_inventory.h"
#include "pins.h"
#include "version.h"
#include "stats.h"

// =====================================================================================
// Pilote CAN pour la bibliothèque NMEA2000, sur le nouveau pilote TWAI d'ESP-IDF
// =====================================================================================
class tNMEA2000_esp32twai : public tNMEA2000 {
 public:
  tNMEA2000_esp32twai(gpio_num_t tx, gpio_num_t rx, bool listenOnly) : tx_(tx), rx_(rx), listenOnly_(listenOnly) {}

  // Appelé une fois par seconde : état du bus, compteur d'erreurs, récupération après bus-off
  void pollStatus() {
    if (!node_) return;
    twai_node_status_t st;
    twai_node_record_t rec;
    if (twai_node_get_info(node_, &st, &rec) != ESP_OK) return;
    g_stats.n2kBusErrors = rec.bus_err_num;
    switch (st.state) {
      case TWAI_ERROR_ACTIVE: g_stats.n2kState = g_stats.n2k.rate > 0 ? "ok" : "bus muet"; break;
      case TWAI_ERROR_WARNING: g_stats.n2kState = "erreurs"; break;
      case TWAI_ERROR_PASSIVE: g_stats.n2kState = "erreurs ++"; break;
      case TWAI_ERROR_BUS_OFF:
        g_stats.n2kState = "bus-off";
        notify(NotifyLevel::Error, "n2k:busoff",
               "Bus NMEA 2000 en bus-off (trop d'erreurs) : cablage, terminaisons ou alimentation du bus ?");
        twai_node_recover(node_);
        break;
    }
  }

 protected:
  bool CANOpen() override {
    rxQueue_ = xQueueCreate(128, sizeof(RxFrame));
    twai_onchip_node_config_t cfg = {};
    cfg.io_cfg.tx = tx_;
    cfg.io_cfg.rx = rx_;
    cfg.io_cfg.quanta_clk_out = GPIO_NUM_NC;
    cfg.io_cfg.bus_off_indicator = GPIO_NUM_NC;
    cfg.bit_timing.bitrate = 250000;
    cfg.fail_retry_cnt = -1;   // comportement CAN standard : réémission jusqu'au succès
    cfg.tx_queue_depth = TX_QUEUE_DEPTH;
    cfg.flags.enable_listen_only = listenOnly_;

    if (twai_new_node_onchip(&cfg, &node_) != ESP_OK) {
      LOG("N2K : création du nœud TWAI impossible");
      return false;
    }
    twai_event_callbacks_t cbs = {};
    cbs.on_rx_done = onRxDone;
    twai_node_register_event_callbacks(node_, &cbs, this);
    if (twai_node_enable(node_) != ESP_OK) {
      LOG("N2K : activation du nœud TWAI impossible");
      return false;
    }
    LOG("N2K : TWAI 250 kbit/s, %s", listenOnly_ ? "écoute seule" : "nœud actif");
    return true;
  }

  bool CANSendFrame(unsigned long id, unsigned char len, const unsigned char* buf, bool wait_sent) override {
    if (listenOnly_ || !node_) return false;
    if (len > 8) len = 8;
    // Le pilote garde un pointeur vers la trame jusqu'à son émission : tampon tournant plus grand
    // que la file d'émission, pour qu'une case ne soit jamais réutilisée avant d'être partie.
    TxSlot& s = txSlots_[txNext_];
    txNext_ = (txNext_ + 1) % TX_SLOTS;
    memcpy(s.data, buf, len);
    s.frame = {};
    s.frame.header.id = id & 0x1FFFFFFF;
    s.frame.header.ide = 1;
    s.frame.header.dlc = len;
    s.frame.buffer = s.data;
    s.frame.buffer_len = len;
    return twai_node_transmit(node_, &s.frame, wait_sent ? 10 : 0) == ESP_OK;
  }

  bool CANGetFrame(unsigned long& id, unsigned char& len, unsigned char* buf) override {
    RxFrame f;
    while (rxQueue_ && xQueueReceive(rxQueue_, &f, 0) == pdTRUE) {
      if (!f.ext) continue;   // NMEA 2000 = identifiants 29 bits uniquement
      id = f.id;
      len = f.len;
      memcpy(buf, f.data, f.len);
      onFrame(f.id);
      diag_recordFrame(f.id, f.len, f.data);
      capture_frame(f.id, f.len, f.data);
      return true;
    }
    return false;
  }

 private:
  static constexpr int TX_QUEUE_DEPTH = 16;
  static constexpr int TX_SLOTS = 32;

  struct RxFrame {
    uint32_t id;
    uint8_t len;
    bool ext;
    uint8_t data[8];
  };
  struct TxSlot {
    twai_frame_t frame;
    uint8_t data[8];
  };

  gpio_num_t tx_, rx_;
  bool listenOnly_;
  twai_node_handle_t node_ = nullptr;
  QueueHandle_t rxQueue_ = nullptr;
  TxSlot txSlots_[TX_SLOTS] = {};
  int txNext_ = 0;

  static bool onRxDone(twai_node_handle_t h, const twai_rx_done_event_data_t* edata, void* ctx);
  static void onFrame(uint32_t id);
};

// Hors de la classe : une fonction IRAM_ATTR définie dans la classe serait "inline", ce que refuse l'éditeur de liens
bool IRAM_ATTR tNMEA2000_esp32twai::onRxDone(twai_node_handle_t h, const twai_rx_done_event_data_t*, void* ctx) {
  auto* self = static_cast<tNMEA2000_esp32twai*>(ctx);
  RxFrame f;
  twai_frame_t rx = {};
  rx.buffer = f.data;
  rx.buffer_len = sizeof(f.data);
  if (twai_node_receive_from_isr(h, &rx) != ESP_OK) return false;
  f.id = rx.header.id;
  f.len = rx.header.dlc > 8 ? 8 : rx.header.dlc;
  f.ext = rx.header.ide;
  BaseType_t woken = pdFALSE;
  if (xQueueSendFromISR(self->rxQueue_, &f, &woken) != pdTRUE) diag_canDropped();   // file pleine : trame perdue
  return woken == pdTRUE;
}

// =====================================================================================
// Statistiques et équipements vus
// =====================================================================================
static uint32_t s_seen[8];   // bitmap des 256 adresses sources N2K
static uint32_t s_seenResetAt = 0;

void tNMEA2000_esp32twai::onFrame(uint32_t id) {
  uint8_t sa = id & 0xFF;
  s_seen[sa >> 5] |= 1u << (sa & 31);
  g_stats.n2k.count++;
  g_stats.n2k.lastRx = millis();
}

static uint8_t countDevices() {
  uint8_t n = 0;
  for (uint32_t w : s_seen) n += __builtin_popcount(w);
  return n;
}

// =====================================================================================
// Conversion AIS
// =====================================================================================
static void onAisSentence(const char* sentence, void*) {
  g_stats.n2kAis++;
  strlcpy(g_stats.n2kLastAis, sentence, sizeof(g_stats.n2kLastAis));
  capture_aisConverted(sentence);
  hub_publish0183(Source::N2K, sentence);
}

static N2kAisConverter s_ais(onAisSentence, nullptr);
static tNMEA2000_esp32twai* s_n2k = nullptr;

static void onN2kMessage(const tN2kMsg& msg) {
  g_stats.n2kMsgs++;
  bool ais = N2kAisConverter::isAisPgn(msg.PGN);
  inv_record(msg, ais);
  ownship_feedN2k(msg);
  capture_n2kMessage(msg, ais);
  if (ais) {
    uint32_t before = s_ais.failed();
    s_ais.handle(msg);
    g_stats.n2kAisFailed = s_ais.failed();
    if (s_ais.failed() != before) inv_aisFailed(msg.PGN, msg.Source, msg.DataLen);
    capture_aisResult(s_ais.failed() == before);
  }
}

void n2k_init() {
  s_n2k = new tNMEA2000_esp32twai((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX, /*listenOnly=*/true);

  uint64_t mac = ESP.getEfuseMac();
  uint32_t serial = (uint32_t)(mac >> 24) & 0x1FFFFF;   // identité unique sur 21 bits
  char serialStr[12];
  snprintf(serialStr, sizeof(serialStr), "%lu", (unsigned long)serial);
  s_n2k->SetProductInformation(serialStr, 100, "Passerelle AIS WiFi", FW_VERSION, BOARD_HW_VERSION);
  // Fonction 135 = passerelle NMEA 0183, classe 25 = équipement inter/intra-réseau, fabricant 2046 = non attribué
  s_n2k->SetDeviceInformation(serial, 135, 25, 2046);
  s_n2k->SetMode(tNMEA2000::N2km_ListenOnly);
  s_n2k->EnableForward(false);
  s_n2k->SetMsgHandler(onN2kMessage);

  if (!s_n2k->Open()) {
    g_stats.n2kState = "erreur init";
    return;
  }
  g_stats.n2kStarted = true;
  g_stats.n2kState = "ecoute";
}

void n2k_loop() {
  if (!s_n2k) return;
  s_n2k->ParseMessages();   // vide la file de réception, réassemble les fast-packets, appelle onN2kMessage

  static uint32_t lastStatus = 0;
  if (millis() - lastStatus >= 1000) {
    lastStatus = millis();
    if (g_stats.n2kStarted) s_n2k->pollStatus();
    g_stats.n2kDevices = countDevices();
    if (millis() - s_seenResetAt > 60000) {   // oubli des équipements disparus
      s_seenResetAt = millis();
      memset(s_seen, 0, sizeof(s_seen));
    }
  }
}
