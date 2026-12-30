#include <cassert>
#include "summary.hpp"
using namespace bench;

int main() {
  for (int i = 0; i < 128; ++i) {
    const auto t = static_cast<Byte>(i);
    for (int v : {0, 1, 127, 128, 16383, 16384, 499999, kTimeout, kTxError, kWrongNote, kReady}) {
      Decoder d;
      const auto frames = report(t, v);
      for (int j = 0; j < 4; ++j) {
        const auto [h,s,a,b] = frames[j];
        assert(h == 11 && s == kControl && a == 80+j && b < 128);
        assert(d.feed(a,b,t) == (j == 3));
      }
      assert(d.value == v);
      for (const auto& p : frames) assert(!d.feed(p[2],p[3],t^1));
      assert(!d.feed(80,t,t) && !d.feed(82,5,t) && !d.feed(83,1,t));
    }
    const Probe a{kEcho,t}, b{kThrough,t}, c{kClip,t};
    assert(a.status()==0x9F && b.status()==0x9D && c.status()==0x91);
    assert(a.note()==96+i%2 && b.note()==a.note() && c.note()==60+i%2);
    assert(c.relevant({9,0x91,c.note(),1}));
    assert(!c.relevant({9,0x92,c.note(),1}));
    assert(!c.relevant({9,0x91,c.note(),0}));
    assert(!c.relevant({8,0x81,c.note(),64}));
    assert(!c.relevant({14,0xE0,5,64}));
  }
  assert(median({1,3,7})==3 && median({1,4})==2.5);
  assert(percentile({1,2,3,4},.95)==4);
  std::cout << "OK: reports, tokens, routing, filters, quantiles\n";
}
