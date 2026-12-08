/* Exception recorder for boot-log builds (TMC_FXCG_BOOTLOG).
 *
 * gint jumps to the panic function with SPC, PR and r15 as they were at the
 * faulting instruction. This stub lives in on-chip ILRAM (P4, never through
 * the TLB), so fetching it cannot take a TLB miss that would overwrite SPC
 * and TEA before they are saved. It stores them, PR, r15 and the top of the
 * stack in the crumbs area through the uncached P2 alias (fxcg_crumbs.h),
 * then continues to Fxcg_PanicTail, which shows gint's usual crash screen.
 * The next start logs the record. */
#include "fxcg_crumbs.h"

	.section .ilram, "ax"
	.align 2
	.global _Fxcg_PanicStub
_Fxcg_PanicStub:
	mov.l	.Lpanic, r0
	mov.l	r4, @(4, r0)		/* code */
	stc	spc, r1
	mov.l	r1, @(8, r0)		/* SPC */
	mov.l	.Ltea, r1
	mov.l	@r1, r1
	mov.l	r1, @(12, r0)		/* TEA */
	sts	pr, r1
	mov.l	r1, @(16, r0)		/* PR */
	mov.l	r15, @(20, r0)		/* r15 */

	/* Copy the stack only when r15 is an aligned address in the 8 MiB of
	 * RAM (P1), so a wild stack pointer cannot fault in here. */
	mov	r15, r1
	mov.l	.Lmask, r2
	and	r2, r1
	mov.l	.Lram, r2
	cmp/eq	r2, r1
	bf	.Ldone
	mov	r15, r1
	mov	r0, r2
	add	#24, r2			/* panicStack */
	mov	#FXCG_PANIC_STACK, r3
.Lcopy:
	mov.l	@r1+, r5
	dt	r3
	mov.l	r5, @r2
	bf/s	.Lcopy
	add	#4, r2
.Ldone:
	mov.l	.Lmagic, r1
	mov.l	r1, @r0			/* valid */
	mov.l	.Ltail, r0
	jmp	@r0
	nop

	.align 2
.Lpanic:	.long FXCG_CRUMBS_P2 + FXCG_PANIC_OFF
.Ltea:		.long 0xff00000c
.Lmask:		.long 0xff800003
.Lram:		.long 0x8c000000
.Lmagic:	.long FXCG_PANIC_MAGIC
.Ltail:		.long _Fxcg_PanicTail
