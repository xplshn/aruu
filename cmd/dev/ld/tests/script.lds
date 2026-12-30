/* the things a kernel script asks of a linker */
OUTPUT_FORMAT("elf64-x86-64")
ENTRY(_start)
BASE = 0x200000;
PHDRS
{
  text PT_LOAD FLAGS(5);
  data PT_LOAD FLAGS(6);
  note PT_NOTE FLAGS(4);
}
SECTIONS
{
  . = BASE + 0x1000;
  _text = .;
  .text : AT(ADDR(.text) - BASE) {
    KEEP(*(.text.start))
    *(.text .text.*)
    . = ALIGN(16);
    _etext = .;
  } :text = 0xcccccccc
  . = ALIGN(0x1000);
  .rodata : AT(ADDR(.rodata) - BASE) {
    __start_rodata = .;
    *(SORT_BY_NAME(.rodata) .rodata.*)
    . = ALIGN(4);
    __set_start = .;
    KEEP(*(myset))
    __set_end = .;
  }
  __start_myset = __set_start;
  __stop_myset = __set_end;
  .init.array : AT(ADDR(.init.array) - BASE) {
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
    KEEP(*(.init_array))
    __init_array_end = .;
  }
  /* empty, and what is said in it still moves with the image */
  .none : AT(ADDR(.none) - BASE) {
    __start_none = .;
    KEEP(*(nothing))
    __stop_none = .;
  }
  . = ALIGN((1 << 12));
  .data : AT(ADDR(.data) - BASE) {
    *(.data .data.*)
    BYTE(0x11) SHORT(0x2233) LONG(0x44556677) QUAD(0x8899aabbccddeeff)
  } :data
  .bss : AT(ADDR(.bss) - BASE) {
    __bss_start = .;
    *(.bss .bss.*) *(COMMON)
    . += 8;
    __bss_stop = .;
  }
  _end = .;
  image_size = SIZEOF(.text) + SIZEOF(.rodata);
  load_of_data = LOADADDR(.data);
  biggest = MAX(SIZEOF(.data), 3K);
  chosen = DEFINED(_end) ? 1 : 2;
  ASSERT(_end - _text < 1M, "image too big")
  /* nothing asks for it, so what it names may be nowhere */
  PROVIDE(nobody_asks = __defined_nowhere);
  /* empty and at 0, they leave the location where it was */
  .stab 0 : { *(.stab) }
  .debug 0 : { *(.debug) }
  .tail : AT(ADDR(.tail) - BASE) { __tail = .; LONG(1) }
  /DISCARD/ : { *(.comment) *(.eh_frame) *(.note.*) *(.llvm_addrsig) }
}
