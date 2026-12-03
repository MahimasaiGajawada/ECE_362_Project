cmake_minimum_required(VERSION 3.13)

# Build with e.g.: cmake -B build -DPICO_BOARD=pico2   (use your board's name)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(pitch_perfect_audio C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(audio_demo
    src/main.c
    src/audio_pwm.c
    src/audio_player.c
    src/lcd.c
    src/spi_bus.c
    src/sd_music.c
    src/diskio.c
    src/ff.c
    src/led.c
)

target_include_directories(audio_demo PRIVATE include)
pico_generate_pio_header(audio_demo ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)

target_compile_definitions(audio_demo PRIVATE
    # AUDIO_PWM_GPIO=14     # pin wired to the RC filter
)

target_link_libraries(audio_demo pico_stdlib hardware_pwm hardware_irq hardware_clocks hardware_sync pico_multicore hardware_spi hardware_pio)

pico_enable_stdio_usb(audio_demo 1)
pico_enable_stdio_uart(audio_demo 0)
pico_add_extra_outputs(audio_demo)
