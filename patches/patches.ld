/* Linker script for the MIPS patch ELF.
 *
 * Patches are ordinary C compiled to MIPS and linked into an ELF that the recompiler then
 * translates AHEAD of the main output, so the linker substitutes a patched function for the
 * original. Nothing here is this game's code: these are addresses in the extra RAM the runtime
 * allocates beyond the console's, which is where anything new lives.
 *
 * RAMBASE and PATCH_RAM_END are NOT chosen here. They are librecomp's own figures, from
 * lib/N64ModernRuntime/librecomp/include/librecomp/addresses.hpp:
 *
 *     constexpr int32_t patch_rdram_start = 0x80801000;
 *     constexpr int32_t mod_rdram_start   = 0x81000000;
 *
 * Getting them wrong does not fail here; it puts patch data where the runtime will later put
 * something else.
 */

RAMBASE       = 0x80801000; /* librecomp's patch_rdram_start: where new symbols live */
PATCH_RAM_END = 0x81000000; /* librecomp's mod_rdram_start: the ceiling */

/* FIXED ROOMS, so a save state outlives a rebuild (the true save states plan, phase 222). A state
 * holds patch memory, and the game's memory points into it, so a value that moves between builds
 * strands the state. The code and the constants take a room of fixed size from RAMBASE, so a change
 * to patch code never moves the data after it; the larger graphics pools, which the game's own
 * memory points into every frame, sit at a fixed address near the top. The data's load address
 * carries the gap, so the image the runtime copies in from RAMBASE (librecomp read_patch_data) holds
 * zeros up to DATA_BASE and every value lands where it is linked. */
DATA_BASE  = 0x80841000; /* RAMBASE plus a 256 KB room for the code and the constants */
POOLS_BASE = 0x80E00000; /* the pools' fixed place, under PATCH_RAM_END */

MEMORY {
    extram : ORIGIN = RAMBASE, LENGTH = 64M
    rom    : ORIGIN = 0,       LENGTH = 64M
}

SECTIONS {
    .ctors         : { *(.ctors*) *(.init_array*)                } >extram AT >rom
    .dtors         : { *(.dtors*)                                } >extram AT >rom
    .text          : { *(.text*)                                 } >extram AT >rom
    .recomp_patch  : { *(.recomp_patch*) *(.recomp_force_patch*) } >extram AT >rom
    .recomp_export : { *(.recomp_export*)                        } >extram AT >rom
    .recomp_event  : { *(.recomp_event*)                         } >extram AT >rom
    .rodata        : { *(.rodata*)                               } >extram AT >rom

    ASSERT(. <= DATA_BASE, "The patch code and constants outgrew their room: raise DATA_BASE, which retires every save state.")

    .data DATA_BASE : AT(DATA_BASE - RAMBASE) { *(.data*) } >extram
    .pools POOLS_BASE (NOLOAD) : { *(.bss.pools) } >extram
    .bss ADDR(.data) + SIZEOF(.data) (NOLOAD) : { *(.bss*) *(COMMON) } >extram

    ASSERT(. <= POOLS_BASE, "The patch data reached the pools: lower POOLS_BASE, which retires every save state.")
    ASSERT(ADDR(.pools) + SIZEOF(.pools) <= PATCH_RAM_END, "Maxed out the patch RAM. See librecomp addresses.hpp.")

    .reloc    0 : { *(.reloc*)  }
    .symtab   0 : { *(.symtab)  }
    .strtab   0 : { *(.strtab)  }
    .shstrtab 0 : { *(.shstrtab) }

    /DISCARD/ : { *(*); }
}
