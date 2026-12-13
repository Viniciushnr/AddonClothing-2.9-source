#include "AutoInput.hpp"
#include "Engine.hpp"
#include "Locale.hpp"
#include "Stores.hpp"

#include <algorithm>
#include <bcrypt.h>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace clothing {
namespace {
using namespace automatic;
constexpr std::wstring_view Owner = L"AddonClothingGenerated";
constexpr wchar_t PortugueseDrop[] = L"Roupas";
constexpr wchar_t EnglishDrop[] = L"Clothes";
constexpr wchar_t IndexName[] = L"generated-cache.txt";
constexpr std::string_view Marker = "Addon Clothing automatic resources v1\n";

bool Linked(const fs::path& path) {
    const auto flags = GetFileAttributesW(path.c_str());
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_REPARSE_POINT);
}

class CacheLock {
public:
    explicit CacheLock(const fs::path& game) {
        auto hash = 14695981039346656037ull;
        for (wchar_t c : game.lexically_normal().wstring()) {
            if (c >= L'A' && c <= L'Z') c += 32;
            hash = (hash ^ c) * 1099511628211ull;
        }
        const auto name = L"Local\\AddonClothingAuto-" + std::to_wstring(hash);
        mutex = CreateMutexW(nullptr, FALSE, name.c_str());
        const auto result = mutex ? WaitForSingleObject(mutex, 5000) : WAIT_FAILED;
        locked = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
    }
    ~CacheLock() {
        if (locked) ReleaseMutex(mutex);
        if (mutex) CloseHandle(mutex);
    }
    explicit operator bool() const { return locked; }
    CacheLock(const CacheLock&) = delete;
    CacheLock& operator=(const CacheLock&) = delete;

private:
    HANDLE mutex{};
    bool locked{};
};

std::wstring Lower(std::wstring name) {
    for (auto& c : name) if (c >= L'A' && c <= L'Z') c += 32;
    return name;
}

std::string AsciiName(const fs::path& path) {
    const auto name = path.filename().wstring();
    const auto length = FoldStringW(MAP_COMPOSITE, name.c_str(), -1, nullptr, 0);
    std::wstring expanded;
    if (length > 0) {
        expanded.resize(length);
        FoldStringW(MAP_COMPOSITE, name.c_str(), -1, expanded.data(), length);
    }
    std::string title;
    for (const auto c : expanded.empty() ? name : expanded) {
        if (title.size() >= 28) break;
        if ((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'-' || c == L'_')
            title.push_back(static_cast<char>(c));
        else if (c == L' ' && !title.empty() && title.back() != ' ') title.push_back(' ');
    }
    while (!title.empty() && title.back() == ' ') title.pop_back();
    return title.empty() ? UnnamedClothes : title;
}

bool MatchesFolder(const std::wstring& name, const char* alias) {
    const auto folder = Lower(fs::path(alias).wstring());
    return name == folder || (folder.ends_with(L"s") && name == folder.substr(0, folder.size() - 1));
}

const Category* CategoryForFolder(const fs::path& path) {
    const auto name = Lower(fs::path(AsciiName(path)).wstring());
    for (const auto& category : Categories) {
        if (MatchesFolder(name, category.folder) || MatchesFolder(name, category.englishFolder))
            return &category;
    }
    return nullptr;
}

const Store* StoreForFolder(const fs::path& path) {
    const auto key = [](std::wstring value) {
        std::erase_if(value, [](wchar_t c) { return c == L' ' || c == L'_' || c == L'-'; });
        return Lower(std::move(value));
    };
    const auto folder = key(path.filename().wstring());
    for (const auto& store : Stores)
        if (folder == key(fs::path(store.folder).wstring())) return &store;
    return nullptr;
}

bool AddStore(std::string& stores, const Store& store) {
    if (StoreListContains(stores, store.code)) return false;
    if (!stores.empty()) stores += ',';
    stores += store.code;
    return true;
}

std::string VariantLabel(const std::string& pack, const Variant& variant, bool repeated, std::set<std::string>& labels) {
    auto suffix = AsciiName(repeated && variant.name.has_parent_path() ? variant.name.parent_path() : variant.name.stem());
    if (suffix.starts_with(pack)) {
        // A filename such as "Camisa Azul.txd" already identifies the pack.
        if (labels.insert(suffix).second) return suffix;
    }
    if (suffix.size() > 15) suffix.resize(15);
    auto combined = pack.substr(0, 25 - suffix.size()) + " - " + suffix;
    const auto stem = combined;
    for (unsigned i = 2; !labels.insert(combined).second; ++i) {
        const auto number = " " + std::to_string(i);
        combined = stem.substr(0, 28 - number.size()) + number;
    }
    return combined;
}

std::string Hex(View data) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string result;
    for (const auto byte : data) {
        result.push_back(digits[byte >> 4]);
        result.push_back(digits[byte & 15]);
    }
    return result;
}

