/* Ghidra pseudocode. Review inferred names, types and control flow. */

undefined1 serial_isr(undefined1 param_1)

{
  char cVar1;
  byte bVar2;
  
  cVar1 = RI;
  if (cVar1 != '\0') {
    DAT_EXTMEM_3c7e = SBUF;
    RI = 0;
    DAT_EXTMEM_3c7f = DAT_EXTMEM_3db0 + 1;
    if (99 < DAT_EXTMEM_3c7f) {
      DAT_EXTMEM_3c7f = 0;
    }
    bVar2 = DAT_EXTMEM_3c7f;
    if (DAT_EXTMEM_3c7f == DAT_EXTMEM_3daf) {
      return param_1;
    }
    *(undefined1 *)CONCAT11('=' - (((0xb4 < DAT_EXTMEM_3db0) << 7) >> 7),DAT_EXTMEM_3db0 + 0x4b) =
         DAT_EXTMEM_3c7e;
    DAT_EXTMEM_3db0 = bVar2;
  }
  cVar1 = TI;
  if (cVar1 != '\0') {
    TI = 0;
    DAT_EXTMEM_3c7f = DAT_EXTMEM_3d49 + 1;
    if (199 < DAT_EXTMEM_3c7f) {
      DAT_EXTMEM_3c7f = 0;
    }
    DAT_EXTMEM_3d49 = DAT_EXTMEM_3c7f;
    if (DAT_EXTMEM_3c7f == BANK3_R6) {
      DAT_EXTMEM_3c80 = 0;
    }
    else {
      SBUF = *(undefined1 *)
              CONCAT11('<' - (((0x7e < DAT_EXTMEM_3c7f) << 7) >> 7),DAT_EXTMEM_3c7f + 0x81);
    }
  }
  return param_1;
}

