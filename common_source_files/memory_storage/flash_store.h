/*
 * flash_store.h
 *
 * Keeps settings in the last pages of the chip's flash memory. Each entry has a number and any size. It is saved
 * completely or not at all, even if the power is lost at any moment, and the other entries aren't affected.
 *
 * Flash memory wears out (10000 erases per page), and the CPU stands still while a page is erased (22 ms). So new values
 * are added behind the old ones, and a page is only erased when the other one is full. STORE_Prepare does that at
 * power-up, before it's needed. Still, only save something after the user did something, not all the time.
 */

#ifndef FLASH_STORE_H_
#define FLASH_STORE_H_

#include <stdint.h>
#include <stdbool.h>

#define STORE_START     0x0801F000U
#define STORE_PAGES     2  // at least 2. One value of each entry has to fit into a single page (2 kB)
#define STORE_MAX_IDS   16 // entry numbers are 0 to 15

// call this at power-up, when it doesn't matter that the CPU stands still. If the page is more than half full, it changes
// to an empty one, so that STORE_Write doesn't have to erase anything later (unless more than half a page is saved)
void STORE_Prepare(void);

// false: there's no such entry, or it has a different size. Don't use the data then
bool STORE_Read(uint8_t id, void *data, uint16_t size);

// false: it couldn't be saved, the old value is still there. Doesn't write anything if the value is the same as before
bool STORE_Write(uint8_t id, const void *data, uint16_t size);

// has to be called by the NMI handler: a write that was interrupted by a power loss can cause an NMI when it's read
void STORE_HandleNMI(void);

#endif /* FLASH_STORE_H_ */
