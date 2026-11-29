#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <sys/stat.h>
#include <dirent.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_timer.h"
#include "esp_err.h"
#include "esp_log.h"
#include "usb/usb_host.h"
#include "usb/msc_host_vfs.h"
#include "ffconf.h"
#include "errno.h"
#include "driver/gpio.h"

static const char *TAG = "USB";

static SemaphoreHandle_t usb_ready_sem = NULL;
static uint8_t dev_addr = 0;

// Колбэк сработает в фоне, когда флешка определится
static void msc_event_cb(const msc_host_event_t *event, void *arg) {
    if (event->event == msc_host_event_t::MSC_DEVICE_CONNECTED) {
        dev_addr = event->device.address;
        xSemaphoreGive(usb_ready_sem); // Сигнализируем фоновой задаче, что флешка найдена
    }
}

// Единая фоновая задача, которая берёт на себя весь USB-стек и монтирование
static void usb_mount_task(void *arg) {
    // 1. Запуск USB Host
    const usb_host_config_t host_config = { .intr_flags = ESP_INTR_FLAG_LEVEL1 };
    ESP_ERROR_CHECK(usb_host_install(&host_config));

    // 2. Запуск драйвера MSC (флешек)
    const msc_host_driver_config_t msc_config = {
        .create_backround_task = true,
        .task_priority = 5,
        .stack_size = 4096,
        .callback = msc_event_cb,
    };
    ESP_ERROR_CHECK(msc_host_install(&msc_config));

    // 3. Крутим цикл событий USB, пока флешка не подключится
    // (Запускаем обработку событий параллельно в отдельной лёгкой задаче или прямо здесь после монтирования)
    while (dev_addr == 0) {
        uint32_t event_flags;
        usb_host_lib_handle_events(pdMS_TO_TICKS(10), &event_flags);
    }

    // 4. Монтируем флешку в папку "/usb"
    msc_host_device_handle_t msc_device;
    msc_host_vfs_handle_t vfs_handle;
    const esp_vfs_fat_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
    };
    ESP_ERROR_CHECK(msc_host_install_device(dev_addr, &msc_device));
    ESP_ERROR_CHECK(msc_host_vfs_register(msc_device, "/usb", &mount_config, &vfs_handle));

    // 5. Флешка полностью смонтирована! Разблокируем app_main
    xSemaphoreGive(usb_ready_sem);

    // 6. Продолжаем обслуживать USB-пакеты в фоне, пока app_main читает файлы
    while (1) {
        uint32_t event_flags;
        usb_host_lib_handle_events(portMAX_DELAY, &event_flags);
    }
}