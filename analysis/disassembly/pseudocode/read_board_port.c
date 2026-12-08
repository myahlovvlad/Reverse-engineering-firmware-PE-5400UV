/* Ghidra pseudocode. Review inferred names, types and control flow. */

char read_board_port(byte param_1)

{
  char cVar1;
  byte bVar2;
  
  cVar1 = param_1 - 6;
  if (param_1 < 6) {
    if (param_1 == 5) {
      bVar2 = DAT_EXTMEM_a002 & 0xf | DAT_EXTMEM_553a & 0xf0;
    }
    else {
      bVar2 = DAT_EXTMEM_8001;
      if (param_1 != 1) {
        bVar2 = *(byte *)CONCAT11('U' - (((0xca < param_1) << 7) >> 7),param_1 + 0x35);
      }
    }
    cVar1 = FUN_CODE_077b(bVar2);
  }
  return cVar1;
}

