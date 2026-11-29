#include <Arduino.h>
#include <dirent.h>
#include "ESP32-HUB75-MatrixPanel-I2S-DMA.h"
#include "AnimatedGIF.h"

// Настройки матрицы
#define PANEL_RES_X 64
#define PANEL_RES_Y 64
#define PANEL_CHAIN 1

MatrixPanel_I2S_DMA *dma_display = nullptr;
AnimatedGIF gif;
uint8_t *frameBuffer = nullptr;

#include "usb_functions.hpp"
#include "gif_functions.hpp"

const int maxGifDurationMs = 10000; // Максимум 10 секунд на один GIF
const char *gif_dir_path = "/usb/gifs";

// Проверка расширения .gif
bool is_gif_file(const char *filename) {
    size_t len = strlen(filename);
    if (len < 4) return false;
    const char *ext = filename + len - 4;
    return (strcasecmp(ext, ".gif") == 0);
}

// Воспроизведение одного файла
void play_gif(const char *filepath) {
    ESP_LOGI("play_gif", "Запуск: %s\n", filepath);
    //dma_display->clearScreen();

    if (gif.open(filepath, GIFOpenFile, GIFCloseFile, GIFReadFile, GIFSeekFile, GIFDraw)) {
        unsigned long start_time = millis();
        int w = dma_display->width();
        int h = dma_display->height();
        memset(frameBuffer, 0, w * h * 3); // Очищаем буфер перед новой гифкой

        while (1) {
            int frame_delay = 0;
            int res = gif.playFrame(true, &frame_delay);
            
            if (res > 0) {
                // копируем наш буфер в буфер dma
                for (int y = 0; y < h; y++) {
                    for (int x = 0; x < w; x++) {
                        int idx = (y * w + x) * 3;
                        dma_display->drawPixelRGB888(x, y, frameBuffer[idx], frameBuffer[idx + 1], frameBuffer[idx + 2]);
                    }
                }
                dma_display->flipDMABuffer(); // свапим буферы dma для вывода без мерцания
            } else if (res == 0) {
                memset(frameBuffer, 0, w * h * 3); // Очищаем при зацикливании
                gif.reset(); // Зацикливаем анимацию
            } else if (res < 0) {
                ESP_LOGE("play_gif", "Ошибка в AnimatedGIF");
                break;
            }

            if ((millis() - start_time) >= maxGifDurationMs) {
                break;
            }
            delay(1); // Отдаем время системе и USB-задачам
        }
        gif.close();
    } else {
        ESP_LOGE("play_gif", "Не удалось открыть файл: %s\n", filepath);
    }
}

void simple_matrix_test() {
    ESP_LOGI(TAG, "simple_test begin");
    dma_display->fillScreen(dma_display->color565(255, 255, 255));
    dma_display->flipDMABuffer();
  
    // fix the screen with green
    dma_display->fillRect(0, 0, dma_display->width(), dma_display->height(), dma_display->color565(0, 255, 0));
    dma_display->flipDMABuffer();
    delay(500);

    // draw a box in yellow
    dma_display->drawRect(0, 0, dma_display->width(), dma_display->height(), dma_display->color565(255, 255, 0));
    dma_display->flipDMABuffer();
    delay(500);

    // draw an 'X' in red
    dma_display->drawLine(0, 0, dma_display->width()-1, dma_display->height()-1, dma_display->color565(255, 0, 0));
    dma_display->drawLine(dma_display->width()-1, 0, 0, dma_display->height()-1, dma_display->color565(255, 0, 0));
    dma_display->flipDMABuffer();
    delay(500);

    // draw a blue circle
    dma_display->drawCircle(10, 10, 10, dma_display->color565(0, 0, 255));
    dma_display->flipDMABuffer();
    delay(500);

    // fill a violet circle
    dma_display->fillCircle(40, 21, 10, dma_display->color565(255, 0, 255));
    dma_display->flipDMABuffer();
    delay(500);

    // fill the screen with 'black'
    dma_display->fillScreen(dma_display->color565(0, 0, 0));
    dma_display->flipDMABuffer();
    ESP_LOGI(TAG, "simple_test end");
}

