/*
 * flash_store.c
 *
 * A page starts with a header, and then the entries follow one after the other. The last entry with a number is the
 * valid one. When a page is full, the valid entries are copied to the next page. Its header is written last, so the old
 * page is used until everything is complete.
 */

#include "flash_store.h"
#include "main.h"
#include <stddef.h>
#include <string.h>

#define PAGE_SIZE     FLASH_PAGE_SIZE

// the flash can only be written in steps of 8 bytes
typedef struct {
  uint32_t generation; // the page with the highest one is used
  uint32_t check;      // ~generation: can't look valid by accident while the page is being erased or written
} Page_Header_t;

typedef struct {
  uint16_t id;
  uint16_t size; // without the header
  uint32_t crc;  // of id, size and data
} Entry_Header_t;

typedef struct {
  int page;            // -1: there is none
  uint32_t generation;
  uint32_t end;        // where the next entry can be written, PAGE_SIZE if nothing can be added
  uint16_t newest[STORE_MAX_IDS]; // where the valid entries are, 0: there is none
} Contents_t;

static volatile bool reading_b = false, read_error_b = false;

void STORE_HandleNMI(void) {
  // Errors anywhere else are not handled here. The NMI comes again then until the watchdog restarts the device.
  if (reading_b && (FLASH->ECCR & FLASH_ECCR_ECCD)) {
    FLASH->ECCR |= FLASH_ECCR_ECCD;
    read_error_b = true;
  }
}

static uint32_t page_address(int page) {
  return STORE_START + page*PAGE_SIZE;
}

static uint32_t entry_size(uint32_t size) {
  return sizeof(Entry_Header_t) + (size + 7)/8*8;
}

static uint32_t crc32(uint32_t crc, const void *data, uint32_t size) {
  const uint8_t *bytes = data;
  crc = ~crc;
  while (size--) {
    crc ^= *bytes++;
    for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320U & -(crc & 1));
  }
  return ~crc;
}

static bool read_doubleword(uint32_t address, void *data) {
  uint32_t words[2];
  read_error_b = false;
  reading_b = true;
  words[0] = ((const volatile uint32_t *)address)[0];
  words[1] = ((const volatile uint32_t *)address)[1];
  __DSB();
  __ISB();
  reading_b = false;
  memcpy(data, words, sizeof(words));
  return !read_error_b;
}

static bool data_valid(uint32_t page, uint32_t offset, const Entry_Header_t *header) {
  uint32_t crc = crc32(0, header, offsetof(Entry_Header_t, crc));
  for (uint32_t i = 0; i < header->size; i += 8) {
    uint8_t part[8];
    if (!read_doubleword(page + offset + sizeof(*header) + i, part)) return false;
    crc = crc32(crc, part, header->size - i < 8 ? header->size - i : 8);
  }
  return crc == header->crc;
}

static Contents_t read_contents(void) {
  Contents_t contents = {.page = -1, .end = PAGE_SIZE};
  for (int i = 0; i < STORE_PAGES; i++) {
    Page_Header_t header;
    if (!read_doubleword(page_address(i), &header) || header.check != ~header.generation) continue;
    if (contents.page >= 0 && header.generation < contents.generation) continue;
    contents.page = i;
    contents.generation = header.generation;
  }
  if (contents.page < 0) return contents;

  const uint32_t page = page_address(contents.page);
  uint32_t offset = sizeof(Page_Header_t);
  bool damaged_b = false;
  while (offset + sizeof(Entry_Header_t) <= PAGE_SIZE) {
    static const uint8_t empty[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    Entry_Header_t header;
    if (!read_doubleword(page + offset, &header)) break;
    if (memcmp(&header, empty, sizeof(empty)) == 0) {
      if (!damaged_b) contents.end = offset;
      break;
    }
    if (header.id >= STORE_MAX_IDS || header.size == 0 || offset + entry_size(header.size) > PAGE_SIZE) break;
    // An entry that was interrupted is skipped, and nothing is added behind it any more. There can still be good entries
    // behind it, because memory that was written halfway doesn't always read the same.
    if (data_valid(page, offset, &header)) contents.newest[header.id] = offset;
    else damaged_b = true;
    offset += entry_size(header.size);
  }
  return contents;
}

static bool erase(int page) {
  FLASH_EraseInitTypeDef init = {.TypeErase = FLASH_TYPEERASE_PAGES, .Banks = FLASH_BANK_1, .NbPages = 1,
                                 .Page = (page_address(page) - FLASH_BASE)/PAGE_SIZE};
  uint32_t error;
  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
  bool ok = HAL_FLASHEx_Erase(&init, &error) == HAL_OK;
  HAL_FLASH_Lock();
  return ok;
}

static bool program(uint32_t address, const void *data, uint32_t size) {
  bool ok = true;
  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
  for (uint32_t i = 0; i < size && ok; i += 8) {
    uint64_t value = UINT64_MAX;
    memcpy(&value, (const uint8_t *)data + i, size - i < 8 ? size - i : 8);
    ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, address + i, value) == HAL_OK;
  }
  HAL_FLASH_Lock();
  return ok;
}

