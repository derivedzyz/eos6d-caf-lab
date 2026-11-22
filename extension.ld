/* EOS 6D 1.1.8 offline integration placement. The main record is extended at
 * its next 16-byte boundary. No claim about flash erase/write acceptance. */
ENTRY(caf118_init_hook)
MEMORY {
    ROM (rx) : ORIGIN = 0xFFD65880, LENGTH = 0xA780
    RAM (rw) : ORIGIN = 0x000D78E0, LENGTH = 0x20000
}
SECTIONS {
    .text : { *(.text*) *(.rodata*) . = ALIGN(16); } > ROM
    .data : { *(.data*) } > RAM
    .bss (NOLOAD) : {
        __caf_bss_start = .;
        *(.bss*) *(COMMON)
        . = ALIGN(32);
        __caf_bss_end = .;
    } > RAM
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) *(.note*) }
    ASSERT(SIZEOF(.data) == 0, "Initialized RAM requires an explicit startup copy")
    ASSERT(__caf_bss_end < 0x0015EC74, "Extension overlaps Canon startup heap")
}
