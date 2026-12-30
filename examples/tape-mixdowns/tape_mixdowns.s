/* tape mixdowns: the stubs. Each place is an 8-byte jump that lands here with the registers as the firmware left them.
 *   0x8fcaf6ee  the builder of a tape's folder, before its first file: the load of an address into R1. R7 is the folder's
 *               node, R4 the tape's number from 1; R4 to R7 are kept by the C function. R0 is the node too.
 *   0x8fcbbacc, 0x8d4efb28, 0x8d4efbf0  the entries of three functions: a frame, the saved registers and a register copy,
 *               done here before the firmware goes on.
 *   0x8d502200, 0x8d50235c, 0x8d5023d0  the album's three writes and reads: what stood there, the call to ours, and on.
 *   0x8d502080  the load of six minutes into R1. */
.section .text
.align 2
.global mixdowns_builder
.type mixdowns_builder, STT_FUNC
mixdowns_builder:
    R0 = R7;
    R1 = R4;
    CALL mixdowns_add;
    R0 = R7;
    R1.H = 0x8490;
    R1.L = 0xfca8;
    P2.H = 0x8fca;
    P2.L = 0xf6f6;
    JUMP (P2);
.size mixdowns_builder, .-mixdowns_builder

.global mixdowns_search
.type mixdowns_search, STT_FUNC
mixdowns_search:
    LINK 0;
    [--SP] = (R7:6);
    SP += -0xc;
    R7 = R1;
    R6 = R0;
    CALL mixdowns_find;
    CC = R0 == 0;
    IF CC JUMP .Lnot_ours;
    SP += 0xc;
    (R7:6) = [SP++];
    UNLINK;
    RTS;
.Lnot_ours:
    R1 = R7;
    R0 = R6;
    SP += 0xc;
    (R7:6) = [SP++];
    UNLINK;
    LINK 0;
    [--SP] = (R7:5);
    R7 = R1;
    P2.H = 0x8fcb;
    P2.L = 0xbad4;
    JUMP (P2);
.size mixdowns_search, .-mixdowns_search

.macro STOCK name, high, low
.global \name
.type \name, STT_FUNC
\name:
    LINK 0x34;
    [--SP] = (R7:4);
    R6 = FP;
    P2.H = \high;
    P2.L = \low;
    JUMP (P2);
.size \name, .-\name
.endm
STOCK mixdowns_stock_a, 0x8d4e, 0xfb30
STOCK mixdowns_stock_b, 0x8d4e, 0xfbf8

.global mixdowns_take_end
.type mixdowns_take_end, STT_FUNC
mixdowns_take_end:
    P1 = P0 + (P1 << 1);
    [SP + 0xc] = P1;
    CALL mixdowns_write;
    P2.H = 0x8d50;
    P2.L = 0x2208;
    JUMP (P2);
.size mixdowns_take_end, .-mixdowns_take_end

.global mixdowns_take
.type mixdowns_take, STT_FUNC
mixdowns_take:
    P2.H = 0x849c;
    P2.L = 0x14e0;
    R0 = [P2];
    CALL mixdowns_write_whole;
    P2.H = 0x8d50;
    P2.L = 0x2368;
    JUMP (P2);
.size mixdowns_take, .-mixdowns_take

.global mixdowns_play
.type mixdowns_play, STT_FUNC
mixdowns_play:
    P1 = P5 + (P1 << 1);
    [SP + 0xc] = P1;
    CALL mixdowns_read_whole;
    P2.H = 0x8d50;
    P2.L = 0x23d8;
    JUMP (P2);
.size mixdowns_play, .-mixdowns_play

/* On the sound's thread. R0 the place, R3 what the recorder does (1 plays): both kept; P1 and P2 are free there. */
.global mixdowns_limit
.type mixdowns_limit, STT_FUNC
mixdowns_limit:
    P1.H = mixdowns_limits;
    P1.L = mixdowns_limits;
    R1 = [P1 + 8];
    CC = R3 == 1;
    IF CC JUMP .Lplays;
    P2.H = 0x8402;
    P2.L = 0x1c5c;
    R1 = B[P2] (Z);
    P2 = R1;
    P1 = P1 + (P2 << 2);
    R1 = [P1];
.Lplays:
    P2.H = 0x8d50;
    P2.L = 0x2088;
    JUMP (P2);
.size mixdowns_limit, .-mixdowns_limit
