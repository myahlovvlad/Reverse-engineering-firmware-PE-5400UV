/* Ghidra pseudocode. Review inferred names, types and control flow. */

undefined1 timer0_isr(undefined1 param_1)

{
  bool bVar1;
  
  DAT_EXTMEM_559b = DAT_EXTMEM_559b + 1;
  bVar1 = DAT_EXTMEM_559b < 0x48;
  if (!bVar1) {
    DAT_EXTMEM_559b = 0;
    DAT_EXTMEM_5599 = DAT_EXTMEM_5599 + 1;
    bVar1 = DAT_EXTMEM_5599 < 5U - ((bVar1 << 7) >> 7);
    if (!bVar1) {
      DAT_EXTMEM_5599 = 0;
      DAT_EXTMEM_559a = DAT_EXTMEM_559a + 1;
      if (10U - ((bVar1 << 7) >> 7) <= DAT_EXTMEM_559a) {
        DAT_EXTMEM_559a = 0;
        DAT_EXTMEM_559c = DAT_EXTMEM_559c + '\x01';
      }
    }
  }
  return param_1;
}

