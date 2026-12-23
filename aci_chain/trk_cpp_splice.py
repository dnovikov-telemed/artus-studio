# one-off splice of AciCompound.cpp for TASK_artus_studio_tracking_fast.md (23.12): GateFill / GateSmooth out of GateUpdate,
# the 22.12d motion compensation section replaced by trk_cpp_region.txt + CalcMc from trk_cpp_calcmc.txt. CRLF kept.
import sys, os
P = r'C:\rx\rfdc_src\sample\AciCompound.cpp'
here = os.path.dirname(os.path.abspath(__file__))
src = open(P, 'rb').read().decode('utf-8')
assert '\r\r' not in src
s = src.replace('\r\n', '\n')

# 1) GateFill / GateSmooth
a = s.index('\tif (m_p.gateFill && noiseOn && m_gNoise > 0 && m_gNoise < nb)\n\t{\n\t\tstd::vector<double> Zc(nbz)')
b = s.index('\t// Gaussian sigma = gate_block_mm (separable, z then x, edge = nearest block)\n', a)
c = s.index('\t// onto the block grid of the 0 deg subframe', b)
fill_body = s[s.index('\n', a) + 1:b]          # '\t{ ... }\n'
smooth_body = s[b:c]
s = s[:a] + '\tif (m_p.gateFill && noiseOn && m_gNoise > 0 && m_gNoise < nb) GateFill(m, isNoise, fabs(step));\n\tGateSmooth(m);\n' + s[c:]
fill_body = fill_body.replace('fabs(step)', 'stepAbs')
funcs = ('\n// 22.12 gate_fill and the Gaussian of the motion gate (moved out of GateUpdate 23.12 without changes: GateUpdate and McGate)\n'
         'void AciCompound::GateFill(std::vector<double>& m, const std::vector<char>& isNoise, double stepAbs)\n{\n'
         '\tconst GateGrid& g = m_gg;\n\tconst int nbz = g.nbz, nbx = g.nbx, nb = nbz * nbx;\n\tconst double dz = m_geo.dz;\n'
         + fill_body + '}\n\n'
         'void AciCompound::GateSmooth(std::vector<double>& m)\n{\n'
         '\tconst GateGrid& g = m_gg;\n\tconst int nbz = g.nbz, nbx = g.nbx, nb = nbz * nbx;\n'
         + smooth_body + '}\n')
k = s.index('double AciCompound::GateMean() const')
s = s[:k] + funcs.lstrip('\n') + '\n' + s[k:]

# 2) motion compensation section
a = s.index('void AciCompound::McGridPrep(int S, int B, double dz, double step)\n')
region = open(os.path.join(here, 'trk_cpp_region.txt'), encoding='utf-8').read().replace('\r\n', '\n')
calc = open(os.path.join(here, 'trk_cpp_calcmc.txt'), encoding='utf-8').read().replace('\r\n', '\n')
s = s[:a] + region + '\n' + calc
if not s.endswith('\n'): s += '\n'
out = s.replace('\n', '\r\n')
assert '\r\r' not in out
open(P, 'wb').write(out.encode('utf-8'))
print('ok', len(src), '->', len(out))
