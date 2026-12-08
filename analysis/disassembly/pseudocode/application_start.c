/* Ghidra pseudocode. Review inferred names, types and control flow. */

void application_start(char param_1)

{
  byte bVar1;
  char cVar2;
  
  CHPENR = 0x87;
  CHPENR = 0x59;
  bVar1 = CHPCON;
  CHPCON = bVar1 & 0xef;
  CHPENR = 0;
  FUN_CODE_b79a(0);
  FUN_CODE_b017();
  cVar2 = '\0';
  DAT_EXTMEM_5282 = 0;
  DAT_EXTMEM_5283 = 0;
  do {
    poll_key_or_cli(cVar2,0x6d,0x52,1);
    if (param_1 == '\x01') break;
    FUN_CODE_07f4(0,0x5282,1);
    bVar1 = 0x13 - (((DAT_EXTMEM_5283 < 0x88) << 7) >> 7);
    cVar2 = DAT_EXTMEM_5282 - bVar1;
  } while ((DAT_EXTMEM_5282 < bVar1) << 7 < '\0');
  FUN_CODE_b422();
  cVar2 = '\0';
  FUN_CODE_87fe(0,0);
  run_diagnostics();
  if (cVar2 == '\0') {
    FUN_CODE_b3ba();
  }
  FUN_CODE_3fff();
  FUN_CODE_b422();
  FUN_CODE_b5ca();
  main_enter();
  return;
}

