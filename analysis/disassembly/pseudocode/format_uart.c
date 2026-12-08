/* Ghidra pseudocode. Review inferred names, types and control flow. */

byte format_uart(byte param_1)

{
  char cVar1;
  byte bVar2;
  byte bVar3;
  byte bVar4;
  
  FUN_CODE_0b67(0x4244);
  FUN_CODE_0b67(0x42d3,0x47,0x42,1);
  FUN_CODE_0b47(0x4244);
  FUN_CODE_0b67(0x553b);
  FUN_CODE_0b47(0x42d3);
  FUN_CODE_0b67(0x553e);
  FUN_CODE_a9c0(0x6f,0x42,1);
  cVar1 = '\0';
  FUN_CODE_0b67(0x42d3,0,0,0);
  FUN_CODE_b6ca(0x6f,0x42,cVar1 + '\x01');
  bVar2 = param_1 + 0x37;
  if ((200 < param_1) || (bVar2 = param_1, param_1 == 0)) {
    return bVar2;
  }
  bVar3 = 0;
  bVar2 = 0;
  while (bVar4 = DAT_EXTMEM_3d4a, bVar2 < (byte)-(((bVar3 < param_1) << 7) >> 7)) {
    *(undefined1 *)CONCAT11('<' - (((0x7e < DAT_EXTMEM_3d4a) << 7) >> 7),DAT_EXTMEM_3d4a + 0x81) =
         *(undefined1 *)CONCAT11((bVar2 - (((0x90 < bVar3) << 7) >> 7)) + 'B',bVar3 + 0x6f);
    bVar4 = bVar4 + 1;
    if (199 < bVar4) {
      bVar4 = 0;
    }
    if (DAT_EXTMEM_3d49 == bVar4) break;
    bVar3 = bVar3 + 1;
    DAT_EXTMEM_3d4a = bVar4;
    if (bVar3 == 0) {
      bVar2 = bVar2 + 1;
    }
  }
  bVar2 = DAT_EXTMEM_3c80;
  if ((DAT_EXTMEM_3c80 == 0) && (bVar2 = 0, DAT_EXTMEM_3d49 != DAT_EXTMEM_3d4a)) {
    SBUF = *(undefined1 *)
            CONCAT11('<' - (((0x7e < DAT_EXTMEM_3d49) << 7) >> 7),DAT_EXTMEM_3d49 + 0x81);
    bVar2 = 1;
    DAT_EXTMEM_3c80 = 1;
  }
  return bVar2;
}

