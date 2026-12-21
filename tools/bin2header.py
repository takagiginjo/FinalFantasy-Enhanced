#!/usr/bin/env python3
"""Turn a DXIL binary into a small C++ header containing an aligned byte array."""
import argparse
from pathlib import Path
import re


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--input', required=True)
    parser.add_argument('--output', required=True)
    parser.add_argument('--symbol', default='flatten_cs')
    args = parser.parse_args()

    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*', args.symbol):
        raise SystemExit('Invalid C++ symbol name')

    data = Path(args.input).read_bytes()
    if not data:
        raise SystemExit('DXIL output is empty')

    rows = []
    for start in range(0, len(data), 16):
        rows.append('    ' + ', '.join(f'0x{b:02x}' for b in data[start:start + 16]) + ',')

    output = (
        '#pragma once\n'
        '#include <cstddef>\n'
        '#include <cstdint>\n\n'
        f'alignas(16) static const unsigned char {args.symbol}[] = {{\n'
        + '\n'.join(rows) + '\n};\n'
        f'static constexpr std::size_t {args.symbol}_size = sizeof({args.symbol});\n'
    )
    out = Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(output, encoding='utf-8', newline='\n')
    print(f'Embedded {len(data)} DXIL bytes in {out}')


if __name__ == '__main__':
    main()
