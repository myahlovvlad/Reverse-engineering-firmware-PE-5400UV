/* Ghidra pseudocode. Review inferred names, types and control flow. */

void run_diagnostics(char param_1)

{
  byte bVar1;
  byte bVar2;
  char cVar3;
  
  DAT_EXTMEM_5209 = '\x01';
  cVar3 = '\0';
  DAT_EXTMEM_520a = 0;
  do {
    FUN_CODE_786d(cVar3);
    if (param_1 == '\0') {
      DAT_EXTMEM_5209 = param_1;
      *(undefined1 *)CONCAT11('T' - (((0x2f < DAT_EXTMEM_520a) << 7) >> 7),DAT_EXTMEM_520a - 0x30) =
           1;
      FUN_CODE_5636();
      FUN_CODE_b3ba();
      do {
        poll_key_or_cli(0xd,0x52,1);
      } while (param_1 == '\0');
    }
    else {
      *(undefined1 *)CONCAT11('T' - (((0x2f < DAT_EXTMEM_520a) << 7) >> 7),DAT_EXTMEM_520a - 0x30) =
           2;
    }
    FUN_CODE_aa0a();
    cVar3 = '\0';
    DAT_EXTMEM_520b = 0;
    DAT_EXTMEM_520c = 0;
    do {
      poll_key_or_cli(cVar3,0xd,0x52,1);
      FUN_CODE_07f4(0,0x520b,1);
      bVar2 = DAT_EXTMEM_520a;
      bVar1 = 3 - (((DAT_EXTMEM_520c < 0xe8) << 7) >> 7);
      cVar3 = DAT_EXTMEM_520b - bVar1;
    } while ((DAT_EXTMEM_520b < bVar1) << 7 < '\0');
    DAT_EXTMEM_520a = DAT_EXTMEM_520a + 1;
    cVar3 = bVar2 - 7;
  } while ((DAT_EXTMEM_520a < 8) << 7 < '\0');
  return;
}

