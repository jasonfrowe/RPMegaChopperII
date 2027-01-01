cmake_minimum_required(VERSION 3.21)

include(${CMAKE_CURRENT_LIST_DIR}/tools/rp6502.cmake)

project(RPMegaChopperII C CXX ASM)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(ART_PYTHON ${Python3_EXECUTABLE})

add_executable(RPMegaChopperII)
rp6502_align(RPMegaChopperII "(?!(?:XRAM_IMG_.*|XRAM_TEXT|XRAM_KEYBOARD|XRAM_GAMEPAD|XRAM_HUD|XRAM_MSG|XRAM_MAP_.*|XRAM_TILES_.*)$)(?:XRAM_.*)")

# Helper function to convert indexed PNGs to 4bpp binary sprites/tiles
# (an optional fifth argument is the bits per pixel, 4 if left out). Loaded
# with the ROM into XRAM at xram_dest, or if that is ROM, left in the ROM as
# ROM:<name>.bin for the game to read when it wants it.
function(chopper_sheet name w h xram_dest)
    set(bpp 4)
    if(ARGC GREATER 4)
        set(bpp ${ARGV4})
    endif()
    set(out ${CMAKE_CURRENT_BINARY_DIR}/${name}.bin)
    add_custom_command(
        OUTPUT ${out}
        COMMAND ${ART_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/tools/png2bin.py
            ${CMAKE_CURRENT_SOURCE_DIR}/images/${name}.png ${out} ${w} ${h} ${bpp}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/png2bin.py ${CMAKE_CURRENT_SOURCE_DIR}/images/${name}.png
        VERBATIM
    )
    if(xram_dest STREQUAL ROM)
        rp6502_asset(RPMegaChopperII ${name}.bin ${out})
    else()
        rp6502_asset(RPMegaChopperII XRAM(${xram_dest}) ${out})
    endif()
endfunction()

# Sprite sheets (frame width, height)
chopper_sheet(chopper 40 20 XRAM_IMG_CHOPPER)
chopper_sheet(bomb 8 8 XRAM_IMG_BOMB)
chopper_sheet(bullet 8 4 XRAM_IMG_BULLET)
chopper_sheet(explosion 32 32 XRAM_IMG_EXPLOSION)
chopper_sheet(smallexplosion 16 16 XRAM_IMG_SMALLEXPLOSION)
chopper_sheet(flags 24 16 XRAM_IMG_FLAGS)
chopper_sheet(target 16 16 XRAM_IMG_TARGET)
chopper_sheet(snow 4 4 XRAM_IMG_SNOW)
chopper_sheet(gust 16 8 XRAM_IMG_GUST)
chopper_sheet(blips 8 8 XRAM_IMG_BLIPS 2)
# These two share a place in XRAM: the title loads one, a game the other.
chopper_sheet(hostages 16 16 ROM)
chopper_sheet(logo 64 24 ROM 1)

# The font, with its palettes
rp6502_asset(RPMegaChopperII XRAM(XRAM_TEXT) images/text.bin)

# Sound effects, played from RAM
rp6502_asset(RPMegaChopperII sfx.bin music/sfx.bin)

# Each level's own art (enemies, tiles, maps, palettes), packed as
# ROM:level<N>.bin and loaded into XRAM when the level starts.
function(chopper_level n)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/level${n}.bin)
    file(GLOB deps CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/images/level${n}/*)
    add_custom_command(
        OUTPUT ${out}
        COMMAND ${ART_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/tools/mklevel.py
            ${CMAKE_CURRENT_SOURCE_DIR}/images/level${n}/level.json ${out}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/mklevel.py ${CMAKE_CURRENT_SOURCE_DIR}/tools/png2bin.py ${deps}
        VERBATIM
    )
    rp6502_asset(RPMegaChopperII level${n}.bin ${out})
endfunction()

foreach(n RANGE 1 9)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/images/level${n}/level.json)
        chopper_level(${n})
    endif()
endforeach()

# Streamed VGM music tracks in ROM
foreach(track Title Stage1 Stage2 Stage3 Stage4 Victory Gameover)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/music/${track}.vgm)
        rp6502_asset(RPMegaChopperII ${track}.vgm music/${track}.vgm)
    endif()
endforeach()

# Each level's own enemies: overlays (src/overlay.ld), cut out of the linked
# program as ROM:code<N>.bin and loaded with the level. Relocations stay in
# the .elf for ovlcheck.py, which stops the build if one overlay uses another.
target_link_options(RPMegaChopperII PRIVATE -T ${CMAKE_CURRENT_SOURCE_DIR}/src/overlay.ld -Wl,--emit-relocs)
set_property(TARGET RPMegaChopperII APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/overlay.ld)
add_custom_command(TARGET RPMegaChopperII POST_BUILD
    COMMAND ${ART_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/tools/ovlcheck.py $<TARGET_FILE:RPMegaChopperII>.elf
    VERBATIM
)
foreach(n 1 2 3 4 H)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/code${n}.bin)
    add_custom_command(TARGET RPMegaChopperII POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary --only-section=.ovl${n} $<TARGET_FILE:RPMegaChopperII>.elf ${out}
        BYPRODUCTS ${out}
        VERBATIM
    )
    rp6502_byproduct(RPMegaChopperII code${n}.bin ${out})
endforeach()

rp6502_executable(RPMegaChopperII DATA default RESET default)
rp6502_web(RPMegaChopperII)

target_include_directories(RPMegaChopperII PRIVATE src)
target_compile_options(RPMegaChopperII PRIVATE -Oz -Wall)

target_sources(RPMegaChopperII PRIVATE
    src/main.c
    src/bg.c
    src/compounds.c
    src/enemies.c
    src/foes1.c
    src/foes2.c
    src/foes3.c
    src/foes4.c
    src/fx.c
    src/hiscore.c
    src/hostages.c
    src/hud.c
    src/input.c
    src/level.c
    src/music.c
    src/opl.c
    src/player.c
    src/projectiles.c
    src/sfx.c
    src/sprites.c
    src/vgm.c
    src/weather.c
)
