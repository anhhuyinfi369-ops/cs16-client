import sys
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools import subset
src, chars, out = sys.argv[1:4]
f = TTFont(src)
print([ (a.axisTag,a.minValue,a.defaultValue,a.maxValue) for a in f['fvar'].axes])
f = instancer.instantiateVariableFont(f, {'wght': 500})
cps = set(ord(c) for c in open(chars, encoding='utf-8').read())
for a,b in [(0x20,0x7E),(0xA0,0x17F),(0x1A0,0x1B0),(0x1EA0,0x1EF9),(0x400,0x45F),(0x2000,0x206F),(0x3000,0x303F),(0xFF01,0xFF5E)]:
    cps.update(range(a,b+1))
opts = subset.Options(); opts.layout_features=['*']; opts.name_IDs=['*']; opts.notdef_outline=True; opts.hinting=False
opts.drop_tables += ['BASE','GPOS','GSUB','vhea','vmtx','VORG']
s = subset.Subsetter(opts); s.populate(unicodes=cps); s.subset(f)
cmap=f.getBestCmap()
miss=[chr(c) for c in sorted(set(ord(c) for c in open(chars,encoding='utf-8').read())) if c not in cmap]
print('missing in font:', miss)
viet=[c for c in range(0x1EA0,0x1EFA) if c not in cmap]; print('viet missing', len(viet))
f.save(out)
