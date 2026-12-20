"""Two microWakeWord models in one file: either one hearing its phrase is enough.

    uv run --with ai-edge-litert --with numpy tools/merge_wakewords.py first.tflite second.tflite both.tflite

The file scores what the higher of the two would, on every 30 ms. It uses only operations that the device and
ESPHome's micro_wake_word run. Give it a .json of its own, with the lower probability_cutoff of the two and both
tensor_arena_size added up, then send it with `tools/bonobos.py wakeword both.tflite`.
"""
import sys, copy
import numpy as np
from ai_edge_litert import schema_py_generated as S
import flatbuffers

def load(p):
    return S.ModelT.InitFromObj(S.Model.GetRootAsModel(open(p, 'rb').read(), 0))

def code_of(m, op):
    c = m.operatorCodes[op.opcodeIndex]
    return max(c.builtinCode, c.deprecatedBuiltinCode)

a, b = load(sys.argv[1]), load(sys.argv[2])
out = copy.deepcopy(a)

# Buffers: b's follow a's. Buffer 0 is the empty one in both.
boff = len(out.buffers)
out.buffers += copy.deepcopy(b.buffers)
def bbuf(i):
    return 0 if i == 0 else i + boff

# Operator codes, shared
def opcode(code):
    for i, c in enumerate(out.operatorCodes):
        if max(c.builtinCode, c.deprecatedBuiltinCode) == code:
            return i
    c = S.OperatorCodeT()
    c.builtinCode = code
    c.deprecatedBuiltinCode = min(code, 127)
    c.version = 1
    out.operatorCodes.append(c)
    return len(out.operatorCodes) - 1

PREFIX = b'second/'
def take_subgraph(dst, src, keep_input=None):
    """Appends src's tensors and operators to dst. Returns the map of tensor indices."""
    toff = len(dst.tensors)
    remap = {}
    for i, t in enumerate(src.tensors):
        if keep_input is not None and i == keep_input[0]:
            remap[i] = keep_input[1]
            continue
        t = copy.deepcopy(t)
        t.buffer = bbuf(t.buffer)
        t.name = PREFIX + (t.name or b'')
        remap[i] = len(dst.tensors)
        dst.tensors.append(t)
    for o in src.operators:
        code = code_of(b, o)
        if code == S.BuiltinOperator.CALL_ONCE:
            continue
        o = copy.deepcopy(o)
        o.opcodeIndex = opcode(code)
        o.inputs = [remap[i] if i >= 0 else i for i in o.inputs]
        o.outputs = [remap[i] if i >= 0 else i for i in o.outputs]
        if code == S.BuiltinOperator.VAR_HANDLE:
            o.builtinOptions.sharedName = PREFIX + o.builtinOptions.sharedName
        dst.operators.append(o)
    return remap

main_a, main_b = out.subgraphs[0], b.subgraphs[0]
assert len(main_a.inputs) == len(main_b.inputs) == 1 and len(main_a.outputs) == len(main_b.outputs) == 1
ia, ib = main_a.inputs[0], main_b.inputs[0]
qa, qb = main_a.tensors[ia].quantization, main_b.tensors[ib].quantization
assert list(main_a.tensors[ia].shape) == list(main_b.tensors[ib].shape), "different input shapes"
assert np.allclose(qa.scale, qb.scale) and list(qa.zeroPoint) == list(qb.zeroPoint), "different input scales"

# Each model ends with QUANTIZE from int8 to the uint8 output. Take the int8 values before it.
def last_quantize(m, g):
    q = [o for o in g.operators if code_of(m, o) == S.BuiltinOperator.QUANTIZE and g.outputs[0] in o.outputs]
    assert len(q) == 1
    return q[0]
qop_a = last_quantize(a, main_a)
pre_a = qop_a.inputs[0]
qop_b = last_quantize(b, main_b)
pre_b_src = qop_b.inputs[0]
ta, tb = main_a.tensors[pre_a], main_b.tensors[pre_b_src]
assert ta.type == tb.type == S.TensorType.INT8
assert np.allclose(ta.quantization.scale, tb.quantization.scale) and list(ta.quantization.zeroPoint) == list(tb.quantization.zeroPoint)
final_out = main_a.outputs[0]
main_a.operators.remove(qop_a)

