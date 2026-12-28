"""Where a shader holds the most numbers at once (docs/systems/build-and-release.md, "Shader size").

A number that is made early and wanted late sits in a register all the way between, in every pixel, and the driver gives the whole
shader the registers of its fullest line. This lists the fullest lines, and for the fullest of all what is held there, by the line that made it.

    glslc --target-env=vulkan1.3 -O -g <defines as in tools/cmake/shaders.cmake> -Ishaders shaders/cube.frag -o x.spv
    spirv-dis --raw-id x.spv -o x.dis
    python tools/dev/shader_live.py x.dis [lines to list, 25]

What the driver makes of it in the end: tools/dev/shader_regs.cpp.
"""
import collections
import re
import sys

WIDTH = {}            # type id -> 32-bit numbers
STR = {}
ORDER, BLOCKS = [], {}
DEF_LINE = {}
IDS = re.compile(r'%\w+')
POINTERS = {'OpAccessChain', 'OpInBoundsAccessChain', 'OpVariable', 'OpPtrAccessChain', 'OpSampledImage', 'OpUndef', 'OpConvertUToPtr'}


def read(path):
    """The first function (everything is pasted into main): its blocks as (result, op, uses, source line)."""
    line, cur, inside, types = None, None, False, {}
    for l in open(path, encoding='utf8', errors='replace'):
        l = l.strip()
        m = re.match(r'(%\S+) = (Op\w+)\s*(.*)', l)
        if not inside:
            if not m:
                continue
            i, op, rest = m.groups()
            a = rest.split()
            if op == 'OpString':
                STR[i] = rest.strip('"')
            elif op == 'OpTypeBool':
                WIDTH[i] = 0.25
            elif op in ('OpTypeFloat', 'OpTypeInt'):
                WIDTH[i] = 1
            elif op in ('OpTypeVector', 'OpTypeMatrix'):
                WIDTH[i] = WIDTH.get(a[0], 1) * int(a[1])
            elif op == 'OpTypeStruct':
                WIDTH[i] = sum(WIDTH.get(x, 1) for x in a)
            elif op == 'OpTypeArray':
                WIDTH[i] = WIDTH.get(a[0], 1) * 8
            elif op.startswith('OpType'):
                WIDTH[i] = 0
            inside = op == 'OpFunction'
            continue
        if l.startswith('OpLine'):
            p = l.split()
            line = STR.get(p[1], '?').split('/')[-1] + ':' + p[2]
        elif l.startswith('OpFunctionEnd'):
            break
        elif m:
            i, op, rest = m.groups()
            if op == 'OpLabel':
                cur = i
                BLOCKS[cur] = []
                ORDER.append(cur)
                continue
            types[i] = (op, rest.split()[0] if rest else None)
            DEF_LINE[i] = line
            if cur:
                BLOCKS[cur].append((i, op, IDS.findall(rest)[1:], line))
        elif l and l[0] != ';' and cur and not l.startswith('OpNoLine'):
            BLOCKS[cur].append((None, l.split()[0], IDS.findall(l), line))
    return types


def main():
    types = read(sys.argv[1])
    top = int(sys.argv[2]) if len(sys.argv) > 2 else 25
    num, w = {}, []
    for i, (op, t) in types.items():
        if op not in POINTERS and WIDTH.get(t, 1):
            num[i] = len(w)
            w.append(WIDTH.get(t, 1))
    back = list(num)
    succ, use, made, phi, carried = {}, {}, {}, {}, collections.defaultdict(int)
    for b in ORDER:
        last = BLOCKS[b][-1]
        to = {'OpBranch': last[2], 'OpBranchConditional': last[2][1:3], 'OpSwitch': last[2][1:]}.get(last[1], [])
        succ[b] = [x for x in to if x in BLOCKS]
        u = d = p = 0
        for i, op, uses, _ in BLOCKS[b]:
            if op == 'OpPhi':
                for k in range(0, len(uses), 2):
                    if uses[k] in num:
                        carried[uses[k + 1]] |= 1 << num[uses[k]]
                if i in num:
                    p |= 1 << num[i]
            else:
                for x in uses:
                    if x in num and not d >> num[x] & 1:
                        u |= 1 << num[x]
            if i in num:
                d |= 1 << num[i]
        use[b], made[b], phi[b] = u, d, p
    start, end = dict.fromkeys(ORDER, 0), dict.fromkeys(ORDER, 0)
    again = True
    while again:
        again = False
        for b in reversed(ORDER):
            o = carried[b]
            for s in succ[b]:
                o |= start[s] & ~phi[s]
            n = use[b] | (o & ~made[b]) | phi[b]
            if o != end[b] or n != start[b]:
                end[b], start[b], again = o, n, True

    def members(x):
        s = bin(x)[:1:-1]
        k = s.find('1')
        while k >= 0:
            yield k
            k = s.find('1', k + 1)

    fullest, best = {}, (0, None, None)
    for b in ORDER:
        live = set(members(end[b]))
        total = sum(w[k] for k in live)
        for i, op, uses, line in reversed(BLOCKS[b]):
            if op == 'OpPhi':
                continue
            if i in num and num[i] in live:
                live.discard(num[i])
                total -= w[num[i]]
            for x in uses:
                if x in num and num[x] not in live:
                    live.add(num[x])
                    total += w[num[x]]
            fullest[line] = max(fullest.get(line, 0), total)
            if total > best[0]:
                best = (total, line, frozenset(live))
    print('numbers held at once, the fullest lines:')
    for line, n in sorted(fullest.items(), key=lambda q: -q[1])[:top]:
        print('%6.0f  %s' % (n, line))
    if best[2]:
        print('held at %s, by the line that made them:' % best[1])
        c = collections.Counter()
        for k in best[2]:
            c[DEF_LINE[back[k]]] += w[k]
        for line, n in c.most_common(top * 2):
            print('%6.1f  %s' % (n, line))


main()
