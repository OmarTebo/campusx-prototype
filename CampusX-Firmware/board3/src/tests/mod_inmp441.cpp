#include <Arduino.h>
#include <driver/i2s.h>

#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_inmp441.h"

// ---------------------------------------------------------------------------
// INMP441 module — SD14 SCK26 WS25, I2S, 512-sample @16kHz, 5s cadence
// ---------------------------------------------------------------------------
#define I2S_NUM I2S_NUM_0
#define I2S_SAMPLES 512
#define I2S_RATE 16000

static unsigned long g_last_publish = 0;
static bool g_active = false;
static bool g_i2s_init = false;

void mod_inmp441_init() {
  i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = I2S_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = (i2s_comm_format_t)(I2S_COMM_FORMAT_I2S | I2S_COMM_FORMAT_I2S_MSB),
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 4,
    .dma_buf_len = 512,
    .use_apll = false
  };
  i2s_pin_config_t i2s_pins = {
    .bck_io_num = PIN_I2S_SCK,
    .ws_io_num  = PIN_I2S_WS,
    .data_out_num = -1,
    .data_in_num  = PIN_I2S_SD
  };
  i2s_driver_install(I2S_NUM, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_NUM, &i2s_pins);
  g_i2s_init = true;
  g_last_publish = 0;
  g_active = false;
  Serial.println("[MOD] inmp441 initialized — SD14 SCK26 WS25");
}

void mod_inmp441_run() {
  if (!g_active) return;

  unsigned long now = millis();
  if (now - g_last_publish < TELEMETRY_INTERVAL_MS && g_last_publish != 0) return;
  g_last_publish = now;

  int32_t samples[I2S_SAMPLES];
  size_t bytes_read = 0;
  i2s_read(I2S_NUM, samples, I2S_SAMPLES * sizeof(int32_t), &bytes_read, portMAX_DELAY);
  int num_samples = bytes_read / sizeof(int32_t);
  if (num_samples == 0) {
    Serial.println("[INMP441] No samples read");
    return;
  }

  int32_t dc_sum = 0;
  int32_t adjusted[I2S_SAMPLES];
  for (int i = 0; i < num_samples; i++) {
    int32_t s = samples[i] >> 8;
    adjusted[i] = s;
    dc_sum += s;
  }
  int32_t dc_mean = dc_sum / num_samples;

  double rms_sum = 0;
  int32_t peak_abs = 0;
  for (int i = 0; i < num_samples; i++) {
    int32_t s = adjusted[i] - dc_mean;
    rms_sum += (double)s * (double)s;
    int32_t a = s < 0 ? -s : s;
    if (a > peak_abs) peak_abs = a;
  }
  double rms = sqrt(rms_sum / num_samples);

  const double full_scale = 8388608.0; // 2^23
  double dbfs_avg = 20.0 * log10(rms / full_scale);
  double dbfs_peak = 20.0 * log10((double)peak_abs / full_scale);
  double db_avg = dbfs_avg + 120.0;
  double db_peak = dbfs_peak + 120.0;

  char payload[256];
  size_t used = 0;
  used = unit_json_open_object(payload, sizeof(payload), used);
  used = unit_json_append_field(payload, sizeof(payload), used, "device_id", g_device_code);
  used = unit_json_append_field(payload, sizeof(payload), used, "node_code", g_node_code);

  char msg_id[64];
  unit_build_message_id(msg_id, sizeof(msg_id));
  used = unit_json_append_field(payload, sizeof(payload), used, "message_id", msg_id);

  used = unit_json_open_array(payload, sizeof(payload), used);
  used = unit_json_append_reading(payload, sizeof(payload), used, "noise_db_avg", db_avg, "dB");
  used = unit_json_append_reading(payload, sizeof(payload), used, "noise_db_peak", db_peak, "dB");
  used = unit_json_close_array(payload, sizeof(payload), used);
  used = unit_json_close_object(payload, sizeof(payload), used);
  payload[used] = '\0';

  Serial.print("[INMP441] avg="); Serial.print(db_avg, 1);
  Serial.print(" dB  peak="); Serial.print(db_peak, 1);
  Serial.print(" dB | "); Serial.println(payload);

  if (g_mqtt.connected()) {
    g_mqtt.publish_telemetry(payload);
  }
}

void mod_inmp441_set_active(bool active) { g_active = active; }
