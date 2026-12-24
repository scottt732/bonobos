# The licenses of the software in the firmware, as "name|component|file". They are copied from the
# code itself at build time, so that they match the versions in use.
set(software_licenses
    "Boost|espressif__esp-boost|license.txt"
    "Board manager|espressif__esp_board_manager|LICENSE"
    "Button|espressif__button|license.txt"
    "cJSON|espressif__cjson|cJSON/LICENSE"
    "Codec driver|espressif__esp_codec_dev|LICENSE"
    "ESP-Brookesia|brookesia_core|license.txt"
    "ELF loader|espressif__elf_loader|license.txt"
    "ESP-Extconn|esp-extconn|LICENSE.txt"
    "ESP library utilities|espressif__esp-lib-utils|license.txt"
    "ESP-NN|espressif__esp-nn|LICENSE"
    "FreeRTOS|freertos|FreeRTOS-Kernel/LICENSE.md"
    "FreeType|espressif__freetype|freetype/LICENSE.TXT"
    "HTTP parser|http_parser|LICENSE.txt"
    "Image assets|espressif__esp_mmap_assets|license.txt"
    "Image decoder|espressif__esp_lv_decoder|license.txt"
    "Image files|espressif__esp_lv_fs|license.txt"
    "Image player|espressif2022__image_player|LICENSE"
    "JPEG decoder|espressif__esp_new_jpeg|LICENSE"
    "Knob|espressif__knob|license.txt"
    "libpng|espressif__libpng|libpng/LICENSE"
    "littlefs|joltwallet__littlefs|src/littlefs/LICENSE.md"
    "littlefs for ESP-IDF|joltwallet__littlefs|LICENSE"
    "LVGL|lvgl__lvgl|LICENCE.txt"
    "LVGL adapter|espressif__esp_lvgl_adapter|LICENSE"
    "lwIP|lwip|lwip/COPYING"
    "Mbed TLS|mbedtls|mbedtls/LICENSE"
    "mDNS|espressif__mdns|LICENSE"
    "MQTT client|espressif__mqtt|LICENSE"
    "Newlib|esp_libc|COPYING.NEWLIB"
    "Phosphor Icons|xlinx_icons|Phosphor.txt"
    "Picolibc|esp_libc|COPYING.picolibc"
    "QOI|espressif__qoi|qoi/LICENSE"
    "Screen driver|espressif__esp_lcd_co5300|license.txt"
    "QR codes|lvgl__lvgl|src/libs/qrcode/LICENSE.txt"
    "Speech features|esphome__esp-micro-speech-features|LICENSE"
    "SPIFFS|spiffs|spiffs/LICENSE"
    "TensorFlow Lite Micro|espressif__esp-tflite-micro|LICENSE"
    "FlatBuffers|espressif__esp-tflite-micro|third_party/flatbuffers/LICENSE"
    "KISS FFT|espressif__esp-tflite-micro|third_party/kissfft/COPYING"
    "TinyUSB|espressif__tinyusb|LICENSE"
    "Touch|espressif__esp_lcd_touch|license.txt"
    "Touch driver|waveshare__esp_lcd_touch_cst9217|license.txt"
    "USB audio|usb_device_uac|license.txt"
    "USB host|espressif__usb|LICENSE"
    "USB host audio|espressif__usb_host_uac|LICENSE"
    "Waveshare boards|waveshare__waveshare_boards|LICENSE"
    "Wi-Fi library|esp_wifi|lib/LICENSE"
    "WPA supplicant|wpa_supplicant|COPYING"
    "zlib|espressif__zlib|zlib/LICENSE"
)
# Build tools, which are not in the firmware
set(software_not_included espressif__cmake_utilities espressif__esp_boards)

function(copy_software_licenses folder)
    idf_build_get_property(components BUILD_COMPONENTS)
    set(listed ${software_not_included})
    foreach(item ${software_licenses})
        string(REPLACE "|" ";" item "${item}")
        list(GET item 0 name)
        list(GET item 1 component)
        list(GET item 2 file)
        list(APPEND listed ${component})
        if(component IN_LIST components)
            idf_component_get_property(dir ${component} COMPONENT_DIR)
            configure_file("${dir}/${file}" "${folder}/${name}.txt" COPYONLY)
        endif()
    endforeach()
    idf_build_get_property(idf_path IDF_PATH)
    configure_file("${idf_path}/LICENSE" "${folder}/ESP-IDF.txt" COPYONLY)
    configure_file("${PROJECT_DIR}/../LICENSE" "${folder}/Waveshare firmware.txt" COPYONLY)

    # A library added later must not be forgotten
    foreach(component ${components})
        if(component MATCHES "__" AND NOT component IN_LIST listed)
            idf_component_get_property(dir ${component} COMPONENT_DIR)
            file(GLOB found "${dir}/[Ll][Ii][Cc][Ee][Nn][CcSs][Ee]*")
            if(found)
                message(WARNING "Add ${component} to software_licenses.cmake")
            endif()
        endif()
    endforeach()
endfunction()
