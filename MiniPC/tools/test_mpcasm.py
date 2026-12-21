import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
sys.dont_write_bytecode = True

from mpcasm import AsmError, assemble, listing


ADD = """MOVI R0, 5
MOVI R1,3
ADD R0,R1
STORE R0,[10h]
LOAD R2,[10h]
OUT R2
HALT
"""
ADD_BYTES = bytes.fromhex("010005 010103 020001 050010 040210 070200 FF0000")


class AssemblerTests(unittest.TestCase):
    def test_subroutine(self):
        source = """MOVI R0, 3
CALL subroutine
OUT R0
HALT
subroutine: PUSH R1
MOVI R1, 1
ADD R0, R1
POP R1
RET
"""
        self.assertEqual(
            assemble(source),
            bytes.fromhex("010003 0A0400 070000 FF0000 080100 010101 020001 090100 0B0000"),
        )
        self.assertEqual(listing(source)[1], "01: 0A 04 00  CALL subroutine")

    def test_call_numeric_target(self):
        self.assertEqual(assemble("call 2"), bytes.fromhex("0A0200"))

    def test_stack_errors(self):
        cases = [
            ("RET R0", "RET expects 0 operand(s)"),
            ("PUSH", "PUSH expects 1 operand(s)"),
            ("PUSH 5", "invalid register '5'"),
            ("CALL [3]", "invalid number '[3]'"),
            ("CALL nowhere", "unknown label 'nowhere'"),
            ("call: HALT", "reserved label 'call'"),
        ]
        for instruction, message in cases:
            with self.subTest(instruction=instruction):
                with self.assertRaises(AsmError) as context:
                    assemble("HALT\n" + instruction)
                self.assertEqual(context.exception.line, 2)
                self.assertEqual(str(context.exception), message)

    def test_add(self):
        self.assertEqual(assemble(ADD), ADD_BYTES)

    def test_countdown(self):
        source = """MOVI R0,3
MOVI R1,1
loop: OUT R0
SUB R0,R1
JNZ loop
HALT
"""
        self.assertEqual(
            assemble(source), bytes.fromhex("010003 010101 070000 030001 060200 FF0000")
        )

    def test_numbers_labels_and_comments(self):
        source = """; forward reference

    jnz MiXeD
    movi r0, 10
mixed: ; label on its own line
    movi r1, 10h
    movi r2, 0x10
    movi r3, 0FFh
    jnz 0XFF
"""
        self.assertEqual(
            assemble(source), bytes.fromhex("060200 01000A 010110 010210 0103FF 06FF00")
        )

    def test_empty_and_maximum_size(self):
        self.assertEqual(assemble("\n; empty\n"), b"")
        source = "HALT\n" * 255 + "last: JNZ last"
        self.assertEqual(assemble(source), bytes.fromhex("FF0000") * 255 + b"\x06\xff\x00")
        self.assertEqual(listing(source)[-1], "FF: 06 FF 00  JNZ last")

    def test_errors(self):
        cases = [
            ("name:\n\nName: HALT", 3),
            ("; reserved\nr0: HALT", 2),
            ("; reserved\nhAlT: HALT", 2),
            ("HALT\nJNZ missing", 2),
            ("HALT\nMOVI R0", 2),
            ("HALT\nOUT R1,R2", 2),
            ("HALT\nADD R0,", 2),
            ("HALT\nADD R0,R4", 2),
            ("HALT\nMOVI R0,256", 2),
            ("HALT\nMOVI R0,-129", 2),
            ("HALT\nLOAD R0,[-1]", 2),
            ("HALT\nLDR R0,R1", 2),
            ("HALT\nSTR R0,[R4]", 2),
            ("HALT\nX EQU Y\nY EQU 1", 2),
            ("HALT\nX EQU 1\nx: HALT", 3),
            ("HALT\nequ: HALT", 2),
            ("HALT\nV EQU 0F0h\nSTORE R0,[V+16]", 3),
            ("HALT\nMOVI R0,1+", 2),
            ("HALT\nMOVI R0,FFh", 2),
            ("HALT\nLOAD R0,10h", 2),
            ("HALT\nSTORE R0,[100h]", 2),
            ("HALT\nMOVI R0,[5]", 2),
            ("HALT\nJNZ [5]", 2),
            ("HALT\nOUT [R0]", 2),
            ("HALT\nNOPE", 2),
            ("HALT\n5label: HALT", 2),
            ("; comment\n" + "HALT\n" * 257, 258),
            ("JNZ end\n" + "HALT\n" * 255 + "end:", 1),
        ]
        for source, line in cases:
            with self.subTest(source=source[:80]):
                with self.assertRaises(AsmError) as context:
                    assemble(source)
                self.assertEqual(context.exception.line, line)

    def test_v2_instructions(self):
        source = """MOV R1,R2
LDR R0,[R3]
STR R2,[ r1 ]
IN R3,1
AND R0,R1
OR R0,R1
XOR R0,R1
CMP R0,R1
SHL R2
SHR R3
ADDI R0,-1
ANDI R1,0Fh
CMPI R2,160
top: JMP top
JZ top
JC top
JNC top
EI isr
DI
isr: IRET
"""
        self.assertEqual(
            assemble(source),
            bytes.fromhex(
                "0C0102 0D0003 0E0201 0F0301 100001 110001 120001 130001 140200 150300"
                "1600FF 17010F 1802A0 190D00 1A0D00 1B0D00 1C0D00 1D1300 1E0000 1F0000"
            ),
        )

    def test_equ_and_expressions(self):
        source = """VRAM EQU 0E0h
LAST EQU VRAM + 19   ; constants may use earlier constants
STEP equ -16
    MOVI R0, STEP
    STORE R0, [VRAM+2]
    LOAD R1, [ last - 1 ]
    ADDI R1, step + 1
loop: JNZ loop+1
"""
        self.assertEqual(assemble(source), bytes.fromhex("0100F0 0500E2 0401F2 1601F1 060500"))
        self.assertEqual(listing(source)[0], "00: 01 00 F0  MOVI R0, STEP")

    def test_listing(self):
        self.assertEqual(listing(ADD)[0], "00: 01 00 05  MOVI R0, 5")
        self.assertEqual(
            listing("entry:\t movi\t r0,   5  ; note"), ["00: 01 00 05  movi r0, 5"]
        )
        with self.assertRaises(AsmError) as context:
            listing("\nJNZ missing")
        self.assertEqual(context.exception.line, 2)


class CLITests(unittest.TestCase):
    def run_assembler(self, source, *options):
        return subprocess.run(
            [sys.executable, str(TOOLS / "mpcasm.py"), str(source), *options],
            capture_output=True,
            text=True,
        )

    def test_writes_binary_and_listing(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "add.mpc"
            source.write_text(ADD, encoding="utf-8-sig")
            result = self.run_assembler(source, "--list")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(source.with_suffix(".bin").read_bytes(), ADD_BYTES)
            self.assertEqual(result.stdout.splitlines(), listing(ADD))
            custom = source.with_name("custom.bin")
            result = self.run_assembler(source, "-o", str(custom))
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(custom.read_bytes(), ADD_BYTES)
            self.assertEqual(result.stdout, "")

    def test_error_writes_no_binary(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "bad.mpc"
            source.write_text("HALT\nJNZ missing", encoding="utf-8")
            result = self.run_assembler(source, "--list")
            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stdout, "")
            self.assertEqual(result.stderr, f"{source}:2: error: unknown label 'missing'\n")
            self.assertFalse(source.with_suffix(".bin").exists())


if __name__ == "__main__":
    unittest.main()
