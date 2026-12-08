/* Ghidra pseudocode. Review inferred names, types and control flow. */

void poll_key_or_cli(char param_1,byte param_2)

{
  undefined1 uVar1;
  char cVar2;
  byte bVar3;
  
  FUN_CODE_0b67(0x5122);
  scan_key_matrix(0x29,0x51,1);
  if (param_2 == 1) {
    FUN_CODE_b875();
    uVar1 = DAT_EXTMEM_5129;
    FUN_CODE_0b47(0x5122,DAT_EXTMEM_5129);
    FUN_CODE_077b(uVar1);
    return;
  }
  read_cli_line(0x29,0x51,1);
  if (param_2 != 1) {
    return;
  }
  FUN_CODE_b6ca(0x29,0x51,1);
  if (param_2 == 0 && param_1 == '\0') {
    uVar1 = 0x11;
    param_2 = 0;
  }
  else {
    FUN_CODE_0b47(0x5122);
    FUN_CODE_0b67(0x50d9);
    parse_cli(0x29,0x51,1);
    param_2 = param_2 ^ 1;
    if (param_2 == 0) {
      FUN_CODE_0b47(0x5122);
      cVar2 = FUN_CODE_0702();
      if (cVar2 == '(') {
        format_uart(0x13,0xf5,0xff);
        DAT_EXTMEM_5125 = 0;
        do {
          for (DAT_EXTMEM_5126 = 0; DAT_EXTMEM_5126 < 0x80; DAT_EXTMEM_5126 = DAT_EXTMEM_5126 + 1) {
            lcd_buffer_byte(0x28,0x51,1,DAT_EXTMEM_5126,DAT_EXTMEM_5125);
            DAT_EXTMEM_4247 = DAT_EXTMEM_5128;
            format_uart(0x5e,0xf5,0xff);
          }
          bVar3 = DAT_EXTMEM_5125 + 1;
          param_2 = DAT_EXTMEM_5125 - 7;
          DAT_EXTMEM_5125 = bVar3;
        } while ((bVar3 < 8) << 7 < '\0');
        uVar1 = 0x67;
      }
      else {
        FUN_CODE_0b47(0x5122);
        cVar2 = FUN_CODE_0702();
        if (cVar2 == '\'') {
          FUN_CODE_b1a9(0xb,0xb8);
          FUN_CODE_b422();
          FUN_CODE_0b67(0x3f55,0x6a,0xf5,0xff);
          FUN_CODE_6490(0,10,3);
          FUN_CODE_b443();
          return;
        }
        FUN_CODE_0b47(0x5122);
        cVar2 = FUN_CODE_0702();
        if (cVar2 == ')') {
          format_uart(0x76,0xf5,0xff);
          DAT_EXTMEM_5127 = 0;
          while( true ) {
            param_2 = DAT_EXTMEM_5127 - 0x1f;
            if (0x1e < DAT_EXTMEM_5127) break;
            FUN_CODE_0b70(CONCAT11(-0xb - (((0x4f < DAT_EXTMEM_5127 * '\x04') << 7) >> 7),
                                   DAT_EXTMEM_5127 * '\x04' + 0xb0));
            FUN_CODE_0b67(0x4247);
            format_uart(0x86,0xf5,0xff);
            DAT_EXTMEM_5127 = DAT_EXTMEM_5127 + 1;
          }
          uVar1 = 0x8c;
        }
        else {
          FUN_CODE_0b47(0x5122);
          cVar2 = FUN_CODE_0702();
          if (cVar2 != '*') {
            return;
          }
          param_2 = format_uart(0x90,0xf5,0xff);
          uVar1 = 0x8c;
        }
      }
    }
    else {
      uVar1 = 0x9c;
    }
  }
  format_uart(param_2,uVar1,0xf5,0xff);
  return;
}

