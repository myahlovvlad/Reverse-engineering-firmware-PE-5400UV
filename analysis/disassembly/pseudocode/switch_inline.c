/* Ghidra pseudocode. Review inferred names, types and control flow. */

void switch_inline(char param_1)

{
  char *pcVar1;
  undefined1 uStackX_0;
  undefined1 in_stack_000000ff;
  
  for (pcVar1 = (char *)CONCAT11(uStackX_0,in_stack_000000ff);
      (*pcVar1 != '\0' || (pcVar1[1] != '\0')); pcVar1 = pcVar1 + 3) {
    if (pcVar1[2] == param_1) goto LAB_CODE_0b8c;
  }
  pcVar1 = pcVar1 + 2;
LAB_CODE_0b8c:
                    /* WARNING: Could not recover jumptable at 0x0b96. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (**(code **)pcVar1)();
  return;
}

