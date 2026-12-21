"""Assembler for the MiniPC-8."""

import argparse
from pathlib import Path
import re
import sys


class AsmError(Exception):
    def __init__(self, line: int, message: str):
        super().__init__(message)
        self.line = line


INSTRUCTIONS = {
    "MOVI": (0x01, ("register", "number")),
    "ADD": (0x02, ("register", "register")),
    "SUB": (0x03, ("register", "register")),
    "LOAD": (0x04, ("register", "address")),
    "STORE": (0x05, ("register", "address")),
    "JNZ": (0x06, ("target",)),
    "OUT": (0x07, ("register",)),
    "PUSH": (0x08, ("register",)),
    "POP": (0x09, ("register",)),
    "CALL": (0x0A, ("target",)),
    "RET": (0x0B, ()),
    "MOV": (0x0C, ("register", "register")),
    "LDR": (0x0D, ("register", "indirect")),
    "STR": (0x0E, ("register", "indirect")),
    "IN": (0x0F, ("register", "number")),
    "AND": (0x10, ("register", "register")),
    "OR": (0x11, ("register", "register")),
    "XOR": (0x12, ("register", "register")),
    "CMP": (0x13, ("register", "register")),
    "SHL": (0x14, ("register",)),
    "SHR": (0x15, ("register",)),
    "ADDI": (0x16, ("register", "number")),
    "ANDI": (0x17, ("register", "number")),
    "CMPI": (0x18, ("register", "number")),
    "JMP": (0x19, ("target",)),
    "JZ": (0x1A, ("target",)),
    "JC": (0x1B, ("target",)),
    "JNC": (0x1C, ("target",)),
    "EI": (0x1D, ("target",)),
    "DI": (0x1E, ()),
    "IRET": (0x1F, ()),
    "HALT": (0xFF, ()),
}
REGISTERS = {f"R{i}": i for i in range(4)}
LABEL = r"[A-Za-z_][A-Za-z0-9_]*"
RESERVED = {*REGISTERS, *INSTRUCTIONS, "EQU"}


def _number(token: str, line: int) -> int:
    if re.fullmatch(r"[0-9]+", token):
        digits, base = token, 10
    elif re.fullmatch(r"0[xX][0-9A-Fa-f]+", token):
        digits, base = token[2:], 16
    elif re.fullmatch(r"[0-9][0-9A-Fa-f]*[hH]", token):
        digits, base = token[:-1], 16
    else:
        raise AsmError(line, f"invalid number {token!r}")
    digits = digits.lstrip("0") or "0"
    if len(digits) > 3 or (value := int(digits, base)) > 255:
        raise AsmError(line, f"number out of range: {token!r}")
    return value


def _value(text: str, line: int, symbols: dict[str, int], low: int = 0) -> int:
    """Numbers and labels / EQU constants joined by + or -, e.g. VRAM+3 or -1; result low..255."""
    parts = [part.strip() for part in re.split(r"([+-])", text)]
    if parts[0] == "" and len(parts) > 1:
        parts[0] = "0"                                  # leading sign: -1 means 0 - 1
    total = 0
    for index in range(0, len(parts), 2):
        term = parts[index]
        if re.fullmatch(LABEL, term):
            if term.upper() not in symbols:
                raise AsmError(line, f"unknown label {term!r}")
            value = symbols[term.upper()]
        else:
            value = _number(term, line)
        total += -value if index and parts[index - 1] == "-" else value
    if not low <= total <= 255:
        raise AsmError(line, f"value out of range: {text!r}")
    return total


def _define(symbols: dict[str, int], name: str, value: int, line: int) -> None:
    if not re.fullmatch(LABEL, name):
        raise AsmError(line, f"invalid label {name!r}")
    key = name.upper()
    if key in RESERVED:
        raise AsmError(line, f"reserved label {name!r}")
    if key in symbols:
        raise AsmError(line, f"duplicate label {name!r}")
    symbols[key] = value


def _encode(text: str) -> list[tuple[bytes, str]]:
    symbols = {}                                        # labels and EQU constants share one namespace
    instructions = []
    for line, raw in enumerate(text.splitlines(), 1):
        source = raw.partition(";")[0].strip()
        if ":" in source:
            name, source = source.split(":", 1)
            _define(symbols, name, len(instructions), line)
        constant = re.fullmatch(rf"({LABEL})\s+EQU\s+(.+)", source.strip(), re.IGNORECASE)
        if constant:                                    # NAME EQU value (only earlier names may be used)
            _define(symbols, constant[1], _value(constant[2], line, symbols, -128), line)
        elif source.strip():
            if len(instructions) == 256:
                raise AsmError(line, "program exceeds 256 instructions")
            instructions.append((line, " ".join(source.split())))

    encoded = []
    for line, source in instructions:
        mnemonic, _, operands = source.partition(" ")
        key = mnemonic.upper()
        if key not in INSTRUCTIONS:
            raise AsmError(line, f"unknown instruction {mnemonic!r}")
        opcode, kinds = INSTRUCTIONS[key]
        tokens = [token.strip() for token in operands.split(",")] if operands else []
        if len(tokens) != len(kinds) or "" in tokens:
            raise AsmError(line, f"{mnemonic} expects {len(kinds)} operand(s)")
        values = [opcode, 0, 0]
        for index, (kind, token) in enumerate(zip(kinds, tokens), 1):
            if kind in ("address", "indirect"):
                inner = re.fullmatch(r"\[([^\[\]]*)\]", token)
                if not inner:
                    raise AsmError(line, "expected an address in brackets")
                token = inner[1].strip()
            if kind in ("register", "indirect"):
                if token.upper() not in REGISTERS:
                    raise AsmError(line, f"invalid register {token!r}")
                values[index] = REGISTERS[token.upper()]
            else:                                       # only immediates may be negative (two's complement)
                values[index] = _value(token, line, symbols, -128 if kind == "number" else 0) & 0xFF
        encoded.append((bytes(values), source))
    return encoded


def assemble(text: str) -> bytes:
    return b"".join(code for code, _ in _encode(text))


def _format_listing(encoded: list[tuple[bytes, str]]) -> list[str]:
    return [
        f"{index:02X}: {code.hex(' ').upper()}  {source}"
        for index, (code, source) in enumerate(encoded)
    ]


def listing(text: str) -> list[str]:
    return _format_listing(_encode(text))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", metavar="IN.mpc")
    parser.add_argument("-o", type=Path, metavar="OUT.bin")
    parser.add_argument("--list", action="store_true", help="print the assembly listing")
    args = parser.parse_args()
    source = Path(args.input)
    try:
        encoded = _encode(source.read_text(encoding="utf-8-sig"))
        output = args.o if args.o is not None else source.with_suffix(".bin")
        output.write_bytes(b"".join(code for code, _ in encoded))
    except AsmError as error:
        print(f"{args.input}:{error.line}: error: {error}", file=sys.stderr)
        return 1
    except (OSError, UnicodeError) as error:
        print(f"{args.input}: error: {error}", file=sys.stderr)
        return 1
    if args.list:
        for row in _format_listing(encoded):
            print(row)
    return 0


if __name__ == "__main__":
    sys.exit(main())
