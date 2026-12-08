// Seed the verified vectors and export the MCS-51 listing.
// @category Firmware

import java.io.BufferedWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HexFormat;
import java.util.List;
import java.util.Map;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.ArrayDataType;
import ghidra.program.model.data.ByteDataType;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;

public class PE5400Listing extends GhidraScript {
    // Unused vector slots contain ordinary application code.
    private static final int[] VECTORS = {0x0000, 0x000b, 0x0023};
    private static final int[] ENTRY = {0x8e4d, 0xae49, 0x8893};
    private static final String[] NAMES = {"reset_startup", "timer0_isr", "serial_isr"};
    private static final int[] SWITCH_CALLS = {0x2298, 0x5555, 0x5f8a, 0x609b, 0x65c2, 0x66c0};
    private static final Map<Integer, String> ROUTINES = Map.ofEntries(
        Map.entry(0x0b7c, "switch_inline"), Map.entry(0x4194, "scan_key_matrix"),
        Map.entry(0x4321, "poll_key_or_cli"), Map.entry(0x4d28, "parse_cli"),
        Map.entry(0x5501, "main_enter"), Map.entry(0x5765, "read_cli_line"),
        Map.entry(0x76d9, "format_uart"), Map.entry(0x9391, "run_diagnostics"),
        Map.entry(0x9e0e, "application_start"), Map.entry(0xaa9c, "uart_init"),
        Map.entry(0xb0ea, "read_board_port"), Map.entry(0xb201, "init_board_ports"),
        Map.entry(0xb595, "lcd_buffer_byte"));
    private static final Map<Integer, String> SFR = Map.ofEntries(
        Map.entry(0x84, "P40AL"), Map.entry(0x85, "P40AH"), Map.entry(0x86, "P0UPR"),
        Map.entry(0x8e, "AUXR"), Map.entry(0x8f, "WDTC"),
        Map.entry(0x94, "P41AL"), Map.entry(0x95, "P41AH"),
        Map.entry(0xac, "P42AL"), Map.entry(0xad, "P42AH"), Map.entry(0xae, "P2ECON"),
        Map.entry(0xb4, "P43AL"), Map.entry(0xb5, "P43AH"), Map.entry(0xbf, "CHPCON"),
        Map.entry(0xc0, "XICON"), Map.entry(0xc2, "P4CONA"), Map.entry(0xc3, "P4CONB"),
        Map.entry(0xc4, "SFRAL"), Map.entry(0xc5, "SFRAH"), Map.entry(0xc6, "SFRFD"),
        Map.entry(0xc7, "SFRCN"), Map.entry(0xd8, "P4"), Map.entry(0xf6, "CHPENR"));

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        switch (args[0]) {
            case "seed" -> seed(Path.of(args[1]));
            case "export" -> export(Path.of(args[1]));
            default -> throw new IllegalArgumentException("Expected seed or export");
        }
    }

    private void seed(Path dynamicEntries) throws Exception {
        var sfrSpace = currentProgram.getAddressFactory().getAddressSpace("SFR");
        for (var register : SFR.entrySet()) {
            createLabel(sfrSpace.getAddress(register.getKey()), register.getValue(), true);
        }
        markData(0xf43f, 0xf511, "cli_command_strings");
        markData(0xf5b0, 0xf62c, "cli_command_table");
        markData(0xfdc0, 0xfdf2, "key_matrix_codes");
        var switchTargets = new java.util.ArrayList<Integer>();
        for (int call : SWITCH_CALLS) {
            switchTargets.addAll(markSwitch(call));
        }
        for (int target : switchTargets) {
            disassemble(toAddr(target));
        }
        for (int index = 0; index < VECTORS.length; index++) {
            Address vector = toAddr(VECTORS[index]);
            Address address = toAddr(ENTRY[index]);
            byte[] bytes = getBytes(vector, 3);
            int target = Byte.toUnsignedInt(bytes[1]) * 256 + Byte.toUnsignedInt(bytes[2]);
            if (bytes[0] != 2 || target != ENTRY[index]) {
                throw new IllegalStateException("Unexpected vector at " + vector);
            }
            disassemble(vector);
            if (index != 0) {
                addEntryPoint(vector);
            }
            disassemble(address);
            nameFunction(address, NAMES[index]);
        }
        for (var routine : ROUTINES.entrySet()) {
            Address address = toAddr(routine.getKey());
            disassemble(address);
            nameFunction(address, routine.getValue());
        }
        if (Files.exists(dynamicEntries)) {
            for (String line : Files.readAllLines(dynamicEntries)) {
                monitor.checkCancelled();
                Address address = toAddr(Long.parseLong(line, 16));
                if (getInstructionContaining(address) == null
                        && currentProgram.getListing().getDefinedDataContaining(address) == null) {
                    disassemble(address);
                }
            }
        }
        println("PE5400_SEED_OK");
    }

    private List<Integer> markSwitch(int call) throws Exception {
        byte[] opcode = getBytes(toAddr(call), 3);
        if (opcode[0] != 0x12 || opcode[1] != 0x0b || opcode[2] != 0x7c) {
            throw new IllegalStateException("Unexpected switch dispatcher at " + toAddr(call));
        }
        int start = call + 3;
        int cursor = start;
        var targets = new java.util.ArrayList<Integer>();
        while (readWord(cursor) != 0) {
            targets.add(readWord(cursor));
            cursor += 3;
        }
        targets.add(readWord(cursor + 2));
        markData(start, cursor + 4, String.format("switch_table_%04X", call));
        return targets;
    }

    private int readWord(int address) throws Exception {
        byte[] bytes = getBytes(toAddr(address), 2);
        return Byte.toUnsignedInt(bytes[0]) * 256 + Byte.toUnsignedInt(bytes[1]);
    }

    private void markData(int start, int end, String label) throws Exception {
        Address address = toAddr(start);
        createData(address, new ArrayDataType(ByteDataType.dataType, end - start, 1));
        createLabel(address, label, true);
    }

    private void nameFunction(Address address, String name) throws Exception {
        Function function = getFunctionAt(address);
        if (function == null) {
            function = createFunction(address, name);
        }
        if (function != null && !function.getName().equals(name)) {
            function.setName(name, SourceType.USER_DEFINED);
        }
    }

    private void export(Path output) throws Exception {
        Files.createDirectories(output);
        HexFormat hex = HexFormat.ofDelimiter(" ").withUpperCase();
        var listing = currentProgram.getListing();
        try (BufferedWriter asm = Files.newBufferedWriter(output.resolve("firmware.asm"));
             BufferedWriter csv = Files.newBufferedWriter(output.resolve("instructions.csv"));
             BufferedWriter xrefs = Files.newBufferedWriter(output.resolve("cross_references.csv"))) {
            asm.write("; PE-5400UV 3.17.0, MCS-51 CODE at 0000h. Gaps require classification.\n");
            csv.write("address,bytes,mnemonic,listing\n");
            xrefs.write("source,target,type\n");
            for (Instruction instruction : listing.getInstructions(true)) {
                monitor.checkCancelled();
                Address address = instruction.getAddress();
                String bytes = hex.formatHex(instruction.getBytes());
                String text = instruction.toString();
                Function function = getFunctionAt(address);
                if (function != null) {
                    asm.write(String.format("%n%s:%n", function.getName()));
                }
                asm.write(String.format("%04X  %-8s  %s%n", address.getOffset(), bytes, text));
                csv.write(String.format("%04X,%s,%s,\"%s\"\n", address.getOffset(), bytes,
                    instruction.getMnemonicString(), text.replace("\"", "\"\"")));
                for (var reference : instruction.getReferencesFrom()) {
                    xrefs.write(String.format("%04X,%s,%s\n", address.getOffset(),
                        reference.getToAddress().toString(true), reference.getReferenceType()));
                }
            }
        }
        try (BufferedWriter index = Files.newBufferedWriter(output.resolve("functions.csv"))) {
            index.write("address,name,body_bytes\n");
            for (Function function : listing.getFunctions(true)) {
                index.write(String.format("%04X,%s,%d\n", function.getEntryPoint().getOffset(),
                    function.getName(), function.getBody().getNumAddresses()));
            }
        }
        var decompiler = new DecompInterface();
        try {
            if (!decompiler.openProgram(currentProgram)) {
                throw new IllegalStateException("Ghidra decompiler unavailable");
            }
            Path pseudo = Files.createDirectories(output.resolve("pseudocode"));
            var entries = new java.util.TreeMap<Integer, String>(ROUTINES);
            for (int index = 0; index < ENTRY.length; index++) {
                entries.put(ENTRY[index], NAMES[index]);
            }
            for (var entry : entries.entrySet()) {
                Function function = getFunctionAt(toAddr(entry.getKey()));
                if (function != null) {
                    var result = decompiler.decompileFunction(function, 60, monitor);
                    if (result.decompileCompleted()) {
                        Files.writeString(pseudo.resolve(entry.getValue() + ".c"),
                            "/* Ghidra pseudocode. Review inferred names, types and control flow. */\n"
                            + result.getDecompiledFunction().getC());
                    } else {
                        printerr("Decompilation failed: " + entry.getValue());
                    }
                }
            }
        } finally {
            decompiler.dispose();
        }
        println("PE5400_LISTING_OK");
    }
}
