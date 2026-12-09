ENTRY(Reset_Handler) /* Entry Point */

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 256K /* khai báo dung lượng và địa chỉ FLASH */
    SRAM  (rwx) : ORIGIN = 0x20000000, LENGTH = 48K  /* khai báo dung lượng và địa chỉ SRAM */
}

/* Chuyển đến địa chỉ cuối SRAM */
_estack = ORIGIN(SRAM) + LENGTH(SRAM);

_Min_Heap_Size  = 0x200; /* cấp 512 bytes cho Heap */
_Min_Stack_Size = 0x400; /* cấp 1024 bytes cho Stack */

SECTIONS
{
    .text : /* gom file .o thành mã máy */
    {
        . = ALIGN(4);/* Đặt bảng vector ngắt ở đầu FLASH */
        KEEP(*(.isr_vector))/* Gom mã máy của các hàm */
        *(.text*)/* Gom dữ liệu chỉ đọc */
        *(.rodata*)
        . = ALIGN(4);/* Đánh dấu địa chỉ kết thúc vùng .text */
        _etext = .;
    } > FLASH

    _sidata = LOADADDR(.data);
    .data : /* dùng cho biến toàn cục gán giá trị ban đầu */
    {
        . = ALIGN(4);/* Địa chỉ bắt đầu vùng .data trong SRAM */
        _sdata = .;
        *(.data*)
        . = ALIGN(4); /* Địa chỉ kết thúc vùng .data trong SRAM */
        _edata = .;
    } > SRAM AT> FLASH

    .bss : /* dùng cho biến toàn cục chưa được gán giá trị ban đầu */
    {
        . = ALIGN(4);/* Địa chỉ bắt đầu vùng .bss */
        _sbss = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);/* Địa chỉ kết thúc vùng .bss */
        _ebss = .;
    } > SRAM

    ._user_heap_stack : /* dành trước RAM tối thiểu cho Heap và Stack, giúp linker phát hiện khi chương trình dùng quá nhiều RAM */
    {
        . = ALIGN(8);
        PROVIDE(end = .);
        PROVIDE(_end = .);
        . = . + _Min_Heap_Size;  /* cấp 512 bytes cho Heap */
        . = . + _Min_Stack_Size; /* cấp 1024 bytes cho Stack */
        . = ALIGN(8);
    } > SRAM

    .ARM.attributes 0 : /* gom thông tin kiến trúc ARM, ABI và thuộc tính tương thích của object file */
    {
        *(.ARM.attributes)
    }
}