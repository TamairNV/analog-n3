// stage0_loader.s — Volatile CEVA-X Stage-0 Program-DMA loader (N3 Analog, GPL-3.0-or-later)
// Runs from external SHARERAM at 0x733B7000 (set via DSP_BOOT_ADDR 0x500D0004).
// Writes breadcrumb 0x11111111 -> DTCM 0x7F000, Program-DMAs Stage-1 kernel from
// SHARERAM 0x733B7400 -> PTCM 0x29100 (4096 B), writes breadcrumb 0x22222222 -> DTCM 0x7F004,
// then jumps into zero-wait-state PTCM 0x29100.

S.mov #0x1B,modg

// Breadcrumb 1: external fetch alive
SC.mov #0x7F000,r5
S.mov #0x11111111,a0
LS0.st{dw} a0,(r5)

// Program DMA: cpm 0x08 = src (0x733B7400), cpm 0x0C = dst (0x29100), cpm 0x10 = len (0x1000)
SC.mov #0x733B7400,r1
SC.mov #0x08,r2
SC.out{dw,cpm} r1,(r2)

SC.mov #0x29100,r0
SC.mov #0x0C,r2
SC.out{dw,cpm} r0,(r2)

S.mov #0x00001000,a0
SC.mov #0x10,r1
SC.mov a0,g2
SC.out{dw,cpm} g2,(r1)

// Poll cpm 0x10 bit 29 (busy) until 0
wait_pdma:
SC.in{dw,cpm} (r1),g1
SC.tsts{bit} g1,#0x1D,prs0
SQ.br{nt} wait_pdma,?prs0

// Breadcrumb 2: Program DMA finished
SC.mov #0x7F004,r5
S.mov #0x22222222,a0
LS0.st{dw} a0,(r5)

// Jump into zero-wait-state PTCM 0x29100
SQ.br{t} 0x29100
halt
