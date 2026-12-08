/* Ghidra pseudocode. Review inferred names, types and control flow. */

void main_enter(char param_1)

{
  byte bVar1;
  char cVar2;
  
  FUN_CODE_adcf();
  FUN_CODE_b6b5();
  if (DAT_EXTMEM_3459 == 2) {
    FUN_CODE_aa53();
    bVar1 = DAT_EXTMEM_3459 + 1;
    cVar2 = DAT_EXTMEM_3459 - 3;
    DAT_EXTMEM_3459 = bVar1;
    if (3 < bVar1) {
      cVar2 = '\0';
      DAT_EXTMEM_3459 = 0;
    }
    FUN_CODE_9a17(cVar2);
  }
  if (DAT_EXTMEM_3459 == 3) {
    FUN_CODE_a84a();
    bVar1 = DAT_EXTMEM_3459 + 1;
    cVar2 = DAT_EXTMEM_3459 - 3;
    DAT_EXTMEM_3459 = bVar1;
    if (3 < bVar1) {
      cVar2 = '\0';
      DAT_EXTMEM_3459 = 0;
    }
    FUN_CODE_8fe9(cVar2);
    FUN_CODE_9a17();
  }
  while( true ) {
    poll_key_or_cli(0xa4,0x47,1);
    if (param_1 == '\x01') break;
    FUN_CODE_31db();
  }
                    /* WARNING: Subroutine does not return */
  switch_inline(DAT_EXTMEM_47a4);
}

