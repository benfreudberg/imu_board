/*
 * main.c
 *
 * Bootloader: starts the firmware, or receives new firmware from the setup program over USB (setup_protocol.h).
 * It is never overwritten by an update, so an interrupted update can always be repeated.
 */

#include "main.h"
#include "usb_tracker.h"
#include "boot_flags.h"
#include <string.h>

#define PAGE_SIZE           FLASH_PAGE_SIZE // 2 kB
#define MAX_FAILED_STARTS   3
#define IDLE_TIME           60000           // ms without a command until the firmware is started again
#define ROM_BOOTLOADER      0x1FFF0000U

extern PCD_HandleTypeDef hpcd_USB_FS;

// set when a page can't be read because its programming was interrupted
static volatile bool flash_error = false;

typedef struct {
  bool active;
  uint32_t size, crc, received;
  // The first page makes the firmware valid. It is kept here until everything else is checked.
  uint8_t first_page[PAGE_SIZE] __attribute__((aligned(8)));
} Update_t;
static Update_t update;

static bool vectors_valid(const uint32_t *vectors) {
  uint32_t stack = vectors[0], reset = vectors[1];
  const App_Info_t *info = (const App_Info_t *)((const uint8_t *)vectors + APP_INFO_OFFSET);
  return stack > SRAM_BASE && stack <= SRAM_BASE + 0x8000 && (reset & 1) &&
         reset > FLASH_APP_START && reset < FLASH_APP_START + FLASH_APP_MAX_SIZE && info->magic == APP_INFO_MAGIC;
}

static bool app_valid(void) {
  flash_error = false;
  bool valid = vectors_valid((const uint32_t *)FLASH_APP_START);
  return valid && !flash_error;
}

static void __attribute__((noreturn)) start_program(uint32_t address) {
  const volatile uint32_t *vectors = (const volatile uint32_t *)address;
  uint32_t stack = vectors[0], reset = vectors[1];
  SCB->VTOR = address;
  __DSB();
  __ISB();
  __asm volatile("msr msp, %0\n bx %1\n" : : "r" (stack), "r" (reset));
  __builtin_unreachable();
}

static void start_rom_bootloader(void) {
  RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
  (void)RCC->APB2ENR;
  SYSCFG->MEMRMP = (SYSCFG->MEMRMP & ~SYSCFG_MEMRMP_MEM_MODE) | SYSCFG_MEMRMP_MEM_MODE_0; // system memory at 0
  start_program(ROM_BOOTLOADER);
}

static void start_watchdog(void) {
  IWDG->KR = 0xCCCC;
  IWDG->KR = 0x5555;
  IWDG->PR = 4;     // 32 kHz / 64
  IWDG->RLR = 2000; // 4 s
  while (IWDG->SR);
  IWDG->KR = 0xAAAA;
}

static uint32_t crc32(uint32_t crc, const uint8_t *data, uint32_t size) {
  crc = ~crc;
  while (size--) {
    crc ^= *data++;
    for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320U & -(crc & 1));
  }
  return ~crc;
}

static bool erase(uint32_t size) {
  FLASH_EraseInitTypeDef page = {.TypeErase = FLASH_TYPEERASE_PAGES, .Banks = FLASH_BANK_1, .NbPages = 1};
  uint32_t error;
  bool ok = true;
  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
  // from the start, so that the old firmware is invalid from the first moment on
  for (uint32_t offset = 0; offset < size && ok; offset += PAGE_SIZE) {
    page.Page = (FLASH_APP_START - FLASH_BASE + offset)/PAGE_SIZE;
    ok = HAL_FLASHEx_Erase(&page, &error) == HAL_OK;
  }
  HAL_FLASH_Lock();
  return ok;
}

static bool program(uint32_t offset, const uint8_t *data, uint32_t size) {
  bool ok = true;
  HAL_FLASH_Unlock();
  for (uint32_t i = 0; i < size && ok; i += 8) {
    uint64_t value;
    memcpy(&value, data + i, 8);
    ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, FLASH_APP_START + offset + i, value) == HAL_OK;
  }
  HAL_FLASH_Lock();
  return ok && memcmp((const void *)(FLASH_APP_START + offset), data, size) == 0;
}

static uint8_t update_begin(uint32_t size, uint32_t crc) {
  update.active = false;
  if (size < 2*PAGE_SIZE || size > FLASH_APP_MAX_SIZE || size % 8 != 0) return RESULT_INVALID_DATA;
  if (!erase(size)) return RESULT_FAILED;
  update.size = size;
  update.crc = crc;
  update.received = 0;
  update.active = true;
  return RESULT_OK;
}

static uint8_t update_write(const Setup_Write_t *part) {
  if (!update.active || part->offset != update.received || part->size == 0 || part->size % 8 != 0 ||
      part->size > sizeof(part->data) || part->offset + part->size > update.size) return RESULT_INVALID_DATA;
  uint32_t kept = 0;
  if (part->offset < PAGE_SIZE) {
    kept = PAGE_SIZE - part->offset;
    if (kept > part->size) kept = part->size;
    memcpy(update.first_page + part->offset, part->data, kept);
  }
  if (kept < part->size && !program(part->offset + kept, part->data + kept, part->size - kept)) return RESULT_FAILED;
  update.received += part->size;
  return RESULT_OK;
}

