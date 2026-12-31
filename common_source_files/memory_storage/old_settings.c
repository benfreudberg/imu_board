/*
 * old_settings.c
 */

#include "old_settings.h"
#include "main.h"
#include "spi.h"
#include <string.h>

#define READ_COMMAND  0x03
#define VERSION_CODE  0x7ac69b55U // is at the start if there are settings

typedef struct {
  uint32_t version_code;
  CAL_Data_t data;
} Old_Settings_t;

_Static_assert(sizeof(Old_Settings_t) == 56, "this is how it is in the chip, it can't be changed");

bool OLD_ReadSettings(CAL_Data_t *data) {
  uint8_t tx[3 + sizeof(Old_Settings_t)] = {READ_COMMAND, 0, 0}, rx[sizeof(tx)] = {0}; // from address 0
  Old_Settings_t settings;

  HAL_GPIO_WritePin(CS_FRAM0_GPIO_Port, CS_FRAM0_Pin, GPIO_PIN_RESET);
  HAL_StatusTypeDef status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, sizeof(tx), 10);
  HAL_GPIO_WritePin(CS_FRAM0_GPIO_Port, CS_FRAM0_Pin, GPIO_PIN_SET);

  memcpy(&settings, rx + 3, sizeof(settings));
  if (status != HAL_OK || settings.version_code != VERSION_CODE) return false;
  *data = settings.data;
  return true;
}
