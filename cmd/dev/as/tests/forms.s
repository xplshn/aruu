adc %r15, %fs:0
adc %rbx, %rbx
adc 127(%r13d,%r14d,8), %si
adcb $0, 16(%rip)
adcb %r15b, %spl
adcl $32767, %eax
adcl %ecx, %r8d
adcq %rsi, 128(%rax)
adcw $127, 16(%rip)
adcw %ax, sym(%rip)
add %gs:16, %dl
add %r13, %rbx
addb $-1, %fs:0
addb $-128, %al
addb %al, %al
addl $2147483648, -129(,%r12,1)
addl %ebp, %ebx
addl %r13d, 0(%rax,%r12,4)
addps %xmm7, %xmm8
addps 127(%rsp,%rcx), %xmm1
addq $-128, sym+8(%rip)
addq $65536, %rax
addq %r15, %rsi
addsd %xmm7, %xmm15
addsd sym+4(%r13d), %xmm0
addw $1, %cx
and $-2147483648, %rcx
and %r13, %r15
and 1024(,%r13,4), %r15
andb %dil, %fs:(%rsp)
andl $127, sym(%rip)
andl %r8d, -128(,%r15,8)
andl sym, %ebx
andnpd %xmm1, %xmm15
andnpd 1024(%rax), %xmm7
andnps 4096, %xmm7
andpd %xmm7, %xmm1
andpd 128(%r13,%r13), %xmm8
andps %xmm15, %xmm0
andq $127, -128(%r13d,%edx)
andq %rsi, %rsi
andw $-1, sym+8(%rip)
andw $128, %ax
bsfl %eax, %esp
bsfl 8(%r13d), %r8d
bsfq sym, %rbp
bsr 16(%rip), %cx
bsrl %esp, %ecx
bsrw %r13w, %si
bswapl %r12d
bswapq %rsp
btc $255, %dx
btcl $1, -8(%r9,%r15,2)
btcq $7, %r15
btcw $0, -129(%rax)
btcw %ax, %dx
btl $255, %fs:0
btl $7, %r8d
btl %esp, sym(%rip)
btq $1, -128(%rbx)
btq %r12, %rbx
btr %r13w, sym
btrl $0, %r8d
btrl $1, %fs:(%r13)
btrl %eax, 8(,%r12,1)
btrq $7, %rsp
btrq %rsi, 0(,%rcx,2)
bts %rcx, %r15
btsl %edi, %ebx
btsl %edi, 16(%rip)
btsq $255, sym(%rip)
btsq %r15, %r13
btsq %rsi, %fs:0
btsw %r13w, %r13w
btw $1, 4096
btw $7, %dx
call *%gs:8
cbtw
clac
cld
clflush 8(%r13,%r15,4)
clflushopt 4096
cltq
clts
clwb 127(%rbp)
cmovb 4096, %si
cmovc %fs:(%rsp), %rcx
cmovna %cx, %dx
cmovnb %edi, %ebx
cmovnbe %ebp, %r8d
cmovnbe 1024(%ecx), %r13d
cmovne %fs:(%rsp), %r13w
cmovne %r9w, %ax
cmovng %eax, %r12d
cmovnge %rsp, %r12
cmovnl %r12, %rax
cmovno %edi, %esp
cmovnz %gs:16, %esp
cmovpe sym(%rip), %rax
cmovs %edi, %ebp
cmovz %dx, %r9w
cmp $1000, %rax
cmp %dil, %dl
cmp %edi, 127(,%rcx,1)
cmp 128(%rsp,%r15,8), %r12d
cmpb $1, 16(%rip)
cmpl $-128, sym(%rip)
cmpl %ebp, %fs:0
cmpl %r12d, %ebp
cmpq $-128, %r12
cmpq %rcx, sym+8(%rip)
cmpq 4096, %r15
cmpsb
cmpsq
cmpw $32767, %ax
cmpw %sp, sym(%rip)
cmpxchg %r8d, %esp
cmpxchg %rbp, 16(%rip)
cmpxchg16b %fs:(%r13d)
cmpxchgb %r8b, sym
cmpxchgl %r13d, %ebx
cmpxchgl %r8d, %fs:0
cmpxchgq %rax, %fs:0
cmpxchgq %rax, %rsp
cmpxchgw %si, %cx
cmpxchgw %sp, %fs:0
comisd %xmm7, %xmm15
comisd 4096, %xmm7
cpuid
cqo
cqto
crc32b 0(%r13), %r8d
crc32l %r13d, %edi
crc32l sym(,%rbp,2), %ecx
crc32q %rsi, %r12
crc32q -129(%rbp), %rbx
crc32w %r13w, %esp
crc32w sym+8(%rip), %ebx
cvtdq2pd 1024(,%r12,1), %xmm15
cvtdq2ps %gs:16, %xmm7
cvtdq2ps %xmm1, %xmm8
cvtpd2dq %xmm15, %xmm8
cvtpd2ps %xmm7, %xmm7
cvtpd2ps sym, %xmm1
cvtps2dq %xmm15, %xmm8
cvtps2pd 8(,%r12,1), %xmm7
cvtsd2si 4096, %eax
cvtsd2sil %fs:(%rax), %edi
cvtsd2sil %xmm15, %r8d
cvtsd2siq %xmm7, %r13
cvtsd2siq 4096, %rbx
cvtsd2ss %xmm7, %xmm7
cvtsd2ss -128(%ecx), %xmm8
cvtsi2sdl %ebx, %xmm7
cvtsi2sdl sym(%rip), %xmm15
cvtsi2sdq %fs:0, %xmm7
cvtsi2sdq %rbp, %xmm7
cvtsi2ssl %ecx, %xmm7
cvtsi2ssq %r15, %xmm1
cvtsi2ssq 0(%r13,%r13), %xmm1
cvtss2sd %xmm8, %xmm0
cvtss2sd sym, %xmm15
cvtss2si %xmm1, %ecx
cvtss2si 16(%rip), %r13d
cvtss2sil 16(%rip), %esp
cvttpd2dq %xmm15, %xmm0
cvttpd2dq 1024(,%rcx,1), %xmm15
cvttps2dq %xmm15, %xmm8
cvttsd2si 1024(,%r13,2), %r8d
cvttsd2sil %gs:16, %ecx
cvttsd2sil %xmm8, %ebx
cvttsd2siq sym, %rbx
cvttss2si %xmm15, %r8d
cvttss2sil %xmm15, %esp
cvttss2sil 4096, %ecx
cvttss2siq %xmm15, %rax
cvttss2siq -8(%r9,%r13), %r13
cwd
cwtd
data16 nop
decb %sil
decb sym+4(,%r15,4)
decl %r13d
decq %rax
div %r13w
divb 128(%rbp)
divpd %fs:0, %xmm15
divpd %xmm1, %xmm7
divq %rax
divq -129(%r13d,%r14d,2)
divsd %fs:(%r12), %xmm7
divw %si
endbr32
endbr64
enter $0, $0
fninit
fwait
fxrstor64 sym+4(%r9)
fxsave sym(%rax,%r12)
hlt
idiv %r15b
idivb %al
idivb sym+8(%rip)
idivl %r12d
idivq %fs:(%ecx)
idivw %si
idivw sym(,%rcx,4)
imul $255, %ax, %sp
imul %dx, %r13w
imul 8(%rbx,%r13), %si
imulb %r8b
imull $1000, sym, %esp
imull $256, %r8d, %ebx
imull %edi, %eax
imull %fs:0, %r12d
imull 4096
imulq $1, %r8, %rcx
imulq $127, %rbx
imulq %rax
imulq %rsp, %rbp
imulw $-1, %r13w
imulw $1, 16(%rip), %r13w
imulw %ax, %si
imulw 1024(%rbp)
in %dx, %al
inb %dx, %al
inc %sp
incl -129(%r12,%rcx)
inl $255, %eax
inl %dx, %eax
insb
insl
int $255
invpcid sym(,%r12,4), %r8
inw %dx, %ax
lahf
lar 1024(%rsp), %r13d
larl %gs:16, %r13d
larq %ax, %rcx
larq %fs:(%r13), %rbp
larw %ax, %si
leave
leaw 16(%rip), %si
lfence
lidt 8(%r12,%rcx,2)
lldt %cx
lldt sym
lmsw %cx
lock addl $1, (%rax)
lodsb
lodsl
lodsq
lretq
lslq %cx, %rax
lslw %dx, %dx
lslw sym, %r9w
ltr %si
lzcntl %ebx, %ebx
lzcntq %fs:0, %rbp
lzcntq %r8, %rbx
lzcntw sym(%rip), %si
maxpd 4096, %xmm1
maxps %xmm1, %xmm8
maxps -129(,%r13,2), %xmm8
maxss %fs:(%ecx), %xmm1
maxss %xmm8, %xmm7
minpd %xmm7, %xmm1
minpd 128(,%edx,8), %xmm15
minps %xmm7, %xmm1
minps sym+4(,%rcx,1), %xmm1
minss %xmm15, %xmm8
minss sym(%r9,%rbp,4), %xmm1
mov $0, %r8b
mov %cl, 16(%rip)
movapd %fs:(%r13), %xmm7
movapd %xmm15, %gs:16
movapd %xmm7, %xmm8
movaps %xmm1, -129(%r13,%rcx,4)
movaps %xmm15, %xmm8
movaps 128(%ecx), %xmm0
movb $-128, %r15b
movb $127, sym(,%rcx,8)
movd %r13, %xmm15
movdqa %xmm7, %fs:0
movdqa sym, %xmm15
movdqu %xmm15, %xmm0
movdqu 1024(%r12,%r15,2), %xmm15
movhlps %xmm1, %xmm7
movhps %xmm15, -128(%r13,%rbp)
movhps sym+4(%rsp,%r12,4), %xmm15
movl $-2147483648, -8(,%r12,2)
movl %ss, %esp
movl 4096, %esp
movlhps %xmm15, %xmm0
movlpd %fs:0, %xmm1
movlpd %xmm0, sym(%rbp,%r15)
movlps %xmm15, %fs:(%rbp)
movlps 16(%rip), %xmm15
movmskpd %xmm8, %eax
movntdq %xmm7, %fs:0
movq %xmm15, 127(%r12,%rbp)
movq sym+8(%rip), %xmm0
movsb
movsb %cl, %rcx
movsb %fs:0, %rbx
movsbl 127(%r13), %edi
movsbw %dil, %sp
movsbw sym(%rip), %ax
movsd %xmm0, %xmm8
movsl
movsl %ebp, %rbp
movsl -128(%r13,%rcx), %rbx
movsq
movss %xmm1, %xmm1
movsw
movswl %fs:(%rsp), %r8d
movswl %si, %r8d
movswq %ax, %rcx
movswq sym, %rsi
movsx %r9w, %edi
movsx 4096, %rbx
movupd %xmm7, 16(%rip)
movupd %xmm8, %xmm15
movupd sym(%rsp,%r13,8), %xmm0
movups %fs:(%rbx), %xmm1
movups %xmm0, 0(%r9,%r15,1)
movw %cx, sym(%rip)
movw %gs:16, %r9w
movzbl %r8b, %r8d
movzbl -8(%r13d,%edx), %r8d
movzbq %r8b, %rcx
movzbw %bl, %r13w
movzwl %sp, %r12d
movzx %dx, %edi
mul %r8d
mulb %r8b
mull %edi
mull 128(%rax,%r13,8)
mulps %fs:(%rbp), %xmm1
mulps %xmm15, %xmm8
mulq %fs:0
mulq %r13
mulsd %xmm1, %xmm7
mulsd 127(%ecx), %xmm0
mulss %fs:0, %xmm1
mulss %xmm8, %xmm1
mulw 127(%r9,%r13,8)
neg %sil
negb %r15b
negl 16(%rip)
negq %rsi
negw %cx
negw -8(%r9)
nop
nop %r15
nopl %ebp
nopq %rsi
not %esp
notb %cl
notw %ax
notw -8(%r12,%r13,8)
or sym(%rip), %ax
orb $1, %al
orb %bl, %gs:16
orb %cl, %spl
orb -8(%r12), %cl
orl %ecx, %ebx
orpd %xmm15, %xmm0
orq $0, 4096
orq %r15, %rbx
orq 8(%r9,%r12,8), %rcx
orw $65535, %fs:0
orw -128(,%r13,8), %r13w
out %eax, %dx
outl %eax, $1
outsb
outsl
outsw
packssdw %xmm0, %xmm1
packsswb %xmm8, %xmm0
packsswb sym(%rip), %xmm15
packuswb %xmm1, %xmm0
paddb %xmm15, %xmm7
paddb (%rbp,%rcx,8), %xmm0
paddq sym, %xmm8
palignr $0, %xmm15, %xmm8
pandn %xmm1, %xmm15
pandn 8(%r9,%rcx,8), %xmm0
pause
pavgb %fs:(%r13d), %xmm7
pavgb %xmm0, %xmm1
pcmpeqb -129(%rax,%rcx), %xmm1
pcmpeqd sym, %xmm7
pcmpeqw %xmm7, %xmm0
pcmpgtd -128(%r13,%rbp,2), %xmm15
pcmpgtw %xmm8, %xmm0
pcmpgtw 128(%rax), %xmm7
pextrd $0, %xmm1, %ebp
pinsrd $7, %esp, %xmm7
pinsrw $1, %edi, %xmm1
pinsrw $7, 4096, %xmm15
pmulld %xmm15, %xmm8
pmulld sym(%rip), %xmm1
pmullw %fs:(%ecx), %xmm0
pmullw %xmm15, %xmm1
pmuludq 8(%ecx,%r14d,1), %xmm8
pop %r12
pop sym(%rip)
popcnt %fs:(%rsp), %r13
popcnt %rsp, %r15
popf
por %xmm1, %xmm8
prefetcht0 %fs:(%r13)
prefetcht2 -8(,%r12,2)
psadbw %xmm7, %xmm7
pshufb 4096, %xmm8
pshufhw $255, 4096, %xmm7
pshuflw $0, %fs:(%r12), %xmm1
pslld %fs:0, %xmm7
pslld %xmm7, %xmm1
psllq $7, %xmm0
psllq %gs:16, %xmm1
psllq %xmm8, %xmm8
psllw $0, %xmm0
psrad %fs:(%ecx), %xmm7
psrad %xmm0, %xmm15
psraw $255, %xmm0
psrld %xmm7, %xmm0
psrld sym, %xmm1
psrlq $255, %xmm15
psrlq %gs:16, %xmm15
psrlw %xmm0, %xmm1
psubb %xmm1, %xmm7
psubd %fs:(%rsp), %xmm7
psubd %xmm1, %xmm0
psubw 4096, %xmm1
ptest -8(%rsp,%rcx,1), %xmm8
punpckhbw %xmm15, %xmm7
punpckhqdq 1024(%r12,%r12,2), %xmm8
punpckhwd %xmm7, %xmm15
punpckhwd sym+4(,%r15,2), %xmm1
punpcklbw %xmm0, %xmm7
punpcklbw -129(%r12,%r12,1), %xmm0
punpckldq sym, %xmm0
punpcklwd %xmm1, %xmm0
punpcklwd sym(%rip), %xmm15
push %r13
push 127(%ecx,%edx)
pushf
pxor sym+4(%rsp,%r15,4), %xmm7
rcl $1, %r13
rcl %dil
rclb $1, %fs:0
rclb $1, %sil
rclb %cl, 16(%rip)
rclb %gs:16
rcll $255, -128(%r12)
rcll %cl, %edi
rcll %esp
rclq $1, %rsp
rclq %cl, %rbp
rclq %rax
rclw $1, %si
rclw %cl, 16(%rip)
rcr $1, %ah
rcr %cl, %r13
rcrb $1, %bh
rcrb %cl, %spl
rcrl $255, %ebx
rcrq $0, %rsi
rcrq -129(%rbp,%r12,1)
rcrw $0, %cx
rcrw $1, 16(%rip)
rcrw %r9w
rcrw sym(%ecx)
rdfsbase %r13d
rdmsr
rdrand %eax
rdtsc
rdtscp
ret $8
rol %dx
rolb $1, %dl
rolb %cl, %gs:16
roll $0, sym(%rip)
roll %cl, %r12d
rolq $1, 0(%rbp,%r15)
rolq %fs:0
rolw %cl, %ax
rolw %cl, sym(%rip)
rolw %fs:0
ror $1, %ax
rorb $0, 8(%rbp,%rbp,8)
rorb $1, %sil
rorb %al
rorb %cl, %spl
rorl $1, %eax
rorl $1, 1024(%r13,%r12)
rorl %cl, %fs:0
rorl sym
rorq $1, %r12
rorq %cl, %fs:0
rorq %cl, %rax
rorq %rsp
rorw %cl, %dx
rorw %cl, -8(%r9,%r12)
rorw 16(%rip)
roundsd $1, %fs:(%rbx), %xmm7
roundsd $7, %xmm15, %xmm15
roundss $1, sym+8(%rip), %xmm8
sal %cl, %cx
salb $0, sym+8(%rip)
salb %cl, %sil
salb %cl, 16(%rip)
salb sym+4(%rbp)
sall $0, %fs:(%rbp)
sall $7, %r13d
sall %r13d
salq %cl, %rax
salq %cl, sym
salq %fs:(%rsp)
salw %cl, %fs:(%rbp)
salw sym(%rip)
sar $1, %edi
sarb %r8b
sarl $1, %gs:16
sarl %cl, sym+4(%rbx,%r13)
sarl %ebp
sarl (%rbx,%r12)
sarq $1, 0(%r13d)
sarq %cl, %fs:0
sarq %rbx
sarq -8(%rbx,%rcx,1)
sarw $1, %si
sarw %cl, %dx
sarw %cl, sym+8(%rip)
sarw %cx
sbb $128, %al
sbb %dx, %ax
sbb %rcx, sym
sbb 4096, %rcx
sbbb %bh, %gs:16
sbbb 8(%rax,%r13), %sil
sbbl $0, %r13d
sbbq $-1, %fs:0
sbbq %gs:16, %rsp
sbbw $0, %fs:0
sbbw %dx, -8(,%rbp,2)
scasb
scasw
seta 4096
setbe %fs:(%r13d)
setg %dl
setg %fs:0
setnae sym(%rip)
setnb %fs:0
setng %dl
setnge %dl
setno %gs:16
setns 4096
setpo %dl
setz 4096
sfence
sgdt -128(%r12)
shl %cl, %cx
shlb $0, %dl
shlb $1, sym+4(%rbx,%rcx)
shlb %cl, %dl
shlb %cl, -129(%r13d,%r14d,8)
shlb 4096
shld $0, %r13, %r12
shld $1, %cx, sym+8(%rip)
shld %cl, %rsp, 16(%rip)
shldl $255, %edi, %esp
shldq $255, %rbp, %r15
shldq %cl, %r15, %fs:0
shldq %cl, %rsi, %r13
shldw $1, %ax, %r13w
shldw %cl, %r9w, 4096
shll $255, sym(%rip)
shll %cl, 4096
shll %edi
shll %gs:16
shlq $1, %rax
shlq %cl, %r13
shlq %cl, 4096
shlw $1, sym+8(%rip)
shlw %cl, 0(,%rcx,1)
shr %sil
shrb $1, %gs:16
shrb %cl, %bl
shrb 4096
shrd $1, %edi, 16(%rip)
shrd %cl, %ebx, %esp
shrdq %cl, %rcx, 16(%rip)
shrl %cl, %ebp
shrl %cl, 4096
shrq $1, (%r13)
shrq $7, %r8
shrq %cl, %rax
shrq 16(%rip)
shrw $1, %r13w
shrw $1, sym+4(%r12)
shrw -8(%rax,%r12,2)
shufpd $1, %xmm7, %xmm8
shufps $0, sym, %xmm0
shufps $255, %xmm0, %xmm7
sidt 4096
sldtl %eax
sldtq %r8
sldtw %sp
smsw %ax
smsw 127(%r12,%r13,4)
sqrtps -129(%r9,%r13,2), %xmm0
sqrtsd %xmm0, %xmm8
sqrtss -8(,%r14d,4), %xmm1
stac
stc
std
stmxcsr sym(%ecx)
stosb
stosq
stosw
str %si
strq %r15
strw %r9w
sub $2147483648, %eax
sub %esp, %r12d
sub %sp, 16(%rip)
sub 0(,%r12,2), %r13d
subb $0, %al
subb %fs:(%rbp), %ah
subb %r15b, %al
subb %sil, sym+8(%rip)
subpd %xmm15, %xmm8
subpd -128(,%r13,1), %xmm15
subps %xmm0, %xmm0
subps 4096, %xmm1
subq $-1, 16(%rip)
subq $255, %rbx
subq %r15, %fs:0
subsd 16(%rip), %xmm15
subss %xmm1, %xmm15
subw $1, sym(%rip)
subw %dx, 4096
sysenter
sysretl
test 16(%rip), %ax
testb %dl, %r8b
testb %r8b, 16(%rip)
testl $-2147483648, 4096
testl %eax, (%rbx,%rcx)
testl %fs:(%ecx), %r13d
testq $1000, %rcx
testq $32767, %fs:0
testq %r12, %rbp
testq %rbp, sym+8(%rip)
testq sym(%rip), %rbp
tzcnt %gs:16, %ebp
tzcnt %r13w, %r13w
tzcntl -8(%r9), %esp
tzcntq sym(%rip), %rsi
tzcntw %r13w, %r13w
ucomisd 8(,%rbp,4), %xmm15
unpckhpd sym+8(%rip), %xmm8
unpckhps sym, %xmm0
unpcklpd %gs:16, %xmm7
unpcklps 128(%r12), %xmm15
verr %dx
verw 4096
wrgsbase %rax
wrmsr
xadd %sp, %sp
xaddq %r12, %rbx
xaddw %r13w, %r13w
xchg %ebp, %fs:0
xchg -129(,%rbp,2), %si
xchgl %ebp, %eax
xchgl %esp, sym
xchgq %rsp, %r15
xchgw %fs:(%r9), %cx
xor %r15, %rax
xor %r8d, 4096
xorb $0, (%ecx,%edx)
xorb $1, %bh
xorb %dl, %r8b
xorb %r8b, sym+8(%rip)
xorl %edi, %esp
xorpd %xmm0, %xmm8
xorps sym+8(%rip), %xmm1
xorq $127, %r8
xorq %fs:0, %rax
xorq %r13, sym
xorw %ax, %si
xsave %gs:16
movw %ax, %fs
mov %eax, %gs
movw %fs, %ax
movw (%rax), %es
lsl %ecx,%eax
lsl %cx,%ax
lar %ecx,%eax
lsll (%rax),%eax
fninit
fnclex
fnstsw %ax
fnstsw (%rax)
fnstsw
1:
	jrcxz 1b
	jecxz 1b
