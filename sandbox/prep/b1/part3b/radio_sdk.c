/* radio_sdk.c — «код виробника». НЕ змінювати. */
#define _POSIX_C_SOURCE 200809L /* nanosleep у режимі -std=c17 */

#include "radio_sdk.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct radio_device {
  pthread_t thread;
  int running; /* читається з двох потоків — лише через __atomic_* */
  radio_packet_cb cb;
  void *user_data;
  uint32_t next_seq;
};

static int g_is_open = 0;

static uint8_t crc8_dvb_s2(const uint8_t *data, size_t len) {
  uint8_t crc = 0;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0xD5) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

static void put_u32_le(uint8_t *out, uint32_t v) {
  out[0] = (uint8_t)v;
  out[1] = (uint8_t)(v >> 8);
  out[2] = (uint8_t)(v >> 16);
  out[3] = (uint8_t)(v >> 24);
}

int radio_open(const char *device, radio_device **out) {
  if (device == NULL || out == NULL || strcmp(device, "/dev/radio0") != 0) {
    return RADIO_ERR_NO_DEVICE;
  }
  if (g_is_open) {
    return RADIO_ERR_BUSY;
  }
  radio_device *dev = calloc(1, sizeof *dev);
  if (dev == NULL) {
    return RADIO_ERR_IO;
  }
  g_is_open = 1;
  *out = dev;
  return RADIO_OK;
}

void radio_close(radio_device *dev) {
  if (dev == NULL) {
    return;
  }
  if (!g_is_open) {
    fprintf(stderr, "radio_sdk: radio_close викликано вдруге для того самого пристрою\n");
    abort();
  }
  if (__atomic_load_n(&dev->running, __ATOMIC_ACQUIRE)) {
    fprintf(stderr, "radio_sdk: radio_close на запущеному пристрої — спершу треба radio_stop\n");
    abort();
  }
  g_is_open = 0;
  free(dev);
}

char *radio_firmware_version(radio_device *dev) {
  if (dev == NULL) {
    return NULL;
  }
  const char text[] = "radio-fw 2.4.1";
  char *copy = malloc(sizeof text);
  if (copy != NULL) {
    memcpy(copy, text, sizeof text);
  }
  return copy;
}

void radio_free_string(char *s) { free(s); }

const char *radio_strerror(int err) {
  switch (err) {
  case RADIO_OK: return "ok";
  case RADIO_ERR_NO_DEVICE: return "no such device";
  case RADIO_ERR_IO: return "i/o error";
  case RADIO_ERR_BUSY: return "device busy";
  default: return "unknown error";
  }
}

/* Потік SDK: «приймає» пакети [seq u32 LE][altitude i32 LE][crc8] і віддає їх у колбек.
 * Кожен 7-й пакет (seq % 7 == 6) приходить зі зіпсованою CRC — як справжні перешкоди в ефірі. */
static void *rx_loop(void *arg) {
  radio_device *dev = arg;
  while (__atomic_load_n(&dev->running, __ATOMIC_ACQUIRE)) {
    uint8_t *packet = malloc(9);
    if (packet == NULL) {
      break;
    }
    const uint32_t seq = dev->next_seq++;
    put_u32_le(packet, seq);
    put_u32_le(packet + 4, (uint32_t)(1000 + (int32_t)seq));
    packet[8] = crc8_dvb_s2(packet, 8);
    if (seq % 7 == 6) {
      packet[8] ^= 0xFF;
    }
    dev->cb(packet, 9, dev->user_data);
    memset(packet, 0xDD, 9); /* буфер більше не ваш */
    free(packet);
    const struct timespec pause = {0, 200 * 1000}; /* 0.2 мс між пакетами */
    nanosleep(&pause, NULL);
  }
  return NULL;
}

int radio_start(radio_device *dev, radio_packet_cb cb, void *user_data) {
  if (dev == NULL || cb == NULL) {
    return RADIO_ERR_IO;
  }
  if (__atomic_load_n(&dev->running, __ATOMIC_ACQUIRE)) {
    return RADIO_ERR_BUSY;
  }
  dev->cb = cb;
  dev->user_data = user_data;
  __atomic_store_n(&dev->running, 1, __ATOMIC_RELEASE);
  if (pthread_create(&dev->thread, NULL, rx_loop, dev) != 0) {
    __atomic_store_n(&dev->running, 0, __ATOMIC_RELEASE);
    return RADIO_ERR_IO;
  }
  return RADIO_OK;
}

void radio_stop(radio_device *dev) {
  if (dev == NULL || !__atomic_load_n(&dev->running, __ATOMIC_ACQUIRE)) {
    return;
  }
  __atomic_store_n(&dev->running, 0, __ATOMIC_RELEASE);
  pthread_join(dev->thread, NULL);
}
