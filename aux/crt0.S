	.section .text.entry, "ax"
	.set noreorder
	.globl _start
_start:
	la	$sp, _stack_top

	/* Enable Ingenic Base MXU 1.0 SIMD (S32I2M xr16, 1) */
	li	$v0, 1
	.word	0x7002042f

	/* Zero .bss */
	la	$t0, __bss_start
	la	$t1, __bss_end
1:
	beq	$t0, $t1, 2f
	nop
	sw	$zero, 0($t0)
	b	1b
	addiu	$t0, $t0, 4
2:
	jal	aux_main
	nop

3:
	b	3b
	nop