fnstcw (%rcx)
fldcw (%r9)
flds (%rax)
fldl (%rcx)
fstps (%rax)
fstpl 8(%rsp)
fildl (%rax)
monitorx
mwaitx
umonitor %rax
umonitor %r9
umwait %ecx
tpause %ecx
rdpid %rax
rdpid %r12
fxsaveq (%rax)
fxrstorq (%rdx)
xrstors (%rax)
xrstors64 (%rcx)
xsavec (%rax)
xsavec64 (%rax)
xsaves (%rax)
xsaves64 (%rcx)
movl %eax, %ds
movl %r9d, %es
subl $-3221291777, %eax
addl $-2147483649, %ebx
ljmpl *(%rax)
ljmp *(%rbx)
lcall *(%rax)
lcalll *(%rax)
flds (%rax)
fldl 4(%r9)
fsts (%rax)
fstl 4(%r9)
fstps (%rax)
fstpl 4(%r9)
fadds (%rax)
faddl 4(%r9)
fmuls (%rax)
fmull 4(%r9)
fcoms (%rax)
fcoml 4(%r9)
fcomps (%rax)
fcompl 4(%r9)
fsubs (%rax)
fsubl 4(%r9)
fsubrs (%rax)
fsubrl 4(%r9)
fdivs (%rax)
fdivl 4(%r9)
fdivrs (%rax)
fdivrl 4(%r9)
fldt (%rdx)
fstpt (%rdx)
filds (%rdx)
fildl (%rdx)
fildq (%rdx)
fists (%rdx)
fistl (%rdx)
fistps (%rdx)
fistpl (%rdx)
fistpq (%rdx)
fnsave (%rdx)
frstor (%rdx)
fldenv (%rdx)
fnstenv (%rdx)
xsaveopt (%rdx)
xsaveopt64 (%rdx)
fld1
fldl2t
fldl2e
fldpi
fldlg2
fldln2
fldz
fchs
fabs
ftst
fxam
f2xm1
fyl2x
fptan
fpatan
fxtract
fprem1
fdecstp
fincstp
fprem
fyl2xp1
fsqrt
fsincos
frndint
fscale
fsin
fcos
fxch
fucom
fucomp
fucompp
fcompp
faddp
fmulp
fsubp
fsubrp
fdivp
fdivrp
fld %st(3)
fst %st(3)
fstp %st(3)
fxch %st(3)
ffree %st(3)
fucom %st(3)
fucomp %st(3)
fcom %st(3)
fcomp %st(3)
fcomi %st(3)
fcomi %st(2), %st
fcomip %st(3)
fcomip %st(2), %st
fucomi %st(3)
fucomi %st(2), %st
fucomip %st(3)
fucomip %st(2), %st
fadd %st(1)
fadd %st(2), %st
fadd %st, %st(3)
fadd %st(0), %st(4)
faddp %st(5)
faddp %st, %st(6)
fmul %st(1)
fmul %st(2), %st
fmul %st, %st(3)
fmul %st(0), %st(4)
fmulp %st(5)
fmulp %st, %st(6)
fsub %st(1)
fsub %st(2), %st
fsub %st, %st(3)
fsub %st(0), %st(4)
fsubp %st(5)
fsubp %st, %st(6)
fsubr %st(1)
fsubr %st(2), %st
fsubr %st, %st(3)
fsubr %st(0), %st(4)
fsubrp %st(5)
fsubrp %st, %st(6)
fdiv %st(1)
fdiv %st(2), %st
fdiv %st, %st(3)
fdiv %st(0), %st(4)
fdivp %st(5)
fdivp %st, %st(6)
fdivr %st(1)
fdivr %st(2), %st
fdivr %st, %st(3)
fdivr %st(0), %st(4)
fdivrp %st(5)
fdivrp %st, %st(6)
fstcw (%rax)
fstsw %ax
fstsw (%rcx)
finit
fstenv 8(%rsp)
fsave (%rdx)
fclex
ud1 (%edx), %rdi
sha1rnds4 $3, %xmm1, %xmm2
sha1nexte %xmm1, %xmm2
sha1msg1 (%rax), %xmm2
sha1msg2 %xmm1, %xmm12
sha256rnds2 %xmm1, %xmm2
sha256rnds2 %xmm0, (%rsi), %xmm9
sha256msg1 %xmm1, %xmm2
sha256msg2 %xmm1, %xmm2
movl forms_rip(% rip), %eax
X0 = %xmm4
.set out, %rdi
Y0 = X0
movdqu (out, %rax), X0
paddd Y0, X0
movq %rax, (out)
.macro pick reg=%rax
.if \reg == %rsp
incl %eax
.else
decl %eax
.endif
.endm
pick %rsp
pick %rbx
9 :
jmp 9b
.octa 0xA54FF53A3C6EF372BB67AE856A09E667, 5
forms_rip:
.long 0