static uint8_t update_finish(void) {
  if (!update.active || update.received != update.size) return RESULT_INVALID_DATA;
  update.active = false;
  uint32_t crc = crc32(0, update.first_page, PAGE_SIZE);
  crc = crc32(crc, (const uint8_t *)FLASH_APP_START + PAGE_SIZE, update.size - PAGE_SIZE);
  if (crc != update.crc || !vectors_valid((const uint32_t *)update.first_page)) return RESULT_INVALID_DATA;
  // the first 8 bytes come last: without them the firmware isn't started
  if (!program(8, update.first_page + 8, PAGE_SIZE - 8) || !program(0, update.first_page, 8)) return RESULT_FAILED;
  return RESULT_OK;
}

static void restart(uint32_t request) {
  HAL_Delay(50); // lets the PC pick up the reply
  USB_Tracker_Disconnect();
  BOOT_REQUEST = request;
  BOOT_FAILED_STARTS = 0;
  HAL_Delay(100);
  NVIC_SystemReset();
}

static void run_command(const Setup_Command_t *command) {
  Setup_Reply_t reply = {.type = SETUP_REPLY, .cmd = command->cmd, .number = command->number, .result = RESULT_OK};
  bool restart_b = false;
  uint32_t request = BOOT_REQUEST_NONE, u[2];
  memcpy(u, command->data, sizeof(u));

  switch (command->cmd) {
    case CMD_INFO : {
      Setup_Info_t info = {
        .protocol = SETUP_PROTOCOL_VERSION,
        .mode = MODE_BOOTLOADER,
        .app_start = FLASH_APP_START,
        .app_max_size = FLASH_APP_MAX_SIZE,
      };
      if (app_valid()) memcpy(info.version, ((const App_Info_t *)(FLASH_APP_START + APP_INFO_OFFSET))->version, 3);
      memcpy(reply.data, &info, sizeof(info));
      break;
    }
    case CMD_UPDATE_BEGIN :
      reply.result = update_begin(u[0], u[1]);
      break;
    case CMD_UPDATE_WRITE :
      reply.result = update_write((const Setup_Write_t *)command->data);
      break;
    case CMD_UPDATE_FINISH :
      reply.result = update_finish();
      break;
    case CMD_RESTART :
      restart_b = true;
      break;
    case CMD_START_DFU :
      restart_b = true;
      request = BOOT_REQUEST_DFU;
      break;
    default :
      reply.result = RESULT_UNKNOWN_COMMAND;
  }

  uint32_t start = HAL_GetTick();
  while (!USB_Tracker_SendSetup(&reply) && HAL_GetTick() - start < 100);
  if (restart_b) restart(request);
}

// the same as in the firmware: 144 MHz from the crystal, 48 MHz for USB
void SystemClock_Config(void) {
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};
  HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1);
  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState = RCC_HSE_ON;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLM = RCC_PLLM_DIV2;
  osc.PLL.PLLN = 24;
  osc.PLL.PLLP = RCC_PLLP_DIV2;
  osc.PLL.PLLQ = RCC_PLLQ_DIV6;
  osc.PLL.PLLR = RCC_PLLR_DIV2;
  HAL_RCC_OscConfig(&osc);
  clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV1;
  clk.APB2CLKDivider = RCC_HCLK_DIV1;
  HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4);
  __HAL_RCC_PLLCLKOUT_ENABLE(RCC_PLL_48M1CLK);
  __HAL_RCC_USB_CONFIG(RCC_USBCLKSOURCE_PLL);
}

int main(void) {
  // everything is still as after a reset here, that's what the ROM bootloader and the firmware expect
  BOOT_EnableFlags();
  uint32_t request = BOOT_REQUEST;
  BOOT_REQUEST = BOOT_REQUEST_NONE;
  if (request == BOOT_REQUEST_DFU) start_rom_bootloader();

  if (RCC->CSR & RCC_CSR_IWDGRSTF) BOOT_FAILED_STARTS++;
  RCC->CSR |= RCC_CSR_RMVF;
  if (request != BOOT_REQUEST_UPDATE && BOOT_FAILED_STARTS < MAX_FAILED_STARTS && app_valid()) {
    start_watchdog();
    start_program(FLASH_APP_START);
  }

  HAL_Init();
  SystemClock_Config();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  (void)RCC->AHB2ENR;
  T8_2N_LED0_GPIO_Port->MODER = (T8_2N_LED0_GPIO_Port->MODER & ~GPIO_MODER_MODE4) | GPIO_MODER_MODE4_0; // output
  USB_Tracker_Init();

  uint32_t last_command = HAL_GetTick();
  while (1) {
    uint32_t now = HAL_GetTick();
    HAL_GPIO_WritePin(T8_2N_LED0_GPIO_Port, T8_2N_LED0_Pin, now % 200 < 100);
    const Setup_Command_t *command = USB_Tracker_GetCommand();
    if (command != NULL) {
      run_command(command);
      USB_Tracker_CommandDone();
      last_command = HAL_GetTick();
    } else if (now - last_command > IDLE_TIME && app_valid()) {
      restart(BOOT_REQUEST_NONE); // the setup program was closed
    }
  }
}

void Error_Handler(void) {
}

void SysTick_Handler(void) {
  HAL_IncTick();
}

void USB_LP_IRQHandler(void) {
  HAL_PCD_IRQHandler(&hpcd_USB_FS);
}

void NMI_Handler(void) {
  if (FLASH->ECCR & FLASH_ECCR_ECCD) {
    FLASH->ECCR |= FLASH_ECCR_ECCD;
    flash_error = true;
  } else {
    NVIC_SystemReset();
  }
}

void HardFault_Handler(void) {
  NVIC_SystemReset();
}
