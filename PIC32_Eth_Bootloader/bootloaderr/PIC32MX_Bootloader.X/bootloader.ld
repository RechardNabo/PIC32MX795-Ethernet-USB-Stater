/*--------------------------------------------------------------------------
 * PIC32MX795F512L OTA bootloader linker script
 *
 * Layout (must stay consistent with src/config/default/p32MX795F512L_app.ld):
 *
 *   Boot flash (12 KB, owned by the bootloader forever):
 *     0xBFC00000  .reset / .bev_excpt          (reset entry)
 *     0x9FC00490  .startup                     (crt0)
 *     0x9FC01000  exception_mem (ebase)        (unused - no interrupts)
 *     0xBFC02000  debug executive (ICSP only)
 *     0xBFC02FF0  config words
 *
 *   Program flash (512 KB):
 *     0x9D000000  bootloader code (8 KB)
 *     0x9D002000  application     (244 KB)  <- app linker script origin
 *     0x9D03F000  OTA staging     (252 KB)
 *     0x9D07F000  OTA flag page   (4 KB, accessed by pointer only)
 *
 * The bootloader's boot-flash crt0 runs its main() here; on completion it
 * jumps to the application's own crt0 at 0x9D002000, which performs the
 * full (relocated) startup: SP/gp, .data/.bss, CP0 EBase, then app main().
 *--------------------------------------------------------------------------*/

OUTPUT_FORMAT("elf32-tradlittlemips")
OUTPUT_ARCH(pic32mx)
ENTRY(_reset)

EXTERN (_min_stack_size _min_heap_size)
PROVIDE(_min_stack_size = 0x400) ;

PROVIDE(_vector_spacing = 0x0001);
PROVIDE(_ebase_address = 0x9FC01000);

_RESET_ADDR    = 0xBFC00000;
_BEV_EXCPT_ADDR = 0xBFC00380;
_DBG_EXCPT_ADDR = 0xBFC00480;
_DBG_CODE_ADDR  = 0xBFC02000;
_DBG_CODE_SIZE  = 0xFF0;
_GEN_EXCPT_ADDR = _ebase_address + 0x180;

MEMORY
{
  kseg0_program_mem (rx)  : ORIGIN = 0x9D000000, LENGTH = 0x2000
  kseg0_boot_mem          : ORIGIN = 0x9FC00490, LENGTH = 0x970
  exception_mem           : ORIGIN = 0x9FC01000, LENGTH = 0x1000
  kseg1_boot_mem          : ORIGIN = 0xBFC00000, LENGTH = 0x490
  debug_exec_mem          : ORIGIN = 0xBFC02000, LENGTH = 0xFF0
  config3                 : ORIGIN = 0xBFC02FF0, LENGTH = 0x4
  config2                 : ORIGIN = 0xBFC02FF4, LENGTH = 0x4
  config1                 : ORIGIN = 0xBFC02FF8, LENGTH = 0x4
  config0                 : ORIGIN = 0xBFC02FFC, LENGTH = 0x4
  kseg1_data_mem (w!x)    : ORIGIN = 0xA0000000, LENGTH = 0x20000
  sfrs                    : ORIGIN = 0xBF800000, LENGTH = 0x100000
  configsfrs              : ORIGIN = 0xBFC02FF0, LENGTH = 0x10
}

