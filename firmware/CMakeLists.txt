# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors
cmake_minimum_required(VERSION 3.25)
project(ap30fw C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_EXECUTABLE_SUFFIX ".elf")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(TOOLS ${CMAKE_SOURCE_DIR}/../tools)

set(BUILD_ID "dev" CACHE STRING "Text shown and logged by development images")
set(AP30_RELEASE_VERSION "" CACHE STRING "Version shown by the player and written to its firmware IMG header")
set(HELLO_SECONDS 6 CACHE STRING "The hello image ends this long after the last input")
set(HELLO_FIRST_SECONDS 6 CACHE STRING "How long the hello image waits for the first input")
option(HELLO_FAST "The hello image switches to the 400 MHz PLL (core at 200 MHz)" OFF)

# Warnings for our own code only; third-party code gets its own targets later
add_library(ap30_warn INTERFACE)
target_compile_options(ap30_warn INTERFACE -Os -g -ffreestanding -Wall -Wextra -Werror -Wshadow
    -Wformat=2 -Wstrict-prototypes -Wmissing-prototypes -Wvla -Wundef)

# Built-in ASCII font, generated from the vendored Fusion Pixel BDF
set(FONT_BDF ${CMAKE_SOURCE_DIR}/third_party/fusion-pixel-12px/fusion-pixel-12px-proportional-ja.bdf)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/font_ascii.c
    COMMAND ${Python3_EXECUTABLE} -I ${TOOLS}/mkfont.py ${FONT_BDF} ${CMAKE_BINARY_DIR}/font_ascii.c
    DEPENDS ${TOOLS}/mkfont.py ${FONT_BDF})

set(LCD_DMA 1 CACHE STRING "Screen: 1 DMA (the default: the user saw a clean picture on the panel, 2026-11-22); 0 the CPU writes every byte; 2 DMA in stock's byte order (pixels swapped in pairs, to compare by eye)")
add_compile_definitions(LCD_DMA=${LCD_DMA})
add_library(kern STATIC
    kern/start.c kern/board_ap30.c kern/keyladder.c kern/keys.c kern/bezel.c kern/lcd_jd9853.c kern/text.c kern/mshc.c kern/emmc.c kern/devlog.c
    kern/devapp.c kern/blk.c kern/sd.c kern/usb.c kern/msc.c kern/uart1.c kern/i2c.c
    ${CMAKE_BINARY_DIR}/font_ascii.c)
target_include_directories(kern PUBLIC kern boot)
target_link_libraries(kern PRIVATE ap30_warn)

# FatFs (third party: no warnings as errors, its own flags)
add_library(tp_fatfs STATIC third_party/fatfs/ff.c third_party/fatfs/ffunicode.c)
target_include_directories(tp_fatfs SYSTEM PUBLIC third_party/fatfs config)
target_compile_options(tp_fatfs PRIVATE -Os -g -ffreestanding -w)
target_link_libraries(kern PUBLIC tp_fatfs)

# The services ported from echo-mini-newfw (ADR 0012), with the device's platform
add_library(svc STATIC svc/fat.c svc/tags.c svc/library.c svc/libbuild.c svc/libview.c svc/libfile.c
    svc/codecs.c svc/libopen.c svc/port_dev.c svc/hifi.c svc/audio.c svc/player.c svc/oggseek.c svc/mp4.c svc/perf.c
    svc/dac_none.c svc/dac_ap30.c svc/play.c svc/settings.c svc/resume.c svc/favs.c svc/bt_proto.c svc/bt_link.c svc/bt_store.c svc/eq_design.c svc/eq_presets.c svc/eq_feed.c)
target_include_directories(svc PUBLIC svc)
target_link_libraries(svc PUBLIC kern PRIVATE gcc)
target_compile_options(svc PRIVATE -Os -g -ffreestanding -Wall -Wextra -Wno-unused-parameter)

