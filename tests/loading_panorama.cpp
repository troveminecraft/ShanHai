#include "runtime/LoadingPanorama.h"
#include <cassert>
#include <set>

int main() {
    for (double w : {120., 384., 853.5, 1920., 4096.}) {
        std::set<int> faces;
        for (int turn=-720; turn<=720; ++turn) {
            float end=0, prevU=0;
            int prev=-1, count=0;
            mountains::loading::projectPanorama(w,480,turn*std::numbers::pi/360,
              [&](int face,float l,float r,float u,float v,float span) {
                assert(face>=0 && face<4 && end==l && r>=l);
                assert(u>=0 && v>=u && v<=1 && span>0 && span<=1);
                if (prev>=0 && prev!=face) {
                    assert(face==(prev+1)%4 && prevU>.99999f && u<.00001f);
                } else if(prev>=0) assert(std::abs(prevU-u)<.00001f);
                faces.insert(face);
                prev=face; end=r; prevU=v;
                assert(++count<=194);
              });
            assert(end==float(w));
        }
        assert(faces.size()==4);
    }
}