std::array<Byte, 32> Digest(View data) {
    BCRYPT_ALG_HANDLE algorithm{};
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0)
        throw std::runtime_error("SHA-256 unavailable");
    std::array<Byte, 32> result{};
    BCRYPT_HASH_HANDLE hash{};
    auto status = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0);
    if (status == 0) {
        status = BCryptHashData(hash, const_cast<Byte*>(data.data()), static_cast<ULONG>(data.size()), 0);
        if (status == 0) status = BCryptFinishHash(hash, result.data(), result.size(), 0);
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (status != 0) throw std::runtime_error("could not calculate SHA-256");
    return result;
}

std::set<std::wstring> ReadPlayerDirectory(const fs::path& archive) {
    std::ifstream in(archive, std::ios::binary);
    std::array<Byte, 8> header{};
    if (!in.read(reinterpret_cast<char*>(header.data()), header.size()) || U32(header, 0) != 0x32524556)
        throw std::runtime_error("player.img is missing or invalid");
    const auto count = U32(header, 4);
    if (!count || 8ull + count * 32ull > fs::file_size(archive))
        throw std::runtime_error("invalid player.img directory size");
    std::set<std::wstring> names;
    for (unsigned i = 0; i < count; ++i) {
        std::array<Byte, 32> entry{};
        if (!in.read(reinterpret_cast<char*>(entry.data()), entry.size())) throw std::runtime_error("truncated player.img directory");
        const auto name = std::string_view(reinterpret_cast<const char*>(entry.data() + 8), 24);
        std::wstring wideName;
        for (const auto c : name.substr(0, name.find('\0'))) wideName += static_cast<unsigned char>(c);
        const auto lower = Lower(wideName);
        if (!names.insert(lower).second) throw std::runtime_error("duplicate name in player.img");
    }
    return names;
}

void ScanModLoader(const fs::path& directory, const fs::path& cache, std::vector<fs::path>& archives,
                   std::map<std::wstring, fs::path>& loose) {
    const auto parent = Lower(directory.filename().wstring());
    const bool clothesFolder = parent == L"player.img" || parent == L"player_img";
    for (const auto& entry : fs::directory_iterator(directory)) {
        if (entry.is_directory()) {
            const auto name = Lower(entry.path().filename().wstring());
            if (name.starts_with(L".") || entry.path() == cache ||
                (parent == L"addon clothing" && (name == L"roupas" || name == L"clothes")) ||
                Linked(entry.path())) continue;
            ScanModLoader(entry.path(), cache, archives, loose);
            continue;
        }
        const auto file = Lower(entry.path().filename().wstring());
        if (file == L"player.img") {
            if (entry.is_regular_file() && !Linked(entry.path())) archives.push_back(entry.path());
            continue;
        }
        if (!clothesFolder) continue;
        const auto ext = Lower(entry.path().extension().wstring());
        if ((ext == L".txd" || ext == L".dff") && entry.is_regular_file() && !Linked(entry.path()))
            loose.try_emplace(file, entry.path());
    }
}

struct PackInput {
    fs::path path;
    const Category* category;
    const Store* store;
};

enum class FolderRole { Root, Store, Category };

void AddInputs(const fs::path& folder, const Category* category, const Store* store,
               std::vector<PackInput>& inputs, FolderRole role) {
    bool loose = false;
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.path().filename().wstring().starts_with(L".") || Linked(entry.path())) continue;
        const auto ext = Lower(entry.path().extension().wstring());
        if (entry.is_directory()) {
            if (const auto* childStore = role == FolderRole::Root ? StoreForFolder(entry.path()) : nullptr) {
                AddInputs(entry.path(), category, childStore, inputs, FolderRole::Store);
            } else if (const auto* child = role != FolderRole::Category ? CategoryForFolder(entry.path()) : nullptr) {
                AddInputs(entry.path(), child, store, inputs, FolderRole::Category);
            } else inputs.push_back({entry.path(), category, store});
        } else if (entry.is_regular_file()) {
            if (ext == L".zip") inputs.push_back({entry.path(), category, store});
            if (ext == L".dff" || ext == L".txd") loose = true;
        }
    }
    if (loose) inputs.push_back({folder, category, store});
}

