/* Ghidra pseudocode. Review inferred names, types and control flow. */

void read_cli_line(void)

{
  byte bVar1;
  char cVar2;
  byte bVar3;
  
  FUN_CODE_0b67(0x5254);
  if (DAT_EXTMEM_3daf == BANK0_R7) {
    return;
  }
  DAT_EXTMEM_5257 = DAT_EXTMEM_3daf;
  do {
    DAT_EXTMEM_526c = 0;
    do {
      bVar1 = DAT_EXTMEM_5257;
      bVar3 = DAT_EXTMEM_3c7d;
      if (DAT_EXTMEM_3daf == DAT_EXTMEM_3db0) {
        FUN_CODE_76c4();
        return;
      }
      *(undefined1 *)CONCAT11('<' - (((0xa0 < DAT_EXTMEM_3c7d) << 7) >> 7),DAT_EXTMEM_3c7d + 0x5f) =
           *(undefined1 *)
            CONCAT11('=' - (((0xb4 < DAT_EXTMEM_5257) << 7) >> 7),DAT_EXTMEM_5257 + 0x4b);
      *(undefined1 *)CONCAT11('R' - (((0xa7 < DAT_EXTMEM_526c) << 7) >> 7),DAT_EXTMEM_526c + 0x58) =
           *(undefined1 *)CONCAT11('=' - (((0xb4 < bVar1) << 7) >> 7),bVar1 + 0x4b);
      bVar1 = DAT_EXTMEM_526c + 1;
      if (*(char *)CONCAT11('R' - (((0xa8 < bVar1) << 7) >> 7),DAT_EXTMEM_526c + 0x58) == '\r') {
        cVar2 = DAT_EXTMEM_526c + 0x59;
        DAT_EXTMEM_526c = bVar1;
        *(undefined1 *)CONCAT11('R' - (((0xa7 < bVar1) << 7) >> 7),cVar2) = 10;
        bVar1 = DAT_EXTMEM_526c + 1;
      }
      DAT_EXTMEM_526c = bVar1;
      DAT_EXTMEM_5257 = DAT_EXTMEM_5257 + 1;
      if (99 < DAT_EXTMEM_5257) {
        DAT_EXTMEM_5257 = 0;
      }
      DAT_EXTMEM_3daf = DAT_EXTMEM_5257;
      if (*(char *)CONCAT11('<' - (((0xa0 < bVar3) << 7) >> 7),bVar3 + 0x5f) == '\r') {
        FUN_CODE_76c4();
        *(undefined1 *)CONCAT11('<' - (((0xa0 < DAT_EXTMEM_3c7d) << 7) >> 7),DAT_EXTMEM_3c7d + 0x5f)
             = 0;
        FUN_CODE_0b47(0x5254);
        FUN_CODE_06dc(BANK0_R1,0x5f,0x3c,1,BANK0_R2,BANK0_R3,0,0x1e);
        FUN_CODE_0e2c(0x5f,0x3c,1,0,0,0x1f);
        return;
      }
      bVar3 = DAT_EXTMEM_3c7d + 1;
      cVar2 = DAT_EXTMEM_3c7d - 0x1d;
      DAT_EXTMEM_3c7d = bVar3;
      if (0x1d < bVar3) {
        FUN_CODE_0e2c(cVar2,0x5f,0x3c,1,0,0,0x1f);
      }
    } while (DAT_EXTMEM_526c < 0x13);
    FUN_CODE_76ca();
  } while( true );
}

