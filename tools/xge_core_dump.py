"""The Python side of tests/xge_core_test.cpp: same dump from XG Editerer's xge_format.py.
   python3 tools/xge_core_dump.py <XG Editerer config folder> <file.XGE> [part.XGP drums.XGD fx.XGF]"""
import sys, os
sys.path.insert(0, sys.argv[1])
import xge_format as F
def hx(tag, m): print(tag + "".join(" %02x" % b for b in m))
def dump(tag, ms):
    print("== %s %d" % (tag, len(ms)))
    for m in ms: hx("", m)
x = F.XGEFile.load(sys.argv[2])
hx("default", F.default_image())
print("tune %d detune0 %d" % (x.master_tune, x.part_detune(0)))
for b in ("reverb", "chorus", "variation", "insertion"):
    for i in range(16): print("%s.%d %d" % (b, i, x.effect_param(b, i)))
blocks = [("system", F.SYSTEM_ADDRS), ("reverb", F.EFFECT_ADDRS["reverb"]), ("chorus", F.EFFECT_ADDRS["chorus"]),
          ("variation", F.EFFECT_ADDRS["variation"]), ("eq", F.MULTI_EQ_ADDRS), ("insertion", F.INSERTION_ADDRS)]
for b, addrs in blocks:
    for a in addrs: dump("for %s %d" % (b, a), x.messages_for(b, a, 0, 3))
for p in (0, 9, 31):
    for a in F.PART_ADDRS: dump("for part %d %d" % (p, a), x.messages_for("part", a, p))
for pe in (0, 1):
    for bulk in (0, 1):
        for dr in (0, 1):
            kw = dict(part_eq=bool(pe), drums=bool(dr), device=1)
            dump("all pe%d bulk%d dr%d" % (pe, bulk, dr), x.bulk_messages(**kw) if bulk else x.all_messages(**kw))
y = F.XGEFile(bytes(x.data)); y.set("part", 7, 2, 9); y.set("part", 7, 3, 4)
dump("all drums", y.bulk_messages()); dump("all drums params", y.all_messages())
dump("part9", y.part_bulk_messages(9)); dump("some", y.bulk_messages(parts=[4, 9]))
print("schedule %.6f" % F.sysex_schedule(x.bulk_messages())[-1])
z = F.XGEFile()
for m in F.split_sysex(b"".join(bytes(m) for m in x.bulk_messages())): F.apply_xg_sysex(z, m)
print("roundtrip diff %d" % sum(z.data[i] != x.data[i] for i in range(0x0D84)))
if len(sys.argv) >= 6:
    import tempfile
    y = F.XGEFile(bytes(x.data)); t = tempfile.mktemp()
    F.load_xgp(y, 3, sys.argv[3]); F.save_xgp(y, 3, t); print("xgp 1 same %d" % (open(t,'rb').read() == open(sys.argv[3],'rb').read()))
    print("xgd %d" % F.load_xgd(y, 9, sys.argv[4])); F.save_xgd(y, 9, t); a = open(t,'rb').read(); b = open(sys.argv[4],'rb').read()
    print("xgd diff %d" % sum(a[i] != b[i] for i in range(len(b))))
    F.load_xgf(y, sys.argv[5]); F.save_xgf(y, t); print("xgf 1 same %d" % (open(t,'rb').read() == open(sys.argv[5],'rb').read()))
    hx("image", y.data)
