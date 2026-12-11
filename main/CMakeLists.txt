idf_component_register(SRCS "main.c" "epd.c" "button.c" "nfc.c" "storage.c" "qr_screen.c" "ble.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_driver_spi esp_driver_gpio esp_driver_i2c esp_timer nvs_flash bt)