# LVGL (third party), with our trimmed configuration, and its port to the panel and keys
file(GLOB_RECURSE LVGL_SRC third_party/lvgl/src/*.c)
add_library(tp_lvgl STATIC ${LVGL_SRC})
target_include_directories(tp_lvgl SYSTEM PUBLIC third_party/lvgl config)
target_compile_definitions(tp_lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE)
target_compile_options(tp_lvgl PRIVATE -Os -g -w)
# UI fonts, generated from the vendored Montserrat (tools/mklvfont.py; needs Pillow)
set(UI_FONT_TTF ${CMAKE_SOURCE_DIR}/third_party/montserrat/Montserrat-Medium.ttf)
set(UI_FONT_SRC "")
foreach(size 12 14 20)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/ap30_font_${size}.c
        COMMAND ${Python3_EXECUTABLE} -I ${TOOLS}/mklvfont.py ${UI_FONT_TTF} ${size} ap30_font_${size}
                ${CMAKE_BINARY_DIR}/ap30_font_${size}.c
        DEPENDS ${TOOLS}/mklvfont.py ${UI_FONT_TTF})
    list(APPEND UI_FONT_SRC ${CMAKE_BINARY_DIR}/ap30_font_${size}.c)
endforeach()
add_library(ui_fonts STATIC ${UI_FONT_SRC} ui/font_ja.c)
target_compile_definitions(ui_fonts PRIVATE AP30_JAPANESE_FONT)
set(JP_FONT_FILE ${CMAKE_BINARY_DIR}/japanese_font.bin)
add_custom_command(OUTPUT ${JP_FONT_FILE}
    COMMAND ${Python3_EXECUTABLE} -I ${TOOLS}/mkjpfont.py ${FONT_BDF} ${JP_FONT_FILE}
    DEPENDS ${TOOLS}/mkjpfont.py ${FONT_BDF})
target_link_libraries(ui_fonts PUBLIC tp_lvgl PRIVATE svc)
target_compile_options(ui_fonts PRIVATE -Os)
add_library(ui STATIC ui/lv_port.c ui/vlist.c ui/app.c ui/pad.c ui/home.c ui/music.c ui/setpage.c ui/btui.c ui/eqscreen.c ui/files.c ui/nowplay.c ui/art.c ui/status.c ui/screen.c ui/theme.c ui/theme_data.c)
target_include_directories(ui PUBLIC ui)
target_link_libraries(ui PUBLIC tp_lvgl ui_fonts kern svc PRIVATE ap30_warn)

# ap30_app(<name> <linker script> sources...): an ELF and its size report (an application for
# the boot shim: ap30_pack() puts it in a container)
function(ap30_app name ld)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE ap30_warn -Wl,--whole-archive kern -Wl,--no-whole-archive gcc)
    target_link_options(${name} PRIVATE -nostdlib -T${CMAKE_SOURCE_DIR}/${ld}
        -Wl,-Map=${CMAKE_BINARY_DIR}/${name}.map -Wl,--print-memory-usage)
    set_target_properties(${name} PROPERTIES LINK_DEPENDS ${CMAKE_SOURCE_DIR}/${ld})
    add_custom_command(TARGET ${name} POST_BUILD COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${name}>)
endfunction()

# ap30_image(...): the same, plus <name>.img that the stock loader starts directly (small
# images only: code at 0x03050000 below the loader's stack)
function(ap30_image name ld)
    ap30_app(${name} ${ld} ${ARGN})
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${Python3_EXECUTABLE} -I ${TOOLS}/mkimg.py $<TARGET_FILE:${name}>
                ${CMAKE_BINARY_DIR}/${name}.img --model ${name})
endfunction()

ap30_image(hello apps/hello/link.ld apps/hello/main.c)
target_compile_definitions(hello PRIVATE BUILD_ID="${BUILD_ID}" HELLO_SECONDS=${HELLO_SECONDS} HELLO_FIRST_SECONDS=${HELLO_FIRST_SECONDS}
    $<$<BOOL:${HELLO_FAST}>:HELLO_FAST>)

ap30_image(stor apps/hello/link.ld apps/stor/main.c)
target_compile_definitions(stor PRIVATE BUILD_ID="${BUILD_ID}")

set(USBD_SECONDS 60 CACHE STRING "The usbd image ends after this long without a command")
option(USBD_WRITABLE "The usbd image exposes its disks read-write" OFF)
ap30_image(usbd apps/hello/link.ld apps/usbd/main.c)
target_compile_definitions(usbd PRIVATE BUILD_ID="${BUILD_ID}" USBD_SECONDS=${USBD_SECONDS}
    USBD_WRITABLE=$<BOOL:${USBD_WRITABLE}>)

option(PROBE_WDT_ONLY "The probe image only tests that the watchdog resets the chip" OFF)
ap30_image(probe apps/hello/link.ld apps/probe/main.c)
target_compile_definitions(probe PRIVATE BUILD_ID="${BUILD_ID}" PROBE_WDT_ONLY=$<BOOL:${PROBE_WDT_ONLY}>)

# The boot shim (boot/shim.h) and containers that hold it with applications
add_executable(shim boot/shim.c kern/board_ap30.c kern/mshc.c kern/emmc.c)
target_include_directories(shim PRIVATE kern boot)
target_link_libraries(shim PRIVATE ap30_warn gcc)
option(SHIM_WDT "The shim's stub arms the watchdog (first runs of new boot code)" OFF)
target_compile_definitions(shim PRIVATE $<$<BOOL:${SHIM_WDT}>:SHIM_WDT>)
target_link_options(shim PRIVATE -nostdlib -T${CMAKE_SOURCE_DIR}/boot/shim.ld
    -Wl,-Map=${CMAKE_BINARY_DIR}/shim.map -Wl,--print-memory-usage)
set_target_properties(shim PROPERTIES LINK_DEPENDS ${CMAKE_SOURCE_DIR}/boot/shim.ld)

# ap30_pack(<name> <app name>=<target> ...): <name>.img = shim + the applications
function(ap30_pack name)
    set(args "")
    set(deps shim)
    if(name STREQUAL "pack_player" AND AP30_RELEASE_VERSION)
        list(APPEND args --version ${AP30_RELEASE_VERSION})
    endif()
    foreach(pair ${ARGN})
        if(pair STREQUAL "JP_FONT")
            list(APPEND args --jp-font ${JP_FONT_FILE})
            list(APPEND deps ${JP_FONT_FILE})
            continue()
        endif()
        if(pair STREQUAL "CODECS")              # with the core B codec pack
            list(APPEND args --pack ${CMAKE_BINARY_DIR}/hifi/codecs.bin)
            list(APPEND deps codecs ${CMAKE_BINARY_DIR}/hifi/codecs.bin)
            continue()
        endif()
        string(REPLACE "=" ";" kv ${pair})
        list(GET kv 0 app)
        list(GET kv 1 tgt)
        list(APPEND args --app ${app}=$<TARGET_FILE:${tgt}>)
        list(APPEND deps ${tgt})
    endforeach()
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/${name}.img
        COMMAND ${Python3_EXECUTABLE} -I ${TOOLS}/mkimg.py $<TARGET_FILE:shim> ${CMAKE_BINARY_DIR}/${name}.img
                --model ${name} ${args}
        DEPENDS ${deps} ${TOOLS}/mkimg.py ${TOOLS}/ap30flash.py)
    add_custom_target(${name} ALL DEPENDS ${CMAKE_BINARY_DIR}/${name}.img)
endfunction()

ap30_pack(pack_stor main=stor)
ap30_pack(pack_usbd main=usbd probe=probe)

ap30_app(libscan apps/main.ld apps/libscan/main.c)
target_link_libraries(libscan PRIVATE svc)
target_compile_definitions(libscan PRIVATE BUILD_ID="${BUILD_ID}")
ap30_pack(pack_libscan main=libscan)

set(PLAYER_SECONDS 0 CACHE STRING "player, tests: on USB power it ends this long after the last key and returns to the loader (0: it stays on; the wheel held 1.5 s ends it)")
set(player_build_id "${BUILD_ID}")
if(AP30_RELEASE_VERSION)
    # The emulators keep their original build ID so release stamping preserves existing save states.
    set(player_build_id "${AP30_RELEASE_VERSION}")
endif()
ap30_app(player apps/main.ld apps/player/main.c)
target_link_libraries(player PRIVATE ui tp_lvgl ui_fonts svc m c_nano gcc)
target_compile_definitions(player PRIVATE BUILD_ID="${player_build_id}" PLAYER_SECONDS=${PLAYER_SECONDS})
option(PLAYER_DAC_AP30 "player and games: drive the AP30's DAC and output stage (svc/dac_ap30.c). OFF for runs on the device with nobody there" ON)
if(PLAYER_DAC_AP30)
    target_compile_definitions(player PRIVATE PLAYER_DAC_AP30)
endif()
set(PLAYER_AUTOPLAY "" CACHE STRING "player: play four tracks from this library index, with scripted skips and a pause (tests)")
if(NOT PLAYER_AUTOPLAY STREQUAL "")
    target_compile_definitions(player PRIVATE PLAYER_AUTOPLAY=${PLAYER_AUTOPLAY})
endif()
set(PLAYER_KEYS "" CACHE STRING "player: keys pressed by script, e.g. DDA..RRR.A (ui/lv_port.c; tests)")
set(PLAYER_KEY_STEP_MS 200 CACHE STRING "player: scripted key interval in milliseconds (tests)")
if(NOT PLAYER_KEYS STREQUAL "")
    target_compile_definitions(player PRIVATE PLAYER_KEYS="${PLAYER_KEYS}")
    target_compile_definitions(ui PRIVATE LV_PORT_SCRIPT_STEP_MS=${PLAYER_KEY_STEP_MS})
endif()
option(PLAYER_BT "player: the Bluetooth screen with the real module (ui/btui.c; OFF: the home list opens the logging tool)" ON)
if(PLAYER_BT)
    target_compile_definitions(player PRIVATE PLAYER_BT)
endif()
option(PLAYER_BT_SWEEP "player, test: while Bluetooth streams, the output stage's pins step through other states (2026-11-22: a stream with no music)" OFF)
if(PLAYER_BT_SWEEP)
    target_compile_definitions(player PRIVATE PLAYER_BT_SWEEP)
endif()
option(PLAYER_AUTORESUME "player: what the last run left is started again by script (tests)" OFF)
if(PLAYER_AUTORESUME)
    target_compile_definitions(player PRIVATE PLAYER_AUTORESUME)
endif()
set(PLAYER_AUTOSTART "" CACHE STRING "player: start this application of the container right away (tests)")
if(PLAYER_AUTOSTART)
    target_compile_definitions(player PRIVATE PLAYER_AUTOSTART="${PLAYER_AUTOSTART}")
endif()
ap30_app(btlog apps/main.ld apps/btlog/main.c)
set(BTLOG_SECONDS 0 CACHE STRING "btlog: leave by itself after this long without a key (0: never)")
target_compile_definitions(btlog PRIVATE BUILD_ID="${BUILD_ID}" BTLOG_SECONDS=${BTLOG_SECONDS})

ap30_app(bttest apps/main.ld apps/bttest/main.c)
set(BT_PEER "" CACHE STRING "bttest: pair with this address (six bytes as C, e.g. 0xec,0x91,0x61,0xbd,0x33,0xf6) instead of scanning")
option(BT_PEER_REVERSED "bttest: send the address bytes in the opposite order" OFF)
set(BT_WATCH_SECONDS 45 CACHE STRING "bttest: how long to watch a connection attempt")
target_compile_definitions(bttest PRIVATE BUILD_ID="${BUILD_ID}" BT_WATCH_SECONDS=${BT_WATCH_SECONDS}
    BT_PEER_REVERSED=$<BOOL:${BT_PEER_REVERSED}>)
if(BT_PEER)
    target_compile_definitions(bttest PRIVATE "BT_PEER=${BT_PEER}")
endif()
ap30_pack(pack_bttest main=bttest)

ap30_pack(pack_btlog main=btlog)

option(NES_STATE_VRC7_PROBE "Use the built-in VRC7 audio test cartridge for the state test" OFF)
option(AP30_STATE_TEST "Exercise an SD save/load and compare video and PCM after replay (test images)" OFF)

# The Game Boy emulator image (ADR 0009): its own memory layout, the core built for speed
set(EMU_FRAMES 0 CACHE STRING "emu: run this many frames with scripted keys, then leave (0: play)")
option(EMU_BENCH "emu: replay the saved state without modifying it; time every drawn frame" OFF)
set(EMU_MODE 0 CACHE STRING "emu: the picture at start: 0 fit (240x216), 1 fill (296x240), 2 1:1")
option(EMU_BACK "emu: a test run started from the player's list goes back to the player (tests of the way back)" OFF)
option(EMU_CORE_LINES "emu: the core's own line drawing instead of emu/gbline.h (comparison)" OFF)
option(EMU_PRELOAD_ROM "emu: load cartridges that fit in the ROM cache before play" ON)
option(EMU_FAST_CLOCK "emu: use the RKNanoD system core 250 MHz operating point" OFF)
option(EMU_WAIT "emu: core A RAMs with the extra response cycle at 200 MHz (comparison)" OFF)
option(EMU_SOUND "emu: the game's sound computed and sent to the audio output (the output stage is the DAC driver's business)" ON)
set(EMU_PROFILE 0 CACHE STRING "emu: 1-3, where a drawn frame spends its time (apps/emu/main.c)")
add_library(emucore STATIC emu/gbe.c emu/scale.c)
target_include_directories(emucore PUBLIC emu)
target_include_directories(emucore SYSTEM PRIVATE third_party/walnut-cgb third_party/minigb_apu)
target_compile_definitions(emucore PUBLIC GBE_BANKS=32 GBE_PROFILE=$<BOOL:${EMU_BENCH}> PRIVATE GBE_HIGH_BANKS=18)
if(EMU_BENCH)
    target_include_directories(emucore PRIVATE kern)
endif()
target_compile_options(emucore PRIVATE -O3 -g -w)
set(EMU_COMPILER_LAUNCHER "" CACHE FILEPATH "Optional launcher for compiling only the emulator core")
if(EMU_COMPILER_LAUNCHER)
    set_property(TARGET emucore PROPERTY C_COMPILER_LAUNCHER "${EMU_COMPILER_LAUNCHER}")
endif()
add_library(game_menu STATIC ui/game_menu.c ui/theme_data.c svc/cart_save.c svc/machine_state.c svc/state_stream.c svc/state_probe.c)
target_include_directories(game_menu PUBLIC ui)
target_link_libraries(game_menu PRIVATE ap30_warn svc)

ap30_app(emu apps/emu.ld apps/emu/main.c)
target_link_libraries(emu PRIVATE emucore game_menu svc c_nano gcc)
target_compile_options(emu PRIVATE -O2)
target_compile_definitions(emu PRIVATE STATE_TEST=$<BOOL:${AP30_STATE_TEST}> BUILD_ID="${BUILD_ID}" EMU_FRAMES=${EMU_FRAMES} EMU_PROFILE=${EMU_PROFILE} EMU_MODE=${EMU_MODE}
    EMU_WAIT=$<BOOL:${EMU_WAIT}> EMU_BACK=$<BOOL:${EMU_BACK}> EMU_CORE_LINES=$<BOOL:${EMU_CORE_LINES}>
    EMU_SOUND=$<BOOL:${EMU_SOUND}> EMU_PRELOAD_ROM=$<BOOL:${EMU_PRELOAD_ROM}> EMU_BENCH=$<BOOL:${EMU_BENCH}> EMU_FAST_CLOCK=$<BOOL:${EMU_FAST_CLOCK}>)
set(EMU_ROM "" CACHE STRING "emu: started alone, play this file of /ROMS instead of the first one (tests)")
if(NOT EMU_ROM STREQUAL "")
    target_compile_definitions(emu PRIVATE EMU_ROM="${EMU_ROM}")
endif()
if(PLAYER_DAC_AP30)                 # (the same output stage for the games' sound)
    target_compile_definitions(emu PRIVATE EMU_DAC_AP30)
endif()
ap30_pack(pack_emu main=emu)

ap30_app(diag apps/main.ld apps/diag/main.c)
target_compile_definitions(diag PRIVATE BUILD_ID="${BUILD_ID}")

# The NES runs in its own application and uses the same LCD and DAC services.
set(NES_BENCH_FRAMES 0 CACHE STRING "NES: play the embedded probe for this many frames")
option(NES_BENCH_BATCH "NES benchmark: measure all cartridges in one boot" OFF)
set(NES_BENCH_DIR "AP30Test" CACHE STRING "NES benchmark: folder name under /ROMS for batch mode")
option(NES_BENCH_SD "NES benchmark: try a cartridge from /ROMS or /ROMS/NES" OFF)
set(NES_BENCH_ROM "" CACHE STRING "NES benchmark: exact ROM path relative to /ROMS")
set(NES_LIVE_ROM "" CACHE STRING "NES live monitor: start this ROM and accept a USB stop request")
set(NOFRENDO third_party/nofrendo)
add_library(nescore STATIC
    ${NOFRENDO}/nes/nes.c ${NOFRENDO}/nes/cpu.c ${NOFRENDO}/nes/ppu.c
    ${NOFRENDO}/nes/apu.c ${NOFRENDO}/nes/mem.c ${NOFRENDO}/nes/mmc.c ${NOFRENDO}/nes/input.c
    ${NOFRENDO}/mappers/map000.c ${NOFRENDO}/mappers/map001.c ${NOFRENDO}/mappers/map002.c
    ${NOFRENDO}/mappers/map003.c ${NOFRENDO}/mappers/map004.c ${NOFRENDO}/mappers/map005.c
    ${NOFRENDO}/mappers/map007.c ${NOFRENDO}/mappers/map009.c ${NOFRENDO}/mappers/map010.c
    ${NOFRENDO}/mappers/map011.c ${NOFRENDO}/mappers/map015.c ${NOFRENDO}/mappers/map016.c
    ${NOFRENDO}/mappers/map018.c ${NOFRENDO}/mappers/map019.c ${NOFRENDO}/mappers/map021.c
    ${NOFRENDO}/mappers/map022.c ${NOFRENDO}/mappers/map023.c ${NOFRENDO}/mappers/map024.c
    ${NOFRENDO}/mappers/map030.c ${NOFRENDO}/mappers/map032.c ${NOFRENDO}/mappers/map033.c
    ${NOFRENDO}/mappers/map034.c ${NOFRENDO}/mappers/map040.c ${NOFRENDO}/mappers/map041.c
    ${NOFRENDO}/mappers/map042.c ${NOFRENDO}/mappers/map046.c ${NOFRENDO}/mappers/map050.c
    ${NOFRENDO}/mappers/map064.c ${NOFRENDO}/mappers/map065.c ${NOFRENDO}/mappers/map066.c
    ${NOFRENDO}/mappers/map070.c ${NOFRENDO}/mappers/map071.c ${NOFRENDO}/mappers/map073.c
    ${NOFRENDO}/mappers/map075.c ${NOFRENDO}/mappers/map076.c ${NOFRENDO}/mappers/map078.c
    ${NOFRENDO}/mappers/map079.c ${NOFRENDO}/mappers/map085.c ${NOFRENDO}/mappers/map087.c
    ${NOFRENDO}/mappers/map093.c ${NOFRENDO}/mappers/map094.c ${NOFRENDO}/mappers/map160.c
    ${NOFRENDO}/mappers/map162.c ${NOFRENDO}/mappers/map185.c ${NOFRENDO}/mappers/map193.c
    ${NOFRENDO}/mappers/map206.c ${NOFRENDO}/mappers/map228.c ${NOFRENDO}/mappers/map229.c
    ${NOFRENDO}/mappers/map231.c
    ${NOFRENDO}/mappers/map068.c
    ${NOFRENDO}/mappers/map069.c
    ${NOFRENDO}/mappers/map080.c
    ${NOFRENDO}/mappers/map088.c
    ${NOFRENDO}/mappers/map184.c
    ${NOFRENDO}/mappers/map067.c
    ${NOFRENDO}/mappers/discrete.c
    ${NOFRENDO}/mappers/bank_registers.c
    ${NOFRENDO}/mappers/txc.c
    ${NOFRENDO}/mappers/vrc6_audio.c)
target_include_directories(nescore SYSTEM PUBLIC ${NOFRENDO} PRIVATE apps/nes svc)
target_compile_definitions(nescore PRIVATE NOFRENDO_AP30 OPLL_STATIC_NATIVE NES_VRC6_PROFILE=$<BOOL:${NES_BENCH_FRAMES}>)
target_compile_options(nescore PRIVATE -O3 -g -w)
if(EMU_COMPILER_LAUNCHER)
    set_property(TARGET nescore PROPERTY C_COMPILER_LAUNCHER "${EMU_COMPILER_LAUNCHER}")
endif()

# Core B inherits the same fixed-point VRC7 engine previously used by core A.
add_executable(vrc7_core_b apps/nes/vrc7_core_b.c third_party/emu2413/emu2413.c)
target_include_directories(vrc7_core_b PRIVATE svc apps/nes third_party/emu2413)
target_compile_definitions(vrc7_core_b PRIVATE OPLL_STATIC_NATIVE)
target_compile_options(vrc7_core_b PRIVATE -O3 -ffreestanding -w)
if(EMU_COMPILER_LAUNCHER)
    set_property(TARGET vrc7_core_b PROPERTY C_COMPILER_LAUNCHER "${EMU_COMPILER_LAUNCHER}")
endif()
target_link_options(vrc7_core_b PRIVATE -nostdlib -Wl,--gc-sections
    -T${CMAKE_SOURCE_DIR}/apps/nes/vrc7_core_b.ld -Wl,--print-memory-usage)
target_link_libraries(vrc7_core_b PRIVATE m c_nano gcc)
set(VRC7_CORE_B_HEADER ${CMAKE_BINARY_DIR}/vrc7_core_b_image.h)
add_custom_command(OUTPUT ${VRC7_CORE_B_HEADER}
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:vrc7_core_b> ${CMAKE_BINARY_DIR}/vrc7_core_b.bin
    COMMAND ${Python3_EXECUTABLE} -I ${TOOLS}/bin2include.py ${CMAKE_BINARY_DIR}/vrc7_core_b.bin ${VRC7_CORE_B_HEADER}
    DEPENDS vrc7_core_b ${TOOLS}/bin2include.py apps/nes/vrc7_core_b.ld)
ap30_app(nes apps/emu.ld apps/nes/main.c apps/nes/snapshot.c apps/nes/vrc7_host.c ${VRC7_CORE_B_HEADER})
target_include_directories(nes PRIVATE ${CMAKE_BINARY_DIR} third_party/emu2413)
target_link_libraries(nes PRIVATE nescore game_menu svc m c_nano gcc)
target_compile_definitions(nes PRIVATE STATE_VRC7_PROBE=$<BOOL:${NES_STATE_VRC7_PROBE}> STATE_TEST=$<BOOL:${AP30_STATE_TEST}> NES_BENCH_FRAMES=${NES_BENCH_FRAMES} NES_BENCH_SD=$<OR:$<BOOL:${NES_BENCH_SD}>,$<BOOL:${NES_BENCH_BATCH}>> NES_BENCH_BATCH=$<BOOL:${NES_BENCH_BATCH}> NES_BENCH_DIR="${NES_BENCH_DIR}" BUILD_ID="${BUILD_ID}")
if(NOT NES_LIVE_ROM STREQUAL "")
    target_compile_definitions(nes PRIVATE NES_LIVE_ROM="${NES_LIVE_ROM}")
    target_sources(nes PRIVATE apps/nes/live.c)
    ap30_pack(pack_nes_live main=nes)
endif()
if(NES_BENCH_BATCH AND (NOT NES_BENCH_FRAMES OR NES_LIVE_ROM))
    message(FATAL_ERROR "NES_BENCH_BATCH requires NES_BENCH_FRAMES and disables NES_LIVE_ROM")
endif()
if(NES_BENCH_FRAMES)
    if(NOT NES_BENCH_ROM STREQUAL "")
        target_compile_definitions(nes PRIVATE NES_BENCH_ROM="${NES_BENCH_ROM}")
    endif()
    set(NES_PROBE ${CMAKE_BINARY_DIR}/nes_probe.h)
    if(NES_STATE_VRC7_PROBE)
        set(NES_PROBE_EXTRA --vrc7)
    endif()
    add_custom_command(OUTPUT ${NES_PROBE}
        COMMAND ${Python3_EXECUTABLE} -I ${TOOLS}/mknesprobe.py ${NES_PROBE} ${NES_PROBE_EXTRA}
        DEPENDS ${TOOLS}/mknesprobe.py)
    target_sources(nes PRIVATE ${NES_PROBE})
    target_include_directories(nes PRIVATE ${CMAKE_BINARY_DIR})
    ap30_pack(pack_nes_bench main=nes)
endif()

# Game Gear. Both processor and sound are clocked on the cartridge timeline.
set(GG_BENCH_FRAMES 0 CACHE STRING "Game Gear: benchmark SD cartridges for this many frames")
set(SMSPLUS third_party/smsplus)
add_library(ggcore STATIC gg/gg.c
    ${SMSPLUS}/pio.c ${SMSPLUS}/render.c ${SMSPLUS}/tms.c ${SMSPLUS}/vdp.c
    third_party/redcode-z80/Z80.c)
target_include_directories(ggcore PUBLIC gg svc PRIVATE ${SMSPLUS} third_party/redcode-z80)
target_compile_definitions(ggcore PRIVATE Z80_STATIC Z80_EXTERNAL_HEADER="z80_types.h")
target_compile_options(ggcore PRIVATE -O3 -fno-strict-aliasing -w)
if(EMU_COMPILER_LAUNCHER)
    set_property(TARGET ggcore PROPERTY C_COMPILER_LAUNCHER "${EMU_COMPILER_LAUNCHER}")
endif()
ap30_app(gg apps/gg.ld apps/gg/main.c)
target_link_libraries(gg PRIVATE ggcore game_menu svc c_nano gcc)
set_source_files_properties(apps/gg/main.c PROPERTIES COMPILE_OPTIONS -O3)
target_compile_definitions(gg PRIVATE STATE_TEST=$<BOOL:${AP30_STATE_TEST}> GG_BENCH_FRAMES=${GG_BENCH_FRAMES} BUILD_ID="${BUILD_ID}")
if(GG_BENCH_FRAMES)
    ap30_pack(pack_gg_bench main=gg)
endif()

ap30_pack(pack_player main=player btlog=btlog emu=emu nes=nes gg=gg libscan=libscan usbd=usbd diag=diag CODECS JP_FONT)
if(EMU_BENCH)
    ap30_pack(pack_emu_bench main=emu)
endif()

# The core B codec images and their pack (hifi/Makefile, echo-mini-newfw's rules)
option(PLAYER_EQ "player: the equaliser in the sound path, core B's images built with it (hifi/eqo.c: proven on the PC; on by the user's word, 2026-11-22)" ON)
set(HIFI_EXTRA "")
if(PLAYER_EQ)
    set(HIFI_EXTRA "-DHP_EQ")
endif()
add_custom_target(codecs ALL
    COMMAND make -f hifi/Makefile BUILD=${CMAKE_BINARY_DIR}/hifi EXTRA=${HIFI_EXTRA}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    BYPRODUCTS ${CMAKE_BINARY_DIR}/hifi/codecs.bin
    COMMENT "core B codec images")

# FreeRTOS (ADR 0003; third party: its own flags) and what joins it to the board layer
add_library(tp_freertos STATIC third_party/freertos/tasks.c third_party/freertos/queue.c third_party/freertos/list.c
    third_party/freertos/portable/GCC/ARM_CM3/port.c)
target_include_directories(tp_freertos SYSTEM PUBLIC third_party/freertos/include third_party/freertos/portable/GCC/ARM_CM3 config)
target_compile_options(tp_freertos PRIVATE -Os -g -w)
add_library(rtos STATIC rtos/rtos.c)
target_include_directories(rtos PUBLIC rtos)
target_link_libraries(rtos PUBLIC tp_freertos kern PRIVATE ap30_warn)

ap30_app(rtostest apps/main.ld apps/rtostest/main.c)
target_link_libraries(rtostest PRIVATE rtos tp_freertos c_nano gcc)
target_compile_definitions(rtostest PRIVATE BUILD_ID="${BUILD_ID}")
ap30_pack(pack_rtostest main=rtostest)

ap30_app(hifitest apps/main.ld apps/hifitest/main.c)
target_link_libraries(hifitest PRIVATE svc)
target_compile_definitions(hifitest PRIVATE BUILD_ID="${BUILD_ID}")
ap30_pack(pack_hifitest main=hifitest CODECS)

set(PLAY_TRACK 0 CACHE STRING "playtest: index of the track in the library's table")
set(PLAY_SECONDS 8 CACHE STRING "playtest: how long to play")
option(PLAY_SWEEP "playtest: tracks of several kinds and rates instead of one" OFF)
ap30_app(playtest apps/main.ld apps/playtest/main.c)
target_link_libraries(playtest PRIVATE svc)
target_compile_definitions(playtest PRIVATE BUILD_ID="${BUILD_ID}" PLAY_TRACK=${PLAY_TRACK} PLAY_SECONDS=${PLAY_SECONDS}
    PLAY_SWEEP=$<BOOL:${PLAY_SWEEP}>)
ap30_pack(pack_playtest main=playtest CODECS)

ap30_app(dacid apps/main.ld apps/dacid/main.c)
target_compile_definitions(dacid PRIVATE BUILD_ID="${BUILD_ID}")
ap30_pack(pack_dacid main=dacid)

# PLAYER_EQ: core A's part (svc/player.c gives each track its chain; the design needs the
# mathematics library in whatever plays)
if(PLAYER_EQ)
    target_compile_definitions(svc PRIVATE PLAYER_EQ)
    target_compile_definitions(player PRIVATE PLAYER_EQ)
    target_link_libraries(playtest PRIVATE m c_nano gcc)
endif()
