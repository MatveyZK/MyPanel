#pragma once

#include <stdio.h>
#include <stdint.h>
#include "AnimatedGIF.h"
#include "ESP32-HUB75-MatrixPanel-I2S-DMA.h"

extern MatrixPanel_I2S_DMA *dma_display;
extern uint8_t *frameBuffer;
static FILE *FSGifFile = NULL;

static void * GIFOpenFile(const char *fname, int32_t *pSize) {
    FSGifFile = fopen(fname, "rb");
    if (FSGifFile != NULL) {
        fseek(FSGifFile, 0, SEEK_END);
        *pSize = (int32_t)ftell(FSGifFile);
        fseek(FSGifFile, 0, SEEK_SET);
        return (void *)FSGifFile;
    }
    return NULL;
}

static void GIFCloseFile(void *pHandle) {
    FILE *f = static_cast<FILE *>(pHandle);
    if (f != NULL) {
        fclose(f);
        FSGifFile = NULL;
    }
}

static int32_t GIFReadFile(GIFFILE *pFile, uint8_t *pBuf, int32_t iLen) {
    FILE *f = static_cast<FILE *>(pFile->fHandle);
    if (f == NULL) return 0;

    int32_t iBytesRead = (int32_t)fread(pBuf, 1, iLen, f);
    pFile->iPos = (int32_t)ftell(f);
    return iBytesRead;
}

static int32_t GIFSeekFile(GIFFILE *pFile, int32_t iPosition) {
    FILE *f = static_cast<FILE *>(pFile->fHandle);
    if (f == NULL) return 0;

    fseek(f, iPosition, SEEK_SET);
    pFile->iPos = (int32_t)ftell(f);
    return pFile->iPos;
}

static void GIFDraw(GIFDRAW *pDraw) {
    uint8_t *line = pDraw->pPixels; // отрисовываем построчно
    uint8_t *palette = pDraw->pPalette24; // 24-битная палитра (R, G, B)
    int dispWidth = dma_display->width();
    int baseX = pDraw->iX;
    int iWidth = pDraw->iWidth;

    if (baseX + iWidth > dispWidth) {
        iWidth = dispWidth - baseX;
    }

    int y = pDraw->iY + pDraw->y;
    if (y >= dma_display->height() || iWidth <= 0) return;

    // Если предыдущий кадр нужно стереть до цвета фона
    if (pDraw->ucDisposalMethod == 2) {
        for (int x = 0; x < iWidth; x++) {
            if (line[x] == pDraw->ucTransparent) {
                line[x] = pDraw->ucBackground;
            }
        }
        pDraw->ucHasTransparency = 0;
    }

    // Отрисовка строки в наш 24-битный буфер
    for (int x = 0; x < iWidth; x++) {
        uint8_t c = line[x];
        // Если есть прозрачность и пиксель прозрачный — просто пропускаем его
        if (pDraw->ucHasTransparency && c == pDraw->ucTransparent) {
            continue;
        }

        int bufIdx = (y * dispWidth + (baseX + x)) * 3;
        int palIdx = c * 3;
        frameBuffer[bufIdx]     = palette[palIdx];     // R
        frameBuffer[bufIdx + 1] = palette[palIdx + 1]; // G
        frameBuffer[bufIdx + 2] = palette[palIdx + 2]; // B
    }
}