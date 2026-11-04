#undef NDEBUG
#include "native/features/VanillaOreWriter.h"
#include <cassert>
#include <iostream>
#include <set>

using namespace nativegen;

int main(){
    Surface mountain;mountain.biome=5;mountain.mount=1;mountain.height=480;
    assert(!features::vanillaOreCondition(1,mountain,true,false,0,0));
    assert(features::vanillaOreCondition(1,mountain,true,true,0,0));
    mountain.glacier=.1;
    assert(!features::vanillaOreCondition(1,mountain,true,true,0,0));
    Surface plain;plain.biome=8;plain.height=180;
    assert(features::vanillaOreCondition(2,plain,true,false,-.2,0));
    assert(!features::vanillaOreCondition(2,plain,false,false,-.2,0));
    assert(!features::vanillaOreCondition(2,plain,true,false,-.14,0));

    unsigned oreCells=0,haloQueries=0,exposureRejected=0;
    for(int height:{384,576}){
        std::array<Surface,256> surfaces;surfaces.fill(plain);
        std::array<double,256> rock{},habitat{};
        for(int chunk=-4;chunk<4;++chunk){
            const int x0=32768+chunk*16,z0=32768-16;
            // Alternate replaceable stone/deepslate and protected geological,
            // water, bedrock, tree and air columns. The writer must never
            // mistake a convenient custom rock or decoration for vanilla ore host.
            constexpr int materials[]={2,95,48,97,8,1,10,0};
            std::vector<uint16_t> before(256*height);
            for(int i=0;i<256;++i)for(int y=-64;y<=180;++y)
                before[i*height+y+64]=uint16_t(materials[i%8]);
            auto run=[&](bool exposed){
                auto raw=before;
                std::set<std::pair<int,int>> sampled;
                unsigned airQueries=0;
                features::vanillaOreProfiles(x0,z0,{height,271828u,true,true},raw,surfaces,rock,habitat,
                    [&](int x,int z){
                        assert(x>=x0-1&&x<=x0+16&&z>=z0-1&&z<=z0+16);
                        assert(x<x0||x>=x0+16||z<z0||z>=z0+16);
                        assert(sampled.emplace(x,z).second); // one surface sample per halo column
                        return plain;
                    },
                    [&](Surface const&s,int x,int y,int z){
                        assert(s.height==180&&y>=-64&&y<height-64);
                        assert(sampled.contains({x,z}));++airQueries;return exposed;
                    });
                assert(sampled.size()<=68);
                haloQueries+=airQueries;
                for(int i=0;i<256;++i)for(int y=-64;y<height-64;++y){
                    auto index=i*height+y+64;
                    if(before[index]==2||before[index]==95){
                        if(raw[index]!=before[index]){
                            assert(y>=-60&&y<=180);
                            assert(raw[index]>=(before[index]==95?108:100));
                            assert(raw[index]<=(before[index]==95?115:107));
                            ++oreCells;
                        }
                    }else assert(raw[index]==before[index]);
                }
                return raw;
            };
            auto sealed=run(false),open=run(true);
            assert(sealed==run(false));
            for(size_t i=0;i<sealed.size();++i)if(sealed[i]!=open[i])++exposureRejected;
        }
        // A fully empty chunk cannot ask the host for neighbours or acquire
        // any native resource, and the high air-only volume remains untouched.
        std::vector<uint16_t> empty(256*height);
        features::vanillaOreProfiles(32768,32768,{height,1u,true,true},empty,surfaces,rock,habitat,
            [&](int,int)->Surface{assert(false);return {};},
            [&](Surface const&,int,int,int){assert(false);return false;});
        assert(std::all_of(empty.begin(),empty.end(),[](auto v){return v==0;}));
    }
    assert(oreCells>0&&haloQueries>0&&exposureRejected>0);
    std::cout<<"PASS ore host materials, 384/576 bounds, repeatability and lazy read-only halo; "
             <<oreCells<<" ore cells, "<<haloQueries<<" halo air queries, "
             <<exposureRejected<<" exposure differences\n";
}
