#!/usr/bin/env python3
"""Pack a llama2.c model + tokenizer into the X4 flash blob read by lib/TinyLlm."""
import struct
import sys

model, tok, out = sys.argv[1:4]
m, t = open(model, "rb").read(), open(tok, "rb").read()
assert len(m) % 4 == 0, "model size must keep float alignment"
open(out, "wb").write(b"X4LLM001" + struct.pack("<II", len(m), len(t)) + m + t)
print(f"{out}: {16 + len(m) + len(t)} bytes")
