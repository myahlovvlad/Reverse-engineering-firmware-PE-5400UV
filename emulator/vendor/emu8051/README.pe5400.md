# emu8051

The C core, opcode handlers, disassembler and header are from Jari Komppa's emu8051, commit `5dc681275151c4a5d7b85ec9ff4ceb1b25abd5a8`, under the MIT license.

Local changes:

- Stack push and pop use indirectly addressed IRAM above `0x7F`.
- The elapsed cycle count accounts for the opcode handlers returning extra cycles. A tick reports an executed instruction only when an opcode runs.
- Timer 1 keeps its overflow flag when the upstream bit-level transmitter is idle. The board adapter supplies the UART mode used by this firmware.
- `MOV direct,@Ri` (opcodes 86h and 87h) reads indirect IRAM and writes the direct destination. The W78 probe exercises this instruction with a read from the F-RAM settings record.

The implementation is used for the paths covered by the PE-5400UV verification. Timer 2, Winbond ISP/LDROM, watchdog and complete interrupt and clock behavior are outside that coverage.
