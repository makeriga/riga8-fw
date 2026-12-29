
cmake_minimum_required(VERSION 3.13)
set(LWMEM_OPTS_FILE ${CMAKE_CURRENT_LIST_DIR}/lwmem_opts_ppp.h)
add_library( pico_shared INTERFACE)
target_sources(pico_shared INTERFACE
menu.cpp
recentgames.cpp
RomLister.cpp
settings.cpp
FrensHelpers.cpp
gamepad.cpp
hid_app.cpp
nespad.cpp
wiipad.cpp
FrensFonts.cpp
progress_bar.cpp
#ffwrappers.cpp
crc32.cpp
vumeter.cpp
riga8lights.cpp # RIGA-8 LED chain; replaces vumeter.cpp when RIGA8_BOARD is set
riga8ui.cpp # RIGA-8 boot screen, menu skin, logo and chime
riga8covers.cpp # RIGA-8 cover browser (box art, preview, info card)
riga8home.cpp # RIGA-8 UI v2 home screen: hero, rows of cards, game page (riga8home.h)
riga8reader.cpp # RIGA-8 UI v2 LASĪTAVA: the book reader (riga8reader.h)
riga8cards.cpp # RIGA-8 UI v2 cards: ident, PAUZE, IESTATĪJUMI (riga8cards.h)
riga8diag.cpp # RIGA-8 diagnostics line: reset cause, temperature, voltage (riga8diag.h)
riga8lang.cpp # RIGA-8 on-screen text, LV and EN (riga8lang.h)
soundrecorder.cpp
samplesound.c
wavplayer.cpp
pwm_audio.c
pio_usb_frame.c
FlashParams.cpp
videomode.cpp # HDMI video mode and the "Keep this picture?" probe (HSTX)
# USB drive mode. Both compile to nothing unless the top-level CMakeLists
# defines FRENS_USB_MSC=1, which it only does for RP2350 builds.
usb_msc.cpp
usb_descriptors.c
#PicoPlusPsram.cpp
)
add_subdirectory(drivers/pico_fatfs)
add_subdirectory(drivers/i2c_bus_recovery)
add_subdirectory(drivers/tlv320dac3100)

option(USE_PICO_EXTRAS_I2S "Use the pico-extras based I2S audio driver instead of the custom one" OFF)
if (USE_PICO_EXTRAS_I2S)
    message(STATUS "Using pico-extras I2S audio driver")
    add_subdirectory(drivers/pico_audio_i2s_pe)
else()
    message(STATUS "Using legacy I2S audio driver")
    add_subdirectory(drivers/pico_audio_i2s)
endif()
add_subdirectory(drivers/lwmem)
# add_subdirectory(drivers/pico_hstx)
# add_subdirectory(drivers/pico_audio_mcp4822) # SPI Audio using MCP4822 DAC. Works but not used
add_subdirectory(drivers/pico_psram)
add_subdirectory(drivers/pico_hdmi)

target_include_directories(pico_shared INTERFACE
        .
)
if (BUILD_FOR_BOOTLOADER)
     set(BOOTLOADER_BUILD 1)
else()
     set(BOOTLOADER_BUILD 0)
endif()

# First HSTX video mode the probe tries, and the mode when none is saved
# (videomode.cpp, drivers/pico_hdmi/video_output.h):
#   0 = 640x480p60 (VIC 1), 1 = 720x480p60 (VIC 2), 2 = 720x576p50 (VIC 17).
if (NOT DEFINED HDMI_VIDEO_MODE)
    set(HDMI_VIDEO_MODE 0 CACHE STRING "First HSTX video mode: 0 640x480p60, 1 720x480p60, 2 720x576p50")
endif()
target_compile_definitions(pico_shared INTERFACE
 NOHSTXCLOCK=1 # Do not set the hstx clock in the pico_hdmi driver, as it is already set FrensHelpers.cpp
 USE_PICO_EXTRAS_I2S=$<BOOL:${USE_PICO_EXTRAS_I2S}>
 BOOTLOADER_BUILD=${BOOTLOADER_BUILD}
 FLASH_RESERVED_TOP=${FLASH_RESERVED_TOP} # end of flash kept free of ROMs (BoardConfigs.cmake)
 PWM_AUDIO_PIN_L=${PWM_AUDIO_PIN_L} # PWM audio jack, -1 = none (pwm_audio.h)
 PWM_AUDIO_PIN_R=${PWM_AUDIO_PIN_R}
 PWM_AUDIO_SMPS_PIN=${PWM_AUDIO_SMPS_PIN}
 PSRAM_MAX_FREQ_HZ=${PSRAM_MAX_FREQ_HZ} # highest PSRAM clock (BoardConfigs.cmake)
 VU_METER_LED_COUNT=${VU_METER_LED_COUNT} # NeoPixel chain length (vumeter.cpp)
 VU_METER_TOGGLE_PIN=${VU_METER_TOGGLE_PIN} # -1 = no VU meter toggle button
 LED_BOOT_ANIMATION=$<BOOL:${LED_BOOT_ANIMATION}>
 RIGA8_BRANDING=$<BOOL:${RIGA8_BRANDING}>
 HDMI_VIDEO_MODE=${HDMI_VIDEO_MODE} # HSTX video timing, see drivers/pico_hdmi/video_output.h
 FIXED_OVERCLOCK=$<BOOL:${FIXED_OVERCLOCK}> # always at the overclock (BoardConfigs.cmake)
 VIDEO_MODE_PROBE=$<BOOL:${VIDEO_MODE_PROBE}> # "Keep this picture?" probe (videomode.cpp)
 HSTX_ALWAYS_ON_PLL_USB=$<BOOL:${HSTX_ALWAYS_ON_PLL_USB}> # HSTX on PLL_USB, built-in USB off
)
pico_generate_pio_header(${projectname} ${CMAKE_CURRENT_LIST_DIR}/ws2812.pio)
target_link_libraries(pico_shared 
                      INTERFACE 
                      pico_rand
                      hardware_adc # riga8lights.cpp reads the USB-C CC lines
                      pico_fatfs
                      pico_audio_i2s
                      i2c_bus_recovery
                      lwmem
                      #pico_hstx 
                      #pico_audio_mcp4822 
                      pico_psram
                      pico_hdmi)

