idf_component_register(SRCS "main.cpp"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES HUB75_DMA Adafruit_GFX Adafruit_BusIO GFX_Lite AnimatedGIF usb usb_host_msc esp_timer fatfs)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error=parentheses)