// returns the address of the entry's header, or 0 if there's no such entry or it can't be read
static uint32_t find_entry(const Contents_t *contents, int id, uint16_t *size) {
  Entry_Header_t header;
  if (contents->newest[id] == 0) return 0;
  uint32_t address = page_address(contents->page) + contents->newest[id];
  if (!read_doubleword(address, &header)) return 0;
  *size = header.size;
  return address;
}

static bool is_same(uint32_t address, const void *data, uint16_t size) {
  for (uint32_t i = 0; i < size; i += 8) {
    uint8_t part[8];
    if (!read_doubleword(address + i, part) || memcmp(part, (const uint8_t *)data + i, size - i < 8 ? size - i : 8) != 0) return false;
  }
  return true;
}

static uint32_t entry_crc(uint8_t id, const void *data, uint16_t size) {
  const Entry_Header_t header = {.id = id, .size = size};
  return crc32(crc32(0, &header, offsetof(Entry_Header_t, crc)), data, size);
}

static bool write_entry(uint32_t page, uint32_t offset, uint8_t id, const void *data, uint16_t size) {
  const Entry_Header_t header = {.id = id, .size = size, .crc = entry_crc(id, data, size)};
  return program(page + offset, &header, sizeof(header)) &&
         program(page + offset + sizeof(header), data, size) &&
         is_same(page + offset, &header, sizeof(header)) &&
         is_same(page + offset + sizeof(header), data, size);
}

static bool copy_entry(uint32_t page, uint32_t offset, uint32_t from, uint32_t size) {
  Entry_Header_t header;
  for (uint32_t i = 0; i < size; i += 8) {
    uint8_t part[8];
    if (!read_doubleword(from + i, part) || !program(page + offset + i, part, sizeof(part))) return false;
  }
  return read_doubleword(page + offset, &header) && entry_size(header.size) == size && data_valid(page, offset, &header);
}

// Copies all entries except for this one, which gets the new value. Size 0: there's no new value, only copy.
// Doesn't do anything if it would fill more than the limit.
static bool move_to_next_page(const Contents_t *contents, int id, const void *data, uint16_t size, uint32_t limit) {
  uint32_t from[STORE_MAX_IDS] = {0}, needed = sizeof(Page_Header_t) + (size > 0 ? entry_size(size) : 0);
  uint16_t sizes[STORE_MAX_IDS];
  for (int i = 0; i < STORE_MAX_IDS; i++) {
    if (contents->newest[i] == 0 || i == id) continue;
    from[i] = find_entry(contents, i, &sizes[i]);
    if (from[i] == 0) return false; // can't be read now, don't lose it
    needed += entry_size(sizes[i]);
  }
  if (needed > limit) return false;

  int next = (contents->page + 1) % STORE_PAGES;
  uint32_t page = page_address(next), offset = sizeof(Page_Header_t);
  if (!erase(next)) return false;
  for (int i = 0; i < STORE_MAX_IDS; i++) {
    if (from[i] == 0) continue;
    if (!copy_entry(page, offset, from[i], entry_size(sizes[i]))) return false;
    offset += entry_size(sizes[i]);
  }
  if (size > 0 && !write_entry(page, offset, id, data, size)) return false;

  // from here on, this page is used
  Page_Header_t header = {.generation = contents->generation + 1};
  header.check = ~header.generation;
  return program(page, &header, sizeof(header)) && is_same(page, &header, sizeof(header));
}

void STORE_Prepare(void) {
  Contents_t contents = read_contents();
  // with the same limit for both, this can't happen again at each power-up if the entries are large
  if (contents.end > PAGE_SIZE/2) move_to_next_page(&contents, -1, NULL, 0, PAGE_SIZE/2);
}

static bool read_entry(uint8_t id, void *data, uint16_t size) {
  Contents_t contents = read_contents();
  Entry_Header_t header;
  if (contents.newest[id] == 0) return false;
  uint32_t address = page_address(contents.page) + contents.newest[id];
  if (!read_doubleword(address, &header) || header.size != size) return false;
  for (uint32_t i = 0; i < size; i += 8) {
    uint8_t part[8];
    if (!read_doubleword(address + sizeof(header) + i, part)) return false;
    memcpy((uint8_t *)data + i, part, size - i < 8 ? size - i : 8);
  }
  return entry_crc(id, data, size) == header.crc;
}

bool STORE_Read(uint8_t id, void *data, uint16_t size) {
  if (id >= STORE_MAX_IDS || size == 0) return false;
  // again if it didn't work: memory that was written halfway doesn't always read the same
  for (int i = 0; i < 3; i++) {
    if (read_entry(id, data, size)) return true;
  }
  return false;
}

bool STORE_Write(uint8_t id, const void *data, uint16_t size) {
  uint16_t saved_size;
  if (id >= STORE_MAX_IDS || size == 0 || sizeof(Page_Header_t) + entry_size(size) > PAGE_SIZE) return false;
  Contents_t contents = read_contents();
  uint32_t address = find_entry(&contents, id, &saved_size);
  if (address != 0 && saved_size == size && is_same(address + sizeof(Entry_Header_t), data, size)) return true;
  if (contents.end + entry_size(size) <= PAGE_SIZE &&
      write_entry(page_address(contents.page), contents.end, id, data, size)) return true;
  return move_to_next_page(&contents, id, data, size, PAGE_SIZE);
}
