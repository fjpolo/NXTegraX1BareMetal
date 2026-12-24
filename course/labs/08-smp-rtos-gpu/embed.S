.section .rodata
.align 4
.global _kernel64_embed
.global _kernel64_embed_end

_kernel64_embed:
    .incbin "build/kernel64.bin"
_kernel64_embed_end:

