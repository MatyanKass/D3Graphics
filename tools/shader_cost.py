#!/usr/bin/env python3
"""What a fragment shader costs along the path each pixel really takes.

Rewrites compiled SPIR-V so that every basic block adds its own number of operations to a counter and the shader writes the
counters instead of its colour. Run on any device, also a software one: counts do not depend on the hardware.

  tools/shader_cost.py count in.spv out.spv [--set ID=VALUE ...]   red: arithmetic / 16320, green: texture reads / 255, blue: 1
  tools/shader_cost.py zero  in.spv out.spv                        writes black (everything that is not to be measured)
  tools/shader_cost.py table in.spv                                arithmetic of the whole text, by kind

Model, in operations of one 32-bit lane: a component added, multiplied, compared, selected or converted is 1; a product that
is only added to something is fused with it; abs, negation, saturate, swizzles and moves are free; dot(n) is n; 1/x, 1/sqrt,
sqrt are 1 (sqrt 2); exp2, log2 4; sin, cos 6; pow 9; atan, acos, asin, tan 12: these last are assumptions. Reads: a filtered
2D or cube read, or a fetch, is 1, a filtered volume read 2.
"""
import os, re, subprocess, sys, tempfile

EXT = {'FAbs': 0, 'FSign': 1, 'Floor': 1, 'Ceil': 1, 'Fract': 2, 'Trunc': 1, 'RoundEven': 1, 'Round': 1, 'FMin': 1, 'FMax': 1, 'UMin': 1, 'UMax': 1,
       'SMin': 1, 'SMax': 1, 'NMin': 1, 'NMax': 1, 'FClamp': 2, 'NClamp': 2, 'SClamp': 2, 'UClamp': 2, 'FMix': 2, 'Step': 1, 'SmoothStep': 7,
       'Fma': 1, 'Sqrt': 2, 'InverseSqrt': 1, 'Exp': 5, 'Exp2': 4, 'Log': 5, 'Log2': 4, 'Pow': 9, 'Sin': 6, 'Cos': 6, 'Tan': 12, 'Atan': 12,
       'Atan2': 14, 'Acos': 12, 'Asin': 12, 'SAbs': 1, 'Ldexp': 1, 'PackHalf2x16': 2, 'UnpackHalf2x16': 2}
FREE = {'FNegate', 'CompositeExtract', 'CompositeConstruct', 'CompositeInsert', 'VectorShuffle', 'CopyObject', 'Bitcast', 'Load', 'Store', 'AccessChain',
        'Phi', 'Label', 'Variable', 'Transpose', 'SampledImage', 'Image', 'ImageQuerySizeLod', 'ImageQuerySize', 'Undef'}
ONE = {'FAdd', 'FSub', 'FMul', 'VectorTimesScalar', 'IAdd', 'ISub', 'IMul', 'Select', 'SNegate', 'FMod', 'FRem', 'Not', 'BitwiseAnd', 'BitwiseOr', 'BitwiseXor',
       'ShiftLeftLogical', 'ShiftRightLogical', 'ShiftRightArithmetic', 'Any', 'All', 'VectorExtractDynamic', 'DPdx', 'DPdy', 'Fwidth', 'BitFieldUExtract'}


def run(*a, data=None):
    r = subprocess.run(a, input=data, capture_output=True)
    if r.returncode:
        sys.exit(' '.join(a) + '\n' + r.stderr.decode()[:2000])
    return r.stdout


