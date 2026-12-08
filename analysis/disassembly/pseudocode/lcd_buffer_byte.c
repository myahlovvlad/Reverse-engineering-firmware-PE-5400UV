/* Ghidra pseudocode. Review inferred names, types and control flow. */

void lcd_buffer_byte(byte param_1,undefined1 param_2)

{
  undefined2 uVar1;
  
  uVar1 = 0x385f;
  FUN_CODE_0b3b(param_2,0x80);
  FUN_CODE_077b(*(undefined1 *)
                 CONCAT11((char)((ushort)uVar1 >> 8) - ((CARRY1((byte)uVar1,param_1) << 7) >> 7),
                          (byte)uVar1 + param_1));
  return;
}

