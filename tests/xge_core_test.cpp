// license:BSD-3-Clause
// Dumps everything xge_core builds, in the same text form as tools/xge_core_dump.py
// does with XG Editerer's Python. The two dumps must be identical.
//   xge_core_test <file.XGE> [part.XGP drums.XGD fx.XGF] > cpp.txt
#include "xge/xge_core.h"
#include <cstdio>
using namespace xge;

static void hex(const char *tag, const message &m)
{
	printf("%s", tag);
	for (uint8_t b : m) printf(" %02x", b);
	printf("\n");
}
static void dump(const char *tag, const messages &ms)
{
	printf("== %s %zu\n", tag, ms.size());
	for (const message &m : ms) hex("", m);
}

int main(int argc, char **argv)
{
	bytes f;
	if (argc < 2 || !load_file(argv[1], f)) return 1;
	image x(widen(f));   // as XGEFile: parts 33-64 follow the file
	hex("default", default_image());
	printf("tune %d detune0 %d\n", x.master_tune(), x.part_detune(0));
	for (block b : { block::reverb, block::chorus, block::variation, block::insertion })
		for (int i = 0; i < 16; i++) printf("%s.%d %d\n", block_name(b), i, x.effect_param(b, i));
	for (block b : { block::system, block::reverb, block::chorus, block::variation, block::eq, block::insertion })
		for (int a : addrs_of(b)) dump((std::string("for ") + block_name(b) + " " + std::to_string(a)).c_str(), x.messages_for(b, a, 0, 3));
	for (int p : { 0, 9, 31 })
		for (int a : addrs_of(block::part)) dump(("for part " + std::to_string(p) + " " + std::to_string(a)).c_str(), x.messages_for(block::part, a, p));
	for (int pe = 0; pe < 2; pe++) for (int bulk = 0; bulk < 2; bulk++) for (int dr = 0; dr < 2; dr++) {
		send_options o; o.part_eq = pe; o.drums = dr; o.device = 1;
		dump(("all pe" + std::to_string(pe) + " bulk" + std::to_string(bulk) + " dr" + std::to_string(dr)).c_str(),
		     bulk ? x.bulk_messages(o) : x.all_messages(o));
	}
	{ image y(x.data); y.set(block::part, 0x07, 2, 9); y.set(block::part, 0x07, 3, 4);
	  send_options o; dump("all drums", y.bulk_messages(o)); dump("all drums params", y.all_messages(o));
	  dump("part9", y.part_bulk_messages(9, o)); o.all_parts = false; o.parts = { 4, 9 }; dump("some", y.bulk_messages(o)); }
	auto sch = schedule(x.bulk_messages(send_options{}));
	printf("schedule %.6f\n", sch.back());
	// sysex round trip
	{ image y; for (const message &m : split_sysex(join(x.bulk_messages(send_options{})))) apply_xg_sysex(y, m);
	  int diff = 0; for (int i = 0; i < 0x0D84; i++) diff += y.data[size_t(i)] != x.data[size_t(i)];
	  printf("roundtrip diff %d\n", diff); }
	if (argc >= 5) {
		bytes p, d, fx; load_file(argv[2], p); load_file(argv[3], d); load_file(argv[4], fx);
		image y(x.data);
		const bool lp = load_xgp(y, 3, p);
		printf("xgp %d same %d\n", lp, make_xgp(y, 3) == p);
		printf("xgd %d\n", load_xgd(y, 9, d)); bytes d2 = make_xgd(y, 9);
		int dd = 0; for (size_t i = 0; i < d.size(); i++) dd += d2[i] != d[i]; printf("xgd diff %d\n", dd);
		const bool lf = load_xgf(y, fx);
		printf("xgf %d same %d\n", lf, make_xgf(y) == fx);
		hex("image", y.data);
	}
	return 0;
}