class Module:
    def __init__(self, path, sets=()):
        with tempfile.TemporaryDirectory() as t:
            o = os.path.join(t, 'o.spv')
            opt = ['spirv-opt', path, '-o', o]
            if sets:
                opt += ['--set-spec-const-default-value=' + ' '.join(s.replace('=', ':') for s in sets)]
            run(*opt, '--freeze-spec-const', '--fold-spec-const-op-composite', '-O', '-O')
            self.lines = run('spirv-dis', '--raw-id', '--no-header', o).decode().splitlines()
        self.width, self.comp, self.cls, self.const = {}, {}, {}, {}
        self.type, self.op, self.uses, self.vol = {}, {}, {}, set()
        for l in self.lines:
            m = re.match(r'\s*(%\d+) = Op(\w+)\s*(.*)', l)
            ids = re.findall(r'%\d+', l)
            for i in ids[1 if m else 0:]:
                self.uses[i] = self.uses.get(i, 0) + 1
            if not m:
                continue
            i, op, rest = m.groups()
            a = rest.split()
            if op == 'TypeVector': self.width[i] = int(a[1])
            elif op == 'TypeMatrix': self.width[i] = int(a[1]) * self.width[a[0]]; self.comp[i] = int(a[1])
            elif op == 'TypeImage' and a[1] == '3D': self.vol.add(i)
            elif op == 'TypeSampledImage' and a[0] in self.vol: self.vol.add(i)
            if not op.startswith('Type') and a and a[0].startswith('%'):
                self.type[i], self.op[i] = a[0], op
        self.ext = next((re.match(r'\s*(%\d+)', l)[1] for l in self.lines if 'OpExtInstImport' in l), '')

    def w(self, i): return self.width.get(self.type.get(i), 1)

    def cost(self, l):
        """(arithmetic, reads, kind) of one line"""
        m = re.match(r'\s*(?:(%\d+) = )?Op(\w+)\s*(.*)', l)
        if not m:
            return 0, 0, ''
        i, op, rest = m.groups()
        a = rest.split()
        n = self.w(i) if i else 1
        if op in FREE or not i or op.startswith(('Type', 'Constant', 'Function', 'Ext')) and op != 'ExtInst':
            return 0, 0, ''
        if op.startswith('ImageSample') or op.startswith('ImageFetch') or op.startswith('ImageGather'):
            return 0, 2 if self.type.get(a[1]) in self.vol and op.startswith('ImageSample') else 1, 'read'
        if op == 'ExtInst':
            f, x = a[2], a[3]
            k = self.w(x)
            if f == 'Normalize': return 2 * k + 1, 0, f
            if f == 'Length': return k + 2, 0, f
            if f == 'Distance': return 2 * k + 2, 0, f
            if f == 'Cross': return 6, 0, f
            if f == 'Reflect': return 2 * k + 1, 0, f
            if f == 'Refract': return 2 * k + 10, 0, f
            if f in ('MatrixInverse', 'Determinant'): return 150, 0, f
            return EXT.get(f, 4) * n, 0, f
        if op in ('FAdd', 'FSub'):
            for x in a[1:3]:
                if self.op.get(x) in ('FMul', 'VectorTimesScalar') and self.uses.get(x) == 1:
                    return 0, 0, 'fused'
            return n, 0, op
        if op == 'Dot': return self.w(a[1]), 0, op
        if op == 'FDiv': return n + 1, 0, op
        if op in ('MatrixTimesVector', 'VectorTimesMatrix'):
            return max(self.width.get(self.type.get(x), 1) for x in a[1:3]), 0, op
        if op == 'MatrixTimesMatrix': return n * self.comp.get(self.type.get(a[1]), 3), 0, op
        if op == 'MatrixTimesScalar' or op in ONE or op.startswith(('Convert', 'F', 'S', 'U', 'I', 'Logical', 'BitField')):
            return n, 0, op
        return 1, 0, op

    def write(self, path):
        data = run('spirv-as', '--preserve-numeric-ids', '--target-env', 'spv1.3', '-', '-o', '-', data=('\n'.join(self.lines) + '\n').encode())
        with open(path, 'wb') as f: f.write(data)
        run('spirv-val', '--target-env', 'vulkan1.1', path)

    def rewrite(self, count):
        L = self.lines
        top = max(int(x) for l in L for x in re.findall(r'%(\d+)', l))
        def new():
            nonlocal top
            top += 1
            return '%%%d' % top
        entry = next(re.search(r'OpEntryPoint \w+ (%\d+)', l)[1] for l in L if 'OpEntryPoint' in l)
        outs = {re.match(r'\s*(%\d+)', l)[1] for l in L if re.search(r'= OpVariable %\d+ Output', l)}
        out = next((x for l in L for x in re.findall(r'OpDecorate (%\d+) Location 0$', l) if x in outs), None)
        if out is None: sys.exit('the shader has no colour output')
        def find(pat):
            return next((re.match(r'\s*(%\d+)', l)[1] for l in L if re.search(pat, l)), None)
        f32 = find(r'= OpTypeFloat 32$'); head = []
        v4 = find(r'= OpTypeVector %s 4$' % f32)
        ptr, va, vt = new(), new(), new()
        zero, one, sa, st = new(), new(), new(), new()
        head += ['%s = OpTypePointer Private %s' % (ptr, f32), '%s = OpConstant %s 0' % (zero, f32), '%s = OpConstant %s 1' % (one, f32),
                 '%s = OpConstant %s %r' % (sa, f32, 1 / 16320), '%s = OpConstant %s %r' % (st, f32, 1 / 255),
                 '%s = OpVariable %s Private %s' % (va, ptr, zero), '%s = OpVariable %s Private %s' % (vt, ptr, zero)]
        have = find(r'= OpTypePointer Private %s$' % f32)
        if have:
            head = [h.replace(ptr, have) for h in head[1:]]
        res, fn, block, merge, consts = [], None, [], [], {}
        start = next(i for i, l in enumerate(L) if re.search(r'= OpFunction ', l))
        def flush(term):
            nonlocal block
            al = rd = 0
            for l in block + term:
                x = self.cost(l)
                al += x[0]; rd += x[1]
            ins = []
            for v, k in ((va, al), (vt, rd)):
                if k and count:
                    if k not in consts: consts[k] = new()
                    p, q = new(), new()
                    ins += ['%s = OpLoad %s %s' % (p, f32, v), '%s = OpFAdd %s %s %s' % (q, f32, p, consts[k]), 'OpStore %s %s' % (v, q)]
            if fn == entry and 'OpReturn' in term[-1]:
                if count:
                    a, b, c, d, e = (new() for _ in range(5))
                    ins += ['%s = OpLoad %s %s' % (a, f32, va), '%s = OpFMul %s %s %s' % (b, f32, a, sa), '%s = OpLoad %s %s' % (c, f32, vt),
                            '%s = OpFMul %s %s %s' % (d, f32, c, st), '%s = OpCompositeConstruct %s %s %s %s %s' % (e, v4, b, d, one, one)]
                else:
                    e = new()
                    ins += ['%s = OpCompositeConstruct %s %s %s %s %s' % (e, v4, zero, zero, zero, one)]
                ins += ['OpStore %s %s' % (out, e)]
            res.extend(block + ins + term)
            block = []
        for l in L[start:]:
            m = re.search(r'(%\d+) = OpFunction ', l)
            if m: fn = m[1]
            s = l.strip()
            if re.match(r'Op(SelectionMerge|LoopMerge)', s):
                merge = [l]  # must stay right before the branch
                continue
            if re.match(r'Op(Branch|BranchConditional|Switch|Return|ReturnValue|Kill|Unreachable|TerminateInvocation)\b', s):
                flush(merge + [l])
                merge = []
            else:
                block.append(l)
        res.extend(block)
        head += ['%s = OpConstant %s %d' % (i, f32, k) for k, i in consts.items()]
        self.lines = L[:start] + head + res


def main():
    mode, src = sys.argv[1:3]
    sets = [sys.argv[i + 1] for i, a in enumerate(sys.argv) if a == '--set']
    m = Module(src, sets)
    if mode == 'table':
        k = {}
        for l in m.lines:
            a, r, n = m.cost(l)
            if a or r: k[n] = k.get(n, 0) + a + r
        print(sum(v for n, v in k.items() if n != 'read'), 'operations,', k.get('read', 0), 'reads;', ', '.join('%s %d' % x for x in sorted(k.items(), key=lambda x: -x[1])[:14]))
        return
    m.rewrite(mode == 'count')
    m.write(sys.argv[3])


main()
