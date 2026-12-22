/* Copyright 2023 Dual Tachyon
 * https://github.com/DualTachyon
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 *     Unless required by applicable law or agreed to in writing, software
 *     distributed under the License is distributed on an "AS IS" BASIS,
 *     WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *     See the License for the specific language governing permissions and
 *     limitations under the License.
 */

#ifdef ENABLE_AIRCOPY

#include <string.h>

#include "app/aircopy.h"
#include "driver/st7565.h"
#include "external/printf/printf.h"
#include "misc.h"
#include "radio.h"
#include "ui/aircopy.h"
#include "ui/helper.h"
#include "ui/inputbox.h"

void UI_DisplayAircopy(void)
{
    char String[20];
    char *pPrintStr;

    UI_DisplayClear();

    const uint16_t totalBlocks = AIRCOPY_GetTotalBlocks();
    // RX keeps listening briefly for a repeated final frame after all blocks arrive.
    const bool receiveComplete = gAircopyState == AIRCOPY_TRANSFER &&
                                 !gAirCopyIsSendMode &&
                                 gAirCopyBlockNumber >= totalBlocks;
    const bool uart = AIRCOPY_UsesUart();
    const bool flash = AIRCOPY_IsFlash();

    if (gAircopyState == AIRCOPY_READY) {
        pPrintStr = flash ? UI_STR("FLASH COPY", ZH_AC_FLASH) : uart ? UI_STR("CABLE COPY", ZH_AC_CABLE)
                                                          : UI_STR("AIR COPY(RDY)", ZH_AC_AIR_RDY);
    } else if (gAircopyState == AIRCOPY_TRANSFER && !receiveComplete) {
        if (gAircopyAll && !flash) {
            // All mode: show the slice being replicated in place of the title.
            const uint8_t m = AIRCOPY_CurrentSliceMap();
            if (m < AIRCOPY_NUM_BANKS)
                sprintf(String, UI_STR("MEM %03u-%03u", ZH_AC_MEM_FMT), (m * 128) + 1, (m + 1) * 128);
            else
                strcpy(String, UI_STR("SETTINGS", ZH_AC_SETTINGS));
            pPrintStr = String;
        } else {
            pPrintStr = flash ? UI_STR("FLASH COPY", ZH_AC_FLASH) : uart ? UI_STR("CABLE COPY", ZH_AC_CABLE)
                                                          : UI_STR("AIR COPY", ZH_AC_AIR);
        }
    } else if (gAircopyState == AIRCOPY_COMPLETE || receiveComplete) {
        pPrintStr = flash && !gAirCopyIsSendMode ? UI_STR("FLASH REBOOT", ZH_AC_FLASH_REBOOT)
                  : flash ? UI_STR("FLASH COPY OK", ZH_AC_FLASH_OK)
                  : uart ? UI_STR("CABLE COPY OK", ZH_AC_CABLE_OK) : UI_STR("AIR COPY OK", ZH_AC_AIR_OK);
    } else {
        pPrintStr = flash ? UI_STR("FLASH COPY FAIL", ZH_AC_FLASH_FAIL) : uart ? UI_STR("CABLE COPY FAIL", ZH_AC_CABLE_FAIL)
                                                               : UI_STR("AIR COPY FAIL", ZH_AC_AIR_FAIL);
    }

    UI_PrintString(pPrintStr, 2, 127, 0, 8);

#ifdef ENABLE_AIRCOPY_UART
    if (uart)
    {
        sprintf(String, "UART %u", (unsigned)AIRCOPY_UART_BAUD_RATE);
        UI_PrintString(String, 2, 127, 2, 8);
    }
    else
#endif
    {
        if (gInputBoxIndex == 0) {
            uint32_t frequency = gRxVfo->freq_config_RX.Frequency;
            sprintf(String, "%3u.%05u", frequency / 100000, frequency % 100000);
            // show the remaining 2 small frequency digits
            UI_PrintStringSmallNormal(String + 7, 97, 0, 3);
            String[7] = 0;
        } else {
            const char *ascii = INPUTBOX_GetAscii();
            sprintf(String, "%.3s.%.3s", ascii, ascii + 3);
        }

        // show the main large frequency digits
        UI_DisplayFrequency(String, 16, 2, false);
    }

    uint16_t doneBlocks = gAirCopyBlockNumber;

    if (doneBlocks > totalBlocks)
        doneBlocks = totalBlocks;

    // Draw memory selection
    if (gAircopyState == AIRCOPY_READY) 
    {
        if (flash) {
            strcpy(String, UI_STR("Flash 2M", ZH_AC_FLASH2M));
        } else if(gAircopyCurrentMapIndex < AIRCOPY_NUM_BANKS) {
            sprintf(String, UI_STR("MEM %03u-%03u", ZH_AC_MEM_FMT), (gAircopyCurrentMapIndex * 128) + 1, (gAircopyCurrentMapIndex + 1) * 128);
        } else if(gAircopyCurrentMapIndex == AIRCOPY_NUM_BANKS) {
            strcpy(String, UI_STR("Settings", ZH_AC_SETTINGS));
        } else {
            strcpy(String, UI_STR("All (Mem+Set)", ZH_AC_ALL));
        }
        UI_PrintString(String, 2, 127, 5, 8);
    } 
    else 
    {
        uint16_t percent = (doneBlocks * 10000) / totalBlocks;
        const unsigned displayedErrors = gErrorsDuringAirCopy > 99u
                                       ? 99u
                                       : gErrorsDuringAirCopy;

        if (gAircopyState == AIRCOPY_COMPLETE || receiveComplete ||
            gAircopyState == AIRCOPY_FAILED) {
            sprintf(String, "%s %u/%u %s:%u",
                    gAircopyState == AIRCOPY_COMPLETE || receiveComplete ? "OK" : "KO",
                    doneBlocks, totalBlocks,
                    gAirCopyIsSendMode ? "RT" : "ER",
                    displayedErrors);
        } else if (gAirCopyIsSendMode == 0) {
            sprintf(String, "RX:%02u.%02u ER:%u", percent / 100, percent % 100,
                    displayedErrors);
        } else {
            sprintf(String, "TX:%02u.%02u RT:%u", percent / 100, percent % 100,
                    displayedErrors);
        }

        UI_PrintString(String, 2, 127, 5, 8);

        gFrameBuffer[4][1] = 0x3c;
        gFrameBuffer[4][2] = 0x42;
        gFrameBuffer[4][3] = 0x81;
        // Match the former DDA gauge exactly, including its partial first pixel.
        const uint8_t filled = (doneBlocks * AIRCOPY_BAR_WIDTH + totalBlocks - 1u)
                             / totalBlocks;
        // Common blocks stay hatched; copied blocks are solid.
        static const uint8_t hatch[3] = { 0xA5, 0x89, 0x91 };
        for (uint8_t col = 0; col < AIRCOPY_BAR_WIDTH; col++)
            gFrameBuffer[4][col + 4] = col >= filled ? 0x81
                                      : AIRCOPY_PixelWasCopied(col) ? 0xBD
                                      : hatch[col % 3u];
        // Leave one clear interior column on each side of a copied run.
        for (uint8_t col = 0; col < filled; col++)
        {
            if (gFrameBuffer[4][col + 4] != 0xBD)
                continue;
            if (col > 0 && gFrameBuffer[4][col + 3] != 0xBD)
                gFrameBuffer[4][col + 3] = 0x81;
            if (col + 1u < filled && gFrameBuffer[4][col + 5] != 0xBD)
                gFrameBuffer[4][col + 5] = 0x81;
        }
        gFrameBuffer[4][124] = 0x81;
        gFrameBuffer[4][125] = 0x42;
        gFrameBuffer[4][126] = 0x3c;
    }

    ST7565_BlitFullScreen();
}

#endif
