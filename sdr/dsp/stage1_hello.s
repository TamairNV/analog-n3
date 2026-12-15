// stage1_hello.s — Live CEVA-X PTCM Hello-World, Vector SIMD & Data DMA Proof (N3 Analog, GPL-3.0-or-later)
// Runs in zero-wait-state PTCM at 0x29100.
// Tests:
//   1. Writes magic 0x33564E54 ("TNV3") -> DTCM 0x7F000, build 0x00010001 -> 0x7F004
//   2. Data DMA IN:  SHARERAM 0x733B8400 -> DTCM 0x50000 (256 B)
//   3. Dual-VU SIMD: VB.vadd32 (+0x00010002) over 256 B -> DTCM 0x50100
//                    VA.vmpyxp{8op,conj} (vps0=8) of [0x50000] * conj([0x50040]) -> DTCM 0x7F100 (64 B)
//   4. Data DMA OUT #1: DTCM 0x50100 -> SHARERAM 0x733B8800 (256 B), status -> 0x7F010
//   5. Data DMA OUT #2: DTCM 0x50100 -> LK-SRAM  0x611F8000 (256 B), status -> 0x7F014
//   6. Heartbeat loop incrementing DTCM 0x7F008 forever.

S.mov #0x1B,modg

// Vector setup (VECTOR.md §1)
SC.lbf #0x1,vux
VB.vlbf #0x0F,vsatmod
VB.vlbf #0x0,vrndx
VB.vlbf #0x0,vrndv
SC.lbf #0x0C,stride0
SC.lbf #0x0,stride1
VB.vlbf #0x8,vps0
VB.vlbf #0x3,vmsn0

// 1. Magic + build ID
SC.mov #0x7F000,r5
S.mov #0x33564E54,a0
LS0.st{dw} a0,(r5)+
S.mov #0x00010001,a1
LS0.st{dw} a1,(r5)+

// 2. Data DMA IN: 0x733B8400 -> DTCM 0x50000 (256 B, ctrl 0x1C000100)
SC.mov #0x50000,r0
SC.mov #0x20,r2
SC.out{dw,cpm} r0,(r2)
SC.mov #0x733B8400,r1
SC.mov #0x1C,r2
SC.out{dw,cpm} r1,(r2)
S.mov #0x1C000100,a0
SC.mov #0x24,r1
SC.mov a0,g2
SC.out{dw,cpm} g2,(r1)

wait_in:
SC.in{dw,cpm} (r1),g1
SC.tsts{bit} g1,#0x1D,prs0
SQ.br{nt} wait_in,?prs0

SC.mov #0x7F00C,r5
LS0.st{dw} g1,(r5)

// 3a. Dual-VU SIMD VB.vadd32 (+0x00010002) on 4 x 64 B (256 B): 0x50000 -> 0x50100
SC.mov #0x40,s0
SC.mov #0x50000,r0
SC.mov #0x50100,r5
S.mov #0x00010002,a0
VB.vmova{1op} a0,vc0
VB.vfill{8op,dw} vc0,vi2[0]
S.mov #0x3,a12
SQ.mov a12,lci0
SQ.bkrep lci0,vadd_end
LS0.vlddw{8dw} (r0)+s0,vi1[0]
VB.vadd32{8op} vi1[0],vi2[0],vi4[0]
vadd_end:
LS0.vstdw{8dw} vi4[0],(r5)+s0
nop
nop

// 3b. VA.vmpyxp{8op,conj} (vps0=8 -> >>11): [0x50000] * conj([0x50040]) -> DTCM 0x7F100 (64 B)
SC.mov #0x50000,r0
SC.mov #0x50040,r1
SC.mov #0x7F100,r5
LS0.vlddw{8dw} (r0),vi1[0]
LS0.vlddw{8dw} (r1),vi2[0]
VA.vmpyxp{8op,conj} vi1[0],vi2[0],vi4[0]
LS0.vstdw{8dw} vi4[0],(r5)

// 4. Data DMA OUT #1: DTCM 0x50100 -> SHARERAM 0x733B8800 (256 B, ctrl 0x5C000100)
SC.mov #0x50100,r0
SC.mov #0x20,r2
SC.out{dw,cpm} r0,(r2)
SC.mov #0x733B8800,r1
SC.mov #0x1C,r2
SC.out{dw,cpm} r1,(r2)
S.mov #0x5C000100,a0
SC.mov #0x24,r1
SC.mov a0,g2
SC.out{dw,cpm} g2,(r1)

wait_out1:
SC.in{dw,cpm} (r1),g1
SC.tsts{bit} g1,#0x1D,prs0
SQ.br{nt} wait_out1,?prs0

SC.mov #0x7F010,r5
LS0.st{dw} g1,(r5)

// 5. Data DMA OUT #2: DTCM 0x50100 -> LK-SRAM 0x611F8000 (256 B, ctrl 0x5C000100)
SC.mov #0x50100,r0
SC.mov #0x20,r2
SC.out{dw,cpm} r0,(r2)
SC.mov #0x611F8000,r1
SC.mov #0x1C,r2
SC.out{dw,cpm} r1,(r2)
S.mov #0x5C000100,a0
SC.mov #0x24,r1
SC.mov a0,g2
SC.out{dw,cpm} g2,(r1)

wait_out2:
SC.in{dw,cpm} (r1),g1
SC.tsts{bit} g1,#0x1D,prs0
SQ.br{nt} wait_out2,?prs0

SC.mov #0x7F014,r5
LS0.st{dw} g1,(r5)

// 6. Heartbeat counter at DTCM 0x7F008
SC.mov #0x7F008,r5
S.mov #0x0,a1
hb_loop:
M0.add a1,#0x1,a1
LS0.st{dw} a1,(r5)
SQ.br{t} hb_loop
halt
