/* radio_sdk.c — «код виробника». НЕ змінювати. */
#include "radio_sdk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct radio_device {
  int channel;
};

static int g_is_open = 0;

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
