#!/usr/bin/env python3
"""DeepCW's narrow model (e04, MIT) as the plain weight file src/deepcw/deepcw_model.c reads.

  python3 tools/deepcw/export_weights.py <deepcw-engine>/model_narrow.onnx rootfs/usr/share/x6100/deepcw/narrow.bin

The model is e04's model_narrow.onnx (https://github.com/e04/deepcw-engine, the same file as
web-deep-cw-decoder's public/models/en_narrow): a small Conformer, 199,331 weights, that reads three 12.5 Hz bins
around one CW tone. Nothing is retrained or changed: the tensors go out in the order the graph uses them, as float32,
the two convolutions' int8 weights dequantized (weight = (q - zero point) * scale, per channel) as ONNX Runtime does
before it runs them. The C file checks every tensor's shape as it reads, so another model does not load.

The file: "DEEPCWN1", the tensor count (uint32, little endian as all of it), then for each tensor its number of
dimensions, the dimensions and the float32 values.

Needs the onnx and numpy Python packages (not on the radio and not for the build: the weight file is in the tree).

SPDX-License-Identifier: LGPL-2.1-or-later
Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
"""
import struct
import sys

import numpy as np
import onnx
from onnx import numpy_helper


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__.split("\n\n")[1])
    model = onnx.load(sys.argv[1])
    init = {i.name: numpy_helper.to_array(i) for i in model.graph.initializer}
    out = []

    for node in model.graph.node:
        given = [init[x] for x in node.input if x in init]
        if node.op_type == "QuantizeLinear":
            # an activation rounded to 8 bits: its step; the zero point has to be 0 (the C file clamps to 0..255)
            scale, zero = given
            if zero.item() != 0 or zero.dtype != np.uint8:
                sys.exit("an activation's zero point is not uint8 0")
            out.append(np.array([scale.item()], dtype=np.float32))
        elif node.op_type == "DequantizeLinear" and len(given) == 3:
            q, scale, zero = given
            shape = [-1] + [1] * (q.ndim - 1)
            out.append(((q.astype(np.float32) - zero.astype(np.float32).reshape(shape)) * scale.reshape(shape)))
        elif node.op_type == "InstanceNormalization":
            # the group norms: plain here, their scale and offset come in the Mul and Add after them
            if not (np.all(given[0] == 1) and np.all(given[1] == 0)):
                sys.exit("an instance norm has a scale or an offset of its own")
        elif node.op_type in ("Conv", "MatMul", "Add", "Mul", "Gemm", "LayerNormalization"):
            out += [g for g in given if g.dtype == np.float32 and g.size > 1]

    with open(sys.argv[2], "wb") as f:
        f.write(b"DEEPCWN1" + struct.pack("<I", len(out)))
        for t in out:
            t = np.ascontiguousarray(t, dtype="<f4")
            f.write(struct.pack("<I", t.ndim) + struct.pack(f"<{t.ndim}I", *t.shape) + t.tobytes())
    print(f"{len(out)} tensors, {sum(t.size for t in out)} weights")


if __name__ == "__main__":
    main()
