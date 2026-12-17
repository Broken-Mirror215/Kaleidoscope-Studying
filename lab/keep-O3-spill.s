	.att_syntax
	.file	"<stdin>"
	.text
	.globl	keep                            # -- Begin function keep
	.prefalign	4, .Lfunc_end0, nop
	.type	keep,@function
keep:                                   # @keep
	.cfi_startproc
# %bb.0:                                # %entry
	movsd	%xmm1, -8(%rsp)                 # 8-byte Spill
	movsd	-8(%rsp), %xmm1                 # 8-byte Reload
                                        # xmm1 = mem[0],zero
	addsd	%xmm1, %xmm1
	addsd	%xmm1, %xmm0
	addsd	-8(%rsp), %xmm0                 # 8-byte Folded Reload
	retq
.Lfunc_end0:
	.size	keep, .Lfunc_end0-keep
	.cfi_endproc
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
