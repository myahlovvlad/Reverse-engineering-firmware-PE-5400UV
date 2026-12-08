/* Ghidra pseudocode. Review inferred names, types and control flow. */

char parse_cli(byte param_1,char param_2,byte param_3)

{
  undefined1 uVar1;
  undefined1 uVar2;
  undefined1 uVar3;
  undefined1 uVar4;
  undefined1 uVar5;
  char cVar6;
  byte bVar7;
  byte bVar8;
  
  FUN_CODE_0b67(0x50d6);
  FUN_CODE_b6ca();
  DAT_EXTMEM_50fc = param_3;
  if (0x1d < param_3) {
    return param_3 - 0x1e;
  }
  FUN_CODE_0b47(param_3 - 0x1e,0x50d6);
  FUN_CODE_a4d2();
  if (param_3 == 0) {
    return '\0';
  }
  DAT_EXTMEM_50fb = 0;
  do {
    if (0x1d < DAT_EXTMEM_50fb) {
LAB_CODE_4da7:
      if (0x1d < DAT_EXTMEM_50fb) {
        return DAT_EXTMEM_50fb - 0x1e;
      }
      DAT_EXTMEM_50fa = 0;
      while( true ) {
        if (0x1e < DAT_EXTMEM_50fa) {
          return DAT_EXTMEM_50fa - 0x1f;
        }
        bVar8 = DAT_EXTMEM_50fa;
        FUN_CODE_0b70(CONCAT11(-0xb - (((0x4f < DAT_EXTMEM_50fa * '\x04') << 7) >> 7),
                               DAT_EXTMEM_50fa * '\x04' + 0xb0));
        FUN_CODE_0d26(0xdc,0x50,1);
        if (bVar8 == 0) break;
        DAT_EXTMEM_50fa = DAT_EXTMEM_50fa + 1;
      }
      uVar5 = *(undefined1 *)
               CONCAT11(-0xb - (((0x4c < DAT_EXTMEM_50fa * '\x04') << 7) >> 7),
                        DAT_EXTMEM_50fa * '\x04' + 0xb3);
      FUN_CODE_0b47(0x50d9,uVar5);
      FUN_CODE_077b(uVar5);
      if (DAT_EXTMEM_50fc <= DAT_EXTMEM_50fb) {
        FUN_CODE_0b47(DAT_EXTMEM_50fb - DAT_EXTMEM_50fc,0x50d9,0,0,0x14);
        cVar6 = FUN_CODE_0e2c(param_1 + 1,param_2 - (((0xfe < param_1) << 7) >> 7));
        return cVar6;
      }
      if (0x13 < DAT_EXTMEM_50fc - DAT_EXTMEM_50fb) {
        return (DAT_EXTMEM_50fc - DAT_EXTMEM_50fb) - 0x14;
      }
      cVar6 = 0xfe < DAT_EXTMEM_50fb;
      bVar7 = DAT_EXTMEM_50fb + 1;
      FUN_CODE_0b47(0x50d6,cVar6,bVar7);
      uVar3 = BANK0_R3;
      uVar2 = BANK0_R2;
      uVar5 = BANK0_R1;
      bVar8 = param_1 + bVar7;
      param_2 = param_2 + (cVar6 - ((CARRY1(param_1,bVar7) << 7) >> 7));
      FUN_CODE_0b47(0x50d9,bVar8,param_2);
      uVar4 = BANK0_R3;
      uVar1 = BANK0_R1;
      BANK0_R1 = uVar5;
      BANK0_R2 = uVar2;
      BANK0_R3 = uVar3;
      cVar6 = FUN_CODE_06dc(uVar1,bVar8 + 1,param_2 - (((0xfe < bVar8) << 7) >> 7),uVar4,0,0x14);
      return cVar6;
    }
    bVar7 = DAT_EXTMEM_50fb;
    FUN_CODE_0b47(DAT_EXTMEM_50fb - 0x1e,0x50d6);
    bVar8 = DAT_EXTMEM_50fb;
    uVar5 = FUN_CODE_071b(DAT_EXTMEM_50fb);
    *(undefined1 *)CONCAT11('P' - (((0x23 < bVar8) << 7) >> 7),bVar8 - 0x24) = uVar5;
    cVar6 = *(char *)CONCAT11('P' - (((0x23 < bVar7) << 7) >> 7),bVar7 - 0x24);
    if ((cVar6 == ' ') || (cVar6 == '\0')) {
      *(undefined1 *)CONCAT11('P' - (((0x23 < DAT_EXTMEM_50fb) << 7) >> 7),DAT_EXTMEM_50fb - 0x24) =
           0;
      goto LAB_CODE_4da7;
    }
    DAT_EXTMEM_50fb = DAT_EXTMEM_50fb + 1;
  } while( true );
}