# The second model's operators, minus its own last QUANTIZE
main_b_ops = list(main_b.operators)
main_b.operators = [o for o in main_b_ops if o is not qop_b]
remap = take_subgraph(main_a, main_b, keep_input=(ib, ia))
main_b.operators = main_b_ops
pre_b = remap[pre_b_src]

def tensor(g, name, shape, type_, quant=None, data=None):
    t = S.TensorT()
    t.name, t.shape, t.type = name, list(shape), type_
    t.buffer = 0
    if quant is not None:
        t.quantization = copy.deepcopy(quant)
    if data is not None:
        buf = S.BufferT()
        buf.data = list(np.asarray(data).tobytes())
        out.buffers.append(buf)
        t.buffer = len(out.buffers) - 1
    g.tensors.append(t)
    return len(g.tensors) - 1

def op(g, code, ins, outs, opt_type=0, opt=None):
    o = S.OperatorT()
    o.opcodeIndex = opcode(code)
    o.inputs, o.outputs = list(ins), list(outs)
    o.builtinOptionsType, o.builtinOptions = opt_type, opt
    g.operators.append(o)

g = main_a
q8 = ta.quantization
both = tensor(g, b'either/both', [1, 2], S.TensorType.INT8, q8)
c = S.ConcatenationOptionsT(); c.axis = 1
op(g, S.BuiltinOperator.CONCATENATION, [pre_a, pre_b], [both], S.BuiltinOptions.ConcatenationOptions, c)
shape4 = tensor(g, b'either/shape4', [4], S.TensorType.INT32, data=np.array([1, 1, 2, 1], np.int32))
both4 = tensor(g, b'either/both4', [1, 1, 2, 1], S.TensorType.INT8, q8)
r = S.ReshapeOptionsT(); r.newShape = [1, 1, 2, 1]
op(g, S.BuiltinOperator.RESHAPE, [both, shape4], [both4], S.BuiltinOptions.ReshapeOptions, r)
best4 = tensor(g, b'either/best4', [1, 1, 1, 1], S.TensorType.INT8, q8)
p = S.Pool2DOptionsT(); p.padding = S.Padding.VALID; p.strideW = p.strideH = 1; p.filterWidth = 2; p.filterHeight = 1
op(g, S.BuiltinOperator.MAX_POOL_2D, [both4], [best4], S.BuiltinOptions.Pool2DOptions, p)
shape2 = tensor(g, b'either/shape2', [2], S.TensorType.INT32, data=np.array([1, 1], np.int32))
best = tensor(g, b'either/best', [1, 1], S.TensorType.INT8, q8)
r = S.ReshapeOptionsT(); r.newShape = [1, 1]
op(g, S.BuiltinOperator.RESHAPE, [best4, shape2], [best], S.BuiltinOptions.ReshapeOptions, r)
op(g, S.BuiltinOperator.QUANTIZE, [best], [final_out])

# Variables are set up once: both models' set-up in one subgraph
init_a = [o.builtinOptions.initSubgraphIndex for o in main_a.operators if code_of(out, o) == S.BuiltinOperator.CALL_ONCE]
init_b = [o.builtinOptions.initSubgraphIndex for o in main_b.operators if code_of(b, o) == S.BuiltinOperator.CALL_ONCE]
assert len(init_a) == len(init_b) == 1 and len(out.subgraphs) == len(b.subgraphs) == 2
take_subgraph(out.subgraphs[init_a[0]], b.subgraphs[init_b[0]])

builder = flatbuffers.Builder(1024)
builder.Finish(out.Pack(builder), file_identifier=b'TFL3')
open(sys.argv[3], 'wb').write(builder.Output())
print("written", sys.argv[3], len(builder.Output()), "bytes; ops", len(main_a.operators), "+ init", len(out.subgraphs[1].operators))
