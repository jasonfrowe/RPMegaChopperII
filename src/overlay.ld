/*
 * The SDK's rp6502 linker script, with overlays: code and constants that
 * share one stretch of RAM, at its end, below the stack. Overlay N is level
 * N's own enemies (foes<N>.c), a file in the ROM (code<N>.bin; see
 * CMakeLists.txt) that level_enter() loads with the level's art.
 * H is the high scores (hiscore.c).
 *
 * A #pragma clang section puts code there. Nothing outside may use an
 * overlay's code or data unless it is the one loaded; tools/ovlcheck.py
 * checks the calls. Variables are not in it: they stay resident.
 */
__rc0 = 0x00;
INCLUDE imag-regs.ld
ASSERT(__rc31 == 0x001f, "Inconsistent zero page map.")

MEMORY {
    zp : ORIGIN = __rc31 + 1, LENGTH = 0x100 - (__rc31 + 1)
    ram (rw) : ORIGIN = 0x0200, LENGTH = 0xfd00
}

REGION_ALIAS("c_readonly", ram)
REGION_ALIAS("c_writeable", ram)

SECTIONS {
    INCLUDE c.ld

    /* Loaded from 0x10000 up, which keeps them out of the program's file. */
    __ovl_start = .;
    OVERLAY . : AT(0x10000) {
        .ovl1 { *(.ovl1.*) }
        .ovl2 { *(.ovl2.*) }
        .ovl3 { *(.ovl3.*) }
        .ovl4 { *(.ovl4.*) }
        .ovlH { *(.ovlH.*) }
    }
    __ovl_end = .;
    __heap_start = .;
}

__stack = 0xFF00;
ASSERT(__ovl_end + 0x400 <= __stack, "The program leaves less than 1 KB for the stack.")

OUTPUT_FORMAT {
    SHORT(ORIGIN(ram))
    SHORT(_start)
    TRIM(ram)
}