std::vector<PackInput> Inputs() {
    const auto* primaryName = AddonEnglish ? EnglishDrop : PortugueseDrop;
    const auto* secondaryName = AddonEnglish ? PortugueseDrop : EnglishDrop;
    const auto mod = modLoaderRoot / L"Addon Clothing";
    const auto legacy = root / L"AddonClothing";
    const auto folder = mod / primaryName;
    if (Linked(folder) || Linked(mod))
        throw std::runtime_error("automatic input folder uses a link");
    fs::create_directories(folder);
    for (const auto& store : Stores) {
        const auto storeFolder = folder / store.folder;
        if (Linked(storeFolder)) continue;
        for (const auto& category : Categories) {
            const auto path = storeFolder / (AddonEnglish ? category.englishFolder : category.folder);
            if (!fs::exists(path) && !Linked(path)) fs::create_directories(path);
        }
    }
    std::vector<PackInput> inputs;
    for (const auto& input : {folder, mod / secondaryName, legacy / primaryName, legacy / secondaryName}) {
        if (Linked(input) || Linked(input.parent_path()) || !fs::is_directory(input)) continue;
        const auto start = inputs.size();
        AddInputs(input, CategoryForSlot(0), &Stores.front(), inputs, FolderRole::Root);
        std::ranges::sort(inputs.begin() + start, inputs.end(), {}, &PackInput::path);
    }
    return inputs;
}

fs::path ReserveTemp(const fs::path& directory) {
    wchar_t uniqueName[MAX_PATH];
    if (!GetTempFileNameW(directory.c_str(), L"acl", 0, uniqueName))
        throw std::runtime_error("could not reserve an automatic cache temporary file");
    return fs::path(uniqueName);
}

bool Publish(const fs::path& temp, const fs::path& path) {
    if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    fs::remove(temp);
    return false;
}

