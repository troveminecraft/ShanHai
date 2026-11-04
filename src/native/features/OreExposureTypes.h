#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace nativegen::features {
// Shared value descriptions: neither the carving passes nor ore exposure own a
// terrain generator through these types. Coordinates remain game-world X/Z.
struct ClosedRiftColumn {bool valid=false;int top=0,floor=0;double distance=0,opening=0,undercut=0;};
struct DetailSite {int x=0,z=0,y=0,type=0;double radius=0,angle=0;};
struct GrottoRun {int column,lo,hi,block;};
using GrottoColumns=std::unordered_map<uint64_t,std::vector<GrottoRun>>;

// The recipe's grotto runs are populated before generation and then immutable.
// Copy the matching interval values into a cached column, so cache entries do
// not borrow vector elements from the source index or retain a provider.
struct OreGrottoInterval {int lo,hi,block;};
struct OreHaloCarves {
 ClosedRiftColumn rift;
 std::vector<DetailSite> details;
 std::vector<OreGrottoInterval> grotto;
};
}
