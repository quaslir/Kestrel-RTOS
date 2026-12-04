#ifndef KESTREL_RV32_FRAME_H
#define KESTREL_RV32_FRAME_H

#define FRAME_WORDS 32
#define FRAME_BYTES (FRAME_WORDS * 4)

#define FRAME_MEPC    0
#define FRAME_RA      1
#define FRAME_MSTATUS 2
#define FRAME_A0      10

#define MSTATUS_MIE  (1u << 3)
#define MSTATUS_MPIE (1u << 7)
#define MIE_MTIE     (1u << 7)
#define MIE_MEIE     (1u << 11)

#define MCAUSE_IRQ     0x80000000u
#define MCAUSE_ECALL_M 11u
#define MCAUSE_MTI     (MCAUSE_IRQ | 7u)
#define MCAUSE_MEI     (MCAUSE_IRQ | 11u)

#endif
