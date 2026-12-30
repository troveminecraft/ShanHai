#include "SaveGate.h"
namespace client::savegate {
inline std::atomic<LevelData const*> bound{nullptr};
inline std::atomic_bool recorded{false};
inline void bind(std::filesystem::path const &root, LevelData const &data, bool fresh) {
    if (!prepare(root,fresh)) {
        terrain::log().error("Save gate: invalid marker or unsafe path, protection unavailable");
        return;
    }
    recorded.store(false);
    bound.store(&data);
    terrain::log().info("Save gate: bound verified world fresh={}",fresh);
}
inline bool matches(CompoundTag const &tag, Version const &v) {
    if (!tag.contains(key,Tag::List) || !tag.contains("Generator",Tag::Int) ||
        tag.at("Generator").get<IntTag>().data!=2 || !tag.contains("FlatWorldLayers",Tag::String) ||
        std::string_view(tag.at("FlatWorldLayers")).find("TheVoid")==std::string_view::npos ||
        !tag.contains("StorageVersion",Tag::Int) || !tag.contains("RandomSeed")) return false;
    auto const &list=tag.at(key).get<ListTag>();
    if (list.size()!=v.size()) return false;
    for (size_t i=0;i<v.size();++i)
        if (!list[i] || list[i]->getId()!=Tag::Int || static_cast<IntTag const&>(*list[i]).data!=v[i])
            return false;
    return true;
}
inline void change(CompoundTag &tag, Version const &v) {
    static_cast<IntTag&>(*tag.at(key).get<ListTag>()[0]).data=v[0];
}
LL_TYPE_INSTANCE_HOOK(ReadGate, ll::memory::HookPriority::Normal, CompoundTag,
                      &CompoundTag::$load, Bedrock::Result<void>, IDataInput &input) {
    auto result=origin(input);
    if (result && size()>=6 && contains(marker) && contains(marker,Tag::Int) &&
        at(marker).get<IntTag>().data==1 && matches(*this,gated)) {
        change(*this,minimum);
        terrain::log().info("Save gate: restored 26.60 minimum in memory");
    }
    return result;
}
LL_TYPE_INSTANCE_HOOK(WriteGate, ll::memory::HookPriority::Normal, LevelData,
                      &LevelData::createTag, std::unique_ptr<CompoundTag>) {
    auto tag=origin();
    if (bound.load()==this && tag && matches(*tag,minimum)) {
        tag->putInt(marker,1);
        change(*tag,gated);
        if (!recorded.exchange(true)) terrain::log().info("Save gate: encoded minimum in level tag");
    }
    return tag;
}
}
