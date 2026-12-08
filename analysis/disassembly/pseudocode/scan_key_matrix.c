/* Ghidra pseudocode. Review inferred names, types and control flow. */

void scan_key_matrix(void)

{
  undefined1 uVar1;
  char cVar2;
  byte bVar3;
  char cVar4;
  
  FUN_CODE_0b67(0x5417);
  FUN_CODE_0acc(0x541c);
  nop();
  nop();
  nop();
  nop();
  FUN_CODE_0acc(0x5420);
  nop();
  nop();
  nop();
  nop();
  FUN_CODE_b578(0,1,2);
  FUN_CODE_b578(0,2,2);
  FUN_CODE_b578(0,4,2);
  FUN_CODE_b578(0,8,2);
  DAT_EXTMEM_541b = 0;
  read_board_port(0x1b,0x54,1,1);
  DAT_EXTMEM_541b = DAT_EXTMEM_541b | 0xf;
  if (DAT_EXTMEM_541b == 0xff) {
    DAT_EXTMEM_541b = 0xff;
  }
  else {
    FUN_CODE_b1a9(0,0x96);
    cVar2 = '\0';
    DAT_EXTMEM_541a = 0;
    do {
      FUN_CODE_b578(cVar2,1,1,2);
      FUN_CODE_b578(1,2,2);
      FUN_CODE_b578(1,4,2);
      FUN_CODE_b578(1,8,2);
      if (DAT_EXTMEM_541a == 1) {
        uVar1 = 2;
LAB_CODE_4247:
        FUN_CODE_b578(0,uVar1,2);
      }
      else {
        if (DAT_EXTMEM_541a == 2) {
          uVar1 = 4;
          goto LAB_CODE_4247;
        }
        if (DAT_EXTMEM_541a == 3) {
          uVar1 = 8;
          goto LAB_CODE_4247;
        }
        if (DAT_EXTMEM_541a == 0) {
          uVar1 = 1;
          goto LAB_CODE_4247;
        }
      }
      DAT_EXTMEM_541b = 0;
      read_board_port(0x1b,0x54,1,1);
      DAT_EXTMEM_541b = ~(DAT_EXTMEM_541b | 0xf);
      FUN_CODE_0ac0(0x5420,0,0,0,DAT_EXTMEM_541b);
      FUN_CODE_0a58(0x5420);
      FUN_CODE_09b7(DAT_EXTMEM_541a * '\b',DAT_EXTMEM_541a * '\b');
      FUN_CODE_0a74(0x541c);
      FUN_CODE_0975();
      FUN_CODE_0ac0(0x541c);
      bVar3 = DAT_EXTMEM_541a + 1;
      cVar2 = DAT_EXTMEM_541a - 3;
      DAT_EXTMEM_541a = bVar3;
    } while (bVar3 < 4);
    for (DAT_EXTMEM_541a = 0; DAT_EXTMEM_541a < 10; DAT_EXTMEM_541a = DAT_EXTMEM_541a + 1) {
      FUN_CODE_0a64(CONCAT11(-3 - (((0x3f < DAT_EXTMEM_541a * '\x05') << 7) >> 7),
                             DAT_EXTMEM_541a * '\x05' - 0x40));
      FUN_CODE_0a74(0x541c);
      cVar4 = FUN_CODE_09a6();
      cVar2 = DAT_EXTMEM_5609;
      if (cVar4 == '\0') {
        uVar1 = *(undefined1 *)
                 CONCAT11(-3 - (((0x3b < DAT_EXTMEM_541a * '\x05') << 7) >> 7),
                          DAT_EXTMEM_541a * '\x05' - 0x3c);
        if (DAT_EXTMEM_5609 != BANK0_R6) {
          DAT_EXTMEM_5609 = uVar1;
          FUN_CODE_0b47(0x5417,cVar2);
          FUN_CODE_077b(uVar1);
          return;
        }
        FUN_CODE_0b47(0x5417,DAT_EXTMEM_5609);
        FUN_CODE_077b(cVar2);
        return;
      }
    }
  }
  DAT_EXTMEM_5609 = 0;
  FUN_CODE_0b47(0x5417);
  FUN_CODE_077b(0);
  return;
}