extern "C" void app_main(void) {
    initArduino();
    // 1. Инициализация HUB75 матрицы
    HUB75_I2S_CFG mxconfig(PANEL_RES_X, PANEL_RES_Y, PANEL_CHAIN);
    mxconfig.clkphase = false;
    mxconfig.double_buff = true;
    // Убедитесь, что пины матрицы не занимают GPIO 19 и GPIO 20 (USB)
    
    dma_display = new MatrixPanel_I2S_DMA(mxconfig);
    if (!dma_display->begin()) {
        ESP_LOGE("main", "Ошибка выделения памяти DMA для матрицы!");
        delay(2000);
        return;
    }
    dma_display->setBrightness8(90);
    dma_display->clearScreen();
    simple_matrix_test();
    
    // Создаём семафор (по умолчанию он "пустой")
    usb_ready_sem = xSemaphoreCreateBinary();

    // Запускаем фоновую подготовку USB
    xTaskCreate(usb_mount_task, "usb_mount", 8192, NULL, 6, NULL);

    ESP_LOGI(TAG, "Ждём монтирования флешки...");

    // ПРОГРАММА ОСТАНОВИТСЯ ЗДЕСЬ, пока флешка не будет полностью готова
    xSemaphoreTake(usb_ready_sem, portMAX_DELAY);

    // =========================================================
    // С этого момента "/usb" доступен как обычная папка на диске
    // =========================================================
    ESP_LOGI(TAG, "Флешка смонтирована! Работаем с файлами:");

    // 2. Инициализация декодера GIF
    gif.begin(GIF_PALETTE_RGB888);
    // Буффер для корректной работы двойного буфера HUB75 и прозрачности гифок
    frameBuffer = (uint8_t *)heap_caps_malloc(
        dma_display->width() * dma_display->height() * 3,
        MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT
    );

    DIR *dir = NULL;
    for (int attempt = 0; attempt < 10; attempt++) {
        dir = opendir("/usb/gifs");
        if (dir != NULL) {
            break;
        }
        ESP_LOGW("main", "Попытка %d открыть /usb/gifs...", attempt + 1);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if (dir == NULL) {
        ESP_LOGE("main", "Папка %s не найдена на флешке!\n", gif_dir_path);
        delay(2000);
        return;
    }

    struct dirent *entry;
    while (1) {
        bool played_any = false;

        while ((entry = readdir(dir)) != NULL) {
            if (entry->d_type == DT_REG && is_gif_file(entry->d_name)) {
                char full_path[260];
                snprintf(full_path, sizeof(full_path), "%s/%s", gif_dir_path, entry->d_name);
                play_gif(full_path);
                played_any = true;
            }
        }

        if (!played_any) {
            ESP_LOGW("main", "GIF-файлы не найдены");
            break; // Выходим, чтобы не уйти в 100% загрузку CPU и не вызвать Watchdog
        }

        rewinddir(dir); // Возвращаем указатель в начало директории для нового круга
    }

    closedir(dir);
    // DIR *dir = opendir("/usb");
    // if (dir) {
    //     struct dirent *entry;
    //     while ((entry = readdir(dir)) != NULL) {
    //         if (entry->d_name[0] == '.') continue;
    //         ESP_LOGI(TAG, "Найден файл: %s", entry->d_name);
    //     }
    //     closedir(dir);
    // }

    // // Можете сразу открывать нужный файл и выводить на экран:
    // FILE *f = fopen("/usb/test.txt", "r");
    // if (f) {
    //     char line[64];
    //     while (fgets(line, sizeof(line), f)) {
    //         // Передача строки на ваш экран
    //         ESP_LOGI(TAG, "Текст: %s", line);
    //     }
    //     fclose(f);
    // }
}