/* radio_sdk.h — C SDK радіомодуля. Уявіть, що це бібліотека від виробника: НЕ змінювати.
 *
 * Правила володіння (читайте як документацію справжнього SDK):
 *   radio_open              створює пристрій; закрити його треба рівно один раз через radio_close.
 *   radio_firmware_version  повертає рядок, який виділила бібліотека; звільнити через radio_free_string.
 *   radio_strerror          повертає статичний рядок; звільняти не треба.
 *   Одночасно відкритим може бути лише один пристрій (як камера).
 */
#ifndef RADIO_SDK_H
#define RADIO_SDK_H

#ifdef __cplusplus
extern "C" {
#endif

/* Непрозорий тип: що всередині, знає лише SDK. Ви бачите тільки покажчик. */
typedef struct radio_device radio_device;

enum {
  RADIO_OK = 0,
  RADIO_ERR_NO_DEVICE = -2,
  RADIO_ERR_IO = -5,
  RADIO_ERR_BUSY = -16
};

/* Відкриває пристрій. Успіх: RADIO_OK і *out = новий пристрій.
 * Помилка: код < 0, *out не змінюється. */
int radio_open(const char *device, radio_device **out);

/* Закриває пристрій і звільняє його пам'ять. NULL — нічого не робить.
 * Двічі для того самого пристрою викликати не можна. */
void radio_close(radio_device *dev);

/* Версія прошивки, наприклад "radio-fw 2.4.1". NULL, якщо dev == NULL.
 * Рядок виділила бібліотека: звільнити через radio_free_string. */
char *radio_firmware_version(radio_device *dev);
void radio_free_string(char *s);

/* Текст помилки для коду. Рядок статичний: не звільняти. */
const char *radio_strerror(int err);

#ifdef __cplusplus
}
#endif

#endif /* RADIO_SDK_H */