SECTIONS
{
  .config_BFC02FF0 : { KEEP(*(.config_BFC02FF0)) } > config3
  .config_BFC02FF4 : { KEEP(*(.config_BFC02FF4)) } > config2
  .config_BFC02FF8 : { KEEP(*(.config_BFC02FF8)) } > config1
  .config_BFC02FFC : { KEEP(*(.config_BFC02FFC)) } > config0

  .reset _RESET_ADDR :
  {
    KEEP(*(.reset))
    KEEP(*(.reset.startup))
  } > kseg1_boot_mem
  .bev_excpt _BEV_EXCPT_ADDR :
  {
    KEEP(*(.bev_handler))
  } > kseg1_boot_mem
  .dbg_excpt _DBG_EXCPT_ADDR (NOLOAD) :
  {
    . += (DEFINED (_DEBUGGER) ? 0x8 : 0x0);
  } > kseg1_boot_mem
  .dbg_code _DBG_CODE_ADDR (NOLOAD) :
  {
    . += (DEFINED (_DEBUGGER) ? _DBG_CODE_SIZE : 0x0);
  } > debug_exec_mem

  .app_excpt _GEN_EXCPT_ADDR :
  {
    KEEP(*(.gen_handler))
  } > exception_mem

  .startup ORIGIN(kseg0_boot_mem) :
  {
    KEEP(*(.startup))
  } > kseg0_boot_mem

  .text :
  {
    *(.stub .gnu.linkonce.t.*)
    KEEP (*(.text.*personality*))
    *(.gnu.warning)
    . = ALIGN(4) ;
  } > kseg0_program_mem
  .init   :
  {
    KEEP (*crti.o(.init))
    KEEP (*crtbegin.o(.init))
    KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o *crtn.o ).init))
    KEEP (*crtend.o(.init))
    KEEP (*crtn.o(.init))
    . = ALIGN(4) ;
  } > kseg0_program_mem
  .fini   :
  {
    KEEP (*(.fini))
    . = ALIGN(4) ;
  } > kseg0_program_mem
  .rodata   :
  {
    *( .gnu.linkonce.r.*)
    *(.rodata1)
    . = ALIGN(4) ;
  } > kseg0_program_mem
  .sdata2 ALIGN(4) :
  {
    *(.sdata2 .sdata2.* .gnu.linkonce.s2.*)
    . = ALIGN(4) ;
  } > kseg0_program_mem
  .sbss2 ALIGN(4) :
  {
    *(.sbss2 .sbss2.* .gnu.linkonce.sb2.*)
    . = ALIGN(4) ;
  } > kseg0_program_mem
  .eh_frame_hdr   :
  {
    *(.eh_frame_hdr)
  } > kseg0_program_mem
  .eh_frame   : ONLY_IF_RO
  {
    KEEP (*(.eh_frame))
  } > kseg0_program_mem
  .gcc_except_table   : ONLY_IF_RO
  {
    *(.gcc_except_table .gcc_except_table.*)
  } > kseg0_program_mem

  .dbg_data (NOLOAD) :
  {
    . += (DEFINED (_DEBUGGER) ? 0x200 : 0x0);
  } > kseg1_data_mem
  .jcr   :
  {
    KEEP (*(.jcr))
    . = ALIGN(4) ;
  } > kseg1_data_mem
  .eh_frame    : ONLY_IF_RW
  {
    KEEP (*(.eh_frame))
  } > kseg1_data_mem
  .gcc_except_table    : ONLY_IF_RW
  {
    *(.gcc_except_table .gcc_except_table.*)
  } > kseg1_data_mem
  .persist   :
  {
    _persist_begin = .;
    *(.persist .persist.*)
    . = ALIGN(4) ;
    _persist_end = .;
  } > kseg1_data_mem
  .data   :
  {
    *( .gnu.linkonce.d.*)
    SORT(CONSTRUCTORS)
    *(.data1)
    . = ALIGN(4) ;
  } > kseg1_data_mem
  . = .;
  _gp = ALIGN(16) + 0x7ff0;
  .got ALIGN(4) :
  {
    *(.got.plt) *(.got)
    . = ALIGN(4) ;
  } > kseg1_data_mem
  .sdata ALIGN(4) :
  {
    _sdata_begin = . ;
    *(.sdata .sdata.* .gnu.linkonce.s.*)
    . = ALIGN(4) ;
    _sdata_end = . ;
  } > kseg1_data_mem
  .lit8           :
  {
    *(.lit8)
  } > kseg1_data_mem
  .lit4           :
  {
    *(.lit4)
  } > kseg1_data_mem
  . = ALIGN (4) ;
  _data_end = . ;
  _bss_begin = . ;
  .sbss ALIGN(4) :
  {
    _sbss_begin = . ;
    *(.dynsbss)
    *(.sbss .sbss.* .gnu.linkonce.sb.*)
    *(.scommon)
    _sbss_end = . ;
    . = ALIGN(4) ;
  } > kseg1_data_mem
  .bss     :
  {
    *(.dynbss)
    *(COMMON)
   . = ALIGN(. != 0 ? 4 : 1);
  } > kseg1_data_mem
  . = ALIGN(4) ;
  _end = . ;
  _bss_end = . ;
  _bmxdudba_address = LENGTH(kseg1_data_mem) ;
  _bmxdupba_address = LENGTH(kseg1_data_mem) ;

  /DISCARD/ : { *(.pdr) *(.rel.dyn) *(.note.GNU-stack) *(.gnu_debuglink) *(.gnu.lto_*) *(.discard) }
  .gnu.attributes 0 : { KEEP (*(.gnu.attributes)) }
}
