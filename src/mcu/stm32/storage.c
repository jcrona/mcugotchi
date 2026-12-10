/*
 * MCUGotchi - A Tamagotchi P1 emulator for microcontrollers
 *
 * Copyright (C) 2021 Jean-Christophe Rona <jc@rona.fr>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */
#include <stdint.h>

#include "stm32_hal.h"

#include "storage.h"



static void flash_read(uint32_t addr, void *buffer, uint32_t length)
{
        __IO uint32_t *ptr = (__IO uint32_t *) addr;
        uint8_t *dst = (uint8_t *) buffer;
        uint32_t word;

        while (length-- > 0) {
                word = *(ptr++);

                dst[0] = (uint8_t) word;
                dst[1] = (uint8_t) (word >> 8);
                dst[2] = (uint8_t) (word >> 16);
                dst[3] = (uint8_t) (word >> 24);

                dst += sizeof(uint32_t);
        }
}


static int8_t flash_write(uint32_t addr, const void *buffer, uint32_t length)
{
        __IO uint32_t *ptr = (__IO uint32_t *) addr;
        const uint8_t *src = (const uint8_t *) buffer;
        HAL_StatusTypeDef status;
        uint32_t word;

        while (length-- > 0) {
                word = (uint32_t) src[0]
                     | ((uint32_t) src[1] << 8)
                     | ((uint32_t) src[2] << 16)
                     | ((uint32_t) src[3] << 24);

                status = HAL_FLASH_Program(
                        FLASH_TYPEPROGRAM_WORD,
                        (uint32_t) (ptr++),
                        word
                );

                if (status != HAL_OK) {
                        return -1;
                }

                src += sizeof(uint32_t);
        }

        return 0;
}

static int16_t flash_erase_page(uint32_t addr)
{
	uint32_t error;

	FLASH_EraseInitTypeDef erase_init;

	erase_init.TypeErase = FLASH_TYPEERASE_PAGES;
	erase_init.PageAddress = addr;
	erase_init.NbPages = 1;

	return (HAL_FLASHEx_Erase(&erase_init, &error) == HAL_OK ? 0 : -1);
}

int8_t storage_read(uint32_t offset, void *data, uint32_t length)
{
	if (length == 0) {
		/* Nothing to do */
		return 0;
	}

	if ((offset + length) * sizeof(uint32_t) > STORAGE_SIZE) {
		return -1;
	}

	flash_read(STORAGE_BASE_ADDRESS + (offset << 2), data, length);

	return 0;
}


static int8_t write_within_page(uint32_t addr, const void *buffer, uint32_t length)
{
        uint32_t page[STORAGE_PAGE_SIZE];
        uint8_t *page_bytes = (uint8_t *) page;
        const uint8_t *src = (const uint8_t *) buffer;

        uint32_t page_addr = addr & ~((STORAGE_PAGE_SIZE << 2) - 1);
        uint32_t offset_in_page = (addr >> 2) & (STORAGE_PAGE_SIZE - 1);
        uint32_t byte_offset = offset_in_page * sizeof(uint32_t);
        uint32_t byte_length = length * sizeof(uint32_t);
        uint32_t i;

        if (length > STORAGE_PAGE_SIZE - offset_in_page) {
                return -1;
        }

        /* Read the page if needed */
        if (offset_in_page != 0 || length < STORAGE_PAGE_SIZE) {
                flash_read(page_addr, page, STORAGE_PAGE_SIZE);
        }

        /* Update the page without assuming source alignment */
        for (i = 0; i < byte_length; i++) {
                page_bytes[byte_offset + i] = src[i];
        }

        /* Erase the page */
        if (flash_erase_page(page_addr) < 0) {
                return -1;
        }

        /* Write the page back */
        if (flash_write(page_addr, page, STORAGE_PAGE_SIZE) < 0) {
                return -1;
        }

        return 0;
}


int8_t storage_write(uint32_t offset, const void *buffer, uint32_t length)
{
        uint32_t page_len;
        uint32_t addr = STORAGE_BASE_ADDRESS + (offset << 2);
        const uint8_t *src = (const uint8_t *) buffer;

        HAL_FLASH_Unlock();

        while (length > 0) {
                /* Either a first partial page or a full page */
                page_len = STORAGE_PAGE_SIZE - ((addr >> 2) & (STORAGE_PAGE_SIZE - 1));

                if (page_len > length) {
                        page_len = length;
                }

                if (write_within_page(addr, src, page_len) < 0) {
                        HAL_FLASH_Lock();
                        return -1;
                }

                addr += page_len << 2;
                src += page_len * sizeof(uint32_t);
                length -= page_len;
        }

        HAL_FLASH_Lock();

        return 0;
}

int8_t storage_erase(void)
{
	uint32_t i;

	HAL_FLASH_Unlock();

	for (i = 0; i < (STORAGE_SIZE >> 2)/STORAGE_PAGE_SIZE; i++) {
		if (flash_erase_page(STORAGE_BASE_ADDRESS + i * (STORAGE_PAGE_SIZE << 2)) < 0) {
			HAL_FLASH_Lock();
			return -1;
		}
	}

	HAL_FLASH_Lock();

	return 0;
}
