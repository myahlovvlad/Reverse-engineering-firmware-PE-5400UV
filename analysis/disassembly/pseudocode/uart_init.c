/* Ghidra pseudocode. Review inferred names, types and control flow. */

byte uart_init(void)

{
  byte bVar1;
  byte bVar2;
  
  FUN_CODE_0e2c(0x4b,0x3d,1,0,0,0x66);
  FUN_CODE_0e2c(0x81,0x3c,1,0,0,0xca);
  FUN_CODE_0e2c(0x5f,0x3c,1,0,0,0x1f);
  DAT_EXTMEM_3c80 = 0;
  SCON = 0x50;
  bVar1 = TMOD;
  bVar2 = bVar1 & 0xf | 0x20;
  TMOD = bVar2;
  bVar1 = PCON;
  PCON = bVar1 | 0x80;
  TH1 = 0xff;
  bVar1 = IE;
  IE = bVar1 | 0x90;
  TR1 = 1;
  return bVar2;
}