void Write(const fs::path& path, View bytes, bool checkContents = true) {
    if (Linked(path)) throw std::runtime_error("automatic cache output uses a link");
    if (checkContents && fs::is_regular_file(path) && fs::file_size(path) == bytes.size() &&
        std::ranges::equal(ReadFile(path, MaxAsset), bytes)) return;
    const auto temp = ReserveTemp(path.parent_path());
    {
        std::ofstream out(temp, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        out.close();
        if (!out) {
            fs::remove(temp);
            throw std::runtime_error("could not write automatic cache");
        }
    }
    if (!Publish(temp, path))
        throw std::runtime_error("could not publish automatic cache");
}

enum class HardLink { Unavailable, Created, Reused };

HardLink MountLoose(const fs::path& source, const fs::path& path) {
    if (source.empty()) return HardLink::Unavailable;
    const auto attributes = GetFileAttributesW(source.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return HardLink::Unavailable;
    std::error_code error;
    if (fs::equivalent(source, path, error)) return HardLink::Reused;
    const auto temp = ReserveTemp(path.parent_path());
    fs::remove(temp);
    if (!CreateHardLinkW(temp.c_str(), source.c_str(), nullptr)) return HardLink::Unavailable;
    return Publish(temp, path) ? HardLink::Created : HardLink::Unavailable;
}

bool Generated(std::string_view name) {
    const bool model = name.starts_with("am") && name.ends_with(".dff");
    const bool texture = name.starts_with("ac") && name.ends_with(".txd");
    if (name.size() != 20 || (!model && !texture)) return false;
    return std::ranges::all_of(name.substr(2, 14), [](char c) {
        return (c >= 'a' && c <= 'f') || (c >= '0' && c <= '9');
    });
}

struct FileStamp {
    std::uint64_t size{}, modified{};
    bool operator==(const FileStamp&) const = default;
};

FileStamp Metadata(const fs::path& path) {
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return {};
    return {static_cast<std::uint64_t>(info.nFileSizeHigh) << 32 | info.nFileSizeLow,
            static_cast<std::uint64_t>(info.ftLastWriteTime.dwHighDateTime) << 32 | info.ftLastWriteTime.dwLowDateTime};
}

struct CacheRecord { std::string key; FileStamp stamp; };
using CacheIndex = std::map<std::string, CacheRecord>;
struct Resource { std::string key; Variant source; bool reuseCopy; };
using Resources = std::map<std::string, Resource>;

void PreferLooseFile(Resources& resources, const std::string& name, const Variant& source) {
    if (source.looseFile.empty()) return;
    const auto entry = resources.find(name);
    if (entry != resources.end() && entry->second.source.looseFile.empty()) entry->second.source = source;
}

CacheIndex ReadCache(const fs::path& mod, const fs::path& index) {
    const auto marker = mod / fs::path(Owner);
    if (Linked(mod.parent_path()) || Linked(mod) || Linked(mod / L"player.img") ||
        Linked(marker) || Linked(index) || !fs::is_regular_file(marker) || !fs::is_regular_file(index)) return {};
    if (!std::ranges::equal(ReadFile(marker, 64), Marker)) return {};
    std::ifstream stream(index, std::ios::binary);
    std::string header;
    if (!(stream >> header) || header != "addon-clothing-cache-1") return {};
    CacheIndex records;
    std::string name, key;
    FileStamp stamp;
    while (stream >> name >> key >> stamp.size >> stamp.modified) {
        if (Generated(name) && key.size() <= 96 && stamp.size && stamp.size <= MaxAsset)
            records.emplace(std::move(name), CacheRecord{std::move(key), stamp});
    }
    return records;
}

bool Reuse(const CacheIndex& cache, const fs::path& mod, const std::string& name, const std::string& key) {
    const auto entry = cache.find(name);
    return entry != cache.end() && entry->second.key == key &&
        Metadata(mod / L"player.img" / name) == entry->second.stamp;
}

void Sync(const fs::path& mod, const fs::path& indexPath, const Resources& resources, const std::string& labels) {
    if (resources.empty() && !fs::exists(mod)) return;
    const auto mount = mod / L"player.img";
    const auto marker = mod / fs::path(Owner);
    if (Linked(mod.parent_path()) || Linked(mod) || Linked(mount) || Linked(marker) || Linked(indexPath.parent_path()))
        throw std::runtime_error("automatic cache folder uses a link");
    if (fs::exists(mod)) {
        if (!fs::is_regular_file(marker) ||
            !std::ranges::equal(ReadFile(marker, 64), Marker))
            throw std::runtime_error("automatic cache folder already belongs to another mod");
    } else {
        fs::create_directories(mod);
        Write(marker, View(reinterpret_cast<const Byte*>(Marker.data()), Marker.size()));
    }
    fs::create_directories(mount);
    for (const auto& entry : fs::directory_iterator(mount)) {
        const auto name = entry.path().filename().string();
        if (entry.is_regular_file() && !Linked(entry.path()) && Generated(name) && !resources.contains(name))
            fs::remove(entry.path());
    }
    std::stringstream index;
    index << "addon-clothing-cache-1\n";
    unsigned reused{}, linked{}, looseCopies{};
    for (const auto& [name, resource] : resources) {
        const auto path = mount / name;
        if (Linked(path)) throw std::runtime_error("automatic cache output uses a link");
        const auto link = MountLoose(resource.source.looseFile, path);
        if (link != HardLink::Unavailable) {
            if (link == HardLink::Reused) ++reused;
            ++linked;
            // A hard link shares the source's contents. Only independent copies belong in the cache index.
            continue;
        }
        if (resource.reuseCopy) ++reused;
        else {
            const auto bytes = resource.source.read();
            if (Hex(Digest(bytes)) != std::string_view(resource.key).substr(3))
                throw std::runtime_error("clothing source changed during startup");
            Write(path, bytes, false);
        }
        if (!resource.source.looseFile.empty()) ++looseCopies;
        const auto stamp = Metadata(path);
        if (!stamp.size) throw std::runtime_error("automatic clothing cache output missing");
        index << name << ' ' << resource.key << ' ' << stamp.size << ' ' << stamp.modified << '\n';
    }
    const auto info = index.str();
    Write(indexPath, View(reinterpret_cast<const Byte*>(info.data()), info.size()));
    const auto fxt = mod / L"AddonClothingAuto.fxt";
    if (labels.empty()) {
        if (fs::is_regular_file(fxt) && !Linked(fxt)) fs::remove(fxt);
    } else Write(fxt, View(reinterpret_cast<const Byte*>(labels.data()), labels.size()));
    if (!resources.empty()) {
        Log(("automatic cache: " + std::to_string(reused) + "/" + std::to_string(resources.size()) +
            " resources reused; " + std::to_string(linked) + " hard links").c_str());
        if (looseCopies)
            Log(("automatic cache: used copies for " + std::to_string(looseCopies) +
                " loose assets because hard links were unavailable").c_str());
    }
}
}

void LoadAutomaticPacks() {
    const CacheLock lock(root);
    if (!lock) {
        Log("automatic clothing startup skipped because its cache is busy");
        return;
    }
    const auto oldCache = modLoaderRoot / L"Addon Clothing - Automatico";
    const auto oldMarker = oldCache / fs::path(Owner);
    const bool useOld = !Linked(oldCache) && !Linked(oldMarker) && fs::is_regular_file(oldMarker) &&
        fs::file_size(oldMarker) == Marker.size() && std::ranges::equal(ReadFile(oldMarker, 64), Marker);
    const auto cacheFolder = useOld ? oldCache : modLoaderRoot / L"Addon Clothing/Automatico";
    const auto indexPath = useOld && fs::is_directory(root / L"AddonClothing")
        ? root / L"AddonClothing" / IndexName : cacheFolder / IndexName;
    Resources resources;
    std::string labels;
    std::vector<Item> additions;
    std::unordered_map<std::string, std::size_t> addonIds;
    std::map<std::string, std::string> manualStoreUpdates;
    std::size_t occupied{};
    try {
        const auto inputs = Inputs();
        if (!inputs.empty() || !items.empty()) {
            CacheIndex cache;
            try { cache = ReadCache(cacheFolder, indexPath); }
            catch (const std::exception&) { Log("automatic cache index ignored"); }
            std::vector<fs::path> archives;
            std::map<std::wstring, fs::path> loose;
            ScanModLoader(modLoaderRoot, cacheFolder, archives, loose);
            const auto stock = root / L"models/player.img";
            if (fs::is_regular_file(stock)) archives.push_back(stock);
            if (archives.empty()) throw std::runtime_error("player.img is missing");
            std::set<std::wstring> nativeNames;
            // ModLoader mounts one base archive. Reserve room for any of the available bases.
            for (const auto& archive : archives) {
                auto names = ReadPlayerDirectory(archive);
                const auto extra = std::ranges::count_if(loose, [&](const auto& entry) {
                    return !names.contains(entry.first);
                });
                occupied = std::max(occupied, names.size() + static_cast<std::size_t>(extra));
                nativeNames.merge(names);
            }
            auto allocated = nativeNames;
            for (const auto& [name, path] : loose) allocated.insert(name);
            std::set<std::string> tags;
            for (const auto& item : items) tags.insert(item.tag);
            for (const auto& [input, category, store] : inputs) {
                const auto name = AsciiName(fs::is_directory(input) ? input : input.stem());
                try {
                    auto pack = ReadPack(input);
                    const auto modelBytes = pack.model.read();
                    CheckModel(modelBytes);
                    const auto dffHash = Digest(modelBytes);
                    const auto modelHash = Hex(dffHash);
                    const auto modelKey = "d1-" + modelHash;
                    const auto model = "am" + modelHash.substr(0, 14);
                    const auto dff = model + ".dff";
                    const auto wideDff = fs::path(dff).wstring();
                    if (nativeNames.contains(wideDff)) throw std::runtime_error("automatic model name already exists");
                    if (const auto prev = loose.find(wideDff); prev != loose.end() &&
                        !std::ranges::equal(ReadFile(prev->second, MaxAsset), modelBytes))
                        throw std::runtime_error("automatic model name already belongs to another resource");
                    if (const auto prev = resources.find(dff); prev != resources.end() && prev->second.key != modelKey)
                        throw std::runtime_error("automatic model hash collision");
                    std::set<std::string> packLabels;
                    std::map<std::wstring, unsigned> filenames;
                    for (const auto& variant : pack.variants) ++filenames[Lower(variant.name.filename().wstring())];
                    for (const auto& variant : pack.variants) {
                        const auto title = pack.variants.size() == 1 ? name : VariantLabel(name, variant,
                            filenames.at(Lower(variant.name.filename().wstring())) > 1, packLabels);
                        try {
                            auto raw = variant.read();
                            CheckTexture(raw);
                            const auto txdHash = Digest(raw);
                            std::array<Byte, 65> signature;
                            std::ranges::copy(txdHash, signature.begin());
                            std::ranges::copy(dffHash, signature.begin() + txdHash.size());
                            signature.back() = static_cast<Byte>(category->textureSlot);
                            // Keep the original ID scheme for existing Torso purchases.
                            const auto id = "roupa_" + Hex(Digest(View(signature).first(category->textureSlot ? 65 : 64))).substr(0, 24);
                            const auto token = Hex(Digest(View(reinterpret_cast<const Byte*>(id.data()), id.size())));
                            const auto texture = "ac" + token.substr(0, 14);
                            const auto txd = texture + ".txd";
                            if (const auto existing = addonIds.find(id); existing != addonIds.end()) {
                                PreferLooseFile(resources, dff, pack.model);
                                PreferLooseFile(resources, txd, variant);
                                if (AddStore(additions[existing->second].stores, *store))
                                    Log(("automatic clothing also sold by " + std::string(store->folder) + ": " + title).c_str());
                                continue;
                            }
                            if (const auto existing = std::ranges::find(items, id, &Item::id); existing != items.end()) {
                                if (existing->slot == category->textureSlot && existing->model == model && existing->texture == texture) {
                                    auto& stores = manualStoreUpdates.try_emplace(id, existing->stores).first->second;
                                    AddStore(stores, *store);
                                }
                                continue;
                            }
                            const auto makeTag = [&](std::size_t start) {
                                auto tag = "A" + token.substr(start, 6);
                                for (auto& c : tag) if (c >= 'a' && c <= 'f') c -= 32;
                                return tag;
                            };
                            auto tag = makeTag(0);
                            for (std::size_t start = 1; tags.contains(tag); ++start) {
                                if (start + 6 > token.size()) throw std::runtime_error("catalog tag collision");
                                tag = makeTag(start);
                            }
                            const auto wideTxd = fs::path(txd).wstring();
                            if (allocated.contains(wideTxd)) throw std::runtime_error("automatic texture name already exists");
                            const bool writeModel = !allocated.contains(wideDff);
                            const auto needed = writeModel ? 2u : 1u;
                            // The old t1 cache stored converted TXDs. Only reuse exact copies.
                            const auto key = "t2-" + Hex(txdHash);
                            const bool reuseTexture = Reuse(cache, cacheFolder, txd, key);
                            resources.emplace(txd, Resource{key, variant, reuseTexture});
                            if (writeModel) {
                                const bool reuseModel = Reuse(cache, cacheFolder, dff, modelKey);
                                resources.emplace(dff, Resource{modelKey, pack.model, reuseModel});
                            } else PreferLooseFile(resources, dff, pack.model);
                            allocated.insert(wideDff);
                            allocated.insert(wideTxd);
                            occupied += needed;
                            tags.insert(tag);
                            Item item;
                            item.id = id; item.texture = texture; item.model = model; item.tag = tag;
                            item.stores = store->code; item.price = 20; item.slot = category->textureSlot;
                            addonIds.emplace(id, additions.size());
                            additions.push_back(std::move(item));
                            labels += tag + " " + title + "\n";
                            const auto* folder = AddonEnglish ? category->englishFolder : category->folder;
                            Log(("automatic clothing registered: " + title + " [" + folder + "] at " + store->folder).c_str());
                        } catch (const std::exception& e) {
                            Log(("automatic clothing skipped: " + title + " (" + e.what() + ")").c_str());
                        }
                    }
                } catch (const std::exception& e) {
                    Log(("automatic clothing skipped: " + name + " (" + e.what() + ")").c_str());
                }
            }
        }
    } catch (const std::exception& e) {
        Log(("automatic clothing disabled: " + std::string(e.what())).c_str());
        resources.clear(); labels.clear(); additions.clear(); manualStoreUpdates.clear();
        occupied = 0;
    }
    if (!InstallExpandedTables(occupied, items.size() + additions.size())) {
        Log("automatic clothing disabled: unable to expand the game tables");
        Sync(cacheFolder, indexPath, {}, {});
        items.clear();
        return;
    }
    Sync(cacheFolder, indexPath, resources, labels);
    for (auto& item : items) {
        if (const auto update = manualStoreUpdates.find(item.id); update != manualStoreUpdates.end())
            item.stores = std::move(update->second);
    }
    std::ranges::move(additions, std::back_inserter(items));
    std::ranges::sort(items, {}, &Item::id);
}
}